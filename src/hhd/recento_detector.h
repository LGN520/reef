/*
 * Created on: 2025-07-16.
 *
 * This file defines the HH detector based on CoNEXT'24 RecenTo.
 * 
 * NOTE: refer to the original paper of RecenTo and https://github.com/aviacoh/RecenTo_p4_code/blob/master/RecenTo.p4.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef RECENTO_DETECTOR_H
#define RECENTO_DETECTOR_H

#include <cstdint> // uint16_t, uint8_t
#include <memory> // unique_ptr
#include <vector> // vector

#include "hhd/base_detector.h"
#include "utils/compare_utils.h"

namespace reef
{
    template <typename KeyClass>
    class RecentoDetector : public BaseDetector<KeyClass>
    {
    public:
        RecentoDetector();
        virtual ~RecentoDetector() override;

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
            size_t f_register_; // F-register for the slot
        };

        std::vector<std::vector<Slot>> recento_array_; // 2D array for RecenTo sketch

        PartialKeyEqual<uint8_t> partial_key_equal_; // For comparing partial keys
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
    RecentoDetector<KeyClass>::PRegister::PRegister()
    {
        partial_key_counter_.clear();
        place_counter_ = 0;
    }

    template <typename KeyClass>
    void RecentoDetector<KeyClass>::PRegister::clear()
    {
        partial_key_counter_.clear();
        place_counter_ = 0;
    }

    // struct Slot

    template <typename KeyClass>
    RecentoDetector<KeyClass>::Slot::Slot()
    {
        p_registers_.resize(RECENTO_PERSLOT_P_REGCNT, PRegister());
        f_register_ = 0;
    }

    template <typename KeyClass>
    void RecentoDetector<KeyClass>::Slot::clear()
    {
        for (size_t i = 0; i < p_registers_.size(); i++)
        {
            p_registers_[i].clear();
        }
        f_register_ = 0;
    }

    // class RecentoDetector

    template <typename KeyClass>
    RecentoDetector<KeyClass>::RecentoDetector()
    {
        const size_t arraycnt = CLI::getRecentoArraycnt();
        const size_t width = CLI::getCapacityBytes() / arraycnt / (KeyClass::getAverageSize() + RECENTO_PERSLOT_P_REGCNT * sizeof(uint16_t) + sizeof(size_t));
        recento_array_.resize(arraycnt);
        for (size_t i = 0; i < arraycnt; i++)
        {
            recento_array_[i].resize(width, Slot()); // Initialize each row with empty slots
        }
    }

    template <typename KeyClass>
    RecentoDetector<KeyClass>::~RecentoDetector() {}

    template <typename KeyClass>
    void RecentoDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Split key into partial keys
        std::vector<std::vector<uint8_t>> partial_keys;
        keyptr->split(RECENTO_PERSLOT_P_REGCNT, partial_keys);
        std::ostringstream oss;
        oss << "number of partial keys " << partial_keys.size() << " != RECENTO_PERSLOT_P_REGCNT " << RECENTO_PERSLOT_P_REGCNT;
        DEBUG_ASSERT(partial_keys.size() != RECENTO_PERSLOT_P_REGCNT, oss.str());

        // Update RecenTo sketch
        bool is_tracked = false;
        size_t first_tracked_table_idx = 0;
        std::vector<size_t> duplicate_weights;
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            // Get hash value of the current row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

            // Get bucket index in the current row
            const size_t bucket_index = hash_value_for_sketch % recento_array_[i].size();

            // Get the slot in the current row
            Slot& slot_ref = recento_array_[i][bucket_index];
            std::vector<PRegister>& p_registers_ref = slot_ref.p_registers_;
            size_t& f_register_ref = slot_ref.f_register_;
            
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
                    // Decaying-based admission control
                    if (place_counter_ref >= weight)
                    {
                        place_counter_ref -= weight;
                    }
                    else
                    {
                        place_counter_ref = 0;
                    }

                    is_mismatch = true; // Mark that there is a mismatch
                }
            }

            // Update f-register in the slot
            bool is_current_tracked = false;
            if (!is_replace && !is_mismatch) // Fully match the key
            {
                f_register_ref += weight;

                is_current_tracked = true;
            }
            else if (is_replace)
            {
                f_register_ref = 0; // Reset f-register

                if (!is_mismatch) // Track the key currently
                {
                    f_register_ref = weight;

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
                    if (f_register_ref > RECENTO_FIX_THRESHOLD)
                    {
                        duplicate_weights.push_back(f_register_ref);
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
        if (duplicate_weights.size() > 0) // Update the slot in the first-tracked table
        {
            DEBUG_ASSERT(is_tracked, "Recirculation should be triggered only when the key is tracked in the sketch");
            std::ostringstream oss;
            oss << "First tracked table index " << first_tracked_table_idx << " is out of bounds";
            DEBUG_ASSERT(first_tracked_table_idx < recento_array_.size(), oss.str());

            // Get hash value of the first-tracked row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + first_tracked_table_idx);

            // Get bucket index in the first-tracked row
            const size_t bucket_index = hash_value_for_sketch % recento_array_[first_tracked_table_idx].size();

            // Get the slot in the first-tracked row
            Slot& slot_ref = recento_array_[first_tracked_table_idx][bucket_index];
            std::vector<PRegister>& p_registers_ref = slot_ref.p_registers_;
            size_t& f_register_ref = slot_ref.f_register_;

            // Sum duplicate weights
            size_t duplicate_weight_sum = 0;
            for (size_t i = 0; i < duplicate_weights.size(); i++)
            {
                duplicate_weight_sum += duplicate_weights[i];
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
            f_register_ref += duplicate_weight_sum;
        }

        return;
    }

    template <typename KeyClass>
    void RecentoDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: SpS does not explicitly consider lookup timestamp for top-k queries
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

        // Get all key-freq pairs from RecenTo sketch
        std::vector<std::pair<KeyClass, size_t>> key_freq_pairs;
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            for (size_t j = 0; j < recento_array_[i].size(); j++)
            {
                const Slot& slot = recento_array_[i][j];
                const std::vector<PRegister>& p_registers = slot.p_registers_;
                const size_t f_register = slot.f_register_;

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

                // Add into key-freq pairs
                key_freq_pairs.emplace_back(cur_key, f_register);
            }
        }

        // Sort key-freq pairs by frequency in descending order (consider keys if with equal freqs)
        std::sort(key_freq_pairs.begin(), key_freq_pairs.end(), KeyIntGreater<KeyClass, size_t>());

        // Push top-k objects into the vector and key set
        for (size_t i = 0; i < k && i < key_freq_pairs.size(); i++)
        {
            if (is_perf_test || key_freq_pairs[i].second > this->min_weight_)
            {
                topk_objects_ref.push_back(key_freq_pairs[i].first);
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
    size_t RecentoDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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

        // Check hashed slots in RecenTo sketch
        size_t freq = 0;
        for (size_t i = 0; i < recento_array_.size(); i++)
        {
            // Get hash value of the current row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

            // Get bucket index in the current row
            const size_t bucket_index = hash_value_for_sketch % recento_array_[i].size();

            // Get the slot in the current row
            const Slot& slot = recento_array_[i][bucket_index];
            const std::vector<PRegister>& p_registers = slot.p_registers_;
            const size_t f_register = slot.f_register_;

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
                freq = f_register;
                break; // Found the key in the sketch
            }
        }

        return freq;
    }

    template <typename KeyClass>
    size_t RecentoDetector<KeyClass>::getMemoryUsage() const
    {
        return recento_array_.size() * recento_array_[0].size() * (KeyClass::getAverageSize() + RECENTO_PERSLOT_P_REGCNT * sizeof(uint16_t) + sizeof(size_t));
    }

    template <typename KeyClass>
    void RecentoDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("RecentoDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void RecentoDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("RecentoDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // RECENTO_DETECTOR_H
