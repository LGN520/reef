/*
 * Created on: 2025-07-11.
 *
 * This file define the SketchHeap class, which is a min heap for keyless sketch-based techniques.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SKETCH_HEAP_H
#define SKETCH_HEAP_H

#include <cstddef> // size_t
#include <functional> // greater
#include <map> // multimap

#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class SketchHeap
    {
    public:
        typedef std::multimap<size_t, KeyClass, std::greater<size_t>> MinHeap;
        typedef reef::UnorderedMap<KeyClass, typename MinHeap::iterator, KeyHash> LookupTable;
    public:
        SketchHeap(const size_t capacity);
        ~SketchHeap();

        void updateOrInsert(const KeyClass& key, const size_t freq);

        void getTopK(const size_t k, std::vector<KeyClass>& topk_objects_ref) const;
        size_t getFreq(const KeyClass& key) const;

        size_t getSize() const;

        // For heavy keeper
        void clear();
        typename LookupTable::Iterator find(const KeyClass& key);
        typename LookupTable::Iterator end();
        size_t getMin() const;
        size_t getObjcnt() const;
        void update(typename LookupTable::Iterator table_iter, const size_t freq);
        size_t getFreq(typename LookupTable::Iterator table_iter);
        void insert(const KeyClass& key, const size_t freq);
    private:
        const size_t capacity_;

        MinHeap min_heap_; // Work as a min heap to track O(k) keys with the largest frequencies (descending order)
        LookupTable lookup_table_;

        size_t size_;

        void insertNewObj_(const KeyClass& key, const size_t freq);
        void findVictims_(const size_t increased_size, std::vector<KeyClass>& victims_ref, size_t& max_victim_freq);
        void evictVictims_(const std::vector<KeyClass>& victims);
    };
} // namespace reef

#include <algorithm> // sort
#include <vector> // vector

#include "utils/compare_utils.h"

namespace reef
{
    template <typename KeyClass>
    SketchHeap<KeyClass>::SketchHeap(const size_t capacity)
        : capacity_(capacity)
    {
        min_heap_.clear();
        lookup_table_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    SketchHeap<KeyClass>::~SketchHeap() {}

    template <typename KeyClass>
    void SketchHeap<KeyClass>::updateOrInsert(const KeyClass& key, const size_t freq)
    {
        // Check if key exists in the lookup table
        typename LookupTable::Iterator table_iter = lookup_table_.find(key);
        if (table_iter != lookup_table_.end()) // Key exists
        {
            update(table_iter, freq); // Update frequency
        }
        else // Key not exist
        {
            insert(key, freq); // Insert new key and frequency
        }

        return;
    }

    template <typename KeyClass>
    void SketchHeap<KeyClass>::getTopK(const size_t k, std::vector<KeyClass>& topk_objects_ref) const
    {
        DEBUG_ASSERT(k > 0, "k should be greater than 0");

        topk_objects_ref.clear();
        topk_objects_ref.reserve(k);

        // Sort objects tracked by the heap (ascending order by freqs; consider keys if with equal freqs)
        std::vector<std::pair<KeyClass, size_t>> key_freq_vec;
        key_freq_vec.reserve(min_heap_.size());
        for (typename MinHeap::const_iterator heap_iter = min_heap_.cbegin(); heap_iter != min_heap_.cend(); ++heap_iter)
        {
            key_freq_vec.push_back(std::make_pair(heap_iter->second, heap_iter->first));
        }
        std::sort(key_freq_vec.begin(), key_freq_vec.end(), KeyIntGreater<KeyClass, size_t>());

        // Enumerate the min heap from largest to smallest frequencies
        for (size_t i = 0; i < key_freq_vec.size() && topk_objects_ref.size() < k; ++i)
        {
            topk_objects_ref.push_back(key_freq_vec[i].first);
        }

        return;
    }

    template <typename KeyClass>
    size_t SketchHeap<KeyClass>::getFreq(const KeyClass& key) const
    {
        // Find the key in the lookup table
        typename LookupTable::ConstIterator table_iter = lookup_table_.find(key);
        if (table_iter != lookup_table_.cend()) // Key exists
        {
            typename MinHeap::iterator heap_iter = table_iter->second;
            return heap_iter->first; // Return frequency
        }
        else // Key not exist
        {
            return 0; // Return 0 frequency
        }
    }

    template <typename KeyClass>
    size_t SketchHeap<KeyClass>::getSize() const
    {
        return size_;
    }

    // For heavy keeper

    template <typename KeyClass>
    void SketchHeap<KeyClass>::clear()
    {
        min_heap_.clear();
        lookup_table_.clear();

        size_ = 0;

        return;
    }

    template <typename KeyClass>
    typename SketchHeap<KeyClass>::LookupTable::Iterator SketchHeap<KeyClass>::find(const KeyClass& key)
    {
        return lookup_table_.find(key);
    }

    template <typename KeyClass>
    typename SketchHeap<KeyClass>::LookupTable::Iterator SketchHeap<KeyClass>::end()
    {
        return lookup_table_.end();
    }

    template <typename KeyClass>
    size_t SketchHeap<KeyClass>::getMin() const
    {
        if (min_heap_.empty())
        {
            return 0; // Return 0 if the min heap is empty
        }
        else
        {
            return min_heap_.rbegin()->first; // Return the smallest frequency in the min heap
        }
    }

    template <typename KeyClass>
    size_t SketchHeap<KeyClass>::getObjcnt() const
    {
        return lookup_table_.size(); // Return the number of objects in the lookup table
    }

    template <typename KeyClass>
    void SketchHeap<KeyClass>::update(typename LookupTable::Iterator table_iter, const size_t freq)
    {
        // Update frequency in the min heap (NOTE: NOT change size_)
        const KeyClass& key = table_iter->first;
        typename MinHeap::iterator heap_iter = table_iter->second;
        if (heap_iter->first != freq)
        {
            // Remove the old entry from min heap
            min_heap_.erase(heap_iter);

            // Insert the new entry into min heap
            typename MinHeap::iterator new_heap_iter = min_heap_.insert(std::make_pair(freq, key));

            // Update the lookup table
            table_iter->second = new_heap_iter;
        }

        return;
    }

    template <typename KeyClass>
    size_t SketchHeap<KeyClass>::getFreq(typename LookupTable::Iterator table_iter)
    {
        // Get frequency from the min heap
        typename MinHeap::iterator heap_iter = table_iter->second;
        return heap_iter->first; // Return frequency
    }

    template <typename KeyClass>
    void SketchHeap<KeyClass>::insert(const KeyClass& key, const size_t freq)
    {
        const size_t increased_size = (sizeof(size_t) + key.getSize()) + (key.getSize() + sizeof(typename MinHeap::iterator));

        if (size_ + increased_size <= capacity_) // With sufficient space
        {
            insertNewObj_(key, freq);
        }
        else // No sufficient space
        {
            // Find victims
            std::vector<KeyClass> victims;
            size_t max_victim_freq = 0;
            findVictims_(increased_size, victims, max_victim_freq);

            // Evict victims only if freq is large enough
            if (freq > max_victim_freq)
            {
                evictVictims_(victims);

                std::ostringstream oss;
                oss << "size_ + increased_size " << size_ + increased_size + " should be less than or equal to capacity_ " << capacity_ << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= capacity_, oss.str());

                insertNewObj_(key, freq);
            }
        }

        return;
    }

    template <typename KeyClass>
    void SketchHeap<KeyClass>::insertNewObj_(const KeyClass& key, const size_t freq)
    {
        // Insert the new key and frequency into the min heap
        typename MinHeap::iterator new_heap_iter = min_heap_.insert(std::make_pair(freq, key));
        size_ += (sizeof(size_t) + key.getSize());

        // Insert the new key and its iterator into the lookup table
        lookup_table_.insert(std::make_pair(key, new_heap_iter));
        size_ += (key.getSize() + sizeof(typename MinHeap::iterator));

        return;
    }

    template <typename KeyClass>
    void SketchHeap<KeyClass>::findVictims_(const size_t increased_size, std::vector<KeyClass>& victims_ref, size_t& max_victim_freq)
    {
        DEBUG_ASSERT(min_heap_.size() > 0, "Min heap is empty");

        victims_ref.clear();
        max_victim_freq = 0;

        DEBUG_ASSERT(size_ + increased_size > capacity_, "size_ + increased_size should be greater than capacity_");
        const size_t required_saved_size = size_ + increased_size - capacity_;
        
        // Enumerate the min heap from smallest to largest frequencies to find victims
        size_t current_saved_size = 0;
        for (typename MinHeap::const_reverse_iterator heap_iter = min_heap_.crbegin(); heap_iter != min_heap_.crend(); ++heap_iter)
        {
            const size_t victim_freq = heap_iter->first;
            const KeyClass& victim_key = heap_iter->second;

            // Add the victim to the victims vector
            victims_ref.push_back(victim_key);
            current_saved_size += ((sizeof(size_t) + victim_key.getSize()) + (victim_key.getSize() + sizeof(typename MinHeap::iterator)));

            // Update max_victim_freq
            if (victim_freq > max_victim_freq)
            {
                max_victim_freq = victim_freq;
            }

            // Check if we have saved enough space
            if (current_saved_size >= required_saved_size)
            {
                break;
            }
        }

        DEBUG_ASSERT(victims_ref.size() > 0, "Victims vector should not be empty");

        return;
    }

    template <typename KeyClass>
    void SketchHeap<KeyClass>::evictVictims_(const std::vector<KeyClass>& victims)
    {
        // Remove victims
        for (size_t i = 0; i < victims.size(); i++)
        {
            const KeyClass& victim_key = victims[i];

            // Find the victim in the lookup table
            typename LookupTable::Iterator table_iter = lookup_table_.find(victim_key);
            DEBUG_ASSERT(table_iter != lookup_table_.end(), "Victim key should exist in the lookup table");
            typename MinHeap::iterator heap_iter = table_iter->second;
            DEBUG_ASSERT(heap_iter != min_heap_.end(), "Victim key should exist in the min heap");

            // Remove the victim from the min heap
            const size_t heap_decreased_size = sizeof(size_t) + victim_key.getSize();
            DEBUG_ASSERT(size_ >= heap_decreased_size, "size_ should be greater than or equal to heap_decreased_size");
            min_heap_.erase(heap_iter);
            size_ -= heap_decreased_size;

            // Remove the victim from the lookup table
            const size_t table_decreased_size = victim_key.getSize() + sizeof(typename MinHeap::iterator);
            DEBUG_ASSERT(size_ >= table_decreased_size, "size_ should be greater than or equal to table_decreased_size");
            lookup_table_.erase(table_iter);
            size_ -= table_decreased_size;
        }

        return;
    }
} // namespace reef

#endif
