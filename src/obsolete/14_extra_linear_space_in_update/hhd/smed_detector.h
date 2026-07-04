/*
 * Created on: 2025-07-04.
 *
 * This file defines the HH detector based on IMC'17 SMED, which uses Reduce-By-Sample-Median (RBMC) extension of MG.
 * 
 * NOTE: based on MG and hence NO need ordered structure.
 * 
 * NOTE: as SMED selects the (sample) median as the quantile rather than c_min to evict victims, it could evict more objects than MG with RBMC, which amortizes the eviction cost in a larger scale (unless the sample median is equal to c_min).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SMED_DETECTOR_H
#define SMED_DETECTOR_H

#include <functional> // greater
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
        typedef reef::UnorderedMap<KeyClass, size_t, KeyHash> FreqTable; // Hash table for key and freq

        FreqTable freq_table_;

        size_t size_;

        std::mt19937_64 random_gen_; // Used round index as the random seed

        void insertNewObj_(const KeyClass& key, const size_t weight);
        size_t getSampleMedianFreq_();
        void decrementCounters_(const size_t decrement_value);
    };
} // namespace reef

#include <algorithm> // nth_element
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    SmedDetector<KeyClass>::SmedDetector() : random_gen_(CLI::getRoundIdx())
    {
        freq_table_.clear();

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
                // Get sample median freq as the quantile for eviction
                const size_t smed_freq = getSampleMedianFreq_();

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
            // Update freq table (NOTE: NOT change size_)
            table_iter->second += weight;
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
        // Insert new object into freq table
        freq_table_.insert(std::make_pair(key, weight));
        size_ += (key.getSize() + sizeof(size_t));

        return;
    }

    template <typename KeyClass>
    void SmedDetector<KeyClass>::decrementCounters_(const size_t decrement_value)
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

    template <typename KeyClass>
    size_t SmedDetector<KeyClass>::getSampleMedianFreq_()
    {
        const size_t object_count = freq_table_.size();
        const size_t sample_count = SMED_SAMPLE_COUNT;

        DEBUG_ASSERT(object_count > 0, "Freq table is empty, cannot get sample median frequency");

        // Get freq vector
        std::vector<size_t> freq_vector;
        freq_vector.resize(object_count);
        size_t freq_vector_index = 0;
        for (typename FreqTable::ConstIterator table_const_iter = freq_table_.cbegin(); table_const_iter != freq_table_.cend(); ++table_const_iter)
        {
            // Get the freq of the key
            const size_t freq = table_const_iter->second;

            // Update freq vector
            freq_vector[freq_vector_index++] = freq;
        }

        // Calculate sample median quantile
        size_t median_quantile = 0;
        if (object_count <= sample_count) // No need sampling -> go back to Reduce-By-Median-Counter (MED)
        {
            median_quantile = object_count / 2;
        }
        else // Need sampling
        {
            // Sample sample_count unique indexes from [0, object count)
            // Method 1 (obsolete): reservoir sampling (get a sample index at once by uniform_int_distribution; repeat until collect sample_count unique indexes) -> time-consuming due to sample collisions of duplicate sample indexes
            // Method 2 (used): shuffle all indexes and take the first sample_count indexes

            // Shuffle all freqs using the random generator
            std::shuffle(freq_vector.begin(), freq_vector.end(), random_gen_);

            // Keep the first sample_count freqs as the sampled freqs
            freq_vector.resize(sample_count);

            median_quantile = sample_count / 2;
        }
        DEBUG_ASSERT(median_quantile < freq_vector.size(), "Median quantile is out of range");

        // Get sample median frequency
        std::nth_element(freq_vector.begin(), freq_vector.begin() + median_quantile, freq_vector.end(), std::greater<size_t>()); // NOTE: change freq_vector in place (larger at left and smaller at right)
        size_t median_freq = freq_vector[median_quantile];

        return median_freq;
    }
} // namespace reef

#endif // SMED_DETECTOR_H
