/*
 * Created on: 2025-07-10.
 *
 * This file defines the HH detector based on CoNEXT'24 SQUID.
 * 
 * NOTE: based on unordered SpS and hence NO need ordered structure.
 * 
 * NOTE: use hash table instead of array to support duplicate items in stream processing (original q-MAX only supports unique items).
 * 
 * NOTE: SQUID only needs O(1) extra space during online update for sampling-based approximate quantile calculation.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SQUID_DETECTOR_H
#define SQUID_DETECTOR_H

#include <functional> // greater, less, equal_to

#include "hhd/base_detector.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class SquidDetector : public BaseDetector<KeyClass>
    {
    public:
        SquidDetector();
        virtual ~SquidDetector() override;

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

        // const double qmax_quantile_ratio_; // NO need to evict exactly (1 - qmax_quantile_ratio_) * n victims as in q-MAX
        const size_t squid_sample_count_;
        const size_t squid_sample_quantile_; // Used to get sample quantile freq for eviction

        void insertNewObj_(const KeyClass& key, const size_t weight);
        void findAndEvictVictims_(const size_t increased_size); // Find and evict the victims
        void updateTrackedObj_(typename FreqTable::Iterator& table_iter, const KeyClass& key, const size_t weight);
    };
} // namespace reef

#include <algorithm> // sort
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
//#include "hhd/squid/squid_utils.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

namespace reef
{
    // qmax_quantile_ratio_(CLI::getQmaxQuantileRatio()),
    template <typename KeyClass>
    SquidDetector<KeyClass>::SquidDetector() : squid_sample_count_(CLI::getSquidSampleCount()), squid_sample_quantile_(CLI::getSquidSampleQuantile())
    {
        freq_table_.clear();

        size_ = 0;

        // Initialize squid utils
        //SquidUtils<std::pair<KeyClass, size_t>, KeyIntLess<KeyClass, size_t>, KeyIntLess<KeyClass, size_t>, KeyIntEqual<KeyClass, size_t>>::initSquidUtils();

        std::ostringstream oss;
        // oss << "SquidDetector::qmax_quantile_ratio_ is " << qmax_quantile_ratio_ << std::endl;
        oss << "SquidDetector::squid_sample_count_ is " << squid_sample_count_ << std::endl;
        oss << "SquidDetector::squid_sample_quantile_ is " << squid_sample_quantile_;
        Logger::dumpInfoMsg(oss.str());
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
                // Find and evict victims (the keys with the smallest frequencies)
                findAndEvictVictims_(increased_size);

                std::ostringstream oss;
                oss << "Size " << size_ << " is still insufficient for the increased size " << increased_size << " under the capacity bytes " << CLI::getCapacityBytes() << " after eviction";
                DEBUG_ASSERT(size_ + increased_size <= CLI::getCapacityBytes(), oss.str());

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

        std::ostringstream oss;
        oss << "Top-k objects size " << topk_objects_ref.size() << " exceeds k " << k;
        DEBUG_ASSERT(topk_objects_ref.size() <= k, oss.str());
        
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
    void SquidDetector<KeyClass>::findAndEvictVictims_(const size_t increased_size)
    {
        DEBUG_ASSERT(freq_table_.size() > 0, "Freq table is empty, cannot find a victim to evict");

        // If follow squid source code, sample O(1) objects by a linear pass of the hashtable, get an approximate quantile from sampled objects, partition objects around the quantile by a linear pass of an array, and finds all the victims at the smaller side -> O(2n) time and O(n) space

        // To avoid O(n) extra space, we sample O(1) objects by a linear pass of the hashtable, find an approximate quantile from sampled objects, and evict (objcnt - quantile - 1) objects with freqs <= the quantile by a linear pass of the hashtable -> O(2n) time and O(1) space

        // NOTE: continue to evict victims after target quantile to support variable-sized objects
        while (size_ + increased_size > CLI::getCapacityBytes())
        {
            // Get sampled freqs with replacement
            const size_t sample_count = squid_sample_count_;
            std::vector<size_t> sampled_freqs;
            freq_table_.sampleValues(sample_count, sampled_freqs);
            DEBUG_ASSERT(sampled_freqs.size() <= sample_count, "Sampled freqs size cannot exceed sample count");

            // Get sample quantile freq
            size_t sample_quantile_freq = 0;
            if (squid_sample_quantile_ >= sampled_freqs.size() - 1) // Use the smallest freq
            {
                for (size_t i = 0; i < sampled_freqs.size(); ++i)
                {
                    if (i == 0 || sampled_freqs[i] < sample_quantile_freq)
                    {
                        sample_quantile_freq = sampled_freqs[i];
                    }
                }
            }
            else // Locate the sample quantile
            {
                // Obsolete: SQUID does not need the exact quantile ratio of qMAX in SquidUtils, as it already gets sampled freqs and sample quantile
                // NOTE: change sampled_freqs in place (larger at left and smaller at right)
                //const size_t final_sample_quantile = SquidUtils<size_t, std::less<size_t>, std::less<size_t>, std::equal_to<size_t>>::partitionByKthQuantile(squid_sample_quantile_, sampled_freqs, true);
                //DEBUG_ASSERT(final_sample_quantile == squid_sample_quantile_, "the final sample quantile must be the given one for sampled freqs");
                
                // NOTE: change sampled_freqs in place (larger at left and smaller at right)
                std::nth_element(sampled_freqs.begin(), sampled_freqs.begin() + squid_sample_quantile_, sampled_freqs.end(), std::greater<size_t>());

                sample_quantile_freq = sampled_freqs[squid_sample_quantile_];
            }

            // Enumerate freq table to evict (objcnt - target quantile - 1) victims with freqs <= sample_quantile_freq
            // const size_t target_quantile = static_cast<size_t>(qmax_quantile_ratio_ * freq_table_.size());
            // DEBUG_ASSERT(target_quantile > 0 && target_quantile + 1 < freq_table_.size(), "target quantile is out of scope");
            // const size_t max_victim_cnt = freq_table_.size() - target_quantile - 1;
            // size_t cur_victim_cnt = 0;
            for (typename FreqTable::Iterator table_iter = freq_table_.begin(); table_iter != freq_table_.end();) // && cur_victim_cnt < max_victim_cnt
            {
                // Preserve the next iterator
                typename FreqTable::Iterator next_table_iter = FreqTable::Iterator::next(table_iter);

                // Check if the current object is a victim
                if (table_iter->second <= sample_quantile_freq) // Find a victim
                {
                    // Remove the victim from freq table
                    const size_t table_decreased_size = table_iter->first.getSize() + sizeof(size_t);
                    std::ostringstream oss;
                    oss << "Size " << size_ << " is less than the table decreased size " << table_decreased_size << " for victim key " << table_iter->first.getKeystr();
                    DEBUG_ASSERT(size_ >= table_decreased_size, oss.str());
                    size_ -= table_decreased_size;
                    freq_table_.erase(table_iter);

                    // Update current victim count
                    //cur_victim_cnt += 1;
                }
                else // Not a victim
                {
                    // Do nothing
                }

                // Move to the next iterator
                table_iter = next_table_iter;
            }
        }

        return;
    }
} // namespace reef

#endif // SQUID_DETECTOR_H
