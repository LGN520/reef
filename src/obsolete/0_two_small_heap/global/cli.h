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
        static const std::string getHashName();
        static const std::string getHhdName();
        static const bool isWeighted();
        static const size_t getLookupPeriod();
        static const size_t getLookupPeriodCount();
        static size_t getLtimeCapacityBytes(); // ONLY for Reef detectors
        static const size_t getRecentInterval();
        static size_t getRfreqCapacityBytes(); // ONLY for Reef detectors
        static const uint32_t getRoundIdx();
        static const size_t getK();
        static const std::string getTraceName();
        static const std::string getTraceFileType();
        static const std::string getTraceKeyType();
    private:
        static bool is_valid_;
        static std::string profile_filepath_; // ONLY used inside CLI to load the profile JSON file

        // CLI parameters
        static std::string arrival_distribution_; // Item arrival distribution
        static size_t buffer_capacity_bytes_; // Memory in bytes for the small admit buffer (ONLY for Reef detectors)
        static size_t capacity_bytes_; // Memory in bytes for heavy hitter detection
        static std::string hash_name_; // Hash function name for heavy hitter detection
        static std::string hhd_name_; // Heavy hitter detector name
        static bool is_weighted_; // Whether to use weighted heavy hitter detection
        static size_t lookup_period_; // Lookup recent HHs for every period (in units of us)
        static size_t lookup_period_count_; // Number of lookup periods
        static size_t ltime_capacity_bytes_; // Memory in bytes for max heap of smallest last access times (ONLY for Reef detectors)
        static size_t recent_interval_; // Interval for recent HH detection (define recent HHs; in units of us)
        static size_t rfreq_capacity_bytes_; // Memory in bytes for max heap of smallest recent frequencies (ONLY for Reef detectors)
        static uint32_t round_idx_; // Index of the running round
        static size_t k_; // Top-k value for heavy hitter detection
        static std::string trace_name_; // Trace name
        static std::string trace_file_type_; // Trace file type
        static std::string trace_key_type_; // Trace key type

        static boost::program_options::options_description argument_desc_;
        static boost::program_options::variables_map argument_info_;

        static void verifyParameters_();
        static void checkIsValid_();
    };
} // namespace reef

#endif // CLI_H
