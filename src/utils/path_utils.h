/*
 * Created on: 2025-05-28.
 *
 * This file defines the helper class for path-related utilities.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef PATH_UTILS_H
#define PATH_UTILS_H

#include <stdint.h> // uint32_t
#include <string> // string, stoull
#include <vector> // vector

namespace reef
{
    class PathUtils
    {
    public:
        // Check paths
        static bool isFileExist(const std::string& filepath);
        static bool isDirExist(const std::string& dirpath);
        static void checkFileExist(const std::string& filepath); // Report an error if not exist
        static void checkDirExist(const std::string& dirpath); // Report an error if not exist

        // Walk paths
        static void listAllFiles(const std::string& dirpath, std::vector<std::string>& filepaths);

        // Match paths
        static bool isFileTypeMatch(const std::string& filepath, const std::string& file_type);

        // Extract path number
        static bool hasTraceFilenum(const std::string& filepath);
        static size_t extractTraceFilenum(const std::string& filepath);

        // Create paths
        static void getDirectoryPath(const std::string& filepath, std::string& dirpath_ref);
        static void createDirectoryIfNot(const std::string& dirpath);

        // Assemble paths for groundtruth
        static void getGlobalGroundtruthFilepath(std::string& filepath_ref); // E.g., output/round0/global_groundtruth/facebook_twotuple/global.gt
        static void getRecentGroundtruthDirpath(std::string& dirpath_ref); // E.g., output/round0/recent_groundtruth/facebook_twotuple_interval60_period60_pcnt10
        static void getRecentGroundtruthDirpath(std::string& dirpath_ref, const size_t recent_interval, const size_t lookup_period, const size_t lookup_period_count); // E.g., output/round0/recent_groundtruth/facebook_twotuple_interval60_period60_pcnt10
        static void getRecentGroundtruthFilepaths(std::vector<std::string>& filepath_vec_ref); // E.g., output/round0/recent_groundtruth/facebook_twotuple_interval60_period60_pcnt10/recent.pidx*.gt
        static void getRecentGroundtruthFilepaths(std::vector<std::string>& filepath_vec_ref, const size_t recent_interval, const size_t lookup_period, const size_t lookup_period_count); // E.g., output/round0/recent_groundtruth/facebook_twotuple_interval60_period60_pcnt10/recent.pidx*.gt

        // Assemble paths for trace analysis
        static void getTraceAnalysisDirpath(std::string& dirpath_ref); // E.g., output/trace_analysis/facebook_twotuple_interval60_period60_pcnt10
        static void getTraceAnalysisRfreqDistFilepath(std::string& filepath_ref); // E.g., output/trace_analysis/facebook_twotuple_interval60_period60_pcnt10/rfreq_dist.txt
        static void getTraceAnalysisIatDistFilepath(std::string& filepath_ref); // E.g., output/trace_analysis/facebook_twotuple_interval60_period60_pcnt10/iat_dist.txt
        static void getTraceAnalysisOhhDistFilepath(std::string& filepath_ref); // E.g., output/trace_analysis/facebook_twotuple_interval60_period60_pcnt10/ohh_dist.txt
    private:
        static bool isPathExist_(const std::string& path, const bool& is_file, const bool& is_silent);
    };
} // namespace reef

#endif // PATH_UTILS_H
