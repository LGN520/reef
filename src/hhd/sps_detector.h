/*
 * Created on: 2025-05-20.
 *
 * This file defines the HH detector based on ICDT'05 SpaceSaving (SPS).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SPS_DETECTOR_H
#define SPS_DETECTOR_H

#include <memory> // unique_ptr

#include "hhd/base_detector.h"
#include "hhd/sps/SpaceSaving.h"

namespace reef
{
    template <typename KeyClass>
    class SpsDetector : public BaseDetector<KeyClass>
    {
    public:
        SpsDetector();
        virtual ~SpsDetector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        std::unique_ptr<sps::SpaceSaving<KeyClass>> sps_ptr_;
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "utils/logger.h"
#include "utils/macro.h"

namespace reef
{
    template <typename KeyClass>
    SpsDetector<KeyClass>::SpsDetector()
    {
        // Get capacity bytes from CLI parameters
        const size_t capacity_bytes = CLI::getCapacityBytes();

        sps_ptr_ = std::make_unique<sps::SpaceSaving<KeyClass>>(capacity_bytes);
    }

    template <typename KeyClass>
    SpsDetector<KeyClass>::~SpsDetector()
    {
        // NOTE: sps_ptr_ will be automatically deleted when going out of scope
    }

    template <typename KeyClass>
    void SpsDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Update SpaceSaving with the key and weight
        sps_ptr_->spaceSaving(*keyptr, weight);
        return;
    }

    template <typename KeyClass>
    void SpsDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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

        // Push top-k objects into the vector and key set
        std::vector<KeyClass> tmp_topk_objects;
        sps_ptr_->getTopK(k, tmp_topk_objects); // Consider keys if with equal freqs
        for (size_t i = 0; i < tmp_topk_objects.size(); i++)
        {
            if (is_perf_test || (sps_ptr_->getFreq(tmp_topk_objects[i]) > this->min_weight_))
            {
                topk_objects_ref.push_back(tmp_topk_objects[i]);
            }
        }
        for (size_t i = 0; i < topk_objects_ref.size(); i++)
        {
            key_set_ref.insert(topk_objects_ref[i]);
        }

        std::ostringstream oss;
        oss << "Top-k objects size " << topk_objects_ref.size() << " exceeds k " << k;
        DEBUG_ASSERT(topk_objects_ref.size() <= k, oss.str());
        
        return;
    }
    
    template <typename KeyClass>
    size_t SpsDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
        return sps_ptr_->getFreq(*keyptr);
    }

    template <typename KeyClass>
    size_t SpsDetector<KeyClass>::getMemoryUsage() const
    {
        return sps_ptr_->getSize();
    }

    template <typename KeyClass>
    void SpsDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("SpsDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void SpsDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("SpsDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // SPS_DETECTOR_H
