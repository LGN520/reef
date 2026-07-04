/*
 * Created on: 2025-07-24.
 *
 * This file defines the HH detector based on CoNEXT'19 ConQuest.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef CONQUEST_DETECTOR_H
#define CONQUEST_DETECTOR_H

#include <memory> // unique_ptr
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/cms_detector.h"

namespace reef
{
    template <typename KeyClass>
    class ConquestDetector : public BaseDetector<KeyClass>
    {
    public:
        ConquestDetector();
        virtual ~ConquestDetector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        std::vector<std::unique_ptr<CmsDetector<KeyClass>>> snapshot_ptrs_; // Per-window CMS detector for ConQuest

        // Used to locate and manage snapshots
        bool is_start_;
        size_t global_start_time_;
        size_t latest_interval_idx_;
        std::vector<bool> is_dirty_;
    };
} // namespace reef

#include <algorithm> // sort
#include <functional> // greater
#include <map> // multimap
#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "key/key_factory.h"
#include "key/key_set_factory.h"
#include "utils/compare_utils.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    ConquestDetector<KeyClass>::ConquestDetector()
    {
        const size_t sliding_window_count = CLI::getSlidingWindowCount();
        const size_t total_capacity_bytes = CLI::getCapacityBytes();
        const size_t heap_capacity_bytes = CLI::getHeapCapacityBytes();

        const size_t per_snapshot_main_capacity_bytes = (total_capacity_bytes - heap_capacity_bytes) / sliding_window_count;
        const size_t per_snapshot_heap_capacity_bytes = heap_capacity_bytes / sliding_window_count;

        for (size_t i = 0; i < sliding_window_count; i++)
        {
            snapshot_ptrs_.push_back(std::make_unique<CmsDetector<KeyClass>>(per_snapshot_main_capacity_bytes, per_snapshot_heap_capacity_bytes));
        }

        is_start_ = false;
        global_start_time_ = 0;
        latest_interval_idx_ = 0;
        for (size_t i = 0; i < sliding_window_count; i++)
        {
            is_dirty_.push_back(false);
        }
    }

    template <typename KeyClass>
    ConquestDetector<KeyClass>::~ConquestDetector()
    {
        // NOTE: snapshot_ptrs_ will be automatically deleted when going out of scope
    }

    template <typename KeyClass>
    void ConquestDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Calculate interval index
        size_t current_interval_idx = 0;
        if (!is_start_) // The first item
        {
            is_start_ = true;
            global_start_time_ = current_time;

            current_interval_idx = 0;
        }
        else
        {
            DEBUG_ASSERT(current_time > global_start_time_, "Current time must be larger than global start time");
            current_interval_idx = (current_time - global_start_time_ - 1) / CLI::getRecentInterval();
        }

        // Update latest interval index if necessary
        if (current_interval_idx > latest_interval_idx_)
        {
            // Mark the snapshot of the previously latest interval as dirty
            const size_t prev_snapshot_idx = latest_interval_idx_ % snapshot_ptrs_.size();
            if (!is_dirty_[prev_snapshot_idx])
            {
                is_dirty_[prev_snapshot_idx] = true;
            }

            latest_interval_idx_ = current_interval_idx;
        }
        
        // Locate current snapshot
        const size_t current_snapshot_idx = current_interval_idx % snapshot_ptrs_.size();
        DEBUG_ASSERT(snapshot_ptrs_[current_snapshot_idx] != nullptr, "Snapshot pointer must not be null");

        // Clear the snapshot if it is dirty
        if (is_dirty_[current_snapshot_idx])
        {
            snapshot_ptrs_[current_snapshot_idx]->clear();
            is_dirty_[current_snapshot_idx] = false;
        }

        // Update current snapshot
        snapshot_ptrs_[current_snapshot_idx]->update(item_variant);

        return;
    }

    template <typename KeyClass>
    void ConquestDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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

        // Check if need to aggregate flow sizes (ONLY if lookup time is inside an interval)
        bool need_aggregate = false;
        DEBUG_ASSERT(lookup_time > global_start_time_, "Lookup time must be larger than global start time");
        const size_t lookup_interval_idx = (lookup_time - global_start_time_ - 1) / CLI::getRecentInterval();
        if (lookup_interval_idx >= 1 && ((lookup_time - global_start_time_) % CLI::getRecentInterval()) != 0)
        {
            need_aggregate = true;
        }

        // Get lookup snapshot index
        // NOTE: lookup_time is NOT used by CMS
        const size_t lookup_snapshot_idx = lookup_interval_idx % snapshot_ptrs_.size();
        if (!need_aggregate) // Only check lookup_snapshot_idx
        {
            DEBUG_ASSERT(snapshot_ptrs_[lookup_snapshot_idx] != nullptr, "Snapshot pointer must not be null");
            snapshot_ptrs_[lookup_snapshot_idx]->getTopK(k, multi_key_variant_ref, key_set_variant_ref, lookup_time, is_perf_test); // Consider key with equal rfreqs
        }
        else // Check both lookup_snapshot_idx and prev_snapshot_idx
        {
            // Get top-k from lookup snapshot first
            MultiKeyVariant lookup_multi_key_variant;
            KeyFactory::initMultiKey(lookup_multi_key_variant);
            KeySetVariant lookup_key_set_variant;
            KeySetFactory::initKeySet(lookup_key_set_variant);
            snapshot_ptrs_[lookup_snapshot_idx]->getTopK(k, lookup_multi_key_variant, lookup_key_set_variant, lookup_time, is_perf_test); // Consider key with equal rfreqs 

            // Get top-k from previous snapshot
            const size_t prev_snapshot_idx = (lookup_snapshot_idx == 0) ? snapshot_ptrs_.size() - 1 : lookup_snapshot_idx - 1;
            MultiKeyVariant prev_multi_key_variant;
            KeyFactory::initMultiKey(prev_multi_key_variant);
            KeySetVariant prev_key_set_variant;
            KeySetFactory::initKeySet(prev_key_set_variant);
            snapshot_ptrs_[prev_snapshot_idx]->getTopK(k, prev_multi_key_variant, prev_key_set_variant, lookup_time, is_perf_test); // Consider key with equal rfreqs

            // Sort top-k objects from both snapshots (ascending order by rfreqs; consider keys if with equal rfreqs)
            std::vector<std::pair<KeyClass, size_t>> key_rfreq_vec;
            key_rfreq_vec.reserve(2 * k);
            std::vector<KeyClass>* lookup_topk_objects_ptr = std::get_if<std::vector<KeyClass>>(&lookup_multi_key_variant);
            const std::vector<KeyClass>& lookup_topk_objects = *lookup_topk_objects_ptr;
            for (size_t i = 0; i < lookup_topk_objects.size(); i++)
            {
                const KeyClass& tmp_key = lookup_topk_objects[i];
                const size_t tmp_freq = snapshot_ptrs_[lookup_snapshot_idx]->getFreq(tmp_key, lookup_time);
                key_rfreq_vec.push_back(std::make_pair(tmp_key, tmp_freq));
            }
            std::vector<KeyClass>* previous_topk_objects_ptr = std::get_if<std::vector<KeyClass>>(&prev_multi_key_variant);
            const std::vector<KeyClass>& previous_topk_objects = *previous_topk_objects_ptr;
            for (size_t i = 0; i < previous_topk_objects.size(); i++)
            {
                const KeyClass& tmp_key = previous_topk_objects[i];
                const size_t tmp_freq = snapshot_ptrs_[prev_snapshot_idx]->getFreq(tmp_key, lookup_time);
                key_rfreq_vec.push_back(std::make_pair(tmp_key, tmp_freq));
            }
            std::sort(key_rfreq_vec.begin(), key_rfreq_vec.end(), KeyIntGreater<KeyClass, size_t>());

            // Merge into the final top-k vector and key set
            for (size_t i = 0; i < key_rfreq_vec.size() && topk_objects_ref.size() < k; i++)
            {
                const KeyClass& tmp_key = key_rfreq_vec[i].first;
                if (is_perf_test || (key_rfreq_vec[i].second > this->min_weight_))
                {
                    topk_objects_ref.push_back(tmp_key);
                }
            }
            for (size_t i = 0; i < topk_objects_ref.size(); i++)
            {
                key_set_ref.insert(topk_objects_ref[i]);
            }
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");
        
        return;
    }

    template <typename KeyClass>
    size_t ConquestDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Locate lookup snapshot index
        DEBUG_ASSERT(lookup_time > global_start_time_, "Lookup time must be larger than global start time");
        const size_t lookup_interval_idx = (lookup_time - global_start_time_ - 1) / CLI::getRecentInterval();
        const size_t lookup_snapshot_idx = lookup_interval_idx % snapshot_ptrs_.size();

        // Get freq from the corresponding snapshot
        DEBUG_ASSERT(snapshot_ptrs_[lookup_snapshot_idx] != nullptr, "Snapshot pointer must not be null");
        size_t freq = snapshot_ptrs_[lookup_snapshot_idx]->getFreq(single_key_variant, lookup_time);

        return freq;
    }

    template <typename KeyClass>
    size_t ConquestDetector<KeyClass>::getMemoryUsage() const
    {
        size_t total_size = 0;
        for (size_t i = 0; i < snapshot_ptrs_.size(); i++)
        {
            DEBUG_ASSERT(snapshot_ptrs_[i] != nullptr, "Snapshot pointer must not be null");
            total_size += snapshot_ptrs_[i]->getMemoryUsage();
        }
        return total_size;
    }

    template <typename KeyClass>
    void ConquestDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("ConquestDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void ConquestDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("ConquestDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // CONQUEST_DETECTOR_H
