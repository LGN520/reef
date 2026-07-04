/*
 * Created on: 2025-08-12.
 *
 * This file defines the HH detector based on ReefRecento Version 4, including lightweight recent frequency update, delayed admission, and fast eviction.
 * 
 * NOTE: ONLY support fixed-size keys due to the limitation of RecenTo itself.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef REEFRECENTOV4_DETECTOR_H
#define REEFRECENTOV4_DETECTOR_H

#include <cstdint> // uint16_t, uint8_t
#include <memory> // unique_ptr
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/reef/admit_buffer.h"
#include "hhd/reef/perkey_metadata.h"
#include "utils/compare_utils.h"

namespace reef
{
    template <typename KeyClass>
    class Reefrecentov4Detector : public BaseDetector<KeyClass>
    {
    public:
        Reefrecentov4Detector();
        virtual ~Reefrecentov4Detector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        struct PRegister
        {
        public:
            PRegister();

            void clear();

            std::vector<uint8_t> partial_key_counter_;
            uint16_t place_counter_;
        };

        struct Slot
        {
        public:
            Slot();

            void clear();

            std::vector<PRegister> p_registers_; // P-registers for the slot
            PerkeyMetadata f_register_; // F-register for the slot
        };

        struct PosInfo
        {
        public:
            PosInfo();
            PosInfo(const size_t row_idx, const size_t bucket_idx, const size_t preg_idx);
            PosInfo(const PosInfo& other);

            size_t row_idx_;
            size_t bucket_idx_;
            size_t preg_idx_;
        };
        
        std::vector<std::vector<Slot>> recento_array_; // 2D array for RecenTo sketch

        // For delayed admission
        AdmitBuffer<KeyClass> admit_buffer_;

        // For fast eviction
        size_t global_start_time_; // Global start time of the first item
        bool start_conditional_removal; // Whether the conditional removal has started
        size_t untracked_itemcnt_; // Number of arrived items of untracked objects since the last outdated removal
        size_t max_objcnt_; // Maximum number of tracked objects (used for conditional check of outdated removal)
        size_t removal_threshold_; // Just an impl trick (removal_ratio * max_objcnt, while removal_ratio = 10 by default)

        PartialKeyEqual<uint8_t> partial_key_equal_; // For comparing partial keys

        void outdatedRemoval_(const size_t current_time); // Remove outdated HHs if the removal condition is met
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    // struct PRegister

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::PRegister::PRegister()
    {
        partial_key_counter_.clear();
        place_counter_ = 0;
    }

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::PRegister::clear()
    {
        partial_key_counter_.clear();
        place_counter_ = 0;
    }

    // struct Slot

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::Slot::Slot()
    {
        p_registers_.resize(RECENTO_PERSLOT_P_REGCNT, PRegister());
        f_register_ = PerkeyMetadata();
    }

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::Slot::clear()
    {
        for (size_t i = 0; i < p_registers_.size(); i++)
        {
            p_registers_[i].clear();
        }
        f_register_ = PerkeyMetadata();
    }

    // struct PosInfo

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::PosInfo::PosInfo()
    {
        row_idx_ = 0;
        bucket_idx_ = 0;
        preg_idx_ = 0;
    }

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::PosInfo::PosInfo(const size_t row_idx, const size_t bucket_idx, const size_t preg_idx)
    {
        row_idx_ = row_idx;
        bucket_idx_ = bucket_idx;
        preg_idx_ = preg_idx;
    }

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::PosInfo::PosInfo(const PosInfo& other)
    {
        row_idx_ = other.row_idx_;
        bucket_idx_ = other.bucket_idx_;
        preg_idx_ = other.preg_idx_;
    }

    // class Reefrecentov4Detector

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::Reefrecentov4Detector() : admit_buffer_()
    {
        const size_t arraycnt = DEFAULT_RECENTO_ARRAYCNT;
        const size_t width = (CLI::getCapacityBytes() - CLI::getBufferCapacityBytes()) / arraycnt / (KeyClass::getAverageSize() + RECENTO_PERSLOT_P_REGCNT * sizeof(uint16_t) + PerkeyMetadata::getSize());
        recento_array_.resize(arraycnt);
        for (size_t i = 0; i < arraycnt; i++)
        {
            recento_array_[i].resize(width, Slot()); // Initialize each row with empty slots
        }

        // For fast eviction
        global_start_time_ = 0;
        start_conditional_removal = false;
        untracked_itemcnt_ = 0;
        max_objcnt_ = arraycnt * width;
        removal_threshold_ = static_cast<size_t>(CLI::getRemovalRatio() * max_objcnt_);
    }

    template <typename KeyClass>
    Reefrecentov4Detector<KeyClass>::~Reefrecentov4Detector() {}

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Update for conditional removal
        if (global_start_time_ == 0) // First item
        {
            // Update global start time
            global_start_time_ = current_time;
        }
        else if (!start_conditional_removal) // Check if conditional removal has not started
        {
            // Marked started if necessary
            DEBUG_ASSERT(current_time > global_start_time_, "Current time must be larger than global start time");
            if (current_time - global_start_time_ > CLI::getRecentInterval())
            {
                start_conditional_removal = true;
            }
        }

        // Split key into partial keys
        std::vector<std::vector<uint8_t>> partial_keys;
        keyptr->split(RECENTO_PERSLOT_P_REGCNT, partial_keys);

        // Update the underying RecenTo sketch
        bool is_tracked = false;
        size_t first_tracked_table_idx = 0;
        std::vector<PerkeyMetadata> duplicate_metas;
        std::vector<size_t> hash_values(recento_array_.size(), 0); // Used for hash reusing
        std::vector<PosInfo> mismatch_posvec; // Used to delay decaying-based admission
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            // Get hash value of the current row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);
            hash_values[i] = hash_value_for_sketch;

            // Get bucket index in the current row
            const size_t bucket_index = hash_value_for_sketch % recento_array_[i].size();

            // Get the slot in the current row
            Slot& slot_ref = recento_array_[i][bucket_index];
            std::vector<PRegister>& p_registers_ref = slot_ref.p_registers_;
            PerkeyMetadata& f_register_ref = slot_ref.f_register_;

            // Update all p-registers in the slot first
            bool is_replace = false;
            bool is_mismatch = false;
            for (size_t j = 0; j < p_registers_ref.size(); j++)
            {
                const std::vector<uint8_t>& cur_partial_key = partial_keys[j];

                std::vector<uint8_t>& partial_key_counter_ref = p_registers_ref[j].partial_key_counter_;
                uint16_t& place_counter_ref = p_registers_ref[j].place_counter_;

                if (partial_key_equal_(partial_key_counter_ref, cur_partial_key)) // Match the partial key
                {
                    if (static_cast<size_t>(place_counter_ref) + weight * RECENTO_INC > 0xffff) // Counter overflow
                    {
                        place_counter_ref = 0xffff; // Set to max value
                    }
                    else
                    {
                        place_counter_ref += static_cast<uint16_t>(weight * RECENTO_INC);
                    }
                }
                else if (place_counter_ref == 0) // Empty p register -> admit the partial key by replacement
                {
                    partial_key_counter_ref = cur_partial_key;
                    
                    // NOTE: NOT change place_counter_ref

                    is_replace = true; // Mark that there is a replacement
                }
                else // Mismatch the partial key
                {
                    // Delay the decaying-based admission control
                    mismatch_posvec.push_back(PosInfo(i, bucket_index, j));

                    is_mismatch = true; // Mark that there is a mismatch
                }
            }

            // NOTE: if is_mismatch = true, f_register will not track metadata of current key, i.e., is_current_tracked must be true -> f_register will not be updated or initialized and duplicate_metas will not be affected

            // Update f-register in the slot
            bool is_current_tracked = false;
            if (!is_replace && !is_mismatch) // Fully match the key
            {
                f_register_ref.update(weight, current_time);

                is_current_tracked = true;
            }
            else if (is_replace)
            {
                f_register_ref = PerkeyMetadata(); // Reset f-register

                if (!is_mismatch) // Track the key currently
                {
                    f_register_ref = PerkeyMetadata(1, 0, current_time, static_cast<double>(weight));

                    is_current_tracked = true;
                }
            }
            else // Mismatch the key -> NOT change f-register
            {
                // Do nothing
            }

            // Check if the key is duplicately tracked in the slot
            if (is_current_tracked)
            {
                if (is_tracked) // Tracked in previous hashtables
                {
                    // Update duplicate count if necessary
                    if (f_register_ref.getWeightSum() > RECENTO_FIX_THRESHOLD)
                    {
                        duplicate_metas.push_back(f_register_ref);
                    }

                    // Clear the duplicate instance
                    slot_ref.clear();
                }
                else // The first tracked
                {
                    is_tracked = true;
                    first_tracked_table_idx = i;
                }
            }
        }

        // Recirculation if necessary
        if (duplicate_metas.size() > 0) // Update the slot in the first-tracked table
        {
            DEBUG_ASSERT(is_tracked, "Recirculation should be triggered only when the key is tracked in the sketch");
            DEBUG_ASSERT(first_tracked_table_idx < recento_array_.size(), "First tracked table index is out of bounds");

            // Get hash value of the first-tracked row
            const uint64_t hash_value_for_sketch = hash_values[first_tracked_table_idx];

            // Get bucket index in the first-tracked row
            const size_t bucket_index = hash_value_for_sketch % recento_array_[first_tracked_table_idx].size();

            // Get the slot in the first-tracked row
            Slot& slot_ref = recento_array_[first_tracked_table_idx][bucket_index];
            std::vector<PRegister>& p_registers_ref = slot_ref.p_registers_;
            PerkeyMetadata& f_register_ref = slot_ref.f_register_;

            // Sum duplicate metadatas
            size_t duplicate_weight_sum = 0;
            PerkeyMetadata duplicate_aggmeta;
            for (size_t i = 0; i < duplicate_metas.size(); i++)
            {
                duplicate_weight_sum += duplicate_metas[i].getWeightSum();
                duplicate_aggmeta.update(duplicate_metas[i]);
            } 

            // Update placement counters in each p-register of the first-tracked row
            for (size_t j = 0; j < p_registers_ref.size(); j++)
            {
                uint16_t& place_counter_ref = p_registers_ref[j].place_counter_;
                if (static_cast<size_t>(place_counter_ref) + duplicate_weight_sum * RECENTO_INC > 0xffff) // Counter overflow
                {
                    place_counter_ref = 0xffff; // Set to max value
                }
                else
                {
                    place_counter_ref += static_cast<uint16_t>(duplicate_weight_sum * RECENTO_INC);
                }
            }

            // Update f-register of the first-tracked row
            f_register_ref.update(duplicate_aggmeta);
        }

        // (Delayed) decaying-based admission control if necessary
        if (mismatch_posvec.size() > 0) // Mismatched p register exists
        {
            // NOTE: key.hash() uses CLI::round_index_ as the hash seed by default
            const bool hash_reuse = true;
            const size_t hash_value_for_hashtable = hash_values[0];

            // Get the latest rfreq aggregated in the admit buffer
            typename AdmitBuffer<KeyClass>::UntrackedMetadataTable::Iterator admit_buffer_iter = admit_buffer_.find(*keyptr, hash_reuse, hash_value_for_hashtable);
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

            // Get the max rfreq of victims in mismatched buckets
            size_t max_victim_rfreq = 0;
            for (size_t i = 0; i < mismatch_posvec.size(); i++)
            {
                const Slot& tmp_slot = recento_array_[mismatch_posvec[i].row_idx_][mismatch_posvec[i].bucket_idx_];
                 const size_t tmp_victim_rfreq = tmp_slot.f_register_.getRecentFrequency(current_time);
                if (tmp_victim_rfreq > max_victim_rfreq)
                {
                    max_victim_rfreq = tmp_victim_rfreq;
                }
            }

            // Check admission condition
            if (new_rfreq > max_victim_rfreq)
            {
                // Remove the new key from the admit buffer
                PerkeyMetadata new_perkey_metadata;
                admit_buffer_.remove(admit_buffer_iter, new_perkey_metadata);

                // Get aggregated weight
                const size_t agg_weight = new_perkey_metadata.getWeightSum();

                // Trigger decaying for each mismatched p register
                for (size_t i = 0; i < mismatch_posvec.size(); i++)
                {
                    Slot& tmp_slot_ref = recento_array_[mismatch_posvec[i].row_idx_][mismatch_posvec[i].bucket_idx_];
                    PRegister& tmp_preg_ref = tmp_slot_ref.p_registers_[mismatch_posvec[i].preg_idx_];
                    uint16_t& tmp_place_counter_ref = tmp_preg_ref.place_counter_;

                    if (tmp_place_counter_ref >= agg_weight)
                    {
                        tmp_place_counter_ref -= agg_weight;
                    }
                    else
                    {
                        tmp_place_counter_ref = 0;
                    }
                }
            }
        }

        // Update for conditional removal
        // !is_tracked &&
        if (start_conditional_removal) // Conditional removal has started
        {
            untracked_itemcnt_ += 1;
        }

        // Conditional removal for fast eviction
        if (untracked_itemcnt_ >= removal_threshold_) // Removal condition
        {   
            outdatedRemoval_(current_time);

            untracked_itemcnt_ = 0;
        }

        return;
    }

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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

        // Get all key-rfreq pairs from the underlying RecenTo sketch
        std::vector<std::pair<KeyClass, size_t>> key_rfreq_pairs;
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            for (size_t j = 0; j < recento_array_[i].size(); j++)
            {
                const Slot& slot = recento_array_[i][j];
                const std::vector<PRegister>& p_registers = slot.p_registers_;
                const PerkeyMetadata& f_register = slot.f_register_;

                // Check if any key is tracked in the slot
                if (p_registers[0].partial_key_counter_.size() == 0)
                {
                    // No key is tracked in the slot
                    continue;
                }

                // Merge partial keys into a full key
                std::vector<std::vector<uint8_t>> partial_keys;
                for (size_t p_register_idx = 0; p_register_idx < p_registers.size(); p_register_idx++)
                {
                    const PRegister& p_register = p_registers[p_register_idx];
                    partial_keys.push_back(p_register.partial_key_counter_);
                }
                KeyClass cur_key;
                cur_key.merge(partial_keys);

                // Get rfreq
                const size_t latest_rfreq = f_register.getRecentFrequency(lookup_time); // NOTE: offline query does not care about rfreq recalculation

                // Add into key-freq pairs
                key_rfreq_pairs.emplace_back(cur_key, latest_rfreq);
            }
        }

        // Sort key-freq pairs by frequency in descending order (consider keys if with equal rfreqs)
        std::sort(key_rfreq_pairs.begin(), key_rfreq_pairs.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        for (size_t i = 0; i < k && i < key_rfreq_pairs.size(); i++)
        {
            if (is_perf_test || key_rfreq_pairs[i].second > this->min_weight_)
            {
                const KeyClass& key = key_rfreq_pairs[i].first;
                topk_objects_ref.push_back(key);
                key_set_ref.insert(key);
            }
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");
        
        return;
    }

    template <typename KeyClass>
    size_t Reefrecentov4Detector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Check hashed slots in RecenTo sketch
        size_t rfreq = 0;
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            // Get hash value of the current row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

            // Get bucket index in the current row
            const size_t bucket_index = hash_value_for_sketch % recento_array_[i].size();

            // Get the slot in the current row
            const Slot& slot = recento_array_[i][bucket_index];
            const std::vector<PRegister>& p_registers = slot.p_registers_;
            const PerkeyMetadata& f_register = slot.f_register_;

            // Merge partial keys into a full key
            std::vector<std::vector<uint8_t>> partial_keys;
            for (size_t p_register_idx = 0; p_register_idx < p_registers.size(); p_register_idx++)
            {
                const PRegister& p_register = p_registers[p_register_idx];
                partial_keys.push_back(p_register.partial_key_counter_);
            }
            KeyClass cur_key;
            cur_key.merge(partial_keys);

            if (cur_key == *keyptr)
            {
                rfreq = f_register.getRecentFrequency(lookup_time);
                break; // Found the key in the underlying sketch
            }
        }

        return rfreq;
    }

    template <typename KeyClass>
    size_t Reefrecentov4Detector<KeyClass>::getMemoryUsage() const
    {
        return recento_array_.size() * recento_array_[0].size() * (KeyClass::getAverageSize() + RECENTO_PERSLOT_P_REGCNT * sizeof(uint16_t) + PerkeyMetadata::getSize());
    }

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("Reefrecentov4Detector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("Reefrecentov4Detector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void Reefrecentov4Detector<KeyClass>::outdatedRemoval_(const size_t current_time)
    {
        // Enumerate all tracked objects to remove outdated HHs with rfreq = 0
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            for (size_t j = 0; j < recento_array_[i].size(); j++)
            {
                // Calculate the latest rfreq
                Slot& slot_ref = recento_array_[i][j];
                PerkeyMetadata& f_register_ref = slot_ref.f_register_;
                size_t latest_rfreq = f_register_ref.getRecentFrequency(current_time);

                if (latest_rfreq == 0) // Latest rfreq is 0, directly remove the outdated HH
                {
                    slot_ref.clear(); // Clear p registers and f register
                }
                else // Otherwise, update cached rfreq
                {
                    // TODO: Do nothing for now unless cache rfreqs
                }
            }
        }

        return;
    }
} // namespace reef

#endif // REEFRECENTOV4_DETECTOR_H
