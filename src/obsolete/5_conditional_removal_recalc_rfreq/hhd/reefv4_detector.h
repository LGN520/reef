/*
 * Created on: 2025-06-23.
 *
 * This file defines the HH detector based on Reef Version 4, including lightweight recent frequency update, delayed admission, and accurate eviction.
 * 
 * NOTE: as the current time (i.e., the given ltime) must increase monotonically for each update, we can use a linked list to maintain the recency order implicitly instead of a multimap to maintain the ltimes explicitly.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFV4_DETECTOR_H
#define REEFV4_DETECTOR_H

#include <functional> // greater
#include <list> // list
#include <map> // multimap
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

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for recent)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file

        static size_t estimateObjSize(const KeyClass& key);
    private:
        typedef std::multimap<size_t, KeyClass, std::greater<size_t>> SortedRfreqMap; // Use a multimap <recent (weighted) frequency, key> as a min heap to track per-key rfreq (descending order based on linked tree)
        typedef std::list<KeyClass> SortedLtimeList; // Use a linked list as a min heap to track per-key ltime (the largest ltime, i.e., the most recent access time, is at the front of the list)
        typedef std::pair<PerkeyMetadata, std::pair<typename SortedRfreqMap::iterator, typename SortedLtimeList::iterator>> MetaItersPair;
        typedef reef::UnorderedMap<KeyClass, MetaItersPair, KeyHash> MetadataTable; // Track per-key metadata as well as two iterators (based on linked lists)

        MetadataTable metadata_table_;

        // For accurate eviction
        SortedRfreqMap sorted_rfreq_map_;
        SortedLtimeList sorted_ltime_list_;
        size_t smallest_ltime_; // Just an impl trick (can be read from sorted_ltime_list_.back() if not empty, otherwise 0) (update ONLY if admit the first object, update the least recently accessed object, or evict the least recently accessed object)
        const size_t removal_threshold_; // Just an impl trick (can be calculated by removal ratio * recent interval, where removal ratio >= 1)

        // For delayed admission
        AdmitBuffer<KeyClass> admit_buffer_;

        const size_t main_capacity_bytes_; // Capacity bytes for main structure
        size_t size_; // Memory usage (in units of bytes)

        void insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0);
        void findVictims_(const size_t increased_size, const size_t current_time, std::vector<typename MetadataTable::Iterator>& victim_table_iters_ref, size_t& max_victim_rfreq_ref); // Find the victims
        void outdatedRemoval_(const size_t current_time); // Remove outdated HHs if the removal condition is met
        void evictVictims_(const std::vector<typename MetadataTable::Iterator>& victim_table_iters); // Evict the victims
        void evictTrackedObj_(typename MetadataTable::Iterator& table_iter);
        void insertNewObj_(const KeyClass& key, const PerkeyMetadata& perkey_metadata, const size_t recent_frequency, const bool hash_reuse = false, const size_t hash_value = 0);
        void updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time);
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/constant.h"
#include "global/cli.h"
#include "utils/logger.h"
#include "utils/macro.h"

namespace reef
{
    template <typename KeyClass>
    Reefv4Detector<KeyClass>::Reefv4Detector() : removal_threshold_(static_cast<size_t>(CLI::getRemovalRatio() * CLI::getRecentInterval())), admit_buffer_(), main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getBufferCapacityBytes())
    {
        metadata_table_.clear();

        sorted_rfreq_map_.clear();
        sorted_ltime_list_.clear();
        smallest_ltime_ = 0;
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
            if (size_ + increased_size <= main_capacity_bytes_) // With sufficient space
            {
                insertNewObj_(*keyptr, weight, current_time, hash_reuse, hash_value);
            }
            else // No sufficient space
            {
                // Find victims (the keys with the smallest (latest) recent frequencies)
                std::vector<typename MetadataTable::Iterator> victim_table_iters;
                size_t max_victim_rfreq = 0; // Max (latest) recent frequency of the victims (zero if no need victims)
                findVictims_(increased_size, current_time, victim_table_iters, max_victim_rfreq);

                // Delayed admission (aggregate items of the new key to delay the admission until it gets large enough aggregation)

                // Update admit buffer with the new untracked key (also with its latest recent frequency)
                size_t new_rfreq = admit_buffer_.update(*keyptr, weight, current_time, hash_reuse, hash_value);

                // Check admission condition
                // NOTE: new_rfreq must > instead of >= max_victim_rfreq, otherwise there will still exist frequest admission and eviction across one-hit-wonders
                if (new_rfreq > max_victim_rfreq) // Trigger the admission
                {
                    // Evict the victims
                    evictVictims_(victim_table_iters);

#ifdef ENABLE_DEBUG
                    std::ostringstream oss;
                    oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the main capacity bytes " << main_capacity_bytes_ << " after eviction";
                    DEBUG_ASSERT(size_ + increased_size <= main_capacity_bytes_, oss.str());
#endif

                    // Remove the new key from the admit buffer
                    PerkeyMetadata new_perkey_metadata;
                    admit_buffer_.remove(*keyptr, new_perkey_metadata, hash_reuse, hash_value);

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
    void Reefv4Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time) const
    {
        // NOTE: As we always evict outdated HHs during eviction, the sorted rfreq map can be approximately treated as sorted latest recent frequencies

        // NOTE: for Reef Version 3, directly use approximately latest recent frequencies to get top-k objects, which will not use lookup_time to calculate the latest recent frequencies
        // TODO: We can recalculate the latest recent frequecies of top-2k objects in the sorted rfreq map for more accurate top-k results by trading off with performance
        UNUSED(lookup_time);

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

        // Push top-k objects into the vector and key set
        size_t count = 0;
        for (typename SortedRfreqMap::const_iterator sorted_rfreq_map_const_iter = sorted_rfreq_map_.cbegin(); sorted_rfreq_map_const_iter != sorted_rfreq_map_.cend() && count < k; sorted_rfreq_map_const_iter++, count++)
        {
            if (sorted_rfreq_map_const_iter->first > BASE_FREQUENCY)
            {
#ifdef ENABLE_DEBUG
                const MetaItersPair& tmp_pair_ref = metadata_table_.find(sorted_rfreq_map_const_iter->second)->second;
                const PerkeyMetadata& tmp_metadata_ref = tmp_pair_ref.first;
                size_t tmp_latest_rfreq = tmp_metadata_ref.getRecentFrequency(lookup_time);
                std::ostringstream oss;
                oss << sorted_rfreq_map_const_iter->second.getKeystr() << " outdated rfreq is " << sorted_rfreq_map_const_iter->first << " latest rfreq is " << tmp_latest_rfreq << " in Reefv4Detector::getTopk()";
                Logger::dumpNormalMsg(oss.str());
#endif

                topk_objects_ref.push_back(sorted_rfreq_map_const_iter->second);
                key_set_ref.insert(sorted_rfreq_map_const_iter->second);
            }
        }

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
            const MetaItersPair& meta_iters_pair = table_iter->second;
            const PerkeyMetadata& current_metadata_ref = meta_iters_pair.first;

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
        size_t obj_size = ((sizeof(size_t) + key.getSize()) + key.getSize() + (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator) + sizeof(typename SortedLtimeList::iterator)));
        return obj_size;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        // Prepare a new per-key metadata
        PerkeyMetadata current_metadata(1, 0, current_time, static_cast<double>(weight));

        // Insert into sorted recent frequency map
        size_t current_recent_frequency = current_metadata.getRecentFrequency(current_time);
        typename SortedRfreqMap::iterator new_map_iter = sorted_rfreq_map_.insert(std::make_pair(current_recent_frequency, key));
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Failed to insert key " << key.getKeystr() << " into sorted recent frequency map";
        DEBUG_ASSERT(new_map_iter != sorted_rfreq_map_.end(), oss.str());
#endif
        size_ += (sizeof(size_t) + key.getSize());

        // Place into the head of the sorted ltime list
        sorted_ltime_list_.push_front(key);
        typename SortedLtimeList::iterator new_ltime_iter = sorted_ltime_list_.begin();
        size_ += key.getSize();

        // Update the smallest ltime if necessary (NOTE: NOT change size_)
        if (sorted_ltime_list_.size() == 1) // Admit the single object
        {
            smallest_ltime_ = current_time;
        }

        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, MetaItersPair(current_metadata, std::make_pair(new_map_iter, new_ltime_iter))), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator) + sizeof(typename SortedLtimeList::iterator));

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::findVictims_(const size_t increased_size, const size_t current_time, std::vector<typename MetadataTable::Iterator>& victim_table_iters_ref, size_t& max_victim_rfreq_ref)
    {
        DEBUG_ASSERT(!sorted_rfreq_map_.empty(), "Sorted recent frequency map is empty, cannot find a victim to evict");
        DEBUG_ASSERT(!sorted_ltime_list_.empty(), "Sorted last access time list is empty, cannot find a victim to evict");

        // Conditional removal
        if (current_time - smallest_ltime_ > removal_threshold_) // Removal condition
        {
            outdatedRemoval_(current_time);
        }

        max_victim_rfreq_ref = 0; // Will > 0 if find victims, yet could also = 0 if evict sufficient outdated HHs by conditonal removal
        victim_table_iters_ref.clear();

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
        const size_t required_saved_size = size_ + increased_size - main_capacity_bytes_;

        // For selected victims
        size_t current_saved_size = 0;

        // Victim candidates
        // NOTE: (impl trick) if latest recent frequency is 0, it must be one of the smallest recent frequencies and selected as a victim -> directly select it as a victim instead of a candidate
        std::multimap<size_t, std::pair<KeyClass, typename MetadataTable::Iterator>, std::greater<size_t>> sorted_victim_candidates_map; // Use a multimap <latest recent frequency, <key, table_iter>> as a min heap to track the latest rfreqs of victim candidates

        // Find victim candidates (from smallest to largest (approximately latest) recent frequency) from sorted rfreq map
        size_t rfreq_saved_size = 0;
        const size_t max_rfreq_check_size = 2 * required_saved_size;
        for (typename SortedRfreqMap::const_reverse_iterator victim_map_iter = sorted_rfreq_map_.crbegin(); victim_map_iter != sorted_rfreq_map_.crend() && rfreq_saved_size < max_rfreq_check_size && current_saved_size < required_saved_size; ++victim_map_iter)
        {
            const KeyClass& victim_key = victim_map_iter->second;
            const size_t victim_hash_value = victim_key.hash();

            // Calculate latest rfreq
            typename MetadataTable::Iterator victim_table_iter = metadata_table_.find(victim_key, true, victim_hash_value);
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Cannot find victim " << victim_key.getKeystr() << " in metadata table";
            DEBUG_ASSERT(victim_table_iter != metadata_table_.end(), oss.str());
#endif
            const MetaItersPair& victim_meta_iters_pair = victim_table_iter->second;
            const PerkeyMetadata& victim_metadata_ref = victim_meta_iters_pair.first;
            const size_t latest_rfreq = victim_metadata_ref.getRecentFrequency(current_time);

            // Enumerate up to required_saved_size victim candidates in the sorted rfreq map
            const size_t estimate_objsize = estimateObjSize(victim_key);
            rfreq_saved_size += estimate_objsize;

            if (latest_rfreq == 0) // Latest rfreq is 0, directly select it as a victim
            {
                // Add to victims
                victim_table_iters_ref.push_back(victim_table_iter);

                // Update max victim recent frequency
                if (latest_rfreq > max_victim_rfreq_ref)
                {
                    max_victim_rfreq_ref = latest_rfreq;
                }

                // Update current saved size
                current_saved_size += estimate_objsize;
            }
            else // Latest rfreq is not 0, add it to victim candidates
            {
                // Add to victim candidate map
                sorted_victim_candidates_map.insert(std::make_pair(latest_rfreq, std::make_pair(victim_key, victim_table_iter)));
            }
        }

        if (current_saved_size < required_saved_size) // Still need to find more victims
        {
            // Find victim candidates (from smallest to largest (latest) recent frequency) from victim candidate map
            for (typename std::multimap<size_t, std::pair<KeyClass, typename MetadataTable::Iterator>, std::greater<size_t>>::const_reverse_iterator victim_map_iter = sorted_victim_candidates_map.crbegin(); victim_map_iter != sorted_victim_candidates_map.crend() && current_saved_size < required_saved_size; ++victim_map_iter)
            {
                const KeyClass& victim_key = victim_map_iter->second.first;
                const typename MetadataTable::Iterator victim_table_iter = victim_map_iter->second.second;

                // Add to victims
                victim_table_iters_ref.push_back(victim_table_iter);

                // Update max victim recent frequency
                const size_t latest_rfreq = victim_map_iter->first;
                if (latest_rfreq > max_victim_rfreq_ref)
                {
                    max_victim_rfreq_ref = latest_rfreq;
                }

                // Update current saved size
                current_saved_size += estimateObjSize(victim_key);
            }
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::outdatedRemoval_(const size_t current_time)
    {
        // Find and remove outdated HHs (from smallest to largest last access time in sorted ltime lsit until latest rfreq > 0)
        for (typename SortedLtimeList::const_reverse_iterator ltime_const_iter = sorted_ltime_list_.crbegin(); ltime_const_iter != sorted_ltime_list_.crend(); ++ltime_const_iter)
        {
            const KeyClass& outdated_key = *ltime_const_iter;
            const size_t outdated_hash_value = outdated_key.hash();

            // Calculate latest rfreq
            typename MetadataTable::Iterator outdated_table_iter = metadata_table_.find(outdated_key, true, outdated_hash_value);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find outdated HH " << outdated_key.getKeystr() << " in metadata table";
            DEBUG_ASSERT(outdated_table_iter != metadata_table_.end(), oss.str());
#endif
            const MetaItersPair& outdated_meta_iters_pair = outdated_table_iter->second;
            const PerkeyMetadata& outdated_metadata_ref = outdated_meta_iters_pair.first;
            const size_t latest_rfreq = outdated_metadata_ref.getRecentFrequency(current_time);

            if (latest_rfreq == 0) // Latest rfreq is 0, directly remove the outdated HH
            {
                evictTrackedObj_(outdated_table_iter);
            }
            else // Latest rfreq is not 0, update the smallest ltime and break
            {
                // Update the smallest ltime
                smallest_ltime_ = outdated_metadata_ref.getLastTime();

                break;
            }
        }

        if (sorted_ltime_list_.size() == 0) // Sorted ltime list is empty (i.e., all tracked objects are outdated and removed), reset the smallest ltime
        {
            smallest_ltime_ = 0;
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::evictVictims_(const std::vector<typename MetadataTable::Iterator>& victim_table_iters)
    {
        for (size_t victim_idx = 0; victim_idx < victim_table_iters.size(); ++victim_idx)
        {
            typename MetadataTable::Iterator victim_table_iter = victim_table_iters[victim_idx];
            DEBUG_ASSERT(victim_table_iter != metadata_table_.end(), "Cannot find victim in metadata table");
            const MetaItersPair& meta_iters_pair = victim_table_iter->second;
            const size_t victim_ltime = meta_iters_pair.first.getLastTime();

            // Evict the victim
            evictTrackedObj_(victim_table_iter);

            // Update smallest ltime if necessary
            if (victim_ltime == smallest_ltime_)
            {
                if (sorted_ltime_list_.size() > 0)
                {
                    const KeyClass& smallest_ltime_key = sorted_ltime_list_.back();
                    const size_t smallest_ltime_hash_value = smallest_ltime_key.hash();
                    smallest_ltime_ = metadata_table_.find(smallest_ltime_key, true, smallest_ltime_hash_value)->second.first.getLastTime(); // Get the last access time of the least recently accessed object in the sorted ltime list
                }
                else
                {
                    smallest_ltime_ = 0; // No tracked objects left, reset the smallest ltime
                }
            }
        }

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::evictTrackedObj_(typename MetadataTable::Iterator& table_iter)
    {
        const KeyClass& key = table_iter->first;
        const MetaItersPair& meta_iters_pair = table_iter->second;
        typename SortedRfreqMap::iterator map_iter = meta_iters_pair.second.first;
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Cannot find to-be-evicted tracked key " << key.getKeystr() << " in sorted recent frequency map";
        DEBUG_ASSERT(map_iter != sorted_rfreq_map_.end(), oss.str());
#endif
        typename SortedLtimeList::iterator ltime_iter = meta_iters_pair.second.second;
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Cannot find to-be-evicted tracked key " << key.getKeystr() << " in sorted last access time list";
        DEBUG_ASSERT(ltime_iter != sorted_ltime_list_.end(), oss.str());
#endif

        // Remove the victim from metadata table
        const size_t table_decreased_size = key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator) + sizeof(typename SortedLtimeList::iterator);
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
        size_ -= table_decreased_size;
        metadata_table_.erase(table_iter);

        // Remove the victim from sorted last access time list
        const size_t list_decreased_size = key.getSize();
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size " << size_ << " is less than the ltime decreased size " << list_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= list_decreased_size, oss.str());
#endif
        size_ -= list_decreased_size;
        sorted_ltime_list_.erase(ltime_iter);

        // Remove the victim from sorted recent frequency map
        const size_t map_decreased_size = sizeof(size_t) + key.getSize();
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size " << size_ << " is less than the map decreased size " << map_decreased_size << " for to-be-evicted tracked key " << key.getKeystr();
        DEBUG_ASSERT(size_ >= map_decreased_size, oss.str());
#endif
        size_ -= map_decreased_size;
        sorted_rfreq_map_.erase(map_iter);

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::insertNewObj_(const KeyClass& key, const PerkeyMetadata& perkey_metadata, const size_t recent_frequency, const bool hash_reuse, const size_t hash_value) 
    {
        // Insert into sorted recent frequency map
        typename SortedRfreqMap::iterator new_map_iter = sorted_rfreq_map_.insert(std::make_pair(recent_frequency, key));
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Failed to insert key " << key.getKeystr() << " into sorted recent frequency map";
        DEBUG_ASSERT(new_map_iter != sorted_rfreq_map_.end(), oss.str());
#endif
        size_ += (sizeof(size_t) + key.getSize());

        // Place into the head of the sorted ltime list
        sorted_ltime_list_.push_front(key);
        typename SortedLtimeList::iterator new_ltime_iter = sorted_ltime_list_.begin();
        size_ += key.getSize();

        // Update the smallest ltime if necessary (NOTE: NOT change size_)
        if (sorted_ltime_list_.size() == 1) // Admit the single object
        {
            smallest_ltime_ = perkey_metadata.getLastTime();
        }

        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, MetaItersPair(perkey_metadata, std::make_pair(new_map_iter, new_ltime_iter))), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator) + sizeof(typename SortedLtimeList::iterator));

        return;
    }

    template <typename KeyClass>
    void Reefv4Detector<KeyClass>::updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time)
    {
        // Update per-key metadata (NOTE: NOT change size_)
        MetaItersPair& current_meta_iters_pair_ref = table_iter->second;
        PerkeyMetadata& current_metadata_ref = current_meta_iters_pair_ref.first;
        const size_t prev_ltime = current_metadata_ref.getLastTime();
        std::pair<typename SortedRfreqMap::iterator, typename SortedLtimeList::iterator>& current_iters_ref = current_meta_iters_pair_ref.second;
        current_metadata_ref.update(weight, current_time);

        // Get the lastest recent frequency to update the sorted recent frequency map (NOTE: NOT change size_)
        size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);
        typename SortedRfreqMap::iterator current_map_iter = current_iters_ref.first;

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Invalid sorted recent frequency map iterator for key " << key.getKeystr() << " in metadata table";
        DEBUG_ASSERT(current_map_iter != sorted_rfreq_map_.end(), oss.str());
#endif

        if (current_map_iter->first != current_recent_frequency) // Recent frequency has changed
        {
            // Remove the old entry from sorted recent frequency map
            sorted_rfreq_map_.erase(current_map_iter);

            // Insert the new entry into sorted recent frequency map
            typename SortedRfreqMap::iterator new_map_iter = sorted_rfreq_map_.insert(std::make_pair(current_recent_frequency, key));

#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Failed to update recent frequency of key " << key.getKeystr() << " in sorted recent frequency map";
            DEBUG_ASSERT(new_map_iter != sorted_rfreq_map_.end(), oss.str());
#endif
            
            // Update metadata table with the new map iterator
            current_iters_ref.first = new_map_iter;
        }

        // Update the sorted last access time list (NOTE: NOT change size_)
        typename SortedLtimeList::iterator current_ltime_iter = current_iters_ref.second;
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Invalid sorted last access time list iterator for key " << key.getKeystr() << " in metadata table";
        DEBUG_ASSERT(current_ltime_iter != sorted_ltime_list_.end(), oss.str());
#endif
        if (current_ltime_iter != sorted_ltime_list_.begin()) // Not the first element, need to move it to the front
        {
            // Remove the old entry from sorted last access time list
            sorted_ltime_list_.erase(current_ltime_iter);

            // Place it to the front of the sorted last access time list
            sorted_ltime_list_.push_front(key);
            
            // Update metadata table with the new ltime iterator
            current_iters_ref.second = sorted_ltime_list_.begin();
        }

        // Update the smallest ltime if necessary (NOTE: NOT change size_)
        DEBUG_ASSERT(smallest_ltime_ > 0, "Smallest ltime must be greater than 0 if there exists any tracked object");
        if (prev_ltime <= smallest_ltime_) // Need to update the smallest ltime
        {
            DEBUG_ASSERT(sorted_ltime_list_.size() > 0, "Sorted last access time list must NOT be empty if there exists any tracked object");

            const KeyClass& smallest_ltime_key = sorted_ltime_list_.back();
            const size_t smallest_ltime_hash_value = smallest_ltime_key.hash();
            smallest_ltime_ = metadata_table_.find(smallest_ltime_key, true, smallest_ltime_hash_value)->second.first.getLastTime(); // Get the last access time of the least recently accessed object in the sorted ltime list
        }

        return;
    }
} // namespace reef

#endif // REEFV4_DETECTOR_H
