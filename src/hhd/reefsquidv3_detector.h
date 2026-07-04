/*
 * Created on: 2025-07-06.
 *
 * This file defines the HH detector based on ReefSquid Version 3, including lightweight recent frequency update and fast eviction.
 * 
 * NOTE: based on SQUID and hence NO need ordered structure.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFSQUIDV3_DETECTOR_H
#define REEFSQUIDV3_DETECTOR_H

#include <utility> // pair
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/reef/perkey_metadata.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class Reefsquidv3Detector : public BaseDetector<KeyClass>
    {
    public:
        Reefsquidv3Detector();
        virtual ~Reefsquidv3Detector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for recent)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file

        static size_t estimateObjSize(const KeyClass& key);
    private:
        typedef std::pair<PerkeyMetadata, size_t> MetaRfreqPair;
        typedef reef::UnorderedMap<KeyClass, MetaRfreqPair, KeyHash> MetadataTable; // Track per-key metadata as well as a tuple (based on linked lists)

        MetadataTable metadata_table_;

        // For fast eviction
        size_t global_start_time_; // Global start time of the first item
        bool start_conditional_removal; // Whether the conditional removal has started
        size_t untracked_itemcnt_; // Number of arrived items of untracked objects since the last outdated removal
        size_t max_objcnt_; // Maximum number of tracked objects (used for conditional check of outdated removal)
        size_t removal_threshold_; // Just an impl trick (removal_ratio * max_objcnt, while removal_ratio = 10 by default)

        const size_t main_capacity_bytes_; // Capacity bytes for main structure
        size_t size_; // Memory usage (in units of bytes)

        // const double qmax_quantile_ratio_; // NO need to evict exactly (1 - qmax_quantile_ratio_) * n victims as in q-MAX
        const size_t squid_sample_count_;
        const size_t squid_sample_quantile_; // Used to get sample quantile freq for eviction

        void insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0);
        void findAndEvictVictims_(const size_t increased_size, const size_t current_time); // Find and evict the victims
        void outdatedRemoval_(const size_t current_time); // Remove outdated HHs if the removal condition is met
        void evictTrackedObj_(typename MetadataTable::Iterator& table_iter);
        void updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time);
    };
} // namespace reef

#include <algorithm> // sort, nth_element
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"
#include "utils/macro.h"

namespace reef
{
    // qmax_quantile_ratio_(CLI::getQmaxQuantileRatio()), 
    template <typename KeyClass>
    Reefsquidv3Detector<KeyClass>::Reefsquidv3Detector() : main_capacity_bytes_(CLI::getCapacityBytes()), squid_sample_count_(CLI::getSquidSampleCount()), squid_sample_quantile_(CLI::getSquidSampleQuantile())
    {
        metadata_table_.clear();

        global_start_time_ = 0;
        start_conditional_removal = false;
        untracked_itemcnt_ = 0;
        max_objcnt_ = 0;
        removal_threshold_ = 0;

        size_ = 0;

        std::ostringstream oss;
        // oss << "Reefsquidv3Detector::qmax_quantile_ratio_ is " << qmax_quantile_ratio_ << std::endl;
        oss << "Reefsquidv3Detector::squid_sample_count_ is " << squid_sample_count_ << std::endl;
        oss << "Reefsquidv3Detector::squid_sample_quantile_ is " << squid_sample_quantile_;
        Logger::dumpInfoMsg(oss.str());
    }

    template <typename KeyClass>
    Reefsquidv3Detector<KeyClass>::~Reefsquidv3Detector() {}

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::update(const ItemVariant& item_variant)
    {
        // Get specific item from item_variant
        const Item<KeyClass> *item_ptr = std::get_if<Item<KeyClass>>(&item_variant);
        if (item_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the item of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Get key variant, weight, and current timestamp from item_ptr
        SingleKeyVariant key_variant;
        item_ptr->getKey(key_variant);
        size_t weight = item_ptr->getWeight();
        size_t current_time = item_ptr->getTimestampUsec();

        // Get specific key from key_variant
        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Update min weight in base detector
        this->updateMinWeight_(weight);

        // Update for conditional removal
        if (global_start_time_ == 0) // First item
        {
            // Update global start time
            global_start_time_ = current_time;
        }
        else if (!start_conditional_removal) // Check if conditional removal has not started
        {
            // Marked started if necessary
            DEBUG_ASSERT(current_time > global_start_time_, "Current time must be larger than global start time");
            if (current_time - global_start_time_ > CLI::getRecentInterval())
            {
                start_conditional_removal = true;
            }
        }

        // Pre-compute hash value for hash reusing
        const bool hash_reuse = true;
        const size_t hash_value_for_hashtable = keyptr->hash(CLI::getRoundIdx());

        // Update for conditional removal
        if (start_conditional_removal) // Conditional removal has started
        {
            untracked_itemcnt_ += 1;
        }

        // Update Reef with the key and weight
        typename MetadataTable::Iterator table_iter = metadata_table_.find(*keyptr, hash_reuse, hash_value_for_hashtable);
        if (table_iter == metadata_table_.end()) // Key is not tracked
        {
            // To be increased size if we admit the key
            const size_t increased_size = estimateObjSize(*keyptr);

            // Check if we have sufficient space to admit the new key
            if (size_ + increased_size <= main_capacity_bytes_) // With sufficient space
            {
                // Admit the new key
                insertNewObj_(*keyptr, weight, current_time, hash_reuse, hash_value_for_hashtable);
            }
            else // No sufficient space
            {
                // No admission control (always admit the new key)

                // Find and evict victims (the keys with the smallest (latest) recent frequencies)
                findAndEvictVictims_(increased_size, current_time);

#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the main capacity bytes " << main_capacity_bytes_ << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= main_capacity_bytes_, oss.str());
#endif

                // Admit the new key
                insertNewObj_(*keyptr, weight, current_time, hash_reuse, hash_value_for_hashtable);
            }
        }
        else // Key has been tracked
        {
            updateTrackedObj_(table_iter, *keyptr, weight, current_time);
        }

        return;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        std::vector<KeyClass>* topk_objects_ptr = std::get_if<std::vector<KeyClass>>(&multi_key_variant_ref);
        if (topk_objects_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key vector of KeyClass " << typeid(KeyClass).name() << " from multi_key_variant_ref";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        std::vector<KeyClass>& topk_objects_ref = *topk_objects_ptr;
        topk_objects_ref.clear();

        KeySet<KeyClass>* key_set_ptr = std::get_if<KeySet<KeyClass>>(&key_set_variant_ref);
        if (key_set_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key set of KeyClass " << typeid(KeyClass).name() << " from key_set_variant_ref";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        KeySet<KeyClass>& key_set_ref = *key_set_ptr;
        key_set_ref.clear();

        // Get key-rfreq vector
        std::vector<std::pair<KeyClass, size_t>> key_rfreq_vector;
        key_rfreq_vector.resize(metadata_table_.size());
        size_t index = 0;
        for (typename MetadataTable::ConstIterator table_const_iter = metadata_table_.cbegin(); table_const_iter != metadata_table_.cend(); ++table_const_iter)
        {
            // Get key and rfreq
            const KeyClass& key = table_const_iter->first;
            const MetaRfreqPair& meta_rfreq_pair = table_const_iter->second;
            const size_t latest_rfreq = meta_rfreq_pair.first.getRecentFrequency(lookup_time); // NOTE: offline query does not care about rfreq recalculation

            // Insert into key-rfreq vector
            key_rfreq_vector[index++] = std::make_pair(key, latest_rfreq);
        }

        // Sort key-rfreq vector by rfreq in descending order (consider keys if with equal rfreqs)
        std::sort(key_rfreq_vector.begin(), key_rfreq_vector.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        size_t count = 0;
        for (size_t i = 0; i < key_rfreq_vector.size() && count < k; i++, count++) // From largest to smallest to enumerate up to k objects
        {
            if (is_perf_test || (key_rfreq_vector[i].second > this->min_weight_))
            {
                const KeyClass& key = key_rfreq_vector[i].first;
                topk_objects_ref.push_back(key);
                key_set_ref.insert(key);

#ifdef ENABLE_DEBUG
                const size_t rfreq = key_rfreq_vector[i].second;
                const MetaRfreqPair& meta_rfreq_pair = metadata_table_.find(key)->second;
                std::ostringstream oss;
                oss << key.getKeystr() << " cached rfreq " << meta_rfreq_pair.second << "; latest rfreq " << rfreq << " in Reefsquidv3Detector::getTopK()";
                Logger::dumpNormalMsg(oss.str());
#endif
            }
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");

        return;
    }
    
    template <typename KeyClass>
    size_t Reefsquidv3Detector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        typename MetadataTable::ConstIterator table_iter = metadata_table_.find(*keyptr);
        if (table_iter == metadata_table_.cend())
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << keyptr->getKeystr() << " is not found in Reefsquidv3Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            return 0; // Key is not tracked, return 0
        }
        else
        {
            // Key is tracked, get its metadata
            const MetaRfreqPair& meta_rfreq_pair = table_iter->second;
            const PerkeyMetadata& current_metadata_ref = meta_rfreq_pair.first;

            // Get the lastest recent frequency
            size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(lookup_time);

#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << keyptr->getKeystr() << " latest rfreq is " << current_recent_frequency << " in Reefsquidv3Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            // Return the latest recent frequency (NOTE: NOT use the outdated one in sorted_rfreq_map_)
            return current_recent_frequency;
        }
    }

    template <typename KeyClass>
    size_t Reefsquidv3Detector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("Reefsquidv3Detector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("Reefsquidv3Detector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    size_t Reefsquidv3Detector<KeyClass>::estimateObjSize(const KeyClass& key)
    {
        size_t obj_size = (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t));
        return obj_size;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        // Prepare a new per-key metadata
        PerkeyMetadata current_metadata(1, 0, current_time, static_cast<double>(weight));

        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, std::make_pair(current_metadata, weight)), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t));

        return;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::findAndEvictVictims_(const size_t increased_size, const size_t current_time)
    {
        DEBUG_ASSERT(metadata_table_.size() > 0, "Metadata table is empty, cannot find a victim to evict");

        // Update for conditional removal
        if (max_objcnt_ == 0) // Main structure becomes full the first time
        {
            max_objcnt_ = metadata_table_.size();
            removal_threshold_ = static_cast<size_t>(CLI::getRemovalRatio() * max_objcnt_);
            DEBUG_ASSERT(removal_threshold_ >= max_objcnt_, "removal_threshold_ should >= max_objcnt_");
        }

        // Conditional removal
        if (untracked_itemcnt_ >= removal_threshold_) // Removal condition
        {
            outdatedRemoval_(current_time);

            untracked_itemcnt_ = 0;
        }

        if (size_ + increased_size <= main_capacity_bytes_) // Sufficient space after outdated removal
        {
            return; // No need to find victims, just return
        }

        // If follow squid source code, sample O(1) objects by a linear pass of the hashtable, get an approximate quantile from sampled objects, partition objects around the quantile by a linear pass of an array, and finds all the victims at the smaller side -> O(2n) time and O(n) space

        // To avoid O(n) extra space, we sample O(1) objects by a linear pass of the hashtable, find an approximate quantile from sampled objects, and evict (objcnt - quantile - 1) objects with freqs <= the quantile by a linear pass of the hashtable -> O(2n) time and O(1) space

        // NOTE: continue to evict victims after target quantile to support variable-sized objects
        while (size_ + increased_size > main_capacity_bytes_)
        {
            // Get sampled pairs with replacement
            const size_t sample_count = squid_sample_count_;
            std::vector<MetaRfreqPair> sampled_pairs;
            metadata_table_.sampleValues(sample_count, sampled_pairs);
            DEBUG_ASSERT(sampled_pairs.size() <= sample_count, "Sampled pairs size cannot exceed sample count");

            // Convert sampled pairs to sampled rfreqs
            std::vector<size_t> sampled_rfreqs;
            sampled_rfreqs.resize(sample_count, 0);
            for (size_t i = 0; i < sampled_pairs.size(); ++i)
            {
                sampled_rfreqs[i] = sampled_pairs[i].second; // Get rfreq from the pair
            }

            // Get sample quantile rfreq
            size_t sample_quantile_rfreq = 0;
            if (squid_sample_quantile_ >= sampled_rfreqs.size() - 1) // Use the smallest rfreq
            {
                for (size_t i = 0; i < sampled_rfreqs.size(); ++i)
                {
                    if (i == 0 || sampled_rfreqs[i] < sample_quantile_rfreq)
                    {
                        sample_quantile_rfreq = sampled_rfreqs[i];
                    }
                }
            }
            else // Locate the sample quantile
            {
                // NOTE: change sampled_rfreqs in place (larger at left and smaller at right)
                std::nth_element(sampled_rfreqs.begin(), sampled_rfreqs.begin() + squid_sample_quantile_, sampled_rfreqs.end(), std::greater<size_t>());

                sample_quantile_rfreq = sampled_rfreqs[squid_sample_quantile_];
            }

            // Enumerate metadata table to evict (objcnt - target quantile - 1) victims with rfreqs <= sample_quantile_rfreq
            // const size_t target_quantile = static_cast<size_t>(qmax_quantile_ratio_ * metadata_table_.size());
            // DEBUG_ASSERT(target_quantile > 0 && target_quantile + 1 < metadata_table_.size(), "target quantile is out of scope");
            // const size_t max_victim_cnt = metadata_table_.size() - target_quantile - 1;
            // size_t cur_victim_cnt = 0;
            for (typename MetadataTable::Iterator table_iter = metadata_table_.begin(); table_iter != metadata_table_.end();) // && cur_victim_cnt < max_victim_cnt
            {
                // Preserve the next iterator
                typename MetadataTable::Iterator next_table_iter = MetadataTable::Iterator::next(table_iter);

                // Check if the current object is a victim
                const size_t current_rfreq = table_iter->second.second;
                if (current_rfreq <= sample_quantile_rfreq) // Find a victim
                {
                    // Evict the victim
                    evictTrackedObj_(table_iter);

                    // Update current victim count
                    //cur_victim_cnt += 1;
                }
                else // Not a victim
                {
                    // Do nothing
                }

                // Move to the next iterator
                table_iter = next_table_iter;
            }
        }

        return;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::outdatedRemoval_(const size_t current_time)
    {
        // Enumerate all tracked objects to remove outdated HHs with rfreq = 0
        for (typename MetadataTable::Iterator table_iter = metadata_table_.begin(); table_iter != metadata_table_.end();)
        {
            // Preserve next table iterator
            typename MetadataTable::Iterator next_table_iter = MetadataTable::Iterator::next(table_iter);

            // Calculate the latest rfreq
            MetaRfreqPair& meta_rfreq_pair_ref = table_iter->second;
            PerkeyMetadata& current_metadata_ref = meta_rfreq_pair_ref.first;
            size_t latest_rfreq = current_metadata_ref.getRecentFrequency(current_time);

            if (latest_rfreq == 0) // Latest rfreq is 0, directly remove the outdated HH
            {
                evictTrackedObj_(table_iter);
            }
            else // Otherwise, update cached rfreq
            {
                meta_rfreq_pair_ref.second = latest_rfreq;
            }

            // Move to next iter
            table_iter = next_table_iter;
        }

        return;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::evictTrackedObj_(typename MetadataTable::Iterator& table_iter)
    {
        const KeyClass& key = table_iter->first;

        // Remove the victim from metadata table
        const size_t table_decreased_size = key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t);
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
        size_ -= table_decreased_size;
        metadata_table_.erase(table_iter);

        return;
    }

    template <typename KeyClass>
    void Reefsquidv3Detector<KeyClass>::updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time)
    {
        // Update per-key metadata (NOTE: NOT change size_)
        MetaRfreqPair& current_meta_rfreq_pair_ref = table_iter->second;
        PerkeyMetadata& current_metadata_ref = current_meta_rfreq_pair_ref.first;
        current_metadata_ref.update(weight, current_time);

        // Update cached rfreq (NOTE: NOT change size_)
        size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);
        current_meta_rfreq_pair_ref.second = current_recent_frequency;

        return;
    }
} // namespace reef

#endif // REEFSQUIDV3_DETECTOR_H
