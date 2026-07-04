/*
 * Created on: 2025-07-10.
 *
 * This file defines the HH detector based on CoNEXT'24 SQUID.
 * 
 * NOTE: based on unordered SpS and hence NO need ordered structure.
 * 
 * NOTE: use hash table instead of array to support duplicate items in stream processing (original q-MAX only supports unique items).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SQUID_DETECTOR_H
#define SQUID_DETECTOR_H

#include <functional> // greater

#include "hhd/base_detector.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class SquidDetector : public BaseDetector<KeyClass>
    {
    public:
        SquidDetector();
        ~SquidDetector();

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
        void findVictims_(const size_t increased_size, std::vector<KeyClass>& victims_ref) const; // Find the victims
        void evictVictims_(const std::vector<KeyClass>& victims); // Evict the victims
        void updateTrackedObj_(typename FreqTable::Iterator& table_iter, const KeyClass& key, const size_t weight);
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "hhd/squid/squid_utils.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    SquidDetector<KeyClass>::SquidDetector()
    {
        freq_table_.clear();

        size_ = 0;

        // Initialize squid utils
        SquidUtils<std::pair<KeyClass, size_t>, KeyIntLess<KeyClass, size_t>, KeyIntLess<KeyClass, size_t>, KeyIntEqual<KeyClass, size_t>>::initSquidUtils();
    }

    template <typename KeyClass>
    SquidDetector<KeyClass>::~SquidDetector() {}

    template <typename KeyClass>
    void SquidDetector<KeyClass>::update(const ItemVariant& item_variant)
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
                // Find victims (the keys with the smallest (outdated) recent frequencies)
                std::vector<KeyClass> victims;
                findVictims_(increased_size, victims);

                // Evict the victims
                evictVictims_(victims);

#ifdef ENABLE_DEBUG
                std::ostringstream oss;
                oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the capacity bytes " << CLI::getCapacityBytes() << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= CLI::getCapacityBytes(), oss.str());
#endif

                // Admit the new key
                insertNewObj_(*keyptr, weight);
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
    void SquidDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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

        // Sort key-freq vector by freq in descending order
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
    size_t SquidDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
    size_t SquidDetector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void SquidDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("SquidDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void SquidDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("SquidDetector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void SquidDetector<KeyClass>::insertNewObj_(const KeyClass& key, const size_t weight)
    {
        // Insert new object into freq table
        freq_table_.insert(std::make_pair(key, weight));
        size_ += (key.getSize() + sizeof(size_t));

        return;
    }

    template <typename KeyClass>
    void SquidDetector<KeyClass>::findVictims_(const size_t increased_size, std::vector<KeyClass>& victims_ref) const
    {
        DEBUG_ASSERT(freq_table_.size() > 0, "Freq table is empty, cannot find a victim to evict");

        victims_ref.clear();

        // Calculate the size required to save
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "size_ " << size_ << " + increased_size " << increased_size << " should be larger than capacity bytes " << CLI::getCapacityBytes();
        DEBUG_ASSERT(size_ + increased_size > CLI::getCapacityBytes(), oss.str());
#endif
        size_t required_saved_size = size_ + increased_size - CLI::getCapacityBytes();

        // Follow squid source code to get an approximate percentile in a sampling manner, partition objects around the percentile by a linear pass, and find all victims at the smaller side -> O(n)

        // Get key-freq vector from freq table
        std::vector<std::pair<KeyClass, size_t>> key_freq_vector;
        key_freq_vector.resize(freq_table_.size());
        size_t idx = 0;
        for (typename FreqTable::ConstIterator table_iter = freq_table_.cbegin(); table_iter != freq_table_.cend(); ++table_iter)
        {
            // Get key and freq
            const KeyClass& key = table_iter->first;
            const size_t freq = table_iter->second;

            // Add to key-freq vector
            key_freq_vector[idx++] = std::make_pair(key, freq);
        }

        // NOTE: continue to locate the target quantile to support variable-sized objects
        size_t current_saved_size = 0;
        while (key_freq_vector.size() > 0)
        {
            // NOTE: change key_freq_vector in place (larger at left and smaller at right)
            const size_t target_quantile = static_cast<size_t>(CLI::getQmaxQuantileRatio() * key_freq_vector.size());
            DEBUG_ASSERT(target_quantile > 0 && target_quantile < key_freq_vector.size(), "target quantile is out of scope");
            const size_t approximate_quantile = SquidUtils<std::pair<KeyClass, size_t>, KeyIntLess<KeyClass, size_t>, KeyIntLess<KeyClass, size_t>, KeyIntEqual<KeyClass, size_t>>::partitionByKthQuantile(target_quantile, key_freq_vector);

            // Find victims after the quantile
            for (size_t i = approximate_quantile + 1; i < key_freq_vector.size(); ++i)
            {
                // Add to victims
                const KeyClass& victim_key = key_freq_vector[i].first;
                victims_ref.push_back(victim_key);

                // Update current saved size
                current_saved_size += (victim_key.getSize() + sizeof(size_t));
            }

            if (current_saved_size < required_saved_size)
            {
                // Shrink key_freq_vector to the left side (simulate the eviction of victims)
                key_freq_vector.resize(approximate_quantile + 1);
            }
            else
            {
                break;
            }
        }

        DEBUG_ASSERT(victims_ref.size() > 0, "No victims are found");

        return;
    }

    template <typename KeyClass>
    void SquidDetector<KeyClass>::evictVictims_(const std::vector<KeyClass>& victims)
    {
        for (size_t victim_idx = 0; victim_idx < victims.size(); ++victim_idx)
        {
            const KeyClass& victim_key = victims[victim_idx];
            typename FreqTable::Iterator victim_table_iter = freq_table_.find(victim_key);
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Cannot find victim " << victim_key.getKeystr() << " in freq table";
            DEBUG_ASSERT(victim_table_iter != freq_table_.end(), oss.str());
#endif

            // Remove the victim from freq table
            const size_t table_decreased_size = victim_key.getSize() + sizeof(size_t);
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for victim key " << victim_key.getKeystr();
            DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
#endif
            size_ -= table_decreased_size;
            freq_table_.erase(victim_table_iter);
        }

        return;
    }
} // namespace reef

#endif // SQUID_DETECTOR_H
