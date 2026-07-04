/*
 * Created on: 2025-07-19.
 *
 * This file defines the HH detector based on ReefSketch version 4, including lightweight recent frequency update, delayed admission, and fast eviction.
 * 
 * NOTE: as other sketch-based techniques, this detector is designed for fixed-size objects.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFSKETCHV4_DETECTOR_H
#define REEFSKETCHV4_DETECTOR_H

#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/reef/admit_buffer.h"
#include "hhd/reef/perkey_metadata.h"

namespace reef
{
    template <typename KeyClass>
    class Reefsketchv4Detector : public BaseDetector<KeyClass>
    {
    public:
        Reefsketchv4Detector();
        virtual ~Reefsketchv4Detector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        typedef std::pair<KeyClass, PerkeyMetadata> KeyMetaPair;

        const size_t reefsketch_arraycnt_;
        const size_t main_capacity_bytes_;
        size_t width_;

        // For lightweight recent frequency update
        std::vector<std::vector<KeyMetaPair>> reefsketch_array_; // 2D array for ReefSketch

        // For delayed admission
        AdmitBuffer<KeyClass> admit_buffer_;

        // NOTE: NO need extra metadata for fast eviction
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    Reefsketchv4Detector<KeyClass>::Reefsketchv4Detector() : reefsketch_arraycnt_(CLI::getReefsketchArraycnt()), main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getBufferCapacityBytes()), admit_buffer_()
    {
        width_ = main_capacity_bytes_ / reefsketch_arraycnt_ / (KeyClass::getAverageSize() + PerkeyMetadata::getSize());

        reefsketch_array_.resize(reefsketch_arraycnt_);
        for (size_t i = 0; i < reefsketch_arraycnt_; i++)
        {
            reefsketch_array_[i].resize(width_, std::make_pair(KeyClass(), PerkeyMetadata())); // Initialize each row with empty slots
        }
    }

    template <typename KeyClass>
    Reefsketchv4Detector<KeyClass>::~Reefsketchv4Detector() {}

    template <typename KeyClass>
    void Reefsketchv4Detector<KeyClass>::update(const ItemVariant& item_variant)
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
        size_t current_time = item_ptr->getTimestampUsec();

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

        // Update ReefSketch

        // Preserve bucket indexes for sketch (NOTE: always need the first hash value)
        std::vector<uint64_t> preserved_bucketidxes(reefsketch_arraycnt_, 0);
        std::vector<bool> is_preserved(reefsketch_arraycnt_, false);
        const uint64_t first_hash_value = keyptr->hash(CLI::getRoundIdx());
        preserved_bucketidxes[0] = first_hash_value % width_;
        is_preserved[0] = true;

        // The hash value for unordered structure in admit buffer
        const bool hash_reuse = true;
        const uint64_t hash_value_for_hashtable = first_hash_value;

        // Check existence first
        bool is_tracked = false;
        bool has_empty_bucket = false;
        size_t empty_row_idx = 0;
        for (size_t i = 0; i < reefsketch_arraycnt_; i++)
        {
            // Get bucket index of the current row
            size_t bucket_index = 0;
            if (is_preserved[i])
            {
                bucket_index = preserved_bucketidxes[i];
            }
            else
            {
                const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);
                bucket_index = hash_value_for_sketch % width_;

                preserved_bucketidxes[i] = bucket_index;
                is_preserved[i] = true;
            }

            // Get key-meta pair in the current row
            KeyMetaPair& key_meta_pair_ref = reefsketch_array_[i][bucket_index];

            // Check if key matches the tracked key in the bucket
            if (key_meta_pair_ref.second.isEmpty()) // Key does not match, and the bueckt is empty
            {
                // Record the first empty bucket
                has_empty_bucket = true;
                empty_row_idx = i;
            }
            else if (key_meta_pair_ref.first == *keyptr) // Key matches
            {
                // Update the metadata
                key_meta_pair_ref.second.update(weight, current_time);

                is_tracked = true;

                break;
            }
        }

        // Try to admit if key is not tracked
        if (!is_tracked)
        {
#ifdef ENABLE_DEBUG
            for (size_t i = 0; i < reefsketch_arraycnt_; i++)
            {
                DEBUG_ASSERT(is_preserved[i], "Bucket index of each row must be preserved if key is not tracked");
            }
#endif

            // Lookup admit buffer
            typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator admit_buffer_iter = admit_buffer_.find(*keyptr, hash_reuse, hash_value_for_hashtable);

            if (has_empty_bucket) // With sufficient space
            {
                KeyMetaPair& key_meta_pair_ref = reefsketch_array_[empty_row_idx][preserved_bucketidxes[empty_row_idx]];

                // Prepare the metadata
                PerkeyMetadata perkey_metadata;
                if (admit_buffer_iter == admit_buffer_.end()) // Not maintained in admit buffer
                {
                    // Create a new per-key metadata
                    perkey_metadata = PerkeyMetadata(1, 0, current_time, static_cast<double>(weight));
                }
                else // Maintained in admit buffer
                {
                    // NOTE: this case exists, as fast eviction could evict multiple outdated HHs

                    // Update the admit buffer with the new weight
                    admit_buffer_.update(admit_buffer_iter, weight, current_time); // NO need the returned latest rfreq

                    // Remove the key from the admit buffer
                    admit_buffer_.remove(admit_buffer_iter, perkey_metadata);
                }

                // Admit into sketch
                key_meta_pair_ref.first = *keyptr;
                key_meta_pair_ref.second = perkey_metadata;
            }
            else // No sufficient space
            {
                // Delayed admission (aggregate items of the new key to delay the admission until the aggregated rfreq is large enough)

                // Get the latest rfreq aggregated in the admit buffer
                size_t new_rfreq = 0;
                if (admit_buffer_iter == admit_buffer_.end()) // Not maintained in admit buffer
                {
                    // Insert into admit buffer
                    std::pair<typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator, size_t> tmp_pair = admit_buffer_.insert(*keyptr, weight, current_time, hash_reuse, hash_value_for_hashtable);
                    admit_buffer_iter = tmp_pair.first;
                    new_rfreq = tmp_pair.second;
                }
                else // Maintained in admit buffer
                {
                    // Update the admit buffer with the new weight
                    new_rfreq = admit_buffer_.update(admit_buffer_iter, weight, current_time);
                }

                // Find victims
                bool with_outdated_hh = false;
                std::vector<size_t> outdated_row_idxes;
                outdated_row_idxes.reserve(reefsketch_arraycnt_);
                size_t min_rfreq = 0;
                size_t min_row_idx = 0;
                for (size_t i = 0; i < reefsketch_arraycnt_; i++)
                {
                    KeyMetaPair& key_meta_pair_ref = reefsketch_array_[i][preserved_bucketidxes[i]];
                    const size_t latest_rfreq = key_meta_pair_ref.second.getRecentFrequency(current_time);

                    if (with_outdated_hh) // Already has outdated HHs
                    {
                        if (latest_rfreq == 0) // ONLY consider outdated HHs
                        {
                            outdated_row_idxes.push_back(i);
                        }
                    }
                    else // No outdated HHs by now
                    {
                        if (latest_rfreq == 0) // Find an outdated HH
                        {
                            outdated_row_idxes.push_back(i);
                            with_outdated_hh = true;
                        }
                        else // Not an outdated HH
                        {
                            // NOTE: if i == 0 does not enter this case, all subsequent rows cannot enter this case
                            if (i == 0 || latest_rfreq < min_rfreq) // Find a new minimum rfreq
                            {
                                min_rfreq = latest_rfreq;
                                min_row_idx = i;
                            }
                        }
                    }
                }

                if (with_outdated_hh) // Remove outdated HHs (equal to finding victims with all zero rfreqs) -> trigger the admission
                {
                    // Remove the new key from the admit buffer
                    PerkeyMetadata new_perkey_metadata;
                    admit_buffer_.remove(admit_buffer_iter, new_perkey_metadata);

                    // Evict all outdated HHs and admit into the first one
                    for (size_t i = 0; i < outdated_row_idxes.size(); i++)
                    {
                        size_t outdated_row_idx = outdated_row_idxes[i];
                        KeyMetaPair& key_meta_pair_ref = reefsketch_array_[outdated_row_idx][preserved_bucketidxes[outdated_row_idx]];

                        if (i == 0) // Replace the first outdated HH
                        {
                            // Admit into the first outdated row
                            key_meta_pair_ref.first = *keyptr;
                            key_meta_pair_ref.second = new_perkey_metadata;
                            DEBUG_ASSERT(!key_meta_pair_ref.second.isEmpty(), "PerkeyMetadata should not be empty after replacing the first outdated HH");
                        }
                        else // Remove the outdated HH
                        {
                            key_meta_pair_ref.first = KeyClass(); // Reset
                            key_meta_pair_ref.second = PerkeyMetadata(); // Reset
                            DEBUG_ASSERT(key_meta_pair_ref.second.isEmpty(), "PerkeyMetadata should be empty after evicting the outdated HH");
                        }
                    }
                }
                else if (new_rfreq > min_rfreq) // Check the admission condition to trigger the admission
                {
                    // Remove the new key from the admit buffer
                    PerkeyMetadata new_perkey_metadata;
                    admit_buffer_.remove(admit_buffer_iter, new_perkey_metadata);

                    // Evict the HH with the smallest latest recent frequency
                    KeyMetaPair& key_meta_pair_ref = reefsketch_array_[min_row_idx][preserved_bucketidxes[min_row_idx]];

                    // Replace the victim
                    key_meta_pair_ref.first = *keyptr;
                    key_meta_pair_ref.second = new_perkey_metadata;
                    DEBUG_ASSERT(!key_meta_pair_ref.second.isEmpty(), "PerkeyMetadata should not be empty after replacing the victim");
                }
                else // Delay the admission
                {
                    // Do nothing
                }
            }
        }

        return;
    }

    template <typename KeyClass>
    void Reefsketchv4Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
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

        // Get key-rfreq vector
        std::vector<std::pair<KeyClass, size_t>> key_rfreq_vector;
        key_rfreq_vector.reserve(reefsketch_arraycnt_ * width_); // Up to reefsketch_arraycnt_ * width_ keys
        for (size_t i = 0; i < reefsketch_arraycnt_; i++)
        {
            for (size_t j = 0; j < width_; j++)
            {
                const KeyMetaPair& key_meta_pair_ref = reefsketch_array_[i][j];
                if (!key_meta_pair_ref.second.isEmpty()) // Only consider non-empty keys
                {
                    size_t rfreq = key_meta_pair_ref.second.getRecentFrequency(lookup_time);
                    key_rfreq_vector.emplace_back(key_meta_pair_ref.first, rfreq);
                }
            }
        }

        // Sort key-rfreq vector by rfreq in descending order (consider keys if with equal rfreqs)
        std::sort(key_rfreq_vector.begin(), key_rfreq_vector.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        // NOTE: the key-rfreq vector is sorted, so we can directly take the first k elements
        for (size_t i = 0; i < key_rfreq_vector.size() && i < k; i++)
        {
            const KeyClass& key = key_rfreq_vector[i].first;
            size_t rfreq = key_rfreq_vector[i].second;

            // Only consider keys with frequency larger than min_weight_ (for performance test)
            if (is_perf_test || (rfreq > this->min_weight_))
            {
                topk_objects_ref.push_back(key);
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
    size_t Reefsketchv4Detector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
        
        // Get freq from the sketch
        size_t freq = 0;
        for (size_t i = 0; i < reefsketch_arraycnt_; i++)
        {
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);
            const size_t bucket_index = hash_value_for_sketch % width_;
            const KeyMetaPair& key_meta_pair_ref = reefsketch_array_[i][bucket_index];

            if (key_meta_pair_ref.second.isEmpty()) // The bucket is empty
            {
                continue; // Skip this bucket
            }
            else if (key_meta_pair_ref.first == *keyptr) // The key matches
            {
                // Get the latest recent frequency
                freq = key_meta_pair_ref.second.getRecentFrequency(lookup_time);
            }
            else // The key does not match
            {
                continue; // Skip this bucket
            }
        }

        return freq;
    }

    template <typename KeyClass>
    size_t Reefsketchv4Detector<KeyClass>::getMemoryUsage() const
    {
        return (reefsketch_arraycnt_ * width_ * (KeyClass::getAverageSize() + PerkeyMetadata::getSize())) + admit_buffer_.getMemoryUsage();
    }

    template <typename KeyClass>
    void Reefsketchv4Detector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("Reefsketchv4Detector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefsketchv4Detector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("Reefsketchv4Detector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // REEFSKETCHV4_DETECTOR_H
