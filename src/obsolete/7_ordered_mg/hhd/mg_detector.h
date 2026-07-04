/*
 * Created on: 2025-07-03.
 *
 * This file defines the HH detector based on SOCP'82 Misra-Gries (MG), which uses TODS'10 Reduce-By-Min-Counter (RBMC) extension for weighted HH detection.
 * 
 * NOTE: ideally, MG with RBMC evicts at least (and almost) one object each time of counter decrement; in practice, a bulk of items will have the same freq as c_min and hence multiple objects will be evicted at once, which amortizes the eviction cost.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef MG_DETECTOR_H
#define MG_DETECTOR_H

#include <functional> // greater
#include <iterator> // next
#include <map> // multimap

#include "hhd/base_detector.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class MgDetector : public BaseDetector<KeyClass>
    {
    public:
        MgDetector();
        ~MgDetector();

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        // NOTE: (i) for update, vanilla MG (unweighted version) does not need an ordered structure, but the weighted version (proposed by Berinde in TODS'10) needs it to find c_min for eviction; (ii) for top-k queries, both vanilla and weighted MG need an ordered structure to find top-k objects
        typedef std::multimap<size_t, KeyClass, std::greater<size_t>> SortedMap; // Use a multimap <global (weighted) frequency, key> as a min heap (descending order based on linked tree)
        typedef reef::UnorderedMap<KeyClass, typename SortedMap::iterator, KeyHash> LookupTable; // Lookup table for keys on heap

        SortedMap sorted_map_;
        LookupTable lookup_table_;

        size_t size_;

        void insertNewObj_(const KeyClass& key, const size_t weight);
        void decrementCounters_(const size_t decrement_value);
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
    MgDetector<KeyClass>::MgDetector()
    {
        sorted_map_.clear();
        lookup_table_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    MgDetector<KeyClass>::~MgDetector() {}

    template <typename KeyClass>
    void MgDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Get key variant and weight from item_ptr
        SingleKeyVariant key_variant;
        item_ptr->getKey(key_variant);
        size_t weight = item_ptr->getWeight();

        // Get specific key from key_variant
        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        typename LookupTable::Iterator table_iter = lookup_table_.find(*keyptr);
        if (table_iter == lookup_table_.end()) // Key has not been tracked
        {
            const size_t increased_size = (sizeof(size_t) + keyptr->getSize()) + (keyptr->getSize() + sizeof(typename SortedMap::iterator));

            if (size_ + increased_size <= CLI::getCapacityBytes()) // With sufficient space
            {
                insertNewObj_(*keyptr, weight);
            }
            else // No sufficient space
            {
                // Get the minimum frequency (c_min) from the sorted map
                DEBUG_ASSERT(sorted_map_.size() > 0, "Sorted map is empty, cannot get c_min");
                const size_t c_min = sorted_map_.rbegin()->first;

                // Compare c_min with weight
                bool need_admit = false;
                size_t decrement_value = 0;
                if (weight <= c_min)
                {
                    need_admit = false;
                    decrement_value = weight;
                }
                else
                {
                    need_admit = true;
                    decrement_value = c_min;
                }

                // Decrement counters to evict victims if any
                decrementCounters_(decrement_value);

                // Admit the key if necessary
                if (need_admit && (size_ + increased_size <= CLI::getCapacityBytes())) // Consider variable-sized objects
                {
                    // NOTE: weight must > c_min
                    const size_t remaining_weight = weight - c_min;
                    insertNewObj_(*keyptr, remaining_weight);
                }
            }
        }
        else // Key has been tracked
        {
            // Update freq in sorted map (NOTE: NOT change size_)
            typename SortedMap::iterator original_map_iter = table_iter->second;
            const size_t original_freq = original_map_iter->first;
            sorted_map_.erase(original_map_iter); // Erase the old entry
            typename SortedMap::iterator new_map_iter = sorted_map_.insert(std::make_pair(original_freq + weight, *keyptr)); // Insert the new entry

            // Update lookup table (NOTE: NOT change size_)
            table_iter->second = new_map_iter;
        }
        
        return;
    }

    template <typename KeyClass>
    void MgDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: MG does not explicitly consider lookup timestamp for top-k queries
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
        for (typename SortedMap::const_iterator map_const_iter = sorted_map_.cbegin(); map_const_iter != sorted_map_.cend() && count < k; map_const_iter++, count++) // From largest to smallest to enumerate up to k objects
        {
            if (is_perf_test || (map_const_iter->first > BASE_FREQUENCY))
            {
                const KeyClass& key = map_const_iter->second;
                topk_objects_ref.push_back(key);
                key_set_ref.insert(key);
            }
        }
        
        return;
    }
    
    template <typename KeyClass>
    size_t MgDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        // NOTE: MG does not explicitly consider lookup timestamp for point queries
        UNUSED(lookup_time);

        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
    
        typename LookupTable::ConstIterator table_const_iter = lookup_table_.find(*keyptr);
        if (table_const_iter == lookup_table_.cend()) // Key has not been tracked
        {
            return 0;
        }
        else // Key has been tracked
        {
            // Get the sorted map iterator for the key
            typename SortedMap::const_iterator map_const_iter = table_const_iter->second;
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find key " << keyptr->getKeystr() << " in sorted map";
            DEBUG_ASSERT(map_const_iter != sorted_map_.cend(), oss.str());
#endif

            return map_const_iter->first; // Return the frequency of the key
        }
    }

    template <typename KeyClass>
    size_t MgDetector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void MgDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("MgDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void MgDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("MgDetector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void MgDetector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight)
    {
        // Insert new object into sorted map
        typename SortedMap::iterator sorted_map_iter = sorted_map_.insert(std::make_pair(weight, key));
        size_ += (sizeof(size_t) + key.getSize());
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Failed to insert key " << key.getKeystr(<< " into sorted map";
        DEBUG_ASSERT(sorted_map_iter != sorted_map_.end(), oss.str());
#endif

        // Insert new object into lookup table
        lookup_table_.insert(std::make_pair(key, sorted_map_iter));
        size_ += (key.getSize() + sizeof(typename SortedMap::iterator));

        return;
    }

    template <typename KeyClass>
    void MgDetector<KeyClass>::decrementCounters_(const size_t decrement_value)
    {
        // Enumerate all keys in the sorted map to decrement the value
        for (typename SortedMap::iterator map_iter = sorted_map_.begin(); map_iter != sorted_map_.end();)
        {
            // Get next iterator before erasing map_iter
            typename SortedMap::iterator next_map_iter = std::next(map_iter);

            // Get key and original freq
            const KeyClass& key = map_iter->second;
            const size_t original_freq = map_iter->first;

            // Get the lookup table iterator for the key
            typename LookupTable::Iterator table_iter = lookup_table_.find(key);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find key " << key.getKeystr() << " in lookup table";
            DEBUG_ASSERT(table_iter != lookup_table_.end(), oss.str());
#endif

            // Decrement the freq counter
            if (original_freq > decrement_value) // Update freq
            {
                const size_t new_freq = original_freq - decrement_value;

                // Update sorted map (NOTE: NOT change size_)
                sorted_map_.erase(map_iter);
                typename SortedMap::iterator new_map_iter = sorted_map_.insert(std::make_pair(new_freq, key));

                // Update lookup table (NOTE: NOT change size_)
                table_iter->second = new_map_iter;
            }
            else // Evict the key
            {
                // Evict from sorted map
                const size_t map_decreased_size = sizeof(size_t) + key.getSize();
#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "size_ " << size_ << " is less than the map decreased size " << map_decreased_size << " for key " << key.getKeystr();
                DEBUG_ASSERT(size_ >= map_decreased_size, oss.str());
#endif
                size_ -= map_decreased_size;
                sorted_map_.erase(map_iter);

                // Evict from lookup table
                const size_t table_decreased_size = key.getSize() + sizeof(typename SortedMap::iterator);
#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "size_ " << size_ << " is less than the table decreased size " << table_decreased_size << " for key " << key.getKeystr();
                DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
                size_ -= table_decreased_size;
                lookup_table_.erase(table_iter);
            }

            // Switch to next key
            map_iter = next_map_iter;
        }

        return;
    }
} // namespace reef

#endif // MG_DETECTOR_H
