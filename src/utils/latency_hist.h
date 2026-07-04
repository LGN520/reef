/*
 * Created on: 2025-06-24.
 *
 * This file defines the helper class for approximate latency measurement, including average, median, and tail latencies, via histogram.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef LATENCY_HIST_H
#define LATENCY_HIST_H

#include <cstddef> // size_t
#include <string> // string
#include <vector> // vector

namespace reef
{
    class LatencyHist
    {
    public:
        LatencyHist();
        ~LatencyHist();

        void update(size_t latency_ns);

        const std::string getLatencyStr() const;
    private:
        std::vector<size_t> bins_; // Each bin represents 1 us
    };
} // namespace reef

#endif
