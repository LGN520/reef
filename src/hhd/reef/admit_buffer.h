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
        typedef std::pair<KeyClass, size_t> KeyHvaluePair;
        typedef std::list<KeyHvaluePair> LRUList; // Use a linked list to maintain untracked objects in LRU order (the most recent in the front) as well as their hash values
        typedef std::pair<PerkeyMetadata, typename LRUList::iterator> UntrackedMetaIterPair; // Pair of per-key metadata and LRUList::iterator for each untracked object
        typedef reef::UnorderedMap<KeyClass, UntrackedMetaIterPair, KeyHash> UntrackedMetadataTable; // Maintain per-key metadata as well as UntrackedMetaIterPair for each untracked object (based on linked lists)
    public:
        AdmitBuffer();
        ~AdmitBuffer();

        typename UntrackedMetadataTable::Iterator find(const KeyClass& key, const bool hash_reuse = false, const size_t hash_value = 0);
        typename UntrackedMetadataTable::Iterator end();
        
        // Return the latest recent frequency of the untracked key
        std::pair<typename UntrackedMetadataTable::Iterator, size_t> insert(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse = false, const size_t hash_value = 0); // Insert a new key
        size_t update(typename UntrackedMetadataTable::Iterator& untracked_table_iter, const size_t weight, const size_t current_time); // Update a maintained key

        // Remove a maintained key
        void remove(typename UntrackedMetadataTable::Iterator& untracked_table_iter, PerkeyMetadata& perkey_metadata_ref);

        size_t getMemoryUsage() const;
    private:
        UntrackedMetadataTable untracked_metadata_table_; // Untracked metadata table
        LRUList lru_list_; // For eviction of untracked objects

        size_t size_; // Memory usage of the small LRU buffer (in units of bytes)

        std::pair<typename UntrackedMetadataTable::Iterator, size_t> insertNewUntrackedObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value); // Return the latest recent frequency of the newly-admitted untracked key
        void findUntrackedVictims_(const size_t buffer_increased_size, std::vector<KeyClass>& untracked_victims_ref, std::vector<size_t>& untracked_hash_values_ref) const;
        void evictUntrackedVictims_(const std::vector<KeyClass>& untracked_victims, const std::vector<size_t>& untracked_hash_values);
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
#ifdef ENABLE_DEBUG
        DEBUG_ASSERT(CLI::getBufferCapacityBytes() > 0, "Buffer capacity must be greater than zero");
#endif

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
    typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator AdmitBuffer<KeyClass>::find(const KeyClass& key, const bool hash_reuse, const size_t hash_value)
    {
        typename UntrackedMetadataTable::Iterator untracked_table_iter = untracked_metadata_table_.find(key, hash_reuse, hash_value);
        return untracked_table_iter;
    }

    template <typename KeyClass>
    typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator AdmitBuffer<KeyClass>::end()
    {
        return untracked_metadata_table_.end();
    }

    template <typename KeyClass>
    std::pair<typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator, size_t> AdmitBuffer<KeyClass>::insert(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        // NOTE: key must not be maintained in the admit buffer

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Key " << key.getKeystr() << " should not exist for AdmitBuffer::insert()";
        DEBUG_ASSERT(untracked_metadata_table_.find(key, hash_reuse, hash_value) == untracked_metadata_table_.end(), oss.str());
#endif

        std::pair<typename UntrackedMetadataTable::Iterator, size_t> insert_result = std::make_pair(untracked_metadata_table_.end(), 0);

        const size_t buffer_increased_size = (key.getSize() + sizeof(size_t)) + (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator));

        // Check if the admit buffer has enough space
        const size_t buffer_capacity_bytes = CLI::getBufferCapacityBytes();
        if (size_ + buffer_increased_size <= buffer_capacity_bytes) // With sufficient space
        {
            insert_result = insertNewUntrackedObj_(key, weight, current_time, hash_reuse, hash_value);
        }
        else // No sufficient space
        {
            // Find untracked victims (the keys with the least recency)
            std::vector<KeyClass> untracked_victims;
            std::vector<size_t> untracked_hash_values;
            findUntrackedVictims_(buffer_increased_size, untracked_victims, untracked_hash_values);

            // No admission control (always admit the new key by evicting the untracked victims)

            // Evict the untracked victims
            evictUntrackedVictims_(untracked_victims, untracked_hash_values);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Size " << size_ << " is still insufficient for the increased size " << buffer_increased_size << " under the buffer capacity bytes " << buffer_capacity_bytes << " after eviction";
            DEBUG_ASSERT(size_ + buffer_increased_size <= buffer_capacity_bytes, oss.str());
#endif

            // Admit the new key
            insert_result = insertNewUntrackedObj_(key, weight, current_time, hash_reuse, hash_value);
        }

        return insert_result;
    }

    template <typename KeyClass>
    size_t AdmitBuffer<KeyClass>::update(typename UntrackedMetadataTable::Iterator& untracked_table_iter, const size_t weight, const size_t current_time)
    {
        // NOTE: key must be maintained in the admit buffer

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Invalid untracked_table_iter for AdmitBuffer::update()";
        DEBUG_ASSERT(untracked_table_iter != untracked_metadata_table_.end(), oss.str());
#endif

        size_t latest_recent_frequency = 0;
        const KeyClass& key = untracked_table_iter->first;
    
        // Update per-key metadata (NOTE: NOT change size_)
        UntrackedMetaIterPair& current_meta_iter_pair_ref = untracked_table_iter->second;
        PerkeyMetadata& current_metadata_ref = current_meta_iter_pair_ref.first;
        current_metadata_ref.update(weight, current_time);

        // Get the latest recent frequency
        latest_recent_frequency = current_metadata_ref.getRecentFrequency(current_time);

        // Update the LRU list by moving the key to the front (NOTE: NOT change size_)
        typename LRUList::iterator current_list_iter = current_meta_iter_pair_ref.second;
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Invalid LRU list iterator for key " << key.getKeystr() << " in untracked metadata table";
        DEBUG_ASSERT(current_list_iter != lru_list_.end(), oss.str());
#endif
        const size_t hash_value = current_list_iter->second;
        if (current_list_iter != lru_list_.begin()) // Key is not the most recent
        {
            // Move the key to the front of the LRU list
            lru_list_.erase(current_list_iter);
            lru_list_.push_front(std::make_pair(key, hash_value));

            // Update the LRU list iterator in the metadata table
            current_meta_iter_pair_ref.second = lru_list_.begin();
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Failed to update LRU list iterator for key " << key.getKeystr() << " in untracked metadata table";
            DEBUG_ASSERT(current_meta_iter_pair_ref.second != lru_list_.end(), oss.str());
#endif
        }

        return latest_recent_frequency;
    }

    template <typename KeyClass>
    void AdmitBuffer<KeyClass>::remove(typename UntrackedMetadataTable::Iterator& untracked_table_iter, PerkeyMetadata& perkey_metadata_ref)
    {
        // NOTE: key must be maintained in the admit buffer

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Invalid untracked_table_iter for AdmitBuffer::remove()";
        DEBUG_ASSERT(untracked_table_iter != untracked_metadata_table_.end(), oss.str());
#endif

        const KeyClass key = untracked_table_iter->first;
        typename LRUList::iterator list_iter = untracked_table_iter->second.second;
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Cannot find to-be-removed key " << key.getKeystr() << " in LRU list";
        DEBUG_ASSERT(list_iter != lru_list_.end(), oss.str());
#endif

        // Get per-key metadata preserved in the admit buffer
        perkey_metadata_ref = untracked_table_iter->second.first;

        // Remove from untracked metadata table
        const size_t decreased_table_size = key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator);
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Size is not sufficient to remove to-be-removed key " << key.getKeystr() << " from untracked metadata table";
        DEBUG_ASSERT(size_ >= decreased_table_size, oss.str());
