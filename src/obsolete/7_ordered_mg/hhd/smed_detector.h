/*
 * Created on: 2025-07-04.
 *
 * This file defines the HH detector based on IMC'17 SMED, which uses Reduce-By-Sample-Median (RBMC) extension of MG.
 * 
 * NOTE: as SMED selects the (sample) median as the quantile rather than c_min to evict victims, it could evict more objects than MG with RBMC, which amortizes the eviction cost in a larger scale (unless the sample median is equal to c_min).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SMED_DETECTOR_H
#define SMED_DETECTOR_H

#include <functional> // greater
#include <iterator> // next
#include <map> // multimap
#include <random> // mt19937_64, shuffle (unused: random_device, uniform_int_distribution)

#include "hhd/base_detector.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class SmedDetector : public BaseDetector<KeyClass>
    {
    public:
        SmedDetector();
        ~SmedDetector();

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

        std::mt19937_64 random_gen_; // Used round index as the random seed

        void insertNewObj_(const KeyClass& key, const size_t weight);
        size_t getQuantileFreq_();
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
    SmedDetector<KeyClass>::SmedDetector() : random_gen_(CLI::getRoundIdx())
    {
        sorted_map_.clear();
        lookup_table_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    SmedDetector<KeyClass>::~SmedDetector() {}

    template <typename KeyClass>
    void SmedDetector<KeyClass>::update(const ItemVariant& item_variant)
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
                // Get sample median freq as the quantile for eviction
                const size_t smed_freq = getQuantileFreq_();

                // Decrement counters to evict victims if any
                decrementCounters_(smed_freq);

                // Admit the key if necessary
                if ((weight >= smed_freq) && (size_ + increased_size <= CLI::getCapacityBytes())) // Consider variable-sized objects
                {
                    const size_t remaining_weight = weight - smed_freq; // Must >= 0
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
    void SmedDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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
    size_t SmedDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
    size_t SmedDetector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void SmedDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("SmedDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void SmedDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("SmedDetector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void SmedDetector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight)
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
    void SmedDetector<KeyClass>::decrementCounters_(const size_t decrement_value)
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

    template <typename KeyClass>
    size_t SmedDetector<KeyClass>::getQuantileFreq_()
    {
        const size_t object_count = sorted_map_.size();
        const size_t sample_count = SMED_SAMPLE_COUNT;

        DEBUG_ASSERT(object_count > 0, "Sorted map is empty, cannot get quantile frequency");

        // Calculate median index
        size_t median_index = 0;
        if (object_count <= sample_count) // No need sampling -> go back to Reduce-By-Median-Counter (MED)
        {
            median_index = object_count / 2;
        }
        else // Need sampling
        {
            // Sample sample_count unique indexes from [0, object count)
            // Method 1 (obsolete): reservoir sampling (get a sample index at once by uniform_int_distribution; repeat until collect sample_count unique indexes) -> time-consuming due to sample collisions of duplicate sample indexes
            // Method 2 (used): shuffle all indexes and take the first sample_count indexes

            // Shuffle all indexes using the random generator
            std::vector<size_t> all_indexes(object_count);
            for (size_t i = 0; i < object_count; ++i)
            {
                all_indexes[i] = i;
            }
            std::shuffle(all_indexes.begin(), all_indexes.end(), random_gen_);

            // Calculate median_index from the sampled indexes (i.e, the first sample_count indexes in all_indexes)
            median_index = all_indexes[sample_count / 2];
        }
        DEBUG_ASSERT(median_index < object_count, "Median index is out of range");

        // Enumerate sorted map from largest to smallest to find the median frequency
        size_t median_freq = 0;
        size_t count = 0;
        for (typename SortedMap::const_iterator map_const_iter = sorted_map_.cbegin(); map_const_iter != sorted_map_.cend(); map_const_iter++)
        {
            if (count == median_index) // Found the median frequency
            {
                median_freq = map_const_iter->first;
                break;
            }
            count++;
        }

        return median_freq;
    }
} // namespace reef

#endif // SMED_DETECTOR_H
