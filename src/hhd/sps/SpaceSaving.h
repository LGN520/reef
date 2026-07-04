/*
 * Refer to https://github.com/ZechenM/Space-Saving/tree/main.
 *
 * Make the following changes:
 * (1) Remove unused struct of "Node", unused macro of "newline", and unused function of "print".
 * (2) Encapsulate into a namespace of sps.
 * (3) Use a template class KeyClass instead of std::string for generality.
 * (4) Use std::multimap instead of a custom min heap (original code uses a vector to implement a min heap yet not support insert/delete, which requires to prefill min heap with dummy objects and hence memory insufficient).
 * -> Remove unnecessary heap-related functions, including swap, parent, left, and right.
 * (5) Use # of bytes instead of # of objects as capacity.
 * (6) Support weighted frequency.
 * (7) Support topk and estimate lookups.
 * (8) Use the same unordered map as in Reef detectors for fair comparison (NOT change eval conclusions).
 * (9) Use iterator to avoid unnecessary operator[] operations.
 */

#ifndef SPACESAVING_H
#define SPACESAVING_H

#include <cstddef> // size_t
#include <functional> // less
#include <map> // multimap
#include <vector> // vector

#include "key/base_key.h"
#include "utils/unordered_map.h"

// Declaration
namespace sps
{
    template <typename KeyClass>
    class SpaceSaving
    {
    private:
        typedef std::multimap<size_t, KeyClass, std::less<size_t>> vn; // Use a multimap <global (weighted) frequency, key> as a min heap (ascending order based on linked tree)
        typedef reef::UnorderedMap<KeyClass, typename vn::iterator, reef::KeyHash> umsn;

        const size_t capacity_;                                                      // capacity of heap (in units of bytes)

        vn minHeap;                                                 // data structure for the summary
        umsn dict;                                                  // keys on heap
        size_t size_; // size of SpaceSaving (in units of objects)

    public:
        SpaceSaving(size_t capacity);                                  // constructor (capacity in bytes)
        SpaceSaving(size_t keycnt, size_t perkey_bytes);           // constructor (number of keys, bytes per key)
        ~SpaceSaving();                                             // destructor

        void spaceSaving(const KeyClass& key, const size_t weight);                                // main algorithm (update for each input item)
        void increaseKey(typename umsn::Iterator& dict_iter_ref, const size_t weight);                                    // increment counter

        void getTopK(size_t k, std::vector<KeyClass>& topk_objects) const; // get top-k objects
        void getAllKeys(std::vector<KeyClass>& all_keys) const; // get all keys stored in SpaceSaving
        size_t getFreq(const KeyClass& key) const; // get (weighted) frequency of a key
        void clear(); // clear all data
    
        size_t getSize() const;
    };
} // namespace sps

#include <algorithm> // sort
#include <sstream> // ostringstream
#include <string> // to_string
#include <utility> // pair and make_pair

#include "global/defines.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

// Implementation
namespace sps
{
    // constructor
    template <typename KeyClass>
    SpaceSaving<KeyClass>::SpaceSaving(size_t capacity) : capacity_(capacity)
    {
        minHeap.clear();
        dict.clear();
        size_ = 0;
    }

    // constructor (number of keys, bytes per key)
    template <typename KeyClass>
    SpaceSaving<KeyClass>::SpaceSaving(size_t keycnt, size_t perkey_bytes) : capacity_(keycnt * perkey_bytes)
    {
        minHeap.clear();
        dict.clear();
        size_ = 0;
    }

    // destructor
    template <typename KeyClass>
    SpaceSaving<KeyClass>::~SpaceSaving()
    {
        minHeap.clear();
        dict.clear();
    }