#endif
        size_ -= decreased_table_size;
        untracked_metadata_table_.erase(untracked_table_iter);

        // Remove from LRU list
        const size_t decreased_list_size = key.getSize() + sizeof(size_t);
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
    std::pair<typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator, size_t> AdmitBuffer<KeyClass>::insertNewUntrackedObj_(const KeyClass& key, const size_t weight, const size_t current_time, const bool hash_reuse, const size_t hash_value)
    {
        // Create per-key metadata
        PerkeyMetadata new_metadata(1, 0, current_time, static_cast<double>(weight));
        size_t latest_recent_frequency = new_metadata.getRecentFrequency(current_time);

        // Insert into LRU list
        lru_list_.push_front(std::make_pair(key, hash_value));
        typename LRUList::iterator new_list_iter = lru_list_.begin();
#ifdef ENABLE_DEBUG
        DEBUG_ASSERT(new_list_iter != lru_list_.end(), "Failed to insert new key into LRU list");
        size_ += (key.getSize() + sizeof(size_t));
#endif

        // Insert into untracked metadata table
        const bool check_existence = false; // NO need to check existence, as insertNewUntrackedObj_() is only called when the key is not maintained by admit buffer
        typename UntrackedMetadataTable::Iterator untracked_table_iter = untracked_metadata_table_.insert(std::make_pair(key, UntrackedMetaIterPair(new_metadata, new_list_iter)), hash_reuse, hash_value, check_existence).second;
        size_ += (key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator));

        return std::make_pair(untracked_table_iter, latest_recent_frequency);
    }

    template <typename KeyClass>
    void AdmitBuffer<KeyClass>::findUntrackedVictims_(const size_t buffer_increased_size, std::vector<KeyClass>& untracked_victims_ref, std::vector<size_t>& untracked_hash_values_ref) const
    {
#ifdef ENABLE_DEBUG
        DEBUG_ASSERT(!lru_list_.empty(), "LRU list is empty, cannot find an untracked victim to evict");
#endif

        untracked_victims_ref.clear();
        untracked_hash_values_ref.clear();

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
            const KeyClass& victim_key = victim_list_iter->first;
            const size_t victim_hash_value = victim_list_iter->second;
            untracked_victims_ref.push_back(victim_key);
            untracked_hash_values_ref.push_back(victim_hash_value);

            // Update current saved size
            current_saved_size += ((victim_key.getSize() + sizeof(size_t)) + (victim_key.getSize() + PerkeyMetadata::getSize() + sizeof(typename LRUList::iterator)));
        }

#ifdef ENABLE_DEBUG
        DEBUG_ASSERT(untracked_victims_ref.size() > 0, "No untracked victims are found");
        DEBUG_ASSERT(untracked_victims_ref.size() == untracked_hash_values_ref.size(), "Untracked victims and their hash values should have the same size");
#endif

        return;
    }

    template <typename KeyClass>
    void AdmitBuffer<KeyClass>::evictUntrackedVictims_(const std::vector<KeyClass>& untracked_victims, const std::vector<size_t>& untracked_hash_values)
    {
        for (size_t victim_idx = 0; victim_idx < untracked_victims.size(); victim_idx++)
        {
            const KeyClass& victim_key = untracked_victims[victim_idx];
            const size_t victim_hash_value = untracked_hash_values[victim_idx];

            typename UntrackedMetadataTable::Iterator victim_table_iter = untracked_metadata_table_.find(victim_key, true, victim_hash_value);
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
            const size_t decreased_list_size = victim_key.getSize() + sizeof(size_t);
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
