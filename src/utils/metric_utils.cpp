#include "utils/metric_utils.h"

#include <sstream> // ostringstream

#include "key/key_set.h"
#include "utils/logger.h"

namespace reef
{
    double MetricUtils::calcPrecision(const KeySetVariant& key_set_variant, const KeySetVariant& groundtruth_key_set_variant)
    {
        size_t true_positives = std::visit([&groundtruth_key_set_variant](auto&& key_set) { return key_set.countCommonKeys(groundtruth_key_set_variant); }, key_set_variant);
        size_t keycnt = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, key_set_variant);
        std::ostringstream oss;
        oss << "true_positives " << true_positives << " should not be larger than keycnt " << keycnt;
        DEBUG_ASSERT(true_positives <= keycnt, oss.str());

        if (keycnt == 0)
        {
            size_t groundtruth_keycnt = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, groundtruth_key_set_variant);
            if (groundtruth_keycnt == 0)
            {
                return 1.0; // Groundtruth is null and return null
            }
            else
            {
                return 0.0; // Groundtruth is not null and return null
            }
        }

        double precision = static_cast<double>(true_positives) / keycnt;
        return precision;
    }

    double MetricUtils::calcRecall(const KeySetVariant& key_set_variant, const KeySetVariant& groundtruth_key_set_variant)
    {
        size_t true_positives = std::visit([&key_set_variant](auto&& groundtruth_key_set) { return groundtruth_key_set.countCommonKeys(key_set_variant); }, groundtruth_key_set_variant);
        size_t groundtruth_keycnt = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, groundtruth_key_set_variant);
        std::ostringstream oss;
        oss << "true_positives " << true_positives << " should not be larger than groundtruth_keycnt " << groundtruth_keycnt;
        DEBUG_ASSERT(true_positives <= groundtruth_keycnt, oss.str());

        if (groundtruth_keycnt == 0)
        {
            size_t keycnt = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, key_set_variant);
            if (keycnt == 0)
            {
                return 1.0; // Groundtruth is null and return null
            }
            else
            {
                return 0.0; // Groundtruth is null and return not null 
            }
        }

        double recall = static_cast<double>(true_positives) / groundtruth_keycnt;
        return recall;
    }

    double MetricUtils::calcARE(const std::vector<size_t>& freq_vector, const std::vector<size_t>& groundtruth_freq_vector)
    {
        const size_t freqcnt = freq_vector.size();
        const size_t groundtruth_freqcnt = groundtruth_freq_vector.size();
        std::ostringstream oss;
        oss << "freq_vector size " << freqcnt << " should be equal to groundtruth_freq_vector size " << groundtruth_freqcnt;
        DEBUG_ASSERT(freqcnt == groundtruth_freqcnt, oss.str());

        if (freqcnt == 0)
        {
            return 0.0;
        }

        double ARE = 0.0;
        for (size_t i = 0; i < freqcnt; ++i)
        {
            const size_t freq = freq_vector[i];
            const size_t groundtruth_freq = groundtruth_freq_vector[i];
            oss.clear();
            oss.str("");
            oss << "groundtruth_freq " << groundtruth_freq << " should be larger than 0, but got " << groundtruth_freq;
            DEBUG_ASSERT(groundtruth_freq > 0, oss.str());

            ARE += static_cast<double>(std::abs(static_cast<int64_t>(freq) - static_cast<int64_t>(groundtruth_freq))) / groundtruth_freq;
        }
        ARE = ARE / freqcnt;

        return ARE;
    }
} // namespace reef
