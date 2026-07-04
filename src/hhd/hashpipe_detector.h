/*
 * Created on: 2025-07-14.
 *
 * This file defines the HH detector based on SOSR'17 HashPipe.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef HASHPIPE_DETECTOR_H
#define HASHPIPE_DETECTOR_H

#include <utility> // pair
#include <vector> // vector

#include "hhd/base_detector.h"

namespace reef
{
    template <typename KeyClass>
    class HashpipeDetector : public BaseDetector<KeyClass>
    {
    public:
        HashpipeDetector();
        virtual ~HashpipeDetector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        typedef std::pair<KeyClass, size_t> KeyFreqPair; // Pair of key and its frequency
        std::vector<std::vector<KeyFreqPair>> hashpipe_array_; // 2D array for HashPipe
    };
} // namespace reef

#include <algorithm> // sort
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    HashpipeDetector<KeyClass>::HashpipeDetector()
    {
        const size_t arraycnt = HASHPIPE_ARRAYCNT;
        const size_t width = CLI::getCapacityBytes() / arraycnt / (KeyClass::getAverageSize() + sizeof(size_t));
        hashpipe_array_.resize(arraycnt);
        for (size_t i = 0; i < arraycnt; i++)
        {
            hashpipe_array_[i].resize(width, std::make_pair(KeyClass(), 0)); // Initialize each row with default key and zero frequency
        }
    }

    template <typename KeyClass>
    HashpipeDetector<KeyClass>::~HashpipeDetector() {}

    template <typename KeyClass>
    void HashpipeDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Update min weight in base detector
        this->updateMinWeight_(weight);

        // Update HashPipe
        KeyClass curkey;
        size_t curfreq = 0;
        for (size_t i = 0; i < hashpipe_array_.size(); i++)
        {
            if (i == 0) // Process the first stage
            {
                // Get hash value of the given key in the current row
                const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

                // Get bucket for the given key in the current row
                const size_t bucket_index = hash_value_for_sketch % hashpipe_array_[i].size();
                KeyFreqPair& key_freq_pair_ref = hashpipe_array_[i][bucket_index];

                if (key_freq_pair_ref.first == *keyptr) // Match the given key
                {
                    key_freq_pair_ref.second += weight;
                    break; // End processing
                }
                else if (key_freq_pair_ref.second == 0) // Empty bucket (weight must > 0)
                {
                    key_freq_pair_ref.first = *keyptr;
                    key_freq_pair_ref.second = weight;
                    break; // End processing
                }
                else // Not match the given key
                {
                    curkey = key_freq_pair_ref.first;
                    curfreq = key_freq_pair_ref.second;

                    key_freq_pair_ref.first = *keyptr; // Update key
                    key_freq_pair_ref.second = weight; // Update frequency
                }
            }
            else // Subsequent stages
            {
                // Get hash value of the current key in the current row
                const uint64_t hash_value_for_sketch = curkey.hash(CLI::getRoundIdx() + i);

                // Get bucket for the current key in the current row
                const size_t bucket_index = hash_value_for_sketch % hashpipe_array_[i].size();
                KeyFreqPair& key_freq_pair_ref = hashpipe_array_[i][bucket_index];

                if (key_freq_pair_ref.first == curkey) // Match the current key
                {
                    key_freq_pair_ref.second += curfreq; // Update frequency
                    break; // End processing
                }
                else if (key_freq_pair_ref.second == 0) // Empty bucket (weight must > 0)
                {
                    key_freq_pair_ref.first = curkey; // Update key
                    key_freq_pair_ref.second = curfreq; // Update frequency
                    break; // End processing
                }
                else if (key_freq_pair_ref.second < curfreq) // Not match the current key and with smaller freq
                {
                    KeyClass tmpkey = key_freq_pair_ref.first; // Save the current key
                    size_t tmpfreq = key_freq_pair_ref.second; // Save the current frequency

                    key_freq_pair_ref.first = curkey; // Update key
                    key_freq_pair_ref.second = curfreq; // Update frequency

                    curkey = tmpkey; // Update current key
                    curfreq = tmpfreq; // Update current frequency
                }
            }
        }

        return;
    }

    template <typename KeyClass>
    void HashpipeDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: SpS does not explicitly consider lookup timestamp for top-k queries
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

        // Aggregate per-key freq first
        UnorderedMap<KeyClass, size_t, KeyHash> key_freq_table;
        for (size_t i = 0; i < hashpipe_array_.size(); i++)
        {
            for (size_t j = 0; j < hashpipe_array_[i].size(); j++)
            {
                const KeyFreqPair& key_freq_pair = hashpipe_array_[i][j];
                if (key_freq_pair.second > 0) // Non-empty slot
                {
                    typename UnorderedMap<KeyClass, size_t, KeyHash>::Iterator table_iter = key_freq_table.find(key_freq_pair.first);
                    if (table_iter == key_freq_table.end()) // Key not exist in the table
                    {
                        key_freq_table.insert(std::make_pair(key_freq_pair.first, key_freq_pair.second));
                    }
                    else // Key already exist in the table
                    {
                        table_iter->second += key_freq_pair.second; // Aggregate frequency
                    }
                }
            }
        }

        // Place per-key freq into a vector
        std::vector<KeyFreqPair> key_freq_vector;
        key_freq_vector.reserve(key_freq_table.size());
        for (typename UnorderedMap<KeyClass, size_t, KeyHash>::Iterator table_iter = key_freq_table.begin(); table_iter != key_freq_table.end(); ++table_iter)
        {
            key_freq_vector.emplace_back(table_iter->first, table_iter->second);
        }

        // Sort the vector by frequency in descending order (consider keys if with equal freqs)
        std::sort(key_freq_vector.begin(), key_freq_vector.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        for (size_t i = 0; i < key_freq_vector.size() && topk_objects_ref.size() < k; i++)
        {
            if (is_perf_test || key_freq_vector[i].second > this->min_weight_)
            {
                topk_objects_ref.push_back(key_freq_vector[i].first);
            }
        }
        for (size_t i = 0; i < topk_objects_ref.size(); i++)
        {
            key_set_ref.insert(topk_objects_ref[i]);
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");
        
        return;
    }

    template <typename KeyClass>
    size_t HashpipeDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        // NOTE: SpS does not explicitly consider lookup timestamp for point queries
        UNUSED(lookup_time);

        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        
        // Check if key exists in the HashPipe array
        size_t freq = 0;
        for (size_t i = 0; i < hashpipe_array_.size(); i++)
        {
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);
            const size_t bucket_index = hash_value_for_sketch % hashpipe_array_[i].size();
            const KeyFreqPair& key_freq_pair = hashpipe_array_[i][bucket_index];

            if (key_freq_pair.first == *keyptr) // Match the given key
            {
                freq += key_freq_pair.second; // Aggregate frequency
            }
        }

        return freq;
    }

    template <typename KeyClass>
    size_t HashpipeDetector<KeyClass>::getMemoryUsage() const
    {
        return hashpipe_array_.size() * hashpipe_array_[0].size() * (KeyClass::getAverageSize() + sizeof(size_t));
    }

    template <typename KeyClass>
    void HashpipeDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("HashpipeDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void HashpipeDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("HashpipeDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // HASHPIPE_DETECTOR_H
