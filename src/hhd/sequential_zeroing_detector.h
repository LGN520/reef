/*
 * Created on: 2026-04-06.
 *
 * This file defines the HH detector based on IEEE Networking 2020 Sequential zeroing:
 * Online heavy-hitter detection on programmable hardware.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SEQUENTIAL_ZEROING_DETECTOR_H
#define SEQUENTIAL_ZEROING_DETECTOR_H

#include <memory> // unique_ptr
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/cms/sketch_heap.h"

namespace reef
{
    template <typename KeyClass>
    class SequentialZeroingDetector : public BaseDetector<KeyClass>
    {
    public:
        SequentialZeroingDetector();
        virtual ~SequentialZeroingDetector() override;

        void clear();

        virtual void update(const ItemVariant& item_variant) override;

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override;
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override;

        virtual size_t getMemoryUsage() const override;

        virtual void serialize(const std::string& filepath) const override;
        virtual void deserialize(const std::string& filepath) override;
    private:
        const size_t main_capacity_bytes_;

        // 4D array: sketch[instance_num][stage_num][2][width]
        // instance_num = SZ_K + 1 > 2, SZ_K is number of stages in threshold
        // 2 for two partitions (current_part and zero_part)
        std::vector<std::vector<std::vector<std::vector<size_t>>>> sketch_;
        // 4D array: flag[instance_num][stage_num][2][width]
        std::vector<std::vector<std::vector<std::vector<bool>>>> flag_;

        // Time-based sliding window management (reference to ConQuest)
        bool is_start_;
        size_t global_start_time_;
        size_t latest_sub_interval_idx_;

        size_t current_idx_;      // Current instance index
        size_t current_part_;     // Current partition (0 or 1)
        size_t zero_ptr_;         // Zeroing pointer

        static constexpr size_t thresholds_[SZ_STAGE_NUM - 1] = SZ_THRESHOLD;

        std::unique_ptr<reef::SketchHeap<KeyClass>> sketch_heap_ptr_;
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    SequentialZeroingDetector<KeyClass>::SequentialZeroingDetector() : main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getHeapCapacityBytes())
    {
        DEBUG_ASSERT(SZ_K > 1, "SZ_K must be greater than 1");
        DEBUG_ASSERT(SZ_STAGE_NUM > 1, "SZ_STAGE_NUM must be greater than 1");
        const size_t instance_num = SZ_K + 1;
        const size_t stage_num = SZ_STAGE_NUM;
        const size_t width = main_capacity_bytes_ / (instance_num * stage_num * 2 * (sizeof(size_t) + sizeof(bool)));

        // Initialize 4D sketch array with zeros
        sketch_.resize(instance_num);
        for (size_t i = 0; i < instance_num; i++)
        {
            sketch_[i].resize(stage_num);
            for (size_t s = 0; s < stage_num; s++)
            {
                sketch_[i][s].resize(2);
                for (size_t p = 0; p < 2; p++)
                {
                    sketch_[i][s][p].resize(width, 0);
                }
            }
        }

        // Initialize 4D flag array with false
        flag_.resize(instance_num);
        for (size_t i = 0; i < instance_num; i++)
        {
            flag_[i].resize(stage_num);
            for (size_t s = 0; s < stage_num; s++)
            {
                flag_[i][s].resize(2);
                for (size_t p = 0; p < 2; p++)
                {
                    flag_[i][s][p].resize(width, false);
                }
            }
        }

        // Initialize time-based sliding window state
        is_start_ = false;
        global_start_time_ = 0;
        latest_sub_interval_idx_ = 0;

        // Initialize other state variables
        current_idx_ = 0;
        current_part_ = 0;
        zero_ptr_ = 0;

        // Initialize sketch heap for top-k maintenance
        sketch_heap_ptr_ = std::make_unique<reef::SketchHeap<KeyClass>>(CLI::getHeapCapacityBytes());
    }

    template <typename KeyClass>
    SequentialZeroingDetector<KeyClass>::~SequentialZeroingDetector()
    {
    }

    template <typename KeyClass>
    void SequentialZeroingDetector<KeyClass>::clear()
    {
        // Reset all counters to zero
        for (size_t i = 0; i < sketch_.size(); i++)
        {
            for (size_t s = 0; s < sketch_[i].size(); s++)
            {
                for (size_t p = 0; p < sketch_[i][s].size(); p++)
                {
                    for (size_t pos = 0; pos < sketch_[i][s][p].size(); pos++)
                    {
                        sketch_[i][s][p][pos] = 0;
                        flag_[i][s][p][pos] = false;
                    }
                }
            }
        }

        // Reset time-based sliding window state
        is_start_ = false;
        global_start_time_ = 0;
        latest_sub_interval_idx_ = 0;

        // Reset other state variables
        current_idx_ = 0;
        current_part_ = 0;
        zero_ptr_ = 0;

        // Clear the sketch heap
        sketch_heap_ptr_->clear();

        return;
    }

    template <typename KeyClass>
    void SequentialZeroingDetector<KeyClass>::update(const ItemVariant& item_variant)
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
        size_t current_time = item_ptr->getTimestampUsec();

        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        this->updateMinWeight_(weight);

        const size_t instance_num = sketch_.size(); // instance_num = SZ_K + 1
        const size_t width = sketch_[current_idx_][0][current_part_].size();

        // Calculate current sub-interval index (time-based)
        // sub_interval = RecentInterval / SZ_K: each instance covers one sub-interval
        const size_t sub_interval_us = CLI::getRecentInterval() / SZ_K;
        size_t current_sub_interval_idx = 0;
        if (!is_start_)
        {
            is_start_ = true;
            global_start_time_ = current_time;
            current_sub_interval_idx = 0;
        }
        else
        {
            DEBUG_ASSERT(current_time > global_start_time_, "Current time must be larger than global start time");
            current_sub_interval_idx = (current_time - global_start_time_ - 1) / sub_interval_us;
        }

        // Switch to new instance if sub-interval changed
        bool need_switch = false;
        if (current_sub_interval_idx > latest_sub_interval_idx_)
        {
            need_switch = true;
            latest_sub_interval_idx_ = current_sub_interval_idx;
        }

        // When interval changes: switch to new instance first
        // Only switch partition when wrapping around to the first instance (after SZ_K+1 instances)
        if (need_switch)
        {
            current_idx_ = (current_idx_ + 1) % instance_num;
            // Switch partition only when we wrap back to the first instance
            // (after we've used all SZ_K+1 instances in the current partition)
            if (current_idx_ == 0)
            {
                current_part_ = 1 - current_part_;
            }
        }

        // 1. Determine the latest instance and the oldest instance
        // instance_num = SZ_K + 1, so we need to expire the oldest one which is (current_idx - SZ_K)
        const size_t latest_idx = current_idx_;
        const size_t oldest_idx = (current_idx_ + instance_num - SZ_K) % instance_num;

        // 2. Modulo Sketch updating (only write to latest_idx + current_part)
        size_t val = weight;
        const size_t stage_num = SZ_STAGE_NUM;
        for (size_t s = 0; s < stage_num; s++)
        {
            // Each stage uses a different hash function (roundidx + s as seed)
            const uint64_t hash_value = keyptr->hash(CLI::getRoundIdx() + s);
            const size_t pos = hash_value % width;

            size_t& counter_ref = sketch_[latest_idx][s][current_part_][pos];
            counter_ref += val;
            if (s < stage_num - 1 && counter_ref >= thresholds_[s])
            {
                // Threshold reached: clear current stage, promote to next stage
                // Next stage should add 1, not thresholds[s]
                counter_ref = 0;
                flag_[latest_idx][s][current_part_][pos] = 1;
                val = 1;
            }
            else
            {
                val = 0;
                break;
            }
        }

        // --------------------------
        // Sequential Zeroing core
        // --------------------------
        // Zeroing must happen on the opposite partition from what query uses
        // This ensures zeroing doesn't conflict with concurrent queries
        // Query rule: i <= current_idx_ → use current_part_, i > current_idx_ → use 1 - current_part_
        // So zeroing goes to the opposite partition of what query uses
        size_t zero_part;
        if (oldest_idx <= current_idx_)
        {
            // Query uses current_part_, so zeroing on the other partition
            zero_part = 1 - current_part_;
        }
        else
        {
            // Query uses 1 - current_part_, so zeroing on the other partition
            zero_part = current_part_;
        }
        for (size_t s = 0; s < stage_num; s++)
        {
            sketch_[oldest_idx][s][zero_part][zero_ptr_] = 0;
            flag_[oldest_idx][s][zero_part][zero_ptr_] = 0;
        }

        // 4. Advance zeroing pointer
        zero_ptr_ = (zero_ptr_ + 1) % width;

        // Get current frequency of this key and update sketch heap for top-k maintenance
        SingleKeyVariant single_key_variant;
        single_key_variant = *keyptr;
        const size_t freq = getFreq(single_key_variant, current_time);
        sketch_heap_ptr_->updateOrInsert(*keyptr, freq);
    }

    template <typename KeyClass>
    void SequentialZeroingDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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

        // Get top-k objects from sketch heap
        std::vector<KeyClass> tmp_topk_objects;
        sketch_heap_ptr_->getTopK(k, tmp_topk_objects);
        for (size_t i = 0; i < tmp_topk_objects.size(); i++)
        {
            if (is_perf_test || (sketch_heap_ptr_->getFreq(tmp_topk_objects[i]) > this->min_weight_))
            {
                topk_objects_ref.push_back(tmp_topk_objects[i]);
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
    size_t SequentialZeroingDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        UNUSED(lookup_time);

        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        size_t total = 0;
        const size_t instance_num = sketch_.size(); // instance_num = SZ_K + 1
        const size_t stage_num = SZ_STAGE_NUM;

        // We only sum the latest part of SZ_K+1 instances (not both parts of each instance)
        // For instances i <= current_idx_: use current_part_
        // For instances i > current_idx_: use (1 - current_part_)
        for (size_t i = 0; i < instance_num; i++)
        {
            // Determine which partition to use for this instance
            size_t p;
            if (i <= current_idx_)
            {
                p = current_part_;
            }
            else
            {
                p = 1 - current_part_;
            }

            size_t part_sum = 0;
            size_t coeff = 1;

            for (size_t s = 0; s < stage_num; s++)
            {
                // Each stage uses different hash seed (same as in update)
                const uint64_t hash_value = keyptr->hash(CLI::getRoundIdx() + s);
                const size_t width = sketch_[i][s][p].size();
                const size_t pos = hash_value % width;

                const size_t c = sketch_[i][s][p][pos];
                part_sum += c * coeff;

                if (s < stage_num - 1)
                {
                    if (!flag_[i][s][p][pos])
                    {
                        break;
                    }
                    coeff *= thresholds_[s];
                }
            }

            total += part_sum;
        }

        return total;
    }

    template <typename KeyClass>
    size_t SequentialZeroingDetector<KeyClass>::getMemoryUsage() const
    {
        return main_capacity_bytes_ + sketch_heap_ptr_->getSize();
    }

    template <typename KeyClass>
    void SequentialZeroingDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("SequentialZeroingDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void SequentialZeroingDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("SequentialZeroingDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // SEQUENTIAL_ZEROING_DETECTOR_H
