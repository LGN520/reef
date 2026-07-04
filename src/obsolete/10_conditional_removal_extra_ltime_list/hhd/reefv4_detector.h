/*
 * Created on: 2025-07-06.
 *
 * This file defines the HH detector based on Reef Version 4, including lightweight recent frequency update, delayed admission, and accurate eviction.
 * 
 * NOTE: based on unordered SpS and hence NO need ordered structure.
 * 
 * NOTE: as the current time (i.e., the given ltime) must increase monotonically for each update, we can use a linked list to maintain the recency order implicitly instead of a multimap to maintain the ltimes explicitly.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFV4_DETECTOR_H
#define REEFV4_DETECTOR_H

#include <list> // list
#include <tuple> // tuple
#include <utility> // pair
#include <vector> // vector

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
        typedef std::list<std::pair<KeyClass, size_t>> SortedLtimeList; // Use a linked list as a min heap to track per-key ltime (the largest ltime, i.e., the most recent access time, is at the front of the list)
        typedef std::tuple<PerkeyMetadata, size_t, typename SortedLtimeList::iterator> MetaRfreqIterTuple;
        typedef reef::UnorderedMap<KeyClass, MetaRfreqIterTuple, KeyHash> MetadataTable; // Track per-key metadata as well as a tuple (based on linked lists)

        MetadataTable metadata_table_;

        // For accurate eviction
        SortedLtimeList sorted_ltime_list_;
        const size_t removal_threshold_; // Just an impl trick (can be calculated by removal ratio * recent interval, where removal ratio >= 1)

        // For delayed admission
        AdmitBuffer<KeyClass> admit_buffer_;

        const size_t main_capacity_bytes_; // Capacity bytes for main structure
        size_t size_; // Memory usage (in units of bytes)

        void insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0);
        void findVictims_(const size_t increased_size, const size_t current_time, std::vector<KeyClass>& victims, size_t& max_victim_rfreq_ref); // Find the victims
        void outdatedRemoval_(const size_t current_time); // Remove outdated HHs if the removal condition is met
        void evictVictims_(const std::vector<KeyClass>& victims); // Evict the victims
        void evictTrackedObj_(typename MetadataTable::Iterator& table_iter);
        void insertNewObj_(const KeyClass& key, const PerkeyMetadata& perkey_metadata, const size_t recent_frequency, const bool hash_reuse = false, const size_t hash_value = 0);
        void updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time);
    };
} // namespace reef

#include <algorithm> // nth_element
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"
#include "utils/macro.h"

namespace reef
{
    template <typename KeyClass>
    Reefv4Detector<KeyClass>::Reefv4Detector() : removal_threshold_(static_cast<size_t>(CLI::getRemovalRatio() * CLI::getRecentInterval())), admit_buffer_(), main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getBufferCapacityBytes())
    {
        metadata_table_.clear();

        sorted_ltime_list_.clear();
        DEBUG_ASSERT(removal_threshold_ >= CLI::getRecentInterval(), "Removal threshold must >= recent interval");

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

        // Pre-compute hash value for hash reusing
        const bool hash_reuse = true;
        const size_t hash_value = keyptr->hash();

        // Update Reef with the key and weight
        typename MetadataTable::Iterator table_iter = metadata_table_.find(*keyptr, hash_reuse, hash_value);
        if (table_iter == metadata_table_.end()) // Key is not tracked
        {
            // To be increased size if we admit the key
            const size_t increased_size = estimateObjSize(*keyptr);

            // Check if we have sufficient space to admit the new key
            typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator admit_buffer_iter = admit_buffer_.find(*keyptr, hash_reuse, hash_value);
            if (size_ + increased_size <= main_capacity_bytes_) // With sufficient space
            {
                // Admit the new key
                if (admit_buffer_iter == admit_buffer_.end()) // Not maintained in admit buffer
                {
                    // Admit the new key
                    insertNewObj_(*keyptr, weight, current_time, hash_reuse, hash_value);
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
                    insertNewObj_(*keyptr, perkey_metadata, new_rfreq, hash_reuse, hash_value);
                }
            }
            else // No sufficient space
            {
                // Delayed admission (aggregate items of the new key to delay the admission until it gets large enough aggregation)

                size_t new_rfreq = 0;
                if (admit_buffer_iter == admit_buffer_.end()) // Not maintained in admit buffer
                {
                    // Insert into admit buffer
                    new_rfreq = admit_buffer_.insert(*keyptr, weight, current_time, hash_reuse, hash_value);
                }
                else // Maintained in admit buffer
                {
                    // Update the admit buffer with the new weight
                    new_rfreq = admit_buffer_.update(admit_buffer_iter, weight, current_time);
                }
                
                // Check admission condition
                // NOTE: new_rfreq must > instead of >= 1, otherwise there will still exist frequest admission and eviction across one-hit-wonders
                if (new_rfreq > 1) // Trigger the admission
                {
                    // Find victims (the keys with the smallest (outdated) recent frequencies)
                    std::vector<KeyClass> victims;
                    size_t max_victim_rfreq = 0; // Max (outdated) recent frequency of the victims
                    findVictims_(increased_size, current_time, victims, max_victim_rfreq);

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
                    insertNewObj_(*keyptr, new_perkey_metadata, new_rfreq, hash_reuse, hash_value);
                }
                else // Delay the admission until the recent frequency of the new key is large enough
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
            const MetaRfreqIterTuple& meta_rfreq_iter_tuple = table_const_iter->second;
            const size_t rfreq = std::get<0>(meta_rfreq_iter_tuple).getRecentFrequency(lookup_time); // NOTE: offline query does not care about rfreq recalculation

            // Insert into key-rfreq vector
            key_rfreq_vector[index++] = std::make_pair(key, rfreq);
        }

        // Sort key-rfreq vector by rfreq in descending order
        std::sort(key_rfreq_vector.begin(), key_rfreq_vector.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        size_t count = 0;
        for (size_t i = 0; i < key_rfreq_vector.size() && count < k; i++, count++) // From largest to smallest to enumerate up to k objects
        {
            if (is_perf_test || (key_rfreq_vector[i].second > BASE_FREQUENCY))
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
            const MetaRfreqIterTuple& meta_rfreq_iter_tuple = table_iter->second;
            const PerkeyMetadata& current_metadata_ref = std::get<0>(meta_rfreq_iter_tuple);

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
        size_t obj_size = (key.getSize() + sizeof(size_t)) + (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t) + sizeof(typename SortedLtimeList::iterator));
        return obj_size;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        // Prepare a new per-key metadata
        PerkeyMetadata current_metadata(1, 0, current_time, static_cast<double>(weight));

        // Place into the head of the sorted ltime list
        sorted_ltime_list_.push_front(std::make_pair(key, current_time));
        typename SortedLtimeList::iterator new_ltime_iter = sorted_ltime_list_.begin();
        size_ += (key.getSize() + sizeof(size_t));

        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, std::make_tuple(current_metadata, weight, new_ltime_iter)), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t) + sizeof(typename SortedLtimeList::iterator));

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::findVictims_(const size_t increased_size, const size_t current_time, std::vector<KeyClass>& victims_ref, size_t& max_victim_rfreq_ref)
    {
        DEBUG_ASSERT(metadata_table_.size() > 0, "Metadata table is empty, cannot find a victim to evict");
        DEBUG_ASSERT(!sorted_ltime_list_.empty(), "Sorted last access time list is empty, cannot find a victim to evict");

        // Get smallest ltime
        const size_t smallest_ltime = sorted_ltime_list_.back().second;

        // Conditional removal
        if (current_time - smallest_ltime > removal_threshold_) // Removal condition
        {
            outdatedRemoval_(current_time);
        }

        victims_ref.clear();
        max_victim_rfreq_ref = 0; // Will > 0 if find victims, yet could also = 0 if evict sufficient outdated HHs by conditonal removal

        if (size_ + increased_size <= main_capacity_bytes_) // Sufficient space after outdated removal
        {
            return; // No need to find victims, just return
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
            const MetaRfreqIterTuple& meta_rfreq_iter_tuple = table_iter->second;
            const size_t rfreq = std::get<1>(meta_rfreq_iter_tuple);

            // Add to key-rfreq vector
            key_rfreq_vector[idx++] = std::make_pair(key, rfreq);
        }

        size_t current_saved_size = 0;
        while (key_rfreq_vector.size() > 0)
        {
            // NOTE: change key_rfreq_vector in place (larger at left and smaller at right)
            const size_t target_quantile = static_cast<size_t>(CLI::getQmaxQuantileRatio() * key_rfreq_vector.size());
            DEBUG_ASSERT(target_quantile < key_rfreq_vector.size(), "target quantile is out of scope");
            std::nth_element(key_rfreq_vector.begin(), key_rfreq_vector.begin() + target_quantile, key_rfreq_vector.end(), KeyIntGreater<KeyClass, size_t>());

            // Find victims after the quantile
            for (size_t i = target_quantile + 1; i < key_rfreq_vector.size(); ++i)
            {
                // Add to victims
                const KeyClass& victim_key = key_rfreq_vector[i].first;
                victims_ref.push_back(victim_key);

                // Update max victim recent frequency
                const size_t victim_rfreq = key_rfreq_vector[i].second;
                if (victim_rfreq > max_victim_rfreq_ref)
                {
                    max_victim_rfreq_ref = victim_rfreq;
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

        DEBUG_ASSERT(victims_ref.size() > 0, "No victims are found");

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::outdatedRemoval_(const size_t current_time)
    {
        // Find and remove outdated HHs (from smallest to largest last access time in sorted ltime lsit until latest rfreq > 0)
        for (typename SortedLtimeList::const_reverse_iterator ltime_const_iter = sorted_ltime_list_.crbegin(); ltime_const_iter != sorted_ltime_list_.crend(); ++ltime_const_iter)
        {
            const KeyClass& outdated_key = ltime_const_iter->first;
            const size_t outdated_hash_value = outdated_key.hash();

            // Calculate latest rfreq
            typename MetadataTable::Iterator outdated_table_iter = metadata_table_.find(outdated_key, true, outdated_hash_value);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find outdated HH " << outdated_key.getKeystr() << " in metadata table";
            DEBUG_ASSERT(outdated_table_iter != metadata_table_.end(), oss.str());
#endif
            const MetaRfreqIterTuple& outdated_meta_rfreq_iter_tuple = outdated_table_iter->second;
            const PerkeyMetadata& outdated_metadata_ref = std::get<0>(outdated_meta_rfreq_iter_tuple);
            const size_t latest_rfreq = outdated_metadata_ref.getRecentFrequency(current_time);

            if (latest_rfreq == 0) // Latest rfreq is 0, directly remove the outdated HH
            {
                evictTrackedObj_(outdated_table_iter);
            }
            else // Latest rfreq is not 0, update the smallest ltime and break
            {
                break;
            }
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::evictVictims_(const std::vector<KeyClass>& victims)
    {
        for (size_t victim_idx = 0; victim_idx < victims.size(); ++victim_idx)
        {
            const KeyClass& victim_key = victims[victim_idx];
            const size_t hash_value = victim_key.hash();
            typename MetadataTable::Iterator victim_table_iter = metadata_table_.find(victim_key, true, hash_value);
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
        const MetaRfreqIterTuple& meta_rfreq_iter_tuple = table_iter->second;
        typename SortedLtimeList::iterator ltime_iter = std::get<2>(meta_rfreq_iter_tuple);
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Cannot find to-be-evicted tracked key " << key.getKeystr() << " in sorted last access time list";
        DEBUG_ASSERT(ltime_iter != sorted_ltime_list_.end(), oss.str());
#endif

        // Remove the victim from metadata table
        const size_t table_decreased_size = key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t) + sizeof(typename SortedLtimeList::iterator);
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
        size_ -= table_decreased_size;
        metadata_table_.erase(table_iter);

        // Remove the victim from sorted last access time list
        const size_t list_decreased_size = key.getSize() + sizeof(size_t);
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size " << size_ << " is less than the ltime decreased size " << list_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= list_decreased_size, oss.str());
#endif
        size_ -= list_decreased_size;
        sorted_ltime_list_.erase(ltime_iter);

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::insertNewObj_(const KeyClass& key, const PerkeyMetadata& perkey_metadata, const size_t recent_frequency, const bool hash_reuse, const size_t hash_value) 
    {
        // Place into the head of the sorted ltime list
        sorted_ltime_list_.push_front(std::make_pair(key, perkey_metadata.getLastTime()));
        typename SortedLtimeList::iterator new_ltime_iter = sorted_ltime_list_.begin();
        size_ += (key.getSize() + sizeof(size_t));

        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, MetaRfreqIterTuple(perkey_metadata, recent_frequency, new_ltime_iter)), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(size_t) + sizeof(typename SortedLtimeList::iterator));

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time)
    {
        // Update per-key metadata (NOTE: NOT change size_)
        MetaRfreqIterTuple& current_meta_rfreq_iter_tuple_ref = table_iter->second;
        PerkeyMetadata& current_metadata_ref = std::get<0>(current_meta_rfreq_iter_tuple_ref);
        current_metadata_ref.update(weight, current_time);

        // Update cached rfreq (NOTE: NOT change size_)
        size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);
        std::get<1>(current_meta_rfreq_iter_tuple_ref) = current_recent_frequency;

        // Update the sorted last access time list (NOTE: NOT change size_)
        typename SortedLtimeList::iterator current_ltime_iter = std::get<2>(current_meta_rfreq_iter_tuple_ref);
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Invalid sorted last access time list iterator for key " << key.getKeystr() << " in metadata table";
        DEBUG_ASSERT(current_ltime_iter != sorted_ltime_list_.end(), oss.str());
#endif
        if (current_ltime_iter != sorted_ltime_list_.begin()) // Not the first element, need to move it to the front
        {
            // Remove the old entry from sorted last access time list
            sorted_ltime_list_.erase(current_ltime_iter);

            // Place it to the front of the sorted last access time list
            sorted_ltime_list_.push_front(std::make_pair(key, current_time));
            
            // Update metadata table with the new ltime iterator
            std::get<2>(current_meta_rfreq_iter_tuple_ref) = sorted_ltime_list_.begin();
        }
        else
        {
            current_ltime_iter->second = current_time;
        }

        return;
    }
} // namespace reef

#endif // REEFV4_DETECTOR_H
