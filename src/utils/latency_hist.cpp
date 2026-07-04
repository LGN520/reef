#include "utils/latency_hist.h"

#include <sstream> // ostringstream

#include "global/constant.h"
#include "global/defines.h"

namespace reef
{
    LatencyHist::LatencyHist()
    {
        bins_.resize(LATENCY_HIST_BIN_COUNT, 0);
    }

    LatencyHist::~LatencyHist()
    {
        bins_.clear();
    }

    void LatencyHist::update(size_t latency_ns)
    {
        size_t latency_us = latency_ns / NS_PERUS; // Convert to microseconds
        if (latency_us < LATENCY_HIST_BIN_COUNT)
        {
            bins_[latency_us] += 1; // Increment the bin corresponding to the latency
        }
        else
        {
            bins_.back() += 1; // Increment the last bin for latencies beyond the histogram range
        }

        return;
    }

    const std::string LatencyHist::getLatencyStr() const
    {
        double avg_latency_us = 0;
        size_t median_latency_us = 0;
        size_t p90_latency_us = 0;
        size_t p95_latency_us = 0;
        size_t p99_latency_us = 0;

        // Get total count
        size_t total_count = 0;
        for (size_t i = 0; i < bins_.size(); ++i)
        {
            total_count += bins_[i];
        }

        // Calculate latency statistics
        if (total_count > 0)
        {
            size_t cumulative_count = 0;
            for (size_t i = 0; i < bins_.size(); ++i)
            {
                const size_t cur_count = bins_[i];

                if (cur_count > 0)
                {
                    avg_latency_us += i * cur_count;

                    cumulative_count += cur_count;
                    if (median_latency_us == 0 && cumulative_count >= total_count / 2)
                    {
                        median_latency_us = i;
                    }
                    if (p90_latency_us == 0 && cumulative_count >= total_count * 0.9)
                    {
                        p90_latency_us = i;
                    }
                    if (p95_latency_us == 0 && cumulative_count >= total_count * 0.95)
                    {
                        p95_latency_us = i;
                    }
                    if (p99_latency_us == 0 && cumulative_count >= total_count * 0.99)
                    {
                        p99_latency_us = i;
                    }
                }
            }

            avg_latency_us /= static_cast<double>(total_count); // Average latency in microseconds
        }

        // Get latency string
        std::ostringstream oss;
        oss << "avg = " << avg_latency_us << " us, " << 
            "median = " << median_latency_us << " us, " <<
            "P90 = " << p90_latency_us << " us, " <<
            "P95 = " << p95_latency_us << " us, " <<
            "P99 = " << p99_latency_us << " us";
        return oss.str();
    }
} // namespace reef
