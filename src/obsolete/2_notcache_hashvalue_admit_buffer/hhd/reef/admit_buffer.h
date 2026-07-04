/*
 * Created on: 2025-06-18.
 *
 * This file defines a small LRU buffer for admission control of Reef detectors.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ADMIT_BUFFER_H
#define ADMIT_BUFFER_H

#include <functional> // greater
#include <list> // list
#include <utility> // pair
#include <vector> // vector

#include "hhd/reef/perkey_metadata.h"
#include "key/base_key.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class AdmitBuffer
    {
    public:
        AdmitBuffer();
        ~AdmitBuffer();

        size_t update(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0); // Return the latest recent frequency of the untracked key
        void remove(const KeyClass& key, PerkeyMetadata& perkey_metadata_ref, const bool hash_reuse = false, const size_t hash_value = 0);

        size_t getMemoryUsage() const;
    private:
        typedef std::list<KeyClass> LRUList; // Use a linked list to maintain untracked objects in LRU order (the most recent in the front)
        typedef std::pair<PerkeyMetadata, typename LRUList::iterator> UntrackedMetaIterPair; // Pair of per-key metadata and LRUList::iterator for each untracked object
        typedef reef::UnorderedMap<KeyClass, UntrackedMetaIterPair, KeyHash> UntrackedMetadataTable; // Maintain per-key metadata as well as UntrackedMetaIterPair for each untracked object (based on linked lists)

        UntrackedMetadataTable untracked_metadata_table_; // Untracked metadata table
        LRUList lru_list_; // For eviction of untracked objects

        size_t size_; // Memory usage of the small LRU buffer (in units of bytes)

        size_t insertNewUntrackedObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value); // Return the latest recent frequency of the newly-admitted untracked key
        void findUntrackedVictims_(const size_t buffer_increased_size, std::vector<KeyClass>& untracked_victims_ref) const;
        void evictUntrackedVictims_(const std::vector<KeyClass>& untracked_victims);
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    AdmitBuffer<KeyClass>::AdmitBuffer()
    {
        DEBUG_ASSERT(CLI::getBufferCapacityBytes() > 0, "Buffer capacity must be greater than zero");

        untracked_metadata_table_.clear();
        lru_list_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    AdmitBuffer<KeyClass>::~AdmitBuffer()
    {
        untracked_metadata_table_.clear();
        lru_list_.clear();
    }

    template <typename KeyClass>
    size_t AdmitBuffer<KeyClass>::update(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        size_t latest_recent_frequency = 0;

        // Check if the key is already maintained
        typename UntrackedMetadataTable::Iterator untracked_table_iter = untracked_metadata_table_.find(key, hash_reuse, hash_value);
        if (untracked_table_iter == untracked_metadata_table_.end()) // Key is not tracked
        {
            const size_t buffer_increased_size = (key.getSize()) + (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator));

            // Check if the admit buffer has enough space
            const size_t buffer_capacity_bytes = CLI::getBufferCapacityBytes();
            if (size_ + buffer_increased_size <= buffer_capacity_bytes) // With sufficient space
            {
                latest_recent_frequency = insertNewUntrackedObj_(key, weight, current_time, hash_reuse, hash_value);
            }
            else // No sufficient space
            {
                // Find untracked victims (the keys with the least recency)
                std::vector<KeyClass> untracked_victims;
                findUntrackedVictims_(buffer_increased_size, untracked_victims);

                // No admission control (always admit the new key by evicting the untracked victims)

                // Evict the untracked victims
                evictUntrackedVictims_(untracked_victims);
#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "Size " << size_ << " is still insufficient for the increased size " << buffer_increased_size << " under the buffer capacity bytes " << buffer_capacity_bytes << " after eviction";
                DEBUG_ASSERT(size_ + buffer_increased_size <= buffer_capacity_bytes, oss.str());
#endif

                // Admit the new key
                latest_recent_frequency = insertNewUntrackedObj_(key, weight, current_time, hash_reuse, hash_value);
            }
        }
        else // Key has been tracked
        {
            // Update per-key metadata (NOTE: NOT change size_)
            UntrackedMetaIterPair& current_meta_iter_pair_ref = untracked_table_iter->second;
            PerkeyMetadata& current_metadata_ref = current_meta_iter_pair_ref.first;
            current_metadata_ref.update(weight, current_time);

            // Get the latest recent frequency
            latest_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);

            // Update the LRU list by moving the key to the front (NOTE: NOT change size_)
            typename LRUList::iterator current_list_iter = current_meta_iter_pair_ref.second;
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Invalid LRU list iterator for key " << key.getKeystr() << " in untracked metadata table";
            DEBUG_ASSERT(current_list_iter != lru_list_.end(), oss.str());
#endif
            if (current_list_iter != lru_list_.begin()) // Key is not the most recent
            {
                // Move the key to the front of the LRU list
                lru_list_.erase(current_list_iter);
                lru_list_.push_front(key);

                // Update the LRU list iterator in the metadata table
                current_meta_iter_pair_ref.second = lru_list_.begin();
#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "Failed to update LRU list iterator for key " << key.getKeystr() << " in untracked metadata table";
                DEBUG_ASSERT(current_meta_iter_pair_ref.second != lru_list_.end(), oss.str());
#endif
            }
        }

        return latest_recent_frequency;
    }

    template <typename KeyClass>
    void AdmitBuffer<KeyClass>::remove(const KeyClass& key, PerkeyMetadata& perkey_metadata_ref, const bool hash_reuse, const size_t hash_value)
    {
        typename UntrackedMetadataTable::Iterator table_iter = untracked_metadata_table_.find(key, hash_reuse, hash_value);
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Cannot find key " << key.getKeystr() << " in untracked metadata table";
        DEBUG_ASSERT(table_iter != untracked_metadata_table_.end(), oss.str());
#endif
        typename LRUList::iterator list_iter = table_iter->second.second;
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Cannot find to-be-removed key " << key.getKeystr() << " in LRU list";
        DEBUG_ASSERT(list_iter != lru_list_.end(), oss.str());
#endif

        // Get per-key metadata preserved in the admit buffer
        perkey_metadata_ref = table_iter->second.first;

        // Remove from untracked metadata table
        const size_t decreased_table_size = key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator);
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size is not sufficient to remove to-be-removed key " << key.getKeystr() << " from untracked metadata table";
        DEBUG_ASSERT(size_ >= decreased_table_size, oss.str());
#endif
        size_ -= decreased_table_size;
        untracked_metadata_table_.erase(table_iter);

        // Remove from LRU list
        const size_t decreased_list_size = key.getSize();
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size is not sufficient to remove to-be-removed key " << key.getKeystr() << " from LRU list";
        DEBUG_ASSERT(size_ >= decreased_list_size, oss.str());
#endif
        size_ -= decreased_list_size;
        lru_list_.erase(list_iter);

        return;
    }

    template <typename KeyClass>
    size_t AdmitBuffer<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    size_t AdmitBuffer<KeyClass>::insertNewUntrackedObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        size_t latest_recent_frequency = 0;

        // Create per-key metadata
        PerkeyMetadata new_metadata(1, 0, current_time, static_cast<double>(weight));
        latest_recent_frequency = new_metadata.getRecentFrequency(current_time);

        // Insert into LRU list
        lru_list_.push_front(key);
        typename LRUList::iterator new_list_iter = lru_list_.begin();
        DEBUG_ASSERT(new_list_iter != lru_list_.end(), "Failed to insert new key into LRU list");
        size_ += key.getSize();

        // Insert into untracked metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewUntrackedObj_() is only called when the key is not maintained by admit buffer
        untracked_metadata_table_.insert(std::make_pair(key, UntrackedMetaIterPair(new_metadata, new_list_iter)), hash_reuse, hash_value, check_existence);
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator));

        return latest_recent_frequency;
    }

    template <typename KeyClass>
    void AdmitBuffer<KeyClass>::findUntrackedVictims_(const size_t buffer_increased_size, std::vector<KeyClass>& untracked_victims_ref) const
    {
        DEBUG_ASSERT(!lru_list_.empty(), "LRU list is empty, cannot find an untracked victim to evict");

        untracked_victims_ref.clear();

        // Calculate the size required to save
        const size_t buffer_capacity_bytes = CLI::getBufferCapacityBytes();
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "size_ " << size_ << " + buffer_increased_size " << buffer_increased_size << " should be larger than buffer_capacity_bytes " << buffer_capacity_bytes;
        DEBUG_ASSERT(size_ + buffer_increased_size > buffer_capacity_bytes, oss.str());
#endif
        size_t required_saved_size = size_ + buffer_increased_size - buffer_capacity_bytes;

        // Find victims (from least recent to most recent)
        size_t current_saved_size = 0;
        for (typename LRUList::const_reverse_iterator victim_list_iter = lru_list_.crbegin(); victim_list_iter != lru_list_.crend() && current_saved_size < required_saved_size; ++victim_list_iter)
        {
            // Add to victims
            const KeyClass& victim_key = *victim_list_iter;
            untracked_victims_ref.push_back(victim_key);

            // Update current saved size
            current_saved_size += ((victim_key.getSize()) + (victim_key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator)));
        }

        DEBUG_ASSERT(untracked_victims_ref.size() > 0, "No untracked victims are found");

        return;
    }

    template <typename KeyClass>
    void AdmitBuffer<KeyClass>::evictUntrackedVictims_(const std::vector<KeyClass>& untracked_victims)
    {
        for (size_t victim_idx = 0; victim_idx < untracked_victims.size(); victim_idx++)
        {
            const KeyClass& victim_key = untracked_victims[victim_idx];

            typename UntrackedMetadataTable::Iterator victim_table_iter = untracked_metadata_table_.find(victim_key);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find victim " << victim_key.getKeystr() << " in untracked metadata table";
            DEBUG_ASSERT(victim_table_iter != untracked_metadata_table_.end(), oss.str());
#endif
            typename LRUList::iterator victim_list_iter = victim_table_iter->second.second;
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Cannot find victim " << victim_key.getKeystr() << " in LRU list";
            DEBUG_ASSERT(victim_list_iter != lru_list_.end(), oss.str());
#endif

            // Remove from untracked metadata table
            const size_t decreased_table_size = victim_key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator);
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Size is not sufficient to remove victim " << victim_key.getKeystr() << " from untracked metadata table";
            DEBUG_ASSERT(size_ >= decreased_table_size, oss.str());
#endif
            size_ -= decreased_table_size;
            untracked_metadata_table_.erase(victim_table_iter);

            // Remove from LRU list
            const size_t decreased_list_size = victim_key.getSize();
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Size is not sufficient to remove victim " << victim_key.getKeystr() << " from LRU list";
            DEBUG_ASSERT(size_ >= decreased_list_size, oss.str());
#endif
            size_ -= decreased_list_size;
            lru_list_.erase(victim_list_iter);
        }

        return;
    }
} // namespace reef

#endif // ADMIT_BUFFER_H
