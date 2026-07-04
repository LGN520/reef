/*
 * Compact Space Saving - array-based implementation with Value-Index mapping.
 * Based on the original Space-Saving algorithm by Metwally et al.
 *
 * Data structure:
 * - Counter-Array: sorted array of counters in ascending order of frequency
 * - R: array mapping array index to KeyClass (ID/key)
 * - ID-Index: hash map mapping KeyClass to array index
 * - Value-Index: hash map mapping frequency value to the maximum array index with that frequency
 * - size_: number of active counters
 * - capacity_bytes_: maximum total memory usage in bytes (includes all data structures)
 */

#ifndef COMPACTSPACESAVING_H
#define COMPACTSPACESAVING_H

#include <cstddef>
#include <vector>
#include <utility>
#include <algorithm>
#include <functional>

#include "key/base_key.h"
#include "utils/unordered_map.h"

namespace sps
{

template <typename KeyClass>
class CompactSpaceSaving
{
private:
    typedef reef::UnorderedMap<KeyClass, size_t, reef::KeyHash> id_index_t;
    typedef reef::UnorderedMap<size_t, size_t, std::hash<size_t>> value_index_t;

    const size_t capacity_bytes_;
    std::vector<size_t> counter_array_;
    std::vector<KeyClass> R_;
    id_index_t id_index_;
    value_index_t value_index_;
    size_t memory_used_;

    void update_value_index(size_t old_val, size_t new_val, size_t idx);
    void bubble_up(size_t start_idx);
    void evict_and_insert(const KeyClass& key, size_t weight);
    void full_sort_and_reconstruct();

public:
    explicit CompactSpaceSaving(size_t capacity_bytes);
    ~CompactSpaceSaving();

