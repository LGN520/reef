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
 */

#ifndef SPACESAVING_H
#define SPACESAVING_H

#include <cstddef> // size_t
#include <functional> // less
#include <map> // multimap
#include <unordered_map> // unordered_map
#include <vector> // vector

#include "key/base_key.h"

// Declaration
namespace sps
{
    template <typename KeyClass>
    class SpaceSaving
    {
    private:
        typedef std::multimap<size_t, KeyClass, std::less<size_t>> vn; // Use a multimap <global (weighted) frequency, key> as a min heap (ascending order based on linked tree)
        typedef std::unordered_map<KeyClass, typename vn::iterator, reef::KeyHash> umsn;

        const size_t capacity_;                                                      // capacity of heap (in units of bytes)

        vn minHeap;                                                 // data structure for the summary
        umsn dict;                                                  // keys on heap
        size_t size_; // size of SpaceSaving (in units of objects)

    public:
        SpaceSaving(size_t capacity);                                  // constructor
        ~SpaceSaving();                                             // destructor

        void spaceSaving(const KeyClass& key, const size_t weight);                                // main algorithm (update for each input item)
        void increaseKey(const KeyClass& key, const size_t weight);                                    // increment counter

        void getTopK(size_t k, std::vector<KeyClass>& topk_objects) const; // get top-k objects
        size_t getFreq(const KeyClass& key) const; // get (weighted) frequency of a key
    
        size_t getSize() const;
    };
} // namespace sps

#include <sstream> // ostringstream
#include <string> // to_string
#include <utility> // pair and make_pair

#include "global/defines.h"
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
        if (dict.find(key) != dict.end())
        {
            increaseKey(key, weight);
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

#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "Failed to insert key " << key.getKeystr() << " into minHeap";
                DEBUG_ASSERT(new_iter != minHeap.end(), oss.str());
#endif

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

#ifdef ENABLE_DEBUG
                    std::ostringstream oss;
                    oss << "Cannot find key " << min_key.getKeystr() << " in dict";
                    DEBUG_ASSERT(dict.find(min_key) != dict.end(), oss.str());
#endif

                    // Erase minimum object
                    dict.erase(min_key);
                    minHeap.erase(min_iter);
                    
                    // Update size_ for minimum object
                    size_t decreased_size = min_key.getSize() + sizeof(typename vn::iterator); // dict
                    decreased_size += sizeof(size_t) + min_key.getSize(); // min heap
#ifdef ENABLE_DEBUG
                    oss.clear();
                    oss.str("");
                    oss << "size_ " << size_ << " < decreased_size " << decreased_size;
                    DEBUG_ASSERT(size_ >= decreased_size, oss.str());
#endif
                    size_ -= decreased_size;

                    total_evict_freq += min_freq;
                }

#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "size_ " << size_ << " + increased_size " << increased_size << " should not be smaller than capacity_ " << capacity_ << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= capacity_, oss.str());
#endif
                
                // Insert new object
                typename vn::iterator new_iter = minHeap.insert(std::make_pair(total_evict_freq + weight, key));
                dict.insert(std::make_pair(key, new_iter));

#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "Failed to insert key " << key.getKeystr() << " into minHeap";
                DEBUG_ASSERT(new_iter != minHeap.end(), oss.str());
#endif

                // Update size_ for new object
                size_ += increased_size;
            }
        }

        return;
    }

    template <typename KeyClass>
    void SpaceSaving<KeyClass>::increaseKey(const KeyClass& key, const size_t weight)
    {
        // NOTE: NOT change size_ here

        // Update (weighted) frequency
        size_t curfreq = dict[key]->first;
        curfreq += weight;

        // Remove original object from heap
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Invalid minHeap iterator for key " << key.getKeystr() << " in dict";
        DEBUG_ASSERT(dict[key] != minHeap.end(), oss.str());
#endif
        minHeap.erase(dict[key]);

        // Insert new object into heap
        typename vn::iterator new_iter = minHeap.insert(std::make_pair(curfreq, key));
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Failed to update frequency of key " << key.getKeystr() << " in minHeap";
        DEBUG_ASSERT(new_iter != minHeap.end(), oss.str());
#endif

        // Update iterator in dictionary
        dict[key] = new_iter;

        return;
    }

    template <typename KeyClass>
    void SpaceSaving<KeyClass>::getTopK(size_t k, std::vector<KeyClass>& topk_objects) const
    {
        topk_objects.clear();
        size_t count = 0;

        // Iterate through the min heap reversely
        for (typename vn::const_reverse_iterator const_reverse_iter = minHeap.crbegin(); const_reverse_iter != minHeap.crend() && count < k; const_reverse_iter++)
        {
            topk_objects.push_back(const_reverse_iter->second);
            count += 1;
        }

        return;
    }

    template <typename KeyClass>
    size_t SpaceSaving<KeyClass>::getFreq(const KeyClass& key) const
    {
        // Check if the key exists in the dictionary
        typename umsn::const_iterator const_iter = dict.find(key);
        if (const_iter != dict.end())
        {
            return const_iter->second->first;
        }
        else
        {
            return 0; // KeyClass not found, return 0 frequency
        }
    }

    template <typename KeyClass>
    size_t SpaceSaving<KeyClass>::getSize() const
    {
        return size_;
    }
} // namespace sps

#endif // SPACESAVING_H
