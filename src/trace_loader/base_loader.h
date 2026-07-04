/*
 * Created on: 2025-05-31.
 *
 * This file defines the base class for trace loaders, which parse trace files to get the workload of items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef BASE_LOADER_H
#define BASE_LOADER_H

#include <sstream> // ostringstream
#include <string> // string
#include <vector> // vector

#include "item/item_variant.h"

namespace reef
{
    template <typename KeyClass>
    class BaseLoader
    {
    public:
        BaseLoader(const bool is_recent_detection);
        ~BaseLoader();

        const size_t getItemCount() const;
        void getItem(const size_t index, ItemVariant& item_variant_ref) const;
    protected:
        std::vector<std::string> trace_filepaths_; // Trace files under the trace directory
        std::vector<Item<KeyClass>> items_; // Vector to store items loaded from the trace file

        // Terminate in advance for recent detection
        const bool is_recent_detection_;
        size_t global_start_timestamp_; // Global start timestamp in units of microseconds
        bool is_terminate_;

        virtual void loadItems_() = 0;

        void checkTerminateIfRecent_(const size_t current_timestamp); // Should be invoked before adding the current item into items_
    };
} // namespace reef

#include <algorithm> // sort
#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/profile.h"
#include "utils/logger.h"
#include "utils/path_utils.h"

namespace reef
{
    template <typename KeyClass>
    BaseLoader<KeyClass>::BaseLoader(const bool is_recent_detection) : is_recent_detection_(is_recent_detection)
    {
        // Get target directory path based on CLI and profile settings
        const std::string trace_dirpath = Profile::getTraceDirpath(); // E.g., "data"
        const std::string trace_name = CLI::getTraceName(); // E.g., "witty"
        const std::string target_dirpath = trace_dirpath + "/" + trace_name; // E.g., "data/witty"

        // Get all filepaths under the target directory     
        std::vector<std::string> all_filepaths;
        PathUtils::listAllFiles(target_dirpath, all_filepaths);

        // Check per-file type based on CLI settings to initialize trace_filepaths_ 
        const std::string trace_file_type = CLI::getTraceFileType(); // E.g. "pcap"
        for (size_t i = 0; i < all_filepaths.size(); i++)
        {
            // Check the postfix of the current filepath
            const std::string& cur_filepath = all_filepaths[i];
            bool is_match = PathUtils::isFileTypeMatch(cur_filepath, trace_file_type);
            if (is_match)
            {
                trace_filepaths_.push_back(cur_filepath);
            }
        }

        if (trace_filepaths_.size() == 0)
        {
            std::ostringstream oss;
            oss << "No file matches type " << CLI::getTraceFileType();
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Sort trace_filepaths_ ascending order by trace file number if any
        bool has_filenum = PathUtils::hasTraceFilenum(trace_filepaths_[0]);
        if (has_filenum)
        {
            std::sort(trace_filepaths_.begin(), trace_filepaths_.end(),
                [](const std::string& a, const std::string& b) {
                    return PathUtils::extractTraceFilenum(a) < PathUtils::extractTraceFilenum(b);
                }
            );
        }

        std::ostringstream oss;
        if (trace_filepaths_.size() > 0)
        {
            oss << "Found " << trace_filepaths_.size() << " trace files under directory " << target_dirpath << " with file type " << trace_file_type;
            Logger::dumpInfoMsg(oss.str());
        }
        else
        {
            oss << "No trace file found under directory " << target_dirpath << " with file type " << trace_file_type << "; please check directory or file type!";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        items_.clear();

        global_start_timestamp_ = 0;
        is_terminate_ = false;
    }

    template <typename KeyClass>
    BaseLoader<KeyClass>::~BaseLoader()
    {
    }

    template <typename KeyClass>
    const size_t BaseLoader<KeyClass>::getItemCount() const
    {
        return items_.size();
    }

    template <typename KeyClass>
    void BaseLoader<KeyClass>::getItem(const size_t index, ItemVariant& item_variant_ref) const
    {
        if (index >= items_.size()) {
            std::ostringstream oss;
            oss << "Index " << index << " is out of bounds for items vector of size " << items_.size();
            DEBUG_ASSERT(false, oss.str());
        }
        item_variant_ref = items_[index];
        return;
    }

    template <typename KeyClass>
    void BaseLoader<KeyClass>::checkTerminateIfRecent_(const size_t current_timestamp)
    {
        // Not recent detection
        if (!is_recent_detection_)
        {
            return;
        }

        // Already terminate
        if (is_terminate_)
        {
            return;
        }

        // The first item
        if (items_.size() == 0)
        {
            global_start_timestamp_ = current_timestamp;
            return;
        }

        // Subsequent items
        // NOTE: allow to process one more period after lookup period count, so as to avoid the processing issues of corner items
        size_t current_period_idx = 0;
        if (current_timestamp > global_start_timestamp_)
        {
            current_period_idx = (current_timestamp - global_start_timestamp_ - 1) / CLI::getLookupPeriod();

        }
        if (current_period_idx >= CLI::getLookupPeriodCount() + 1)
        {
            is_terminate_ = true;
        }

        return;
    }
} // namespace reef

#endif // BASE_LOADER_H
