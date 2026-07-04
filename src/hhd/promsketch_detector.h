/*
 * Created on: 2026-04-12.
 *
 * This file defines the HH detector based on PromSketch.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef PROMSKETCH_DETECTOR_H
#define PROMSKETCH_DETECTOR_H

#include <memory>
#include <vector>
#include <unordered_set>

#include "base_detector.h"
#include "cms_detector.h"
#include "utils/unordered_map.h"
#include "item/item_variant.h"
#include "key/base_key.h"
#include "key/key_factory.h"
#include "key/key_set_factory.h"
#include "key/key_variant.h"
#include "item/item.h"

namespace reef
{
    template <typename KeyClass>
    class PromsketchDetector : public BaseDetector<KeyClass>
    {
    public:
        PromsketchDetector();
        virtual ~PromsketchDetector() override;

        virtual void update(const ItemVariant& item_variant) override;
        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override;
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override;

        virtual size_t getMemoryUsage() const override;

        virtual void serialize(const std::string& filepath) const override;
        virtual void deserialize(const std::string& filepath) override;
    private:
        static constexpr size_t BUCKET_MAX = 5;
        static constexpr size_t INITIAL_BUCKET_SIZE = 1;

        struct Bucket
        {
            size_t size;
            size_t capacity;
            bool is_exact;
            size_t smallest_timestamp_us;
            size_t largest_timestamp_us;
            reef::UnorderedMap<KeyClass, size_t, KeyHash> exact_map;
            std::unique_ptr<CmsDetector<KeyClass>> sketch;
        };

        void checkAndMerge();
        std::unique_ptr<CmsDetector<KeyClass>> mergeBuckets(const Bucket* b1, const Bucket* b2) const;

        std::vector<std::unique_ptr<Bucket>> buckets_;
        size_t k_eh_;
        size_t threshold_exact_;
        size_t per_bucket_main_capacity_bytes_;

        friend class CmsDetector<KeyClass>;
    };
}

#include <algorithm>
#include <sstream>
#include <string>
#include <iostream>

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    PromsketchDetector<KeyClass>::PromsketchDetector()
    {
        const size_t total_memory = CLI::getCapacityBytes();
        const size_t max_bucket_num = BUCKET_MAX;
        const size_t avg_key_size = KeyClass::getAverageSize();

        threshold_exact_ = total_memory / (max_bucket_num * avg_key_size);

        const size_t total_heap_required = max_bucket_num * CLI::getHeapCapacityBytes();
        DEBUG_ASSERT(total_memory > total_heap_required, "Total memory must be greater than total heap required");

        const size_t total_sketch_capacity_bytes = total_memory - total_heap_required;
        per_bucket_main_capacity_bytes_ = total_sketch_capacity_bytes / max_bucket_num;
        DEBUG_ASSERT(per_bucket_main_capacity_bytes_ > 0, "per_bucket_main_capacity_bytes must be greater than 0");

        k_eh_ = PROMSKETCH_K_EH;

        std::cout << "[PromsketchDetector] threshold_exact = " << threshold_exact_
                  << ", per_bucket_main_capacity_bytes = " << per_bucket_main_capacity_bytes_
                  << std::endl;
    }

    template <typename KeyClass>
    PromsketchDetector<KeyClass>::~PromsketchDetector()
    {
    }

    template <typename KeyClass>
    void PromsketchDetector<KeyClass>::update(const ItemVariant& item_variant)
    {
        const Item<KeyClass> *item_ptr = std::get_if<Item<KeyClass>>(&item_variant);
        if (item_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the item of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        SingleKeyVariant key_variant;
        item_ptr->getKey(key_variant);
        size_t weight = item_ptr->getWeight();
        size_t current_timestamp = item_ptr->getTimestampUsec();

        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        this->updateMinWeight_(weight);

        if (buckets_.empty())
        {
            auto new_bucket = std::make_unique<Bucket>();
            new_bucket->size = 0;
            new_bucket->capacity = INITIAL_BUCKET_SIZE;
            new_bucket->is_exact = true;
            new_bucket->smallest_timestamp_us = current_timestamp;
            new_bucket->largest_timestamp_us = current_timestamp;
            buckets_.push_back(std::move(new_bucket));
        }

        Bucket* last = buckets_.back().get();

        if (last->size >= last->capacity)
        {
            if (buckets_.size() < BUCKET_MAX)
            {
                const size_t growth_factor = k_eh_ / PROMSKETCH_C_F;
                auto new_bucket = std::make_unique<Bucket>();
                new_bucket->capacity = last->capacity * growth_factor;
                new_bucket->is_exact = true;
                new_bucket->size = 0;
                new_bucket->smallest_timestamp_us = current_timestamp;
                new_bucket->largest_timestamp_us = current_timestamp;
                buckets_.push_back(std::move(new_bucket));
                last = buckets_.back().get();
            }
            else
            {
                checkAndMerge();
            }
        }

        if (last->is_exact)
        {
            auto it = last->exact_map.find(*keyptr);
            if (it != last->exact_map.end())
            {
                it->second += weight;
            }
            else
            {
                last->exact_map.insert(std::make_pair(*keyptr, weight));
            }

            if (last->exact_map.size() >= threshold_exact_)
            {
                std::unique_ptr<CmsDetector<KeyClass>> sketch = std::make_unique<CmsDetector<KeyClass>>(
                    per_bucket_main_capacity_bytes_,
                    CLI::getHeapCapacityBytes()
                );

                for (const auto& pair : last->exact_map)
                {
                    ItemVariant item = Item<KeyClass>(pair.first, pair.second, 0);
                    sketch->update(item);
                }

                last->sketch = std::move(sketch);
                last->is_exact = false;
                last->exact_map.clear();
            }
        }
        else
        {
            DEBUG_ASSERT(last->sketch != nullptr, "Sketch should not be null in approximate mode");
            last->sketch->update(item_variant);
        }

        last->size += 1;
        last->largest_timestamp_us = current_timestamp;
    }

    template <typename KeyClass>
    void PromsketchDetector<KeyClass>::checkAndMerge()
    {
        DEBUG_ASSERT(buckets_.size() == BUCKET_MAX, "buckets_.size() must be BUCKET_MAX");
        DEBUG_ASSERT(buckets_.size() >= 3, "buckets_.size() must be >= 3 to check both invariants");
        
        while (buckets_.size() >= 3)
        {
            bool merged = false;

            for (size_t i = 0; i <= buckets_.size() - 3; ++i)
            {
                Bucket* b1 = buckets_[i].get();
                Bucket* b2 = buckets_[i+1].get();
                size_t rest_after = 0;
                for (size_t j = i+2; j < buckets_.size(); ++j)
                {
                    rest_after += buckets_[j]->size;
                }

                if (b1->size + b2->size <= rest_after / k_eh_)
                {
                    std::unique_ptr<CmsDetector<KeyClass>> merged_sk = mergeBuckets(b1, b2);

                    auto new_bucket = std::make_unique<Bucket>();
                    new_bucket->size = b1->size + b2->size;
                    new_bucket->capacity = new_bucket->size;
                    new_bucket->sketch = std::move(merged_sk);
                    new_bucket->is_exact = false;
                    new_bucket->smallest_timestamp_us = b1->smallest_timestamp_us;
                    new_bucket->largest_timestamp_us = b2->largest_timestamp_us;

                    buckets_[i] = std::move(new_bucket);
                    buckets_.erase(buckets_.begin() + i + 1);

                    // NOTE: re-enter the while loop due to changing buckets_
                    merged = true;
                    break;
                }
            }

            if (!merged) {
                // NOTE: all invariants are satisfied
                break;
            }
        }
    }

    template <typename KeyClass>
    std::unique_ptr<CmsDetector<KeyClass>> PromsketchDetector<KeyClass>::mergeBuckets(const Bucket* b1, const Bucket* b2) const
    {
        std::unique_ptr<CmsDetector<KeyClass>> merged = std::make_unique<CmsDetector<KeyClass>>(
            per_bucket_main_capacity_bytes_,
            CLI::getHeapCapacityBytes()
        );
        auto& merged_cms_array = merged->getCmsArrayRef();

        std::unordered_set<KeyClass, KeyHash> topk_key_set;

        if (b1->is_exact)
        {
            for (auto it = b1->exact_map.cbegin(); it != b1->exact_map.cend(); ++it)
            {
                ItemVariant item = Item<KeyClass>(it->first, it->second, 0);
                merged->update(item);
                topk_key_set.insert(it->first);
            }
        }
        else
        {
            const auto& cms_array = b1->sketch->getCmsArrayRef();
            for (size_t i = 0; i < cms_array.size(); ++i)
            {
                for (size_t j = 0; j < cms_array[i].size(); ++j)
                {
                    merged_cms_array[i][j] += cms_array[i][j];
                }
            }

            MultiKeyVariant multi_key_variant;
            KeySetVariant key_set_variant;
            KeyFactory::initMultiKey(multi_key_variant);
            KeySetFactory::initKeySet(key_set_variant);
            b1->sketch->getTopK(b1->sketch->getMemoryUsage(), multi_key_variant, key_set_variant, 0, false);
            std::vector<KeyClass>* keys_ptr = std::get_if<std::vector<KeyClass>>(&multi_key_variant);
            DEBUG_ASSERT(keys_ptr != nullptr, "Failed to get keys from getTopK");
            for (const auto& key : *keys_ptr)
            {
                topk_key_set.insert(key);
            }
        }

        if (b2->is_exact)
        {
            for (auto it = b2->exact_map.cbegin(); it != b2->exact_map.cend(); ++it)
            {
                ItemVariant item = Item<KeyClass>(it->first, it->second, 0);
                merged->update(item);
                topk_key_set.insert(it->first);
            }
        }
        else
        {
            const auto& cms_array = b2->sketch->getCmsArrayRef();
            for (size_t i = 0; i < cms_array.size(); ++i)
            {
                for (size_t j = 0; j < cms_array[i].size(); ++j)
                {
                    merged_cms_array[i][j] += cms_array[i][j];
                }
            }

            MultiKeyVariant multi_key_variant;
            KeySetVariant key_set_variant;
            KeyFactory::initMultiKey(multi_key_variant);
            KeySetFactory::initKeySet(key_set_variant);
            b2->sketch->getTopK(b2->sketch->getMemoryUsage(), multi_key_variant, key_set_variant, 0, false);
            std::vector<KeyClass>* keys_ptr = std::get_if<std::vector<KeyClass>>(&multi_key_variant);
            DEBUG_ASSERT(keys_ptr != nullptr, "Failed to get keys from getTopK");
            for (const auto& key : *keys_ptr)
            {
                topk_key_set.insert(key);
            }
        }

        // Update sketch heap with all collected keys from the involved buckets
        // Note: CMS only keeps top-k keys in sketch heap, so we can only collect those
        merged->updateSketchHeapFromKeys(topk_key_set);

        return merged;
    }

    template <typename KeyClass>
    void PromsketchDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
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

        const size_t start_time = lookup_time - CLI::getRecentInterval();
        size_t start_idx = 0;

        for (size_t i = 0; i < buckets_.size(); ++i)
        {
            const Bucket* bucket = buckets_[i].get();
            if (bucket->largest_timestamp_us >= start_time)
            {
                start_idx = i;
                break;
            }
        }

        // Collect all candidate keys from all buckets in the query window
        // Note: Ideally we should get all keys, but CMS only tracks top-k keys in sketch heap, so we can only collect those
        std::unordered_map<KeyClass, size_t, KeyHash> total_freq;

        for (size_t i = start_idx; i < buckets_.size(); ++i)
        {
            const Bucket* bucket = buckets_[i].get();
            if (bucket->is_exact)
            {
                for (auto it = bucket->exact_map.cbegin(); it != bucket->exact_map.cend(); ++it)
                {
                    total_freq[it->first] += it->second;
                }
            }
            else
            {
                MultiKeyVariant multi_key_variant;
                KeySetVariant key_set_variant;
                KeyFactory::initMultiKey(multi_key_variant);
                KeySetFactory::initKeySet(key_set_variant);
                bucket->sketch->getTopK(bucket->sketch->getMemoryUsage(), multi_key_variant, key_set_variant, 0, false);
                std::vector<KeyClass>* keys_ptr = std::get_if<std::vector<KeyClass>>(&multi_key_variant);
                DEBUG_ASSERT(keys_ptr != nullptr, "Failed to get keys from getTopK");
                for (const auto& key : *keys_ptr)
                {
                    SingleKeyVariant single_key = key;
                    size_t freq = bucket->sketch->getFreq(single_key, lookup_time);
                    if (freq > 0)
                    {
                        total_freq[key] += freq;
                    }
                }
            }
        }

        // Sort by frequency descending and select top-k
        std::vector<std::pair<size_t, KeyClass>> freq_key_vec;
        for (const auto& pair : total_freq)
        {
            freq_key_vec.emplace_back(-pair.second, pair.first);
        }
        std::sort(freq_key_vec.begin(), freq_key_vec.end());

        size_t take_cnt = std::min((size_t)k, freq_key_vec.size());
        for (size_t i = 0; i < take_cnt; ++i)
        {
            KeyClass key = freq_key_vec[i].second;
            topk_objects_ref.push_back(key);
            key_set_ref.insert(key);
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");
    }

    template <typename KeyClass>
    size_t PromsketchDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        const size_t start_time = lookup_time - CLI::getRecentInterval();
        size_t start_idx = 0;

        for (size_t i = 0; i < buckets_.size(); ++i)
        {
            const Bucket* bucket = buckets_[i].get();
            if (bucket->largest_timestamp_us >= start_time)
            {
                start_idx = i;
                break;
            }
        }

        size_t total_freq = 0;

        for (size_t i = start_idx; i < buckets_.size(); ++i)
        {
            const Bucket* bucket = buckets_[i].get();

            if (bucket->is_exact)
            {
                auto it = bucket->exact_map.find(*keyptr);
                if (it != bucket->exact_map.cend())
                {
                    total_freq += it->second;
                }
            }
            else
            {
                size_t freq = bucket->sketch->getFreq(single_key_variant, lookup_time);
                total_freq += freq;
            }
        }

        return total_freq;
    }

    template <typename KeyClass>
    size_t PromsketchDetector<KeyClass>::getMemoryUsage() const
    {
        size_t total_size = 0;
        for (const auto& bucket_ptr : buckets_)
        {
            if (bucket_ptr->is_exact)
            {
                for (const auto& pair : bucket_ptr->exact_map)
                {
                    total_size += sizeof(pair) + pair.first.getSize();
                }
            }
            else if (bucket_ptr->sketch != nullptr)
            {
                total_size += bucket_ptr->sketch->getMemoryUsage();
            }
        }
        return total_size;
    }

    template <typename KeyClass>
    void PromsketchDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("PromsketchDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void PromsketchDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("PromsketchDetector::deserialize is not implemented yet");
        exit(1);
    }
}

#endif