    // main algorithm
    template <typename KeyClass>
    void SpaceSaving<KeyClass>::spaceSaving(const KeyClass& key, const size_t weight)
    {
        // increment the (weighted) freuqnecy for the input item if it is on the heap
        typename umsn::Iterator dict_iter = dict.find(key);
        if (dict_iter != dict.end())
        {
            increaseKey(dict_iter, weight);
        }
        else
        {
            // Calculate increased size
            size_t increased_size = sizeof(size_t) + key.getSize(); // min heap
            increased_size += key.getSize() + sizeof(typename vn::iterator); // dict

            // Insert new object if not full
            if (size_ + increased_size <= capacity_)
            {
                // Insert new object
                typename vn::iterator new_iter = minHeap.insert(std::make_pair(weight, key));
                dict.insert(std::make_pair(key, new_iter));

                std::ostringstream oss;
                oss << "Failed to insert key " << key.getKeystr() << " into minHeap";
                DEBUG_ASSERT(new_iter != minHeap.end(), oss.str());

                // Update size_ for new object
                size_ += increased_size;
            }
            // o.w. replace the minimum with the new object
            else
            {
                size_t total_evict_freq = 0;
                while (size_ + increased_size > capacity_)
                {
                    typename vn::iterator min_iter = minHeap.begin();
                    size_t min_freq = min_iter->first;
                    KeyClass min_key = min_iter->second;

                    std::ostringstream oss;
                    oss << "Cannot find key " << min_key.getKeystr() << " in dict";
                    DEBUG_ASSERT(dict.find(min_key) != dict.end(), oss.str());

                    // Erase minimum object
                    dict.erase(min_key);
                    minHeap.erase(min_iter);
                    
                    // Update size_ for minimum object
                    size_t decreased_size = min_key.getSize() + sizeof(typename vn::iterator); // dict
                    decreased_size += sizeof(size_t) + min_key.getSize(); // min heap
                    oss.clear();
                    oss.str("");
                    oss << "size_ " << size_ << " < decreased_size " << decreased_size;
                    DEBUG_ASSERT(size_ >= decreased_size, oss.str());
                    size_ -= decreased_size;

                    total_evict_freq += min_freq;
                }

                std::ostringstream oss;
                oss << "size_ " << size_ << " + increased_size " << increased_size << " should not be smaller than capacity_ " << capacity_ << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= capacity_, oss.str());
                
                // Insert new object
                typename vn::iterator new_iter = minHeap.insert(std::make_pair(total_evict_freq + weight, key));
                dict.insert(std::make_pair(key, new_iter));

                oss.clear();
                oss.str("");
                oss << "Failed to insert key " << key.getKeystr() << " into minHeap";
                DEBUG_ASSERT(new_iter != minHeap.end(), oss.str());

                // Update size_ for new object
                size_ += increased_size;
            }
        }

        return;
    }

    template <typename KeyClass>
    void SpaceSaving<KeyClass>::increaseKey(typename umsn::Iterator& dict_iter_ref, const size_t weight)
    {
        // NOTE: NOT change size_ here
        
        const KeyClass& key = dict_iter_ref->first;
        typename vn::iterator minheap_iter = dict_iter_ref->second;

        // Update (weighted) frequency
        std::ostringstream oss;
        oss << "Invalid minHeap iterator for key " << key.getKeystr() << " in dict";
        DEBUG_ASSERT(minheap_iter != minHeap.end(), oss.str());
        size_t curfreq = minheap_iter->first;
        curfreq += weight;

        // Remove original object from heap
        minHeap.erase(minheap_iter);

        // Insert new object into heap
        typename vn::iterator new_minheap_iter = minHeap.insert(std::make_pair(curfreq, key));
        oss.clear();
        oss.str("");
        oss << "Failed to update frequency of key " << key.getKeystr() << " in minHeap";
        DEBUG_ASSERT(new_minheap_iter != minHeap.end(), oss.str());

        // Update iterator in dictionary
        dict_iter_ref->second = new_minheap_iter;

        return;
    }

    template <typename KeyClass>
    void SpaceSaving<KeyClass>::getTopK(size_t k, std::vector<KeyClass>& topk_objects) const
    {
        topk_objects.clear();
        size_t count = 0;

        // Sort tracked objects in descending order by freqs (consider keys if with equal freqs)
        std::vector<std::pair<KeyClass, size_t>> key_freq_vec;
        key_freq_vec.reserve(minHeap.size());
        for (typename vn::const_reverse_iterator const_reverse_iter = minHeap.crbegin(); const_reverse_iter != minHeap.crend(); const_reverse_iter++)
        {
            key_freq_vec.push_back(std::make_pair(const_reverse_iter->second, const_reverse_iter->first));
        }
        std::sort(key_freq_vec.begin(), key_freq_vec.end(), reef::KeyIntGreater<KeyClass, size_t>());

        // Iterate through the min heap reversely
        for (size_t i = 0; i < key_freq_vec.size() && count < k; i++)
        {
            topk_objects.push_back(key_freq_vec[i].first);
            count += 1;
        }

        return;
    }

    template <typename KeyClass>
    size_t SpaceSaving<KeyClass>::getFreq(const KeyClass& key) const
    {
        // Check if the key exists in the dictionary
        typename umsn::ConstIterator const_iter = dict.find(key);
        if (const_iter != dict.cend())
        {
            return const_iter->second->first;
        }
        else
        {
            // Return the minimum value (refer to IMC'17 SMED)
            if (!minHeap.empty())
            {
                return minHeap.begin()->first;
            }
            else
            {
                return 0; // If the min heap is empty, return 0
            }
        }
    }

    template <typename KeyClass>
    void SpaceSaving<KeyClass>::getAllKeys(std::vector<KeyClass>& all_keys) const
    {
        all_keys.clear();
        all_keys.reserve(minHeap.size());
        for (typename vn::const_iterator iter = minHeap.cbegin(); iter != minHeap.cend(); ++iter)
        {
            all_keys.push_back(iter->second);
        }
    }

    template <typename KeyClass>
    void SpaceSaving<KeyClass>::clear()
    {
        minHeap.clear();
        dict.clear();
        size_ = 0;
    }

    template <typename KeyClass>
    size_t SpaceSaving<KeyClass>::getSize() const
    {
        return size_;
    }
} // namespace sps

#endif // SPACESAVING_H
