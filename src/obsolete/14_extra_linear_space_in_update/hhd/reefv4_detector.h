/*
 * Created on: 2025-07-06.
 *
 * This file defines the HH detector based on Reef Version 4, including lightweight recent frequency update, delayed admission, and accurate eviction.
 * 
 * NOTE: based on q-MAX and hence NO need ordered structure.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFV4_DETECTOR_H
#define REEFV4_DETECTOR_H

#include <utility> // pair
#include <vector> // vector

#include "global/defines.h"
#include "hhd/base_detector.h"
#include "hhd/reef/admit_buffer.h"
#include "hhd/reef/perkey_metadata.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class Reefv4Detector : public BaseDetector<KeyClass>
    {
    public:
        Reefv4Detector();
        ~Reefv4Detector();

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

        // For accurate eviction
        size_t global_start_time_; // Global start time of the first item
        bool start_conditional_removal; // Whether the conditional removal has started
        size_t untracked_itemcnt_; // Number of arrived items of untracked objects since the last outdated removal
        size_t max_objcnt_; // Maximum number of tracked objects (used for conditional check of outdated removal)
        size_t removal_threshold_; // Just an impl trick (removal_ratio * max_objcnt, while removal_ratio = 1 by default)

        // For delayed admission
        AdmitBuffer<KeyClass> admit_buffer_;
        mutable size_t prev_max_victim_rfreq_; // Use previous max victim rfreq as the approximate max victim rfreq for the current admission control

#ifdef ENABLE_REEF_MEASUREMENT
        // Measure update rate of prev_max_victim_rfreq_
        mutable size_t first_update_ns_;
        mutable size_t last_update_ns_;
        mutable size_t total_update_count_;
#endif

        const size_t main_capacity_bytes_; // Capacity bytes for main structure
        size_t size_; // Memory usage (in units of bytes)

        void insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0);
        void insertNewObj_(const KeyClass& key, const PerkeyMetadata& perkey_metadata, const size_t recent_frequency, const bool hash_reuse = false, const size_t hash_value = 0);
        void findVictims_(const size_t increased_size, const size_t current_time, std::vector<KeyClass>& victims); // Find the victims
        void outdatedRemoval_(const size_t current_time); // Remove outdated HHs if the removal condition is met
        void evictVictims_(const std::vector<KeyClass>& victims); // Evict the victims
        void evictTrackedObj_(typename MetadataTable::Iterator& table_iter);
        void updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time);
    };
} // namespace reef

#include <algorithm> // nth_element
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/constant.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"
#include "utils/macro.h"
#include "utils/timer.h"

namespace reef
{
    template <typename KeyClass>
    Reefv4Detector<KeyClass>::Reefv4Detector() : admit_buffer_(), main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getBufferCapacityBytes())
    {
        metadata_table_.clear();

        global_start_time_ = 0;
        start_conditional_removal = false;
        untracked_itemcnt_ = 0;
        max_objcnt_ = 0;
        removal_threshold_ = 0;

        prev_max_victim_rfreq_ = 0;

#ifdef ENABLE_REEF_MEASUREMENT
        first_update_ns_ = 0;
        last_update_ns_ = 0;
        total_update_count_ = 0;
#endif

        size_ = 0;
    }

    template <typename KeyClass>
    Reefv4Detector<KeyClass>::~Reefv4Detector() {}

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Update Reef with the key and weight
        typename MetadataTable::Iterator table_iter = metadata_table_.find(*keyptr, hash_reuse, hash_value_for_hashtable);
        if (table_iter == metadata_table_.end()) // Key is not tracked
        {
            // Update for conditional removal
            if (start_conditional_removal) // Conditional removal has started
            {
                untracked_itemcnt_ += 1;
            }

            // To be increased size if we admit the key
            const size_t increased_size = estimateObjSize(*keyptr);

            // Check if we have sufficient space to admit the new key
            typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator admit_buffer_iter = admit_buffer_.find(*keyptr, hash_reuse, hash_value_for_hashtable);
            if (size_ + increased_size <= main_capacity_bytes_) // With sufficient space
            {
                // Admit the new key
                if (admit_buffer_iter == admit_buffer_.end()) // Not maintained in admit buffer
                {
                    // Admit the new key
                    insertNewObj_(*keyptr, weight, current_time, hash_reuse, hash_value_for_hashtable);
                }
                else // Maintained in admit buffer
                {
                    // NOTE: this case exists, as qMAX-like eviction could evict more victims than space required to save

                    // Update the admit buffer with the new weight
                    size_t new_rfreq = admit_buffer_.update(admit_buffer_iter, weight, current_time);

                    // Remove the key from the admit buffer
                    PerkeyMetadata perkey_metadata;
                    admit_buffer_.remove(admit_buffer_iter, perkey_metadata);

                    // Admit the new key
                    // NOTE: NO need to recalculate the latest recent frequency for the new key, as new_rfreq is already calculated based on perkey_metadata when updating the admit buffer
                    insertNewObj_(*keyptr, perkey_metadata, new_rfreq, hash_reuse, hash_value_for_hashtable);
                }
            }
            else // No sufficient space
            {
                // Delayed admission (aggregate items of the new key to delay the admission until the aggregated rfreq is large enough)

                // Get the latest rfreq aggregated in the admit buffer
                size_t new_rfreq = 0;
                if (admit_buffer_iter == admit_buffer_.end()) // Not maintained in admit buffer
                {
                    // Insert into admit buffer
                    std::pair<typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator, size_t> tmp_pair = admit_buffer_.insert(*keyptr, weight, current_time, hash_reuse, hash_value_for_hashtable);
                    admit_buffer_iter = tmp_pair.first;
                    new_rfreq = tmp_pair.second;
                }
                else // Maintained in admit buffer
                {
                    // Update the admit buffer with the new weight
                    new_rfreq = admit_buffer_.update(admit_buffer_iter, weight, current_time);
                }

                // Check admission condition
                if (new_rfreq > prev_max_victim_rfreq_) // Trigger the admission
                {
                    // Find victims (the keys with the smallest (outdated) recent frequencies)
                    std::vector<KeyClass> victims;
                    findVictims_(increased_size, current_time, victims);

                    // Evict the victims from metadata table
                    evictVictims_(victims);

#ifdef ENABLE_DEBUG
                    std::ostringstream oss;
                    oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the main capacity bytes " << main_capacity_bytes_ << " after eviction";
                    DEBUG_ASSERT(size_ + increased_size <= main_capacity_bytes_, oss.str());
#endif

                    // Remove the new key from the admit buffer
                    PerkeyMetadata new_perkey_metadata;
                    admit_buffer_.remove(admit_buffer_iter, new_perkey_metadata);

                    // Admit the new key with the metadata preserved by the admit buffer
                    // NOTE: NO need to recalculate the latest recent frequency for the new key, as new_rfreq is already calculated based on new_perkey_metadata when updating the admit buffer
                    insertNewObj_(*keyptr, new_perkey_metadata, new_rfreq, hash_reuse, hash_value_for_hashtable);
                }
                else // Delay the admission
                {
                    // Do nothing
                }
            }
        }
        else // Key has been tracked
        {
            updateTrackedObj_(table_iter, *keyptr, weight, current_time);
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: As we always evict outdated HHs during eviction, the sorted rfreq map can be approximately treated as sorted latest recent frequencies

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

        // Sort key-rfreq vector by rfreq in descending order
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
                const MetaRfreqIterTuple& meta_rfreq_iter_tuple = metadata_table_.find(key)->second;
                std::ostringstream oss;
                oss << key.getKeystr() << " cached rfreq " << rfreq << "; latest rfreq " << std::get<0>(meta_rfreq_iter_tuple).getRecentFrequency(lookup_time) << " in Reefv4Detector::getTopK()";
                Logger::dumpNormalMsg(oss.str());
#endif
            }
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");

        return;
    }
    
    template <typename KeyClass>
    size_t Reefv4Detector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
            oss << keyptr->getKeystr() << " is not found in Reefv4Detector::getFreq()";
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
            oss << keyptr->getKeystr() << " latest rfreq is " << current_recent_frequency << " in Reefv4Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            // Return the latest recent frequency (NOTE: NOT use the outdated one in sorted_rfreq_map_)
            return current_recent_frequency;
        }
    }

    template <typename KeyClass>
    size_t Reefv4Detector<KeyClass>::getMemoryUsage() const
    {
#ifdef ENABLE_REEF_MEASUREMENT
        DEBUG_ASSERT(total_update_count_ > 1, "total update count of prev_max_victim_rfreq_ should be larger than 1, but is " + std::to_string(total_update_count_));
        const double avg_update_us = static_cast<double>(last_update_ns_ - first_update_ns_) / (total_update_count_ - 1) / NS_PERUS;
        Logger::dumpInfoMsg("Average update time of prev_max_victim_rfreq_: " + std::to_string(avg_update_us) + " us");
#endif

        return size_ + admit_buffer_.getMemoryUsage();
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("Reefv4Detector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("Reefv4Detector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    size_t Reefv4Detector<KeyClass>::estimateObjSize(const KeyClass& key)
    {
        size_t obj_size = (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t));
        return obj_size;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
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
    void Reefv4Detector<KeyClass>::insertNewObj_(const KeyClass& key, const PerkeyMetadata& perkey_metadata, const size_t recent_frequency, const bool hash_reuse, const size_t hash_value) 
    {
        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, MetaRfreqPair(perkey_metadata, recent_frequency)), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t));

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::findVictims_(const size_t increased_size, const size_t current_time, std::vector<KeyClass>& victims_ref)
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

        victims_ref.clear();

        if (size_ + increased_size <= main_capacity_bytes_) // Sufficient space after outdated removal
        {
            return; // No need to find victims, just return (NOTE: NOT change previous max victim rfreq)
        }

        // Calculate the size required to save
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "size_ " << size_ << " + increased_size " << increased_size << " should be larger than main_capacity_bytes_ " << main_capacity_bytes_;
        DEBUG_ASSERT(size_ + increased_size > main_capacity_bytes_, oss.str());
#endif
        size_t required_saved_size = size_ + increased_size - main_capacity_bytes_;

        // Method 1 (obsolete; see src/obsolete/9_unorderedsps_reef): build a min heap and find m victims until achieve the target quantile -> O(n + mlogn)
        // Method 2 (current): get the percentile by a linear pass and find all victims at the smaller side -> O(n)

        // Get key-rfreq vector from metadata table
        std::vector<std::pair<KeyClass, size_t>> key_rfreq_vector;
        key_rfreq_vector.resize(metadata_table_.size());
        size_t idx = 0;
        for (typename MetadataTable::ConstIterator table_iter = metadata_table_.cbegin(); table_iter != metadata_table_.cend(); ++table_iter)
        {
            // Get key and rfreq
            const KeyClass& key = table_iter->first;
            const MetaRfreqPair& meta_rfreq_pair = table_iter->second;
            const size_t rfreq = meta_rfreq_pair.second;

            // Add to key-rfreq vector
            key_rfreq_vector[idx++] = std::make_pair(key, rfreq);
        }

        // NOTE: continue to locate the target quantile to support variable-sized objects
        size_t current_saved_size = 0;
        prev_max_victim_rfreq_ = 0;
        while (key_rfreq_vector.size() > 0)
        {
            // NOTE: change key_rfreq_vector in place (larger at left and smaller at right)
            const size_t target_quantile = static_cast<size_t>(CLI::getQmaxQuantileRatio() * key_rfreq_vector.size());
            DEBUG_ASSERT(target_quantile > 0 && target_quantile + 1 < key_rfreq_vector.size(), "target quantile is out of scope");
            std::nth_element(key_rfreq_vector.begin(), key_rfreq_vector.begin() + target_quantile, key_rfreq_vector.end(), KeyIntGreater<KeyClass, size_t>());

            // Find victims after the quantile
            for (size_t i = target_quantile + 1; i < key_rfreq_vector.size(); ++i)
            {
                // Add to victims
                const KeyClass& victim_key = key_rfreq_vector[i].first;
                victims_ref.push_back(victim_key);

                // Update previous max victim rfreq
                const size_t victim_rfreq = key_rfreq_vector[i].second;
                if (victim_rfreq > prev_max_victim_rfreq_)
                {
                    prev_max_victim_rfreq_ = victim_rfreq;
                }

                // Update current saved size
                current_saved_size += estimateObjSize(victim_key);
            }

            if (current_saved_size < required_saved_size)
            {
                // Shrink key_rfreq_vector to the left side (simulate the eviction of victims)
                key_rfreq_vector.resize(target_quantile + 1);
            }
            else
            {
                break;
            }
        }

#ifdef ENABLE_REEF_MEASUREMENT
        if (first_update_ns_ == 0)
        {
            first_update_ns_ = Timer::getCurrentTimeNs();
        }
        else
        {
            last_update_ns_ = Timer::getCurrentTimeNs();
        }
        total_update_count_ += 1;
#endif

        DEBUG_ASSERT(victims_ref.size() > 0, "No victims are found");

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::outdatedRemoval_(const size_t current_time)
    {
        // Enumerate all tracked objects to remove outdated HHs with rfreq = 0
        for (typename MetadataTable::Iterator table_iter = metadata_table_.begin(); table_iter != metadata_table_.end();)
        {
            // Preserve next table iterator
            typename MetadataTable::Iterator next_table_iter = MetadataTable::Iterator::next(table_iter);

            // Calculate the latest rfreq
            MetaRfreqPair& meta_rfreq_pair_ref = table_iter->second;
            PerkeyMetadata& current_metadata_ref = std::get<0>(meta_rfreq_pair_ref);
            size_t latest_rfreq = current_metadata_ref.getRecentFrequency(current_time);

            if (latest_rfreq == 0) // Latest rfreq is 0, directly remove the outdated HH
            {
                evictTrackedObj_(table_iter);
            }
            else // Otherwise, update cached rfreq
            {
                std::get<1>(meta_rfreq_pair_ref) = latest_rfreq;
            }

            // Move to next iter
            table_iter = next_table_iter;
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::evictVictims_(const std::vector<KeyClass>& victims)
    {
        for (size_t victim_idx = 0; victim_idx < victims.size(); ++victim_idx)
        {
            const KeyClass& victim_key = victims[victim_idx];
            const size_t hash_value_for_hashtable = victim_key.hash(CLI::getRoundIdx());
            typename MetadataTable::Iterator victim_table_iter = metadata_table_.find(victim_key, true, hash_value_for_hashtable);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find victim " << victim_key.getKeystr() << " in metdata table";
            DEBUG_ASSERT(victim_table_iter != metadata_table_.end(), oss.str());
#endif

            // Evict the victim
            evictTrackedObj_(victim_table_iter);
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::evictTrackedObj_(typename MetadataTable::Iterator& table_iter)
    {
        const KeyClass& key = table_iter->first;

        // Remove the victim from metadata table
        const size_t table_decreased_size = key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t);
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
        size_ -= table_decreased_size;
        metadata_table_.erase(table_iter);

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time)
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

#endif // REEFV4_DETECTOR_H
