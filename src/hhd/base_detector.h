/*
 * Created on: 2025-05-20.
 *
 * This file defines the base class for HH detectors.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef BASE_DETECTOR_H
#define BASE_DETECTOR_H

#include <cstddef> // size_t

#include "item/item_variant.h"
#include "key/key_set.h"
#include "key/key_variant.h"

namespace reef
{
    template <typename KeyClass>
    class BaseDetector
    {
    public:
        BaseDetector();
        virtual ~BaseDetector() = 0;

        virtual void update(const ItemVariant& item_variant) = 0; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const = 0; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const = 0; // Get (weighted) frequency of a key
        void getFreqVector(const MultiKeyVariant& multi_key_variant, std::vector<size_t>& freq_vector, const size_t lookup_time) const; // Get frequency vector for multiple keys

        virtual size_t getMemoryUsage() const = 0; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const = 0; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) = 0; // Deserialize the detector from a file
    protected:
        // Heavy hitters must be larger than the minimum weight (e.g., 1000 different one-hit-wonders each with 1 frequency within the interval means no heavy hitters)
        size_t min_weight_;

        void updateMinWeight_(const size_t weight);
    };
} // namespace reef

#include <sstream> // ostringstream

#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    BaseDetector<KeyClass>::BaseDetector()
    {
        min_weight_ = 0;
    }

    template <typename KeyClass>
    BaseDetector<KeyClass>::~BaseDetector() {}

    template <typename KeyClass>
    void BaseDetector<KeyClass>::getFreqVector(const MultiKeyVariant& multi_key_variant, std::vector<size_t>& freq_vector, const size_t lookup_time) const
    {
        freq_vector.clear();
        
        // Get specific key vector from multi_key_variant
        const std::vector<KeyClass> *multi_key_ptr = std::get_if<std::vector<KeyClass>>(&multi_key_variant);
        if (multi_key_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key vector of KeyClass " << typeid(KeyClass).name() << " from multi_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        const size_t keycnt = multi_key_ptr->size();
        freq_vector.reserve(keycnt);
        for (size_t i = 0; i < keycnt; i++)
        {
            const SingleKeyVariant single_key_variant = (*multi_key_ptr)[i];
            size_t freq = getFreq(single_key_variant, lookup_time);
            freq_vector.push_back(freq);
        }

#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "Frequency vector size " << freq_vector.size() << " does not match key count " << keycnt;
        DEBUG_ASSERT(freq_vector.size() == keycnt, oss.str());
#endif

        return;
    }

    template <typename KeyClass>
    void BaseDetector<KeyClass>::updateMinWeight_(const size_t weight)
    {
        // NOTE: weight must > 0
        if (min_weight_ == 0 || weight < min_weight_)
        {
            min_weight_ = weight;
        }

        return;
    }
} // namespace reef

#endif // BASE_DETECTOR_H
