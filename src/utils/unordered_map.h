/*
 * Created on: 2025-06-26.
 *
 * This file defines a custom hash table (resolving hash collision by linked lists), which supports hash reusing.
 *
 * NOTE: just a simple impl trick to simulate std::unordered_map with hash reusing, yet can be optimized by other techniques, e.g., linear detection and Cuckoo-based rehashing, for higher performance as in STL (but NOT change eval conclusions).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef UNORDERED_MAP_H
#define UNORDERED_MAP_H

namespace reef
{
    // Forward declaration of UnorderedMap
    template <typename KeyClass, typename ValueClass, typename HashClass>
    class UnorderedMap;
} // namespace reef

#include <cstddef> // size_t
#include <list> // list
#include <memory> // unique_ptr
#include <random> // mt19937_64, uniform_int_distribution
#include <utility> // pair
#include <vector> // vector

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef {
    template <typename KeyClass, typename ValueClass, typename HashClass>
    class UnorderedMap
    {
    public:
        typedef std::pair<KeyClass, ValueClass> KVPair; // Key-value pair type
        typedef std::list<KVPair> KVList; // List of key-value pairs for each bucket

        class Iterator
        {
            friend class UnorderedMap;
        public:
            Iterator(UnorderedMap<KeyClass, ValueClass, HashClass>* unordered_map_ptr, const size_t bucket_index, typename KVList::iterator list_iter);
            Iterator(const Iterator& other); // Copy constructor
            ~Iterator();

            static Iterator next(const Iterator& iter); // Get a next iterator

            Iterator& operator++(); // Pre-increment operator
            bool operator==(const Iterator& other) const; // Equality operator
            bool operator!=(const Iterator& other) const; // Inequality operator
            Iterator& operator=(const Iterator& other); // Assignment operator

            KVPair& operator*();
            KVPair* operator->();
        private:
            UnorderedMap<KeyClass, ValueClass, HashClass>* unordered_map_ptr_; // Pointer to the current unordered map
            size_t bucket_index_; // Index of the current bucket
            typename KVList::iterator list_iter_; // Iterator for the current bucket's list
        };

        class ConstIterator
        {
            friend class UnorderedMap;
        public:
            ConstIterator(const UnorderedMap<KeyClass, ValueClass, HashClass>* unordered_map_ptr, const size_t bucket_index, typename KVList::const_iterator list_const_iter);
            ConstIterator(const ConstIterator& other); // Copy constructor
            ~ConstIterator();

            static ConstIterator next(const ConstIterator& const_iter); // Get a next iterator

            ConstIterator& operator++(); // Pre-increment operator
            bool operator==(const ConstIterator& other) const; // Equality operator
            bool operator!=(const ConstIterator& other) const; // Inequality operator
            ConstIterator& operator=(const ConstIterator& other); // Assignment operator

            const KVPair& operator*() const;
            const KVPair* operator->() const;
        private:
            const UnorderedMap<KeyClass, ValueClass, HashClass>* unordered_map_ptr_; // Pointer to the current unordered map
            size_t bucket_index_; // Index of the current bucket
            typename KVList::const_iterator list_const_iter_; // Iterator for the current bucket's list
        };

        UnorderedMap(const size_t bucket_count = UNORDERED_MAP_BUCKET_COUNT);
        ~UnorderedMap();

        void clear();
        std::pair<bool, Iterator> insert(const KVPair& kv_pair, const bool hash_reuse = false, const size_t hash_value = 0, const bool check_existence = true);
        void erase(const Iterator& iter);
        void erase(const KeyClass& key);

        size_t size() const;

        Iterator begin();
        Iterator find(const KeyClass& key, const bool hash_reuse = false, const size_t hash_value = 0);
        Iterator end();

        ConstIterator cbegin() const;
        ConstIterator find(const KeyClass& key, const bool hash_reuse = false, const size_t hash_value = 0) const;
        ConstIterator cend() const;

        ValueClass& operator[](const KeyClass& key);

        // Sample with replacement
        void sampleIndexes(const size_t sample_count, std::vector<size_t>& sample_indexes_ref) const;
        void sampleValues(const size_t sample_count, std::vector<ValueClass>& sampled_values_ref) const;
    private:
        std::vector<std::unique_ptr<KVList>> buckets_; // Buckets for the hash table
        size_t count_;

        mutable std::mt19937_64 random_gen_; // Used round index as the random seed

        void next_(Iterator& iter_ref);
        void next_(ConstIterator& const_iter_ref) const;
    };
} // namespace reef

#include <algorithm> // sort

namespace reef
{
    // Iterator

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::Iterator(UnorderedMap<KeyClass, ValueClass, HashClass>* unordered_map_ptr, const size_t bucket_index, typename KVList::iterator list_iter)
        : unordered_map_ptr_(unordered_map_ptr), bucket_index_(bucket_index), list_iter_(list_iter)
    {
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::Iterator(const Iterator& other)
        : unordered_map_ptr_(other.unordered_map_ptr_), bucket_index_(other.bucket_index_), list_iter_(other.list_iter_)
    {
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::~Iterator()
    {
        // Destructor does not need to do anything special (unordered_map will be released by itself)
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::next(const Iterator& iter)
    {
        Iterator next_iter = iter;
        ++next_iter;
        return next_iter;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator& UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::operator++()
    {
        unordered_map_ptr_->next_(*this); // Move to the next element in the unordered map
        return *this;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    bool UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::operator==(const Iterator& other) const
    {
        return (unordered_map_ptr_ == other.unordered_map_ptr_) && (bucket_index_ == other.bucket_index_) && (list_iter_ == other.list_iter_);
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    bool UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::operator!=(const Iterator& other) const
    {
        return !(*this == other);
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator& UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::operator=(const Iterator& other)
    {
        if (this != &other) // Avoid self-assignment
        {
            unordered_map_ptr_ = other.unordered_map_ptr_;
            bucket_index_ = other.bucket_index_;
            list_iter_ = other.list_iter_;
        }
        return *this;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::KVPair& UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::operator*()
    {
        return *list_iter_;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::KVPair* UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator::operator->()
    {
        return &(*list_iter_);
    }

    // ConstIterator

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::ConstIterator(const UnorderedMap<KeyClass, ValueClass, HashClass>* unordered_map_ptr, const size_t bucket_index, typename KVList::const_iterator list_const_iter)
        : unordered_map_ptr_(unordered_map_ptr), bucket_index_(bucket_index), list_const_iter_(list_const_iter)
    {
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::ConstIterator(const ConstIterator& other)
        : unordered_map_ptr_(other.unordered_map_ptr_), bucket_index_(other.bucket_index_), list_const_iter_(other.list_const_iter_)
    {
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::~ConstIterator()
    {
        // Destructor does not need to do anything special (unordered_map will be released by itself)
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::next(const ConstIterator& const_iter)
    {
        ConstIterator next_const_iter = const_iter;
        ++next_const_iter;
        return next_const_iter;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator& UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::operator++()
    {
        unordered_map_ptr_->next_(*this); // Move to the next element in the unordered map
        return *this;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    bool UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::operator==(const ConstIterator& other) const
    {
        return (unordered_map_ptr_ == other.unordered_map_ptr_) && (bucket_index_ == other.bucket_index_) && (list_const_iter_ == other.list_const_iter_);
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    bool UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::operator!=(const ConstIterator& other) const
    {
        return !(*this == other);
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator& UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::operator=(const ConstIterator& other)
    {
        if (this != &other) // Avoid self-assignment
        {
            unordered_map_ptr_ = other.unordered_map_ptr_;
            bucket_index_ = other.bucket_index_;
            list_const_iter_ = other.list_const_iter_;
        }
        return *this;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    const typename UnorderedMap<KeyClass, ValueClass, HashClass>::KVPair& UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::operator*() const
    {
        return *list_const_iter_;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    const typename UnorderedMap<KeyClass, ValueClass, HashClass>::KVPair* UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator::operator->() const
    {
        return &(*list_const_iter_);
    }

    // UnorderedMap

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::UnorderedMap(const size_t bucket_count) : random_gen_(CLI::getRoundIdx())
    {
        buckets_.resize(bucket_count);
        for (size_t i = 0; i < bucket_count; ++i)
        {
            buckets_[i] = std::make_unique<KVList>();
        }

        count_ = 0;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    UnorderedMap<KeyClass, ValueClass, HashClass>::~UnorderedMap()
    {
        // Destructor will automatically clean up the unique_ptrs and their contents
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::clear()
    {
        for (size_t i = 0; i < buckets_.size(); ++i)
        {
            buckets_[i]->clear(); // Clear each bucket's list
        }

        count_ = 0;

        return;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    std::pair<bool, typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator> UnorderedMap<KeyClass, ValueClass, HashClass>::insert(const KVPair& kv_pair, const bool hash_reuse, const size_t hash_value, const bool check_existence)
    {
        const size_t current_hash_value = hash_reuse ? hash_value : HashClass()(kv_pair.first);
        const size_t current_bucket_index = current_hash_value % buckets_.size();
        std::unique_ptr<KVList>& current_kvlist_ptr = buckets_[current_bucket_index];

        if (check_existence) // Need to check existence
        {
            for (typename KVList::iterator list_iter = current_kvlist_ptr->begin(); list_iter != current_kvlist_ptr->end(); ++list_iter)
            {
                if (list_iter->first == kv_pair.first) // Key already exists -> cannot insert
                {
                    return std::make_pair(false, end());
                }
            }
        }

        // No need to check existence (i.e., key must not exist) or key does not exist

        // Insert into the head of the current list for data locality
        current_kvlist_ptr->push_front(kv_pair);
        count_ += 1;

        return std::make_pair(true, Iterator(this, current_bucket_index, current_kvlist_ptr->begin()));
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::erase(const Iterator& iter)
    {
        DEBUG_ASSERT(iter.unordered_map_ptr_ == this, "Iterator does not belong to this unordered map");

        size_t current_bucket_index = iter.bucket_index_;
        std::unique_ptr<KVList>& current_kvlist_ptr = buckets_[current_bucket_index];

        typename KVList::iterator list_iter = iter.list_iter_;
        DEBUG_ASSERT(list_iter != current_kvlist_ptr->end(), "Iterator points to the end of the list");

        current_kvlist_ptr->erase(list_iter); // Erase the current key-value pair
        count_ -= 1;

        return;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::erase(const KeyClass& key)
    {
        // Find the key first
        Iterator iter = find(key);
        if (iter != end()) // Key found
        {
            erase(iter); // Erase the key using the iterator
        }
        else // Key not found, do nothing
        {
            return;
        }
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    size_t UnorderedMap<KeyClass, ValueClass, HashClass>::size() const
    {
        return count_;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator UnorderedMap<KeyClass, ValueClass, HashClass>::begin()
    {
        // Find the first non-empty bucket
        for (size_t i = 0; i < buckets_.size(); ++i)
        {
            if (!buckets_[i]->empty()) // Found a non-empty bucket
            {
                return Iterator(this, i, buckets_[i]->begin()); // Return the first element in this bucket's list
            }
        }

        return end(); // If no non-empty bucket found, return end iterator
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator UnorderedMap<KeyClass, ValueClass, HashClass>::find(const KeyClass& key, const bool hash_reuse, const size_t hash_value)
    {
        const size_t current_hash_value = hash_reuse ? hash_value : HashClass()(key);
        const size_t current_bucket_index = current_hash_value % buckets_.size();
        std::unique_ptr<KVList>& current_kvlist_ptr = buckets_[current_bucket_index];

        for (typename KVList::iterator list_iter = current_kvlist_ptr->begin(); list_iter != current_kvlist_ptr->end(); ++list_iter)
        {
            if (list_iter->first == key) // Found the key
            {
                return Iterator(this, current_bucket_index, list_iter);
            }
        }

        return end(); // Key not found, return end iterator
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::Iterator UnorderedMap<KeyClass, ValueClass, HashClass>::end()
    {
        return Iterator(this, buckets_.size(), typename KVList::iterator());
    }


    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator UnorderedMap<KeyClass, ValueClass, HashClass>::cbegin() const
    {
        // Find the first non-empty bucket
        for (size_t i = 0; i < buckets_.size(); ++i)
        {
            if (!buckets_[i]->empty()) // Found a non-empty bucket
            {
                return ConstIterator(this, i, buckets_[i]->cbegin()); // Return the first element in this bucket's list
            }
        }

        return cend(); // If no non-empty bucket found, return end iterator
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator UnorderedMap<KeyClass, ValueClass, HashClass>::find(const KeyClass& key, const bool hash_reuse, const size_t hash_value) const
    {
        const size_t current_hash_value = hash_reuse ? hash_value : HashClass()(key);
        const size_t current_bucket_index = current_hash_value % buckets_.size();
        const std::unique_ptr<KVList>& current_kvlist_ptr = buckets_[current_bucket_index];

        for (typename KVList::const_iterator list_const_iter = current_kvlist_ptr->cbegin(); list_const_iter != current_kvlist_ptr->cend(); ++list_const_iter)
        {
            if (list_const_iter->first == key) // Found the key
            {
                return ConstIterator(this, current_bucket_index, list_const_iter);
            }
        }

        return cend(); // Key not found, return end iterator
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    typename UnorderedMap<KeyClass, ValueClass, HashClass>::ConstIterator UnorderedMap<KeyClass, ValueClass, HashClass>::cend() const
    {
        return ConstIterator(this, buckets_.size(), typename KVList::const_iterator());
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    ValueClass& UnorderedMap<KeyClass, ValueClass, HashClass>::operator[](const KeyClass& key)
    {
        // Find the key first
        Iterator iter = find(key);
        if (iter != end()) // Key found
        {
            return iter->second; // Return the value associated with the key
        }
        else // Key not found, insert a new key-value pair with default value for ValueClass
        {
            KVPair kv_pair(key, ValueClass());
            std::pair<bool, Iterator> insert_result = insert(kv_pair);
            DEBUG_ASSERT(insert_result.first, "Failed to insert a new key-value pair into the unordered map");
            return insert_result.second->second; // Return the newly inserted value
        }
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::sampleIndexes(const size_t sample_count, std::vector<size_t>& sample_indexes_ref) const
    {
        DEBUG_ASSERT(count_ > 0, "Unordered map is empty, cannot sample indexes");

        sample_indexes_ref.clear();

        if (sample_count >= count_) // No need sampling
        {
            // Get all indexes
            sample_indexes_ref.resize(count_, 0);
            for (size_t i = 0; i < count_; i++)
            {
                sample_indexes_ref[i] = i;
            }
        }
        else // Need sampling
        {
            // Reservoir sampling by a uniform distribution until collect sample_count indexes
            // NOTE: allow replacement to avoid infinite loop when sample_count is close to count_
            std::uniform_int_distribution<size_t> uniform_dist(0, count_ - 1);
            sample_indexes_ref.resize(sample_count, 0);
            for (size_t i = 0; i < sample_count; ++i)
            {
                // Get a random index from [0, count_ - 1]
                sample_indexes_ref[i] = uniform_dist(random_gen_);
            }

            // Sort sampled indexes in ascending order
            std::sort(sample_indexes_ref.begin(), sample_indexes_ref.end(), std::less<size_t>());
        }

        return;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::sampleValues(const size_t sample_count, std::vector<ValueClass>& sampled_values_ref) const
    {
        DEBUG_ASSERT(count_ > 0, "Unordered map is empty, cannot sample values");

        sampled_values_ref.clear();

        if (sample_count >= count_) // No need sampling
        {
            // Get all values
            sampled_values_ref.resize(count_, ValueClass());
            size_t vecidx = 0;
            for (ConstIterator table_const_iter = this->cbegin(); table_const_iter != this->cend(); ++table_const_iter)
            {
                sampled_values_ref[vecidx++] = table_const_iter->second; // Get value
            }
        }
        else // Need sampling
        {
            // Reservoir sampling by a uniform distribution until collect sample_count indexes
            // NOTE: allow replacement to avoid infinite loop when sample_count is close to count_
            std::uniform_int_distribution<size_t> uniform_dist(0, count_ - 1);
            std::vector<size_t> sampled_indexes;
            sampled_indexes.resize(sample_count, 0);
            for (size_t i = 0; i < sample_count; ++i)
            {
                // Get a random index from [0, count_ - 1]
                sampled_indexes[i] = uniform_dist(random_gen_);
            }

            // Sort sampled indexes in ascending order
            std::sort(sampled_indexes.begin(), sampled_indexes.end(), std::less<size_t>());

            // Get sampled values
            sampled_values_ref.resize(sample_count, ValueClass());
            size_t vecidx = 0;
            size_t tableidx = 0;
            for (ConstIterator table_const_iter = this->cbegin(); table_const_iter != this->cend() && vecidx < sample_count;)
            {
                if (sampled_indexes[vecidx] == tableidx) // Found a sampled index
                {
                    sampled_values_ref[vecidx] = table_const_iter->second;
                    ++vecidx;
                }
                else // Not a sampled index, skip this table entry
                {
                    ++table_const_iter;
                    ++tableidx;
                }
            }
        }

        return;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::next_(Iterator& iter_ref)
    {
        DEBUG_ASSERT(iter_ref != end(), "Iterator is already at the end of the unordered map");

        size_t current_bucket_index = iter_ref.bucket_index_;

        // NOTE: iter_ref.list_iter_ must point to a valid list entry instead of end() of some list
        ++(iter_ref.list_iter_); // Move to the next element in the current bucket's list

        if (iter_ref.list_iter_ == buckets_[current_bucket_index]->end()) // Reached the end of the current bucket's list
        {
            // Move to the next bucket
            while (true)
            {
                current_bucket_index += 1; // Move to the next bucket
                if (current_bucket_index >= buckets_.size()) // Reached the end of all buckets
                {
                    // Now iter_ref becomes UnorderedMap::end()
                    iter_ref.bucket_index_ = buckets_.size(); // Set to end
                    iter_ref.list_iter_ = typename KVList::iterator(); // Set to end iterator
                    return;
                }

                if (!buckets_[current_bucket_index]->empty()) // Found a non-empty bucket
                {
                    // Now iter_ref becomes the next list entry
                    iter_ref.bucket_index_ = current_bucket_index;
                    iter_ref.list_iter_ = buckets_[current_bucket_index]->begin(); // Reset to the beginning of the new bucket's list
                    break;
                }
            }
        }

        return;
    }

    template <typename KeyClass, typename ValueClass, typename HashClass>
    void UnorderedMap<KeyClass, ValueClass, HashClass>::next_(ConstIterator& const_iter_ref) const
    {
        DEBUG_ASSERT(const_iter_ref != cend(), "ConstIterator is already at the end of the unordered map");

        size_t current_bucket_index = const_iter_ref.bucket_index_;

        // NOTE: const_iter_ref.list_const_iter_ must point to a valid list entry instead of end() of some list
        ++(const_iter_ref.list_const_iter_); // Move to the next element in the current bucket's list

        if (const_iter_ref.list_const_iter_ == buckets_[current_bucket_index]->cend()) // Reached the end of the current bucket's list
        {
            // Move to the next bucket
            while (true)
            {
                current_bucket_index += 1; // Move to the next bucket
                if (current_bucket_index >= buckets_.size()) // Reached the end of all buckets
                {
                    // Now const_iter_ref becomes UnorderedMap::cend()
                    const_iter_ref.bucket_index_ = buckets_.size(); // Set to end
                    const_iter_ref.list_const_iter_ = typename KVList::const_iterator(); // Set to end iterator
                    return;
                }

                if (!buckets_[current_bucket_index]->empty()) // Found a non-empty bucket
                {
                    // Now const_iter_ref becomes the next list entry
                    const_iter_ref.bucket_index_ = current_bucket_index;
                    const_iter_ref.list_const_iter_ = buckets_[current_bucket_index]->cbegin(); // Reset to the beginning of the new bucket's list
                    break;
                }
            }
        }

        return;
    }
} // namespace reef

#endif // UNORDERED_MAP_H
