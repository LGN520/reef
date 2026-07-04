/*
 * Created on: 2025-06-15.
 *
 * This file defines the HH detector based on Reef Version 1, including lightweight recent frequency update.
 * 
 * NOTE: based on SpS and hence need ordered structure.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFV1_DETECTOR_H
#define REEFV1_DETECTOR_H

#include <functional> // greater
#include <map> // multimap
#include <utility> // pair
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/reef/perkey_metadata.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class Reefv1Detector : public BaseDetector<KeyClass>
    {
    public:
        Reefv1Detector();
        ~Reefv1Detector();

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for recent)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file

        static size_t estimateObjSize(const KeyClass& key);
    private:
        typedef std::multimap<size_t, KeyClass, std::greater<size_t>> SortedRfreqMap; // Use a multimap <recent (weighted) frequency, key> as a min heap to track per-key rfreq (descending order based on linked tree)
        typedef std::pair<PerkeyMetadata, typename SortedRfreqMap::iterator> MetaIterPair;
        typedef reef::UnorderedMap<KeyClass, MetaIterPair, KeyHash> MetadataTable; // Track per-key metadata as well as SortedMap::iterator (based on linked lists)

        MetadataTable metadata_table_;
        SortedRfreqMap sorted_rfreq_map_; // For eviction

        const size_t main_capacity_bytes_; // Capacity bytes for main structure
        size_t size_; // Memory usage (in units of bytes)

        void insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0);
        void findVictims_(const size_t increased_size, std::vector<KeyClass>& victims_ref) const; // Find the victims
        void evictVictims_(const std::vector<KeyClass>& victims); // Evict the victims
        void updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time);
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"
#include "utils/macro.h"

namespace reef
{
    template <typename KeyClass>
    Reefv1Detector<KeyClass>::Reefv1Detector() : main_capacity_bytes_(CLI::getCapacityBytes())
    {
        metadata_table_.clear();
        sorted_rfreq_map_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    Reefv1Detector<KeyClass>::~Reefv1Detector() {}

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::update(const ItemVariant& item_variant)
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
                // Find victims (the keys with the smallest (outdated) recent frequencies)
                std::vector<KeyClass> victims;
                findVictims_(increased_size, victims);

                // No admission control (always admit the new key by evicting the victims)

                // Evict the victims
                evictVictims_(victims);

#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the main capacity bytes " << main_capacity_bytes_ << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= main_capacity_bytes_, oss.str());
#endif

                // Admit the new key
                insertNewObj_(*keyptr, weight, current_time, hash_reuse, hash_value);
            }
        }
        else // Key has been tracked
        {
            updateTrackedObj_(table_iter, *keyptr, weight, current_time);
        }

        return;
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: for Reef Version 1, directly use outdated recent frequencies to get top-k objects, which will not use lookup_time to calculate the latest recent frequencies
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
            if (is_perf_test || (sorted_rfreq_map_const_iter->first > BASE_FREQUENCY))
            {
#ifdef ENABLE_DEBUG
                // Debug information
                const MetaIterPair& tmp_pair_ref = metadata_table_.find(sorted_rfreq_map_const_iter->second)->second;
                const PerkeyMetadata& tmp_metadata_ref = tmp_pair_ref.first;
                size_t tmp_latest_rfreq = tmp_metadata_ref.getRecentFrequency(lookup_time);
                std::ostringstream oss;
                oss << sorted_rfreq_map_const_iter->second.getKeystr() << " outdated rfreq is " << sorted_rfreq_map_const_iter->first << " latest rfreq is " << tmp_latest_rfreq << " in ReefV1Detector::getTopk()";
                Logger::dumpNormalMsg(oss.str());
#endif

                topk_objects_ref.push_back(sorted_rfreq_map_const_iter->second);
                key_set_ref.insert(sorted_rfreq_map_const_iter->second);
            }
        }

        return;
    }
    
    template <typename KeyClass>
    size_t Reefv1Detector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
            oss << keyptr->getKeystr() << " is not found in ReefV1Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            return 0; // Key is not tracked, return 0
        }
        else
        {
            // Key is tracked, get its metadata
            const MetaIterPair& meta_iter_pair = table_iter->second;
            const PerkeyMetadata& current_metadata_ref = meta_iter_pair.first;

            // Get the lastest recent frequency
            size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(lookup_time);

#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << keyptr->getKeystr() << " latest rfreq is " << current_recent_frequency << " in ReefV1Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            // Return the latest recent frequency (NOTE: NOT use the outdated one in sorted_rfreq_map_)
            return current_recent_frequency;
        }
    }

    template <typename KeyClass>
    size_t Reefv1Detector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("Reefv1Detector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("Reefv1Detector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    size_t Reefv1Detector<KeyClass>::estimateObjSize(const KeyClass& key)
    {
        size_t obj_size = ((sizeof(size_t) + key.getSize()) + (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator)));
        return obj_size;
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        // Prepare a new per-key metadata
        PerkeyMetadata current_metadata(1, 0, current_time, static_cast<double>(weight));

        // Insert into sorted recent frequency map
        size_t current_recent_frequency = current_metadata.getRecentFrequency(current_time);
        typename SortedRfreqMap::iterator new_map_iter = sorted_rfreq_map_.insert(std::make_pair(current_recent_frequency, key));
        size_ += (sizeof(size_t) + key.getSize());

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Failed to insert key " << key.getKeystr() << " with recent frequency " << current_recent_frequency << " into sorted recent frequency map";
        DEBUG_ASSERT(new_map_iter != sorted_rfreq_map_.end(), oss.str());
#endif

        // Insert into metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewObj_() is only called when the key is not tracked
        metadata_table_.insert(std::make_pair(key, MetaIterPair(current_metadata, new_map_iter)), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator));

        return;
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::findVictims_(const size_t increased_size, std::vector<KeyClass>& victims_ref) const
    {
        DEBUG_ASSERT(!sorted_rfreq_map_.empty(), "Sorted recent frequency map is empty, cannot find a victim to evict");

        victims_ref.clear();

        // Calculate the size required to save
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "size_ " << size_ << " + increased_size " << increased_size << " should be larger than main_capacity_bytes_ " << main_capacity_bytes_;
        DEBUG_ASSERT(size_ + increased_size > main_capacity_bytes_, oss.str());
#endif
        size_t required_saved_size = size_ + increased_size - main_capacity_bytes_;

        // Find victims (from smallest to largest (outdated) recent frequency)
        size_t current_saved_size = 0;
        for (typename SortedRfreqMap::const_reverse_iterator victim_map_iter = sorted_rfreq_map_.crbegin(); victim_map_iter != sorted_rfreq_map_.crend() && current_saved_size < required_saved_size; ++victim_map_iter)
        {
            // Add to victims
            const KeyClass& victim_key = victim_map_iter->second;
            victims_ref.push_back(victim_key);

            // Update current saved size
            current_saved_size += estimateObjSize(victim_key);
        }

        DEBUG_ASSERT(victims_ref.size() > 0, "No victims are found");

        return;
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::evictVictims_(const std::vector<KeyClass>& victims)
    {
        for (size_t victim_idx = 0; victim_idx < victims.size(); ++victim_idx)
        {
            const KeyClass& victim_key = victims[victim_idx];
            typename MetadataTable::Iterator victim_table_iter = metadata_table_.find(victim_key);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find victim " << victim_key.getKeystr() << " in metadata table";
            DEBUG_ASSERT(victim_table_iter != metadata_table_.end(), oss.str());
#endif
            typename SortedRfreqMap::iterator victim_map_iter = victim_table_iter->second.second;
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Cannot find victim " << victim_key.getKeystr() << " in sorted rfreq map";
            DEBUG_ASSERT(victim_map_iter != sorted_rfreq_map_.end(), oss.str());
#endif

            // Remove the victim from metadata table
            const size_t table_decreased_size = victim_key.getSize() + PerkeyMetadata::getSize() + sizeof(typename SortedRfreqMap::iterator);
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for victim key " << victim_key.getKeystr();
            DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
            size_ -= table_decreased_size;
            metadata_table_.erase(victim_table_iter);

            // Remove the victim from sorted recent frequency map
            const size_t map_decreased_size = sizeof(size_t) + victim_key.getSize();
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Size " << size_ << " is less than the map decreased size " << map_decreased_size << " for victim key " << victim_key.getKeystr();
            DEBUG_ASSERT(size_ >= map_decreased_size, oss.str());
#endif
            size_ -= map_decreased_size;
            sorted_rfreq_map_.erase(victim_map_iter);
        }

        return;
    }

    template <typename KeyClass>
    void Reefv1Detector<KeyClass>::updateTrackedObj_(typename MetadataTable::Iterator& table_iter, const KeyClass& key, const size_t weight, const size_t current_time)
    {
        // Update per-key metadata (NOTE: NOT change size_)
        MetaIterPair& current_meta_iter_pair_ref = table_iter->second;
        PerkeyMetadata& current_metadata_ref = current_meta_iter_pair_ref.first;
        current_metadata_ref.update(weight, current_time);

        // Get the lastest recent frequency to update the sorted recent frequency map (NOTE: NOT change size_)
        size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);
        typename SortedRfreqMap::iterator current_map_iter = current_meta_iter_pair_ref.second;

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Invalid sorted map iterator for key " << key.getKeystr() << " in metadata table";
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
            current_meta_iter_pair_ref.second = new_map_iter;
        }

        return;
    }
} // namespace reef

#endif // REEFV1_DETECTOR_H
