/*
 * Created on: 2025-06-06.
 *
 * This file defines the helper class for metric-related utilities.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef METRIC_UTILS_H
#define METRIC_UTILS_H

#include <vector> // vector

#include "key/key_set.h"

namespace reef
{
    class MetricUtils
    {
    public:
        static double calcPrecision(const KeySetVariant& key_set_variant, const KeySetVariant& groundtruth_key_set_variant);
        static double calcRecall(const KeySetVariant& key_set_variant, const KeySetVariant& groundtruth_key_set_variant);
        static double calcARE(const std::vector<size_t>& freq_vector, const std::vector<size_t>& groundtruth_freq_vector);
    };
} // namespace reef

#endif // METRIC_UTILS_H
