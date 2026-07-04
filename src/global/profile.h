/*
 * Created on: 2025-05-28.
 *
 * This file defines the global profiles (i.e., static settings) from the profile JSON file for the project.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef PROFILE_H
#define PROFILE_H

#include <string> // string

#include <boost/json.hpp>

namespace reef
{
    class Profile
    {
    public:
        // Key strings in the profile JSON file
        static const std::string LIBRARY_DIRPATH_KEYSTR;
        static const std::string OUTPUT_DIRPATH_KEYSTR;
        static const std::string TRACE_DIRPATH_KEYSTR;

        // Entry point to load the profile JSON file
        static void loadJson(const std::string& profile_filepath);

        // Getters for the profile settings
        static std::string getLibraryDirpath();
        static std::string getOutputDirpath();
        static std::string getTraceDirpath();
    private:
        static bool is_valid_; // Whether the profile is valid
        static std::string profile_filepath_;
        static boost::json::object json_object_;

        static std::string library_dirpath_;
        static std::string output_dirpath_;
        static std::string trace_dirpath_;

        // Helper functions
        static void parseJsonFile_(const std::string& profile_filepath);
        static boost::json::key_value_pair* find_(const std::string& key);
        static void checkIsValid_();
    };
} // namespace reef

#endif // PROFILE_H
