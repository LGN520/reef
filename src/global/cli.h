/*
 * Created on: 2025-05-28.
 *
 * This file defines the global CLI parameters (i.e., dynamic settings) for the project.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef CLI_H
#define CLI_H

#include <stdint.h> // uint32_t
#include <string> // string
#include <vector> // vector

#include <boost/program_options.hpp>

namespace reef
{
    class CLI
    {
    public:
        static void parseParameters(int argc, char **argv);

        // Getters for CLI parameters
        static std::string getArrivalDistribution();
        static size_t getBufferCapacityBytes(); // ONLY for Reef detectors
        static size_t getCapacityBytes();
        static std::vector<size_t> getDynamicChangepoints(); // ONLY for dynamic recent interval tests
        static std::vector<size_t> getDynamicIntervals(); // ONLY for dynamic recent interval tests
        static const std::string getHashName();
        static size_t getHeapCapacityBytes(); // ONLY for sketch-based detectors using heap
        static const std::string getHhdName();
        static const bool isWeighted();
        static const size_t getK();
        static const size_t getLookupPeriod();
        static const size_t getLookupPeriodCount();
        static const size_t getPrecisionArraycnt(); // ONLY for PRECISION detectors
        static const double getQmaxQuantileRatio(); // ONLY for q-MAX detectors, which evicts smaller objects after the exact quantile
        static const size_t getRecentInterval();
        static const size_t getRecentoArraycnt(); // ONLY for RecenTo detectors
        static const size_t getReefsketchArraycnt(); // ONLY for ReefSketch detectors
        static const double getRemovalRatio(); // ONLY for ReefCounter detectors
        static const uint32_t getRoundIdx();
        static const size_t getSlidingWindowCount(); // ONLY for window-based detectors, e.g., ConQuest
        static const size_t getSquidSampleCount(); // ONLY for SQUID-like detectors (e.g., SQUID and SQUID-based ReefCounter), which use sampling for approximate quantile calculation
        static const size_t getSquidSampleQuantile(); // ONLY for SQUID-like detectors (e.g., SQUID and SQUID-based ReefCounter), which use sampling for approximate quantile calculation
        static std::string getTraceName();
        static std::string getTraceFileType();
        static std::string getTraceKeyType();
        static double getFlowRate(); // flow rate in items per second (ONLY for Memento)
        //static const double getTrackingFactor();

        // ONLY for dynamic recent interval tests
        static void updateForDynamicIntervalAndPeriod(size_t recent_interval);
    private:
        static bool is_valid_;
        static std::string profile_filepath_; // ONLY used inside CLI to load the profile JSON file

        // CLI parameters
        static std::string arrival_distribution_; // Item arrival distribution
        static size_t buffer_capacity_bytes_; // Memory in bytes for the small admit buffer (ONLY for Reef detectors)
        static size_t capacity_bytes_; // Memory in bytes for heavy hitter detection
        static std::vector<size_t> dynamic_changepoints_; // Dynamic changepoints (i.e., at the beginning of period X or after X periods) for dynamic recent intervals
        static std::vector<size_t> dynamic_intervals_; // Dynamic recent intervals
        static double gamma_; // Gamma value ONLY for q-MAX and SQUID-like detectors (e.g., q-MAX, SQUID, and SQUID-based ReefCounter)
        static std::string hash_name_; // Hash function name for heavy hitter detection
        static size_t heap_perkey_bytes_; // Memory in bytes for each key in sketch-based detectors using heap (e.g., CMS and HeavyKeeper)
        static std::string hhd_name_; // Heavy hitter detector name
        static bool is_weighted_; // Whether to use weighted heavy hitter detection
        static size_t k_; // Top-k value for heavy hitter detection
        static size_t lookup_period_; // Lookup recent HHs for every period (in units of us)
        static size_t lookup_period_count_; // Number of lookup periods
        static size_t precision_arraycnt_; // Number of arrays ONLY for PRECISION detectors
        static size_t recent_interval_; // Interval for recent HH detection (define recent HHs; in units of us)
        static size_t recento_arraycnt_; // Number of arrays ONLY for RecenTo detectors
        static size_t reefsketch_arraycnt_; // Number of arrays ONLY for ReefSketch detectors
        static double removal_ratio_; // Conditional removal ratio (i.e., eviction factor) for fast eviction (ONLY for ReefCounter detectors)
        static uint32_t round_idx_; // Index of the running round
        static size_t sliding_window_count_; // Number of sliding windows (ONLY for window-based detectors, e.g., ConQuest)
        static std::string trace_name_; // Trace name
        static std::string trace_file_type_; // Trace file type
        static std::string trace_key_type_; // Trace key type
        static double flow_rate_; // Flow rate in items per second (ONLY for Memento)
        //static double tracking_factor_; // Tracking factor for recent frequency tracking (ONLY for Reef detectors)

        static boost::program_options::options_description argument_desc_;
        static boost::program_options::variables_map argument_info_;

        static void verifyParameters_();
        static void checkIsValid_();
    };
} // namespace reef

#endif // CLI_H