    void update(const KeyClass& key, size_t weight = 1);
    size_t estimate(const KeyClass& key) const;
    void getTopK(size_t k, std::vector<KeyClass>& topk_objects) const;
    void getAllKeys(std::vector<KeyClass>& all_keys) const;
    void clear();
    size_t calculate_total_memory() const;
    size_t get_size() const;
    size_t get_capacity_bytes() const;
    bool is_full() const;
};

#include <sstream>
#include <string>

#include "global/defines.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

template <typename KeyClass>
CompactSpaceSaving<KeyClass>::CompactSpaceSaving(size_t capacity_bytes)
    : capacity_bytes_(capacity_bytes)
    , counter_array_()
    , R_()
    , id_index_()
    , value_index_()
    , memory_used_(0)
{
}

template <typename KeyClass>
CompactSpaceSaving<KeyClass>::~CompactSpaceSaving()
{
    clear();
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::update_value_index(size_t old_val, size_t new_val, size_t idx)
{
    auto it = value_index_.find(old_val);
    if (it != value_index_.end() && it->second == idx)
    {
        value_index_.erase(it);
        size_t max_k = (size_t)-1;
        for (size_t k = 0; k < counter_array_.size(); ++k)
        {
            if (counter_array_[k] == old_val)
            {
                max_k = k;
            }
        }
        if (max_k != (size_t)-1)
        {
            value_index_[old_val] = max_k;
        }
    }

    auto new_it = value_index_.find(new_val);
    if (new_it == value_index_.end() || idx > new_it->second)
    {
        value_index_[new_val] = idx;
    }
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::full_sort_and_reconstruct()
{
    bool needs_sort = false;
    for (size_t i = 0; i + 1 < counter_array_.size(); ++i)
    {
        if (counter_array_[i] > counter_array_[i + 1])
        {
            needs_sort = true;
            break;
        }
    }

    if (!needs_sort)
    {
        return;
    }

    std::vector<std::pair<size_t, KeyClass>> sorted_pairs;
    sorted_pairs.reserve(counter_array_.size());
    for (size_t i = 0; i < counter_array_.size(); ++i)
    {
        sorted_pairs.emplace_back(counter_array_[i], R_[i]);
    }

    std::sort(sorted_pairs.begin(), sorted_pairs.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });

    for (size_t i = 0; i < sorted_pairs.size(); ++i)
    {
        counter_array_[i] = sorted_pairs[i].first;
        R_[i] = sorted_pairs[i].second;
        id_index_[R_[i]] = i;
    }

    value_index_.clear();
    for (size_t i = 0; i < counter_array_.size(); ++i)
    {
        size_t val = counter_array_[i];
        auto it = value_index_.find(val);
        if (it == value_index_.end())
        {
            value_index_[val] = i;
        }
        else if (i > it->second)
        {
            it->second = i;
        }
    }
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::bubble_up(size_t start_idx)
{
    full_sort_and_reconstruct();
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::evict_and_insert(const KeyClass& key, size_t weight)
{
    DEBUG_ASSERT(!counter_array_.empty(), "counter_array_ must not be empty in evict_and_insert");

    KeyClass old_key = R_[0];
    id_index_.erase(old_key);
    R_[0] = key;
    id_index_[key] = 0;

    size_t i = 0;
    size_t old_val = counter_array_[i];
    size_t val = old_val;

    auto j_it = value_index_.find(val);
    DEBUG_ASSERT(j_it != value_index_.end(), "Value " + std::to_string(val) + " not found in Value-Index");
    size_t j = j_it->second;

    if (i != j)
    {
        std::swap(counter_array_[i], counter_array_[j]);
        std::swap(R_[i], R_[j]);

        id_index_[R_[i]] = i;
        id_index_[R_[j]] = j;
    }

    counter_array_[j] += weight;
    update_value_index(old_val, counter_array_[j], j);

    size_t n = counter_array_.size();
    size_t x = j;
    while (x + 1 < n && counter_array_[x] > counter_array_[x + 1])
    {
        size_t old_val_x = counter_array_[x];
        size_t old_val_x1 = counter_array_[x + 1];

        std::swap(counter_array_[x], counter_array_[x + 1]);
        std::swap(R_[x], R_[x + 1]);

        id_index_[R_[x]] = x;
        id_index_[R_[x + 1]] = x + 1;

        update_value_index(old_val_x, counter_array_[x], x);
        update_value_index(old_val_x1, counter_array_[x + 1], x + 1);

        ++x;
    }
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::update(const KeyClass& key, size_t weight)
{
    auto it = id_index_.find(key);
    if (it != id_index_.end())
    {
        size_t i = it->second;
        size_t old_val = counter_array_[i];
        size_t val = old_val;

        auto j_it = value_index_.find(val);
        DEBUG_ASSERT(j_it != value_index_.end(), "Value " + std::to_string(val) + " not found in Value-Index");
        size_t j = j_it->second;

        if (i != j)
        {
            std::swap(counter_array_[i], counter_array_[j]);
            std::swap(R_[i], R_[j]);

            id_index_[R_[i]] = i;
            id_index_[R_[j]] = j;
        }

        counter_array_[j] += weight;
        update_value_index(old_val, counter_array_[j], j);

        size_t n = counter_array_.size();
        size_t x = j;
        while (x + 1 < n && counter_array_[x] > counter_array_[x + 1])
        {
            size_t old_val_x = counter_array_[x];
            size_t old_val_x1 = counter_array_[x + 1];

            std::swap(counter_array_[x], counter_array_[x + 1]);
            std::swap(R_[x], R_[x + 1]);

            id_index_[R_[x]] = x;
            id_index_[R_[x + 1]] = x + 1;

            update_value_index(old_val_x, counter_array_[x], x);
            update_value_index(old_val_x1, counter_array_[x + 1], x + 1);

            ++x;
        }
    }
    else
    {
        if (memory_used_ <= capacity_bytes_ || counter_array_.empty())
        {
            counter_array_.push_back(weight);
            memory_used_ += sizeof(size_t);

            R_.push_back(key);
            memory_used_ += key.getSize();

            id_index_[key] = counter_array_.size() - 1;
            memory_used_ += key.getSize() + sizeof(size_t);

            size_t new_idx = counter_array_.size() - 1;
            size_t new_val = weight;

            auto it_val = value_index_.find(new_val);
            if (it_val == value_index_.end() || new_idx > it_val->second)
            {
                value_index_[new_val] = new_idx;
                memory_used_ += 2 * sizeof(size_t);
            }

            bubble_up(new_idx);
        }
        else
        {
            evict_and_insert(key, weight);
        }
    }
}

template <typename KeyClass>
size_t CompactSpaceSaving<KeyClass>::estimate(const KeyClass& key) const
{
    auto it = id_index_.find(key);
    if (it != id_index_.cend())
    {
        return counter_array_[it->second];
    }
    else
    {
        return 0;
    }
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::getTopK(size_t k, std::vector<KeyClass>& topk_objects) const
{
    topk_objects.clear();
    if (counter_array_.empty() || k == 0)
    {
        return;
    }

    std::vector<std::pair<KeyClass, size_t>> key_freq_vec;
    key_freq_vec.reserve(counter_array_.size());
    for (size_t i = 0; i < counter_array_.size(); ++i)
    {
        key_freq_vec.emplace_back(R_[i], counter_array_[i]);
    }

    std::sort(key_freq_vec.begin(), key_freq_vec.end(),
        reef::KeyIntGreater<KeyClass, size_t>());

    size_t count = 0;
    for (size_t i = 0; i < key_freq_vec.size() && count < k; ++i)
    {
        topk_objects.push_back(key_freq_vec[i].first);
        count++;
    }
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::getAllKeys(std::vector<KeyClass>& all_keys) const
{
    all_keys.clear();
    all_keys.reserve(counter_array_.size());
    for (size_t i = 0; i < counter_array_.size(); ++i)
    {
        all_keys.push_back(R_[i]);
    }
}

template <typename KeyClass>
void CompactSpaceSaving<KeyClass>::clear()
{
    counter_array_.clear();
    R_.clear();
    id_index_.clear();
    value_index_.clear();
    memory_used_ = 0;
}

template <typename KeyClass>
size_t CompactSpaceSaving<KeyClass>::calculate_total_memory() const
{
    return memory_used_;
}

template <typename KeyClass>
size_t CompactSpaceSaving<KeyClass>::get_size() const
{
    return counter_array_.size();
}

template <typename KeyClass>
size_t CompactSpaceSaving<KeyClass>::get_capacity_bytes() const
{
    return capacity_bytes_;
}

template <typename KeyClass>
bool CompactSpaceSaving<KeyClass>::is_full() const
{
    return memory_used_ >= capacity_bytes_;
}

}

#endif
