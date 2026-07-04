/*
 * Created on: 2026-04-08.
 *
 * This file defines the HH detector based on ACM SIGMETRICS 2017 Memento:
 * Efficient sketches for distributed heavy hitter detection.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef MEMENTO_DETECTOR_H
#define MEMENTO_DETECTOR_H

#include <memory> // unique_ptr
#include <vector> // vector
#include <queue> // queue
#include <list> // list

#include "hhd/base_detector.h"
#include "hhd/sps/CompactSpaceSaving.h"

namespace reef
{
    template <typename KeyClass>
    class MementoDetector : public BaseDetector<KeyClass>
    {
    public:
        MementoDetector();
        virtual ~MementoDetector() override;

        void clear();

        virtual void update(const ItemVariant& item_variant) override;

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override;
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override;

        virtual size_t getMemoryUsage() const override;

        virtual void serialize(const std::string& filepath) const override;
        virtual void deserialize(const std::string& filepath) override;
    private:
        size_t main_capacity_bytes_;

        size_t main_size_;       // Current memory usage in bytes (only count B_ and b_)

        size_t W_;              // Sliding window size in packets = recent_interval (us) * flow_rate (packets/us)
        double epsilon_;         // Error guarantee = MEMENTO_EPSILON
        size_t spsKeycnt_;               // Number of keys for SpaceSaving = ceil(4 / epsilon)
        size_t block_size_;      // Number of packets per block = W / spsKeycnt_
        double tau_;             // Sampling probability = 4 / (W * epsilon^2)
        size_t M_;               // Packet counter modulo W

        std::unordered_map<KeyClass, size_t, KeyHash> B_;  // Overflow block count per flow

        std::queue<std::list<KeyClass>> b_;  // FIFO of blocks (push_back + pop_front), each block is a list of flows

        std::unique_ptr<sps::CompactSpaceSaving<KeyClass>> y_;  // CompactSpaceSaving for counting

        std::uniform_real_distribution<double> dist_;  // Uniform distribution [0, 1) for sampling
        std::mt19937_64 rng_;  // 64-bit Mersenne Twister random number generator

        void windowUpdate();
        void flushNewFrame();
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string
#include <cmath> // ceil

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"
#include <random>

namespace reef
{
    template <typename KeyClass>
    MementoDetector<KeyClass>::MementoDetector()
    {
        const double flow_rate = CLI::getFlowRate();
        DEBUG_ASSERT(flow_rate > 0, "Flow rate must be greater than 0");

        // Calculate and dump W_ and tau_
        W_ = static_cast<size_t>(static_cast<double>(CLI::getRecentInterval()) * flow_rate / static_cast<double>(US_PERSECOND));
        tau_ = MEMENTO_TAU;
        std::ostringstream oss;
        oss << "[MementoDetector] W: " << W_ << ", tau: " << tau_;
        if (tau_ > 1.0)
        {
            tau_ = 1.0;
            oss << " (tau limit to 1.0)";
        }
        reef::Logger::dumpNormalMsg(oss.str());
        oss.clear();
        oss.str("");
        DEBUG_ASSERT(tau_ > 0, "tau must be greater than 0");

        // Calculate and dump epsilon_ from tau: epsilon = 2 / sqrt(W * tau)
        epsilon_ = 2.0 / std::sqrt(static_cast<double>(W_) * tau_);
        oss << "epsilon: " << epsilon_;

        // Calculate and dump spsKeyCnt_
        const size_t avg_key_size = KeyClass::getAverageSize();
        spsKeycnt_ = static_cast<size_t>(std::ceil(4.0 / epsilon_));
        oss << ", spsKeycnt: " << spsKeycnt_;
        if (spsKeycnt_ * avg_key_size > static_cast<size_t>(CLI::getCapacityBytes() * MEMENTO_SPS_MAX_RATIO))
        {
            spsKeycnt_ = static_cast<size_t>(static_cast<double>(CLI::getCapacityBytes()) * MEMENTO_SPS_MAX_RATIO / static_cast<double>(avg_key_size));
            oss << " (limit to " << spsKeycnt_ << ")";
        }
        reef::Logger::dumpNormalMsg(oss.str());
        oss.clear();
        oss.str("");
        DEBUG_ASSERT(spsKeycnt_ > 0, "spsKeycnt_ must be greater than 0");

        // Calculate and dump block_size_
        block_size_ = W_ / spsKeycnt_;
        oss << "block_size: " << block_size_;
        if (block_size_ < 1)
        {
            block_size_ = 1;
            oss << " (limit to 1)";
        }
        reef::Logger::dumpNormalMsg(oss.str());
        oss.clear();
        oss.str("");

        DEBUG_ASSERT(CLI::getCapacityBytes() > spsKeycnt_ * avg_key_size, "Capacity bytes must be greater than spsKeycnt_ * avg_key_size");
        main_capacity_bytes_ = CLI::getCapacityBytes() - avg_key_size * spsKeycnt_;
        size_t sps_capacity_bytes = avg_key_size * spsKeycnt_;
        
        dist_ = std::uniform_real_distribution<double>(0.0, 1.0);
        rng_.seed(static_cast<uint64_t>(CLI::getRoundIdx()));

        main_size_ = 0;
        M_ = 0;

        B_.clear();

        while (!b_.empty())
        {
            b_.pop();
        }

        for (size_t i = 0; i <= spsKeycnt_; ++i)
        {
            b_.push(std::list<KeyClass>());
        }

        y_ = std::make_unique<sps::CompactSpaceSaving<KeyClass>>(sps_capacity_bytes);

        oss << "[MementoDetector] main_capacity_bytes_: " << main_capacity_bytes_ << " bytes, W: " << W_ << ", spsKeycnt: " << spsKeycnt_ << ", block_size: " << block_size_ << ", tau: " << tau_;
        reef::Logger::dumpNormalMsg(oss.str());
    }

    template <typename KeyClass>
    MementoDetector<KeyClass>::~MementoDetector()
    {
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::clear()
    {
        M_ = 0;
        B_.clear();

        while (!b_.empty())
        {
            b_.pop();
        }

        for (size_t i = 0; i <= spsKeycnt_; ++i)
        {
            b_.push(std::list<KeyClass>());
        }

        main_size_ = 0;
        y_->clear();

        return;
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::flushNewFrame()
    {
        y_->clear();
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::windowUpdate()
    {
        if (M_ == 0)
        {
            flushNewFrame();
        }

        if (M_ % block_size_ == 0)
        {
            std::list<KeyClass> popped_block = b_.front();
            b_.pop(); // pop_front
            for (KeyClass& key : popped_block)
            {
                size_t removed_list_size = key.getSize();
                DEBUG_ASSERT(main_size_ >= removed_list_size, "main_size_ underflow when popping entire block");
                main_size_ -= removed_list_size;

                auto it = B_.find(key);
                if (it != B_.end())
                {
                    DEBUG_ASSERT(it->second > 0, "Count should be greater than 0 before decrement when popping block");
                    it->second -= 1;
                    if (it->second == 0)
                    {
                        size_t removed_size = key.getSize() + sizeof(size_t);
                        DEBUG_ASSERT(main_size_ >= removed_size, "main_size_ underflow when removing from B_ after popping entire block");
                        main_size_ -= removed_size;
                        B_.erase(it);
                    }
                }
            }
            b_.push(std::list<KeyClass>()); // push_back
        }

        std::list<KeyClass>& oldest_block = b_.front(); // tail block
        if (!oldest_block.empty())
        {
            KeyClass old_id = oldest_block.front();
            oldest_block.pop_front();

            size_t removed_list_size = old_id.getSize();
            DEBUG_ASSERT(main_size_ >= removed_list_size, "main_size_ underflow when removing from list in windowUpdate");
            main_size_ -= removed_list_size;

            auto it = B_.find(old_id);
            if (it != B_.end())
            {
                DEBUG_ASSERT(it->second > 0, "Count should be greater than 0 before decrement in windowUpdate");
                it->second -= 1;
                if (it->second == 0)
                {
                    size_t removed_size = old_id.getSize() + sizeof(size_t);
                    DEBUG_ASSERT(main_size_ >= removed_size, "main_size_ underflow when removing from B_ in windowUpdate");
                    main_size_ -= removed_size;
                    B_.erase(it);
                }
            }
        }
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::update(const ItemVariant& item_variant)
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
        // size_t current_time = item_ptr->getTimestampUsec();

        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        this->updateMinWeight_(weight);

        M_ = (M_ + 1) % W_;
        windowUpdate();

        double r = dist_(rng_);
        if (r <= tau_)
        {
            y_->update(*keyptr, weight);
            size_t cnt = y_->estimate(*keyptr);
            if (cnt % block_size_ == 0)
            {
                std::list<KeyClass>& latest_block = b_.back(); // head block
                auto it = B_.find(*keyptr);
                if (it == B_.end())
                {
                    size_t added_size = keyptr->getSize() + sizeof(size_t); // B_ entry: key + count
                    main_size_ += added_size;
                }
                B_[*keyptr] = it != B_.end() ? it->second + 1 : 1;

                size_t added_list_size = keyptr->getSize(); // b_ list entry
                main_size_ += added_list_size;
                latest_block.push_back(*keyptr);

                while (main_size_ > main_capacity_bytes_)
                {
                    bool found_non_empty = false;
                    while (!b_.empty())
                    {
                        std::list<KeyClass>& oldest_block = b_.front();
                        if (!oldest_block.empty())
                        {
                            found_non_empty = true;
                            KeyClass old_id = oldest_block.front();
                            oldest_block.pop_front();

                            size_t removed_list_size = old_id.getSize(); // b_ list entry
                            DEBUG_ASSERT(main_size_ >= removed_list_size, "main_size_ underflow when removing from list");
                            main_size_ -= removed_list_size;

                            auto old_it = B_.find(old_id);
                            DEBUG_ASSERT(old_it != B_.end(), "Old key should exist in B_");
                            DEBUG_ASSERT(old_it->second > 0, "Count should be greater than 0 before decrement");
                            old_it->second -= 1;
                            if (old_it->second == 0)
                            {
                                size_t removed_size = old_id.getSize() + sizeof(size_t);
                                DEBUG_ASSERT(main_size_ >= removed_size, "main_size_ underflow when removing from B_");
                                main_size_ -= removed_size;
                                B_.erase(old_it);
                            }
                            break;
                        }
                    }
                    DEBUG_ASSERT(found_non_empty, "No non-empty block found when memory exceeds capacity");
                }
            }
        }

        return;
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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

        std::unordered_set<KeyClass, KeyHash> all_keys;

        std::vector<KeyClass> y_keys;
        y_->getAllKeys(y_keys);
        for (const KeyClass& key : y_keys)
        {
            all_keys.insert(key);
        }

        for (const auto& pair : B_)
        {
            all_keys.insert(pair.first);
        }

        std::vector<std::pair<size_t, KeyClass>> freq_key_vec;
        for (const KeyClass& key : all_keys)
        {
            size_t freq = getFreq(KeyClass(key), lookup_time);
            if (is_perf_test || freq > this->min_weight_)
            {
                freq_key_vec.emplace_back(freq, key);
            }
        }

        std::sort(freq_key_vec.begin(), freq_key_vec.end(), std::greater<std::pair<size_t, KeyClass>>());

        size_t count = 0;
        for (const auto& pair : freq_key_vec)
        {
            if (count >= k)
                break;
            topk_objects_ref.push_back(pair.second);
            key_set_ref.insert(pair.second);
            count++;

            // // [DEBUG] dump top-count key
            // std::ostringstream oss;
            // oss << "[getTopK] top-" << count << " key " << pair.second.getKeystr() << ", freq = " << pair.first;
            // reef::Logger::dumpNormalMsg(oss.str());
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");

        return;
    }

    template <typename KeyClass>
    size_t MementoDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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

        size_t block_cnt = 0;
        auto it = B_.find(*keyptr);
        if (it != B_.end())
        {
            block_cnt = it->second;
        }

        size_t cnt = y_->estimate(*keyptr);
        size_t rem = cnt % block_size_;

        // Optimize estimation formula
        double estimate = 0.0;
        if (block_cnt == 0) {
            // NOTE: if block_cnt equals 0, it means that the given key has never achieved block_size in the current sliding window -> no need to consider block_cnt and block_size
            estimate = static_cast<double>(rem) / tau_;
        } else {
            estimate = (static_cast<double>(block_size_) * (static_cast<double>(block_cnt) + 2.0) + static_cast<double>(rem)) / tau_;
        }

        // // [DEBUG] dump block_size_, block_cnt, cnt, rem, and tau_
        // std::ostringstream oss;
        // oss << "[getFreq] key " << keyptr->getKeystr() << ": block_size_ = " << block_size_ << ", block_cnt = " << block_cnt << ", cnt = " << cnt << ", rem = " << rem << ", tau_ = " << tau_ << ", estimate = " << estimate;
        // reef::Logger::dumpNormalMsg(oss.str());

        return static_cast<size_t>(estimate);
    }

    template <typename KeyClass>
    size_t MementoDetector<KeyClass>::getMemoryUsage() const
    {
        return main_size_ + y_->calculate_total_memory();
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("MementoDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void MementoDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("MementoDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // MEMENTO_DETECTOR_H
