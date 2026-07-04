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

#include "hhd/base_detector.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class MgDetector : public BaseDetector<KeyClass>
    {
    public:
        MgDetector();
        virtual ~MgDetector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        typedef reef::UnorderedMap<KeyClass, size_t, KeyHash> FreqTable; // Hash table for key and freq

        FreqTable freq_table_;

        size_t size_;

        void insertNewObj_(const KeyClass& key, const size_t weight);
        size_t getMinFreq_();
        void decrementCounters_(const size_t decrement_value);
    };
} // namespace reef

#include <algorithm> // sort
#include <sstream> // ostringstream
#include <string> // string
#include <vector> // vector

#include "global/cli.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    MgDetector<KeyClass>::MgDetector()
    {
        freq_table_.clear();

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

        // Update min weight in base detector
        this->updateMinWeight_(weight);

        typename FreqTable::Iterator table_iter = freq_table_.find(*keyptr);
        if (table_iter == freq_table_.end()) // Key has not been tracked
        {
            const size_t increased_size = keyptr->getSize() + sizeof(size_t);

            if (size_ + increased_size <= CLI::getCapacityBytes()) // With sufficient space
            {
                insertNewObj_(*keyptr, weight);
            }
            else // No sufficient space
            {
                // Get the minimum frequency (c_min) from the freq table
                const size_t c_min = getMinFreq_();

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
            // Update freq table (NOTE: NOT change size_)
            table_iter->second += weight;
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

        // Get key-freq vector
        std::vector<std::pair<KeyClass, size_t>> key_freq_vector;
        key_freq_vector.resize(freq_table_.size());
        size_t index = 0;
        for (typename FreqTable::ConstIterator table_const_iter = freq_table_.cbegin(); table_const_iter != freq_table_.cend(); ++table_const_iter)
        {
            // Get key and freq
            const KeyClass& key = table_const_iter->first;
            const size_t freq = table_const_iter->second;

            // Insert into key-freq vector
            key_freq_vector[index++] = std::make_pair(key, freq);
        }

        // Sort key-freq vector by freq in descending order (consider keys if with equal freqs)
        std::sort(key_freq_vector.begin(), key_freq_vector.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        size_t count = 0;
        for (size_t i = 0; i < key_freq_vector.size() && count < k; i++, count++) // From largest to smallest to enumerate up to k objects
        {
            if (is_perf_test || (key_freq_vector[i].second > this->min_weight_))
            {
                const KeyClass& key = key_freq_vector[i].first;
                topk_objects_ref.push_back(key);
                key_set_ref.insert(key);
            }
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");
        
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
    
        typename FreqTable::ConstIterator table_const_iter = freq_table_.find(*keyptr);
        if (table_const_iter == freq_table_.cend()) // Key has not been tracked
        {
            return 0;
        }
        else // Key has been tracked
        {
            return table_const_iter->second; // Return the freq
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
        // Insert new object into freq table
        freq_table_.insert(std::make_pair(key, weight));
        size_ += (key.getSize() + sizeof(size_t));

        return;
    }

    template <typename KeyClass>
    size_t MgDetector<KeyClass>::getMinFreq_()
    {
        DEBUG_ASSERT(freq_table_.size() > 0, "Freq table is empty, cannot get min freq");

        size_t min_freq = 0;
        for (typename FreqTable::ConstIterator table_const_iter = freq_table_.cbegin(); table_const_iter != freq_table_.cend(); ++table_const_iter)
        {
            // Get the freq of the key
            const size_t freq = table_const_iter->second;

            // Update min freq if necessary
            if (table_const_iter == freq_table_.cbegin() || freq < min_freq)
            {
                min_freq = freq;
            }
        }

        return min_freq;
    }

    template <typename KeyClass>
    void MgDetector<KeyClass>::decrementCounters_(const size_t decrement_value)
    {
        // Enumerate all keys to decrement the value
        for (typename FreqTable::Iterator table_iter = freq_table_.begin(); table_iter != freq_table_.end();)
        {
            // Get next iterator before erasing table_iter
            typename FreqTable::Iterator next_table_iter = FreqTable::Iterator::next(table_iter);

            // Get key and original freq
            const KeyClass& key = table_iter->first;
            const size_t original_freq = table_iter->second;

            // Decrement the freq counter
            if (original_freq > decrement_value) // Update freq
            {
                const size_t new_freq = original_freq - decrement_value;

                // Update freq table (NOTE: NOT change size_)
                table_iter->second = new_freq;
            }
            else // Evict the key
            {
                // Evict from freq table
                const size_t table_decreased_size = key.getSize() + sizeof(size_t);
#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "size_ " << size_ << " is less than the table decreased size " << table_decreased_size << " for key " << key.getKeystr();
                DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
                size_ -= table_decreased_size;
                freq_table_.erase(table_iter);
            }

            // Switch to next key
            table_iter = next_table_iter;
        }

        return;
    }
} // namespace reef

#endif // MG_DETECTOR_H
