/*
 * Created on: 2025-06-20.
 *
 * This file defines the HH detector based on Reef Version 3, including lightweight recent frequency update and accurate eviction.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFV3_DETECTOR_H
#define REEFV3_DETECTOR_H

#include <functional> // greater
#include <unordered_map> // unordered_map
#include <utility> // pair
#include <unordered_set> // unordered_set
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/reef/evict_heap.h"
#include "hhd/reef/perkey_metadata.h"

namespace reef
{
    template <typename KeyClass>
    class Reefv3Detector : public BaseDetector<KeyClass>
    {
    public:
        Reefv3Detector();
        ~Reefv3Detector();

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for recent)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file

        static size_t estimateObjSize(const KeyClass& key);
    private:
        typedef std::unordered_map<KeyClass, PerkeyMetadata, KeyHash> MetadataTable; // Track per-key metadata (based on linked lists)

        MetadataTable metadata_table_;
        EvictHeap<KeyClass> evict_heap_; // For accurate eviction

        const size_t main_capacity_bytes_; // Capacity bytes for main structure
        size_t size_; // Memory usage (in units of bytes)

        void insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time);
        void findVictims_(const size_t increased_size, const std::unordered_set<KeyClass, KeyHash>& victim_set, const size_t current_time, std::vector<KeyClass>& victims_ref) const; // Find the victims
        void evictVictims_(const std::vector<KeyClass>& victims); // Evict the victims
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/constant.h"
#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"
#include "utils/macro.h"

namespace reef
{
    template <typename KeyClass>
    Reefv3Detector<KeyClass>::Reefv3Detector() : evict_heap_(), main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getLtimeCapacityBytes() - CLI::getRfreqCapacityBytes())
    {
        metadata_table_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    Reefv3Detector<KeyClass>::~Reefv3Detector() {}

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Update Reef with the key and weight
        typename MetadataTable::iterator table_iter = metadata_table_.find(*keyptr);
        if (table_iter == metadata_table_.end()) // Key is not tracked
        {
            // To be increased size if we admit the key
            const size_t increased_size = estimateObjSize(*keyptr);

            // Check if we have sufficient space to admit the new key
            if (size_ + increased_size <= main_capacity_bytes_) // With sufficient space
            {
                insertNewObj_(*keyptr, weight, current_time);
            }
            else // No sufficient space
            {
                // Find victim candidates from EvictHeap for the main structure
                const size_t required_saved_size = size_ + increased_size - main_capacity_bytes_;
                std::unordered_set<KeyClass, KeyHash> victim_set;
                evict_heap_.findMainVictims(required_saved_size, victim_set);

                // Find final victims (the keys with the smallest (latest) recent frequencies)
                std::vector<KeyClass> victims;
                findVictims_(increased_size, victim_set, current_time, victims);

                // No admission control (always admit the new key by evicting the victims)

                // Evict the victims
                evictVictims_(victims);
                std::ostringstream oss;
                oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the main capacity bytes " << main_capacity_bytes_ << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= main_capacity_bytes_, oss.str());

                // Admit the new key
                insertNewObj_(*keyptr, weight, current_time);
            }
        }
        else // Key has been tracked
        {
            // Update per-key metadata (NOTE: NOT change size_)
            PerkeyMetadata& current_metadata_ref = table_iter->second;
            current_metadata_ref.update(weight, current_time);

            // Get the lastest recent frequency to update the evict heap (NOTE: NOT change size_)
            size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);
            evict_heap_.update(*keyptr, current_recent_frequency);
        }

        return;
    }

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time) const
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

        // TODO: Maintain an extra small min heap for 2*k tracked objects with the largest rfreqs
        // TODO: Enumerate the 2*k objects to calculate the latest rfreqs for top-k query

        // TODO: END HERE

        // Push top-k objects into the vector and key set
        size_t count = 0;
        for (typename SortedRfreqMap::const_iterator sorted_rfreq_map_const_iter = sorted_rfreq_map_.cbegin(); sorted_rfreq_map_const_iter != sorted_rfreq_map_.cend() && count < k; sorted_rfreq_map_const_iter++, count++)
        {
            if (sorted_rfreq_map_const_iter->first > BASE_FREQUENCY)
            {
#ifdef ENABLE_DEBUG
                const MetaIterPair& tmp_pair_ref = metadata_table_.find(sorted_rfreq_map_const_iter->second)->second;
                const PerkeyMetadata& tmp_metadata_ref = tmp_pair_ref.first;
                size_t tmp_latest_rfreq = tmp_metadata_ref.getRecentFrequency(lookup_time);
                std::ostringstream oss;
                oss << sorted_rfreq_map_const_iter->second.getKeystr() << " outdated rfreq is " << sorted_rfreq_map_const_iter->first << " latest rfreq is " << tmp_latest_rfreq << " in Reefv3Detector::getTopk()";
                Logger::dumpNormalMsg(oss.str());
#endif

                topk_objects_ref.push_back(sorted_rfreq_map_const_iter->second);
                key_set_ref.insert(sorted_rfreq_map_const_iter->second);
            }
        }

        return;
    }
    
    template <typename KeyClass>
    size_t Reefv3Detector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        typename MetadataTable::const_iterator table_iter = metadata_table_.find(*keyptr);
        if (table_iter == metadata_table_.end())
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << keyptr->getKeystr() << " is not found in Reefv3Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            return 0; // Key is not tracked, return 0
        }
        else
        {
            // Key is tracked, get its metadata
            const PerkeyMetadata& current_metadata_ref = table_iter->second;

            // Get the lastest recent frequency
            size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(lookup_time);

#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << keyptr->getKeystr() << " latest rfreq is " << current_recent_frequency << " in Reefv3Detector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            // Return the latest recent frequency (NOTE: NOT use the outdated one in sorted_rfreq_map_)
            return current_recent_frequency;
        }
    }

    template <typename KeyClass>
    size_t Reefv3Detector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("Reefv3Detector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("Reefv3Detector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    size_t Reefv3Detector<KeyClass>::estimateObjSize(const KeyClass& key)
    {
        size_t obj_size = (key.getSize() + PerkeyMetadata::getSize());
        return obj_size;
    }

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight, const size_t current_time)
    {
        // Prepare a new per-key metadata
        PerkeyMetadata current_metadata(1, 0, current_time, static_cast<double>(weight));

        // Insert into metadata table
        metadata_table_.insert(std::make_pair(key, current_metadata));
        size_ += (key.getSize() + PerkeyMetadata::getSize());

        // Update evict heap if necessary
        const size_t current_rfreq = current_metadata.getRecentFrequency(current_time);
        evict_heap_.update(key, current_rfreq);

        return;
    }

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::findVictims_(const size_t increased_size, const std::unordered_set<KeyClass, KeyHash>& victim_set, const size_t current_time, std::vector<KeyClass>& victims_ref) const
    {
        DEBUG_ASSERT(!victim_set.empty(), "Candidate victim set is empty, cannot find a victim to evict");

        victims_ref.clear();

        // Calculate the size required to save
        std::ostringstream oss;
        oss << "size_ " << size_ << " + increased_size " << increased_size << " should be larger than main_capacity_bytes_ " << main_capacity_bytes_;
        DEBUG_ASSERT(size_ + increased_size > main_capacity_bytes_, oss.str());
        size_t required_saved_size = size_ + increased_size - main_capacity_bytes_;

        // Calculate the latest recent frequencies of victim candidates
        // NOTE: (impl trick) if latest recent frequency is 0, it must be one of the smallest recent frequencies and selected as a victim -> directly add it into victims_ref without inserting into the min heap
        size_t current_saved_size = 0;
        std::multimap<size_t, KeyClass, std::greater<size_t>> latest_rfreq_map; // Temporary min heap for (positive) latest recent frequencies of victim candidates (descending order)
        for (typename std::unordered_set<KeyClass, KeyHash>::const_iterator victim_set_iter = victim_set.cbegin(); victim_set_iter != victim_set.cend() && current_saved_size < required_saved_size; ++victim_set_iter)
        {
            const KeyClass& victim_key = *victim_set_iter;

            // Find the metadata of the victim key
            typename MetadataTable::const_iterator table_iter = metadata_table_.find(victim_key);
            oss.clear();
            oss.str("");
            oss << "Cannot find victim " << victim_key.getKeystr() << " in metadata table";
            DEBUG_ASSERT(victim_table_iter != metadata_table_.end(), oss.str());

            // Get the latest recent frequency of the victim key
            const PerkeyMetadata& current_metadata_ref = table_iter->second;
            size_t current_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);

            if (current_recent_frequency == 0) // Latest recent frequency is 0, directly add it into victims_ref
            {
                // Add to victims
                const KeyClass& victim_key = rfreq_map_iter->second;
                victims_ref.push_back(victim_key);

                // Update current saved size
                current_saved_size += estimateObjSize(victim_key);
            }
            else // Latest recent frequency is positive, insert it into the min heap
            {
                // Insert into sorted recent frequency map
                latest_rfreq_map.insert(std::make_pair(current_recent_frequency, victim_key));
            }
        }

        if (current_saved_size < required_saved_size) // Still not enough for required saved size
        {
            // Find victims (the keys with the smallest (latest) recent frequencies) from the min heap
            for (typename SortedRfreqMap::const_reverse_iterator rfreq_map_iter = latest_rfreq_map.crbegin(); rfreq_map_iter != latest_rfreq_map.crend() && current_saved_size < required_saved_size; ++rfreq_map_iter)
            {
                // Add to victims
                const KeyClass& victim_key = rfreq_map_iter->second;
                victims_ref.push_back(victim_key);

                // Update current saved size
                current_saved_size += estimateObjSize(victim_key);
            }
        }

        DEBUG_ASSERT(victims_ref.size() > 0, "No victims are found");

        return;
    }

    template <typename KeyClass>
    void Reefv3Detector<KeyClass>::evictVictims_(const std::vector<KeyClass>& victims)
    {
        // Remove victims from EvictHeap
        evict_heap_.remove(victims);

        // Remove victims from metadata table and update size_
        for (size_t victim_idx = 0; victim_idx < victims.size(); ++victim_idx)
        {
            const KeyClass& victim_key = victims[victim_idx];
            typename MetadataTable::iterator victim_table_iter = metadata_table_.find(victim_key);
            std::ostringstream oss;
            oss << "Cannot find victim " << victim_key.getKeystr() << " in metadata table";
            DEBUG_ASSERT(victim_table_iter != metadata_table_.end(), oss.str());

            // Remove the victim from metadata table
            const size_t table_decreased_size = estimateObjSize(victim_key);
            oss.clear();
            oss.str("");
            oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for victim key " << victim_key.getKeystr();
            DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
            size_ -= table_decreased_size;
            metadata_table_.erase(victim_table_iter);
        }

        return;
    }
} // namespace reef

#endif // REEFV3_DETECTOR_H
