/*
 * Created on: 2025-08-23.
 *
 * This file defines the class to parse spmf (sequential pattern mining framework) trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SPMF_LOADER_H
#define SPMF_LOADER_H

#include "trace_loader/base_loader.h"

namespace reef
{
    template <typename KeyClass>
    class SpmfLoader : public BaseLoader<KeyClass>
    {
    public:
        SpmfLoader(const bool is_recent_detection);
        ~SpmfLoader();
    private:
        virtual void loadItems_() override;

        void parseLine_(const std::string& line);
    };
} // namespace reef

#include <fstream> // ifstream
#include <sstream> // istringstream, ostringstream
#include <string> // stoull
#include <vector> // vector

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    SpmfLoader<KeyClass>::SpmfLoader(const bool is_recent_detection) : BaseLoader<KeyClass>(is_recent_detection)
    {
        loadItems_();
    }

    template <typename KeyClass>
    SpmfLoader<KeyClass>::~SpmfLoader() {}

    template <typename KeyClass>
    void SpmfLoader<KeyClass>::loadItems_()
    {
        // Load items from each spmf file
        // NOTE: if is_terminate_ becomes true, the current spmf file will be terminated immediately
        size_t last_item_idx = 0;
        size_t load_filecnt = 0;
        for (size_t i = 0; i < this->trace_filepaths_.size() && !this->is_terminate_; i++)
        {
            std::ostringstream oss;
            oss << "Start to load trace_filepaths_[" << i << "] " << this->trace_filepaths_[i] << "...";
            Logger::dumpNormalMsg(oss.str());

            // Open the spmf file
            const std::string& cur_trace_filepath = this->trace_filepaths_[i];
            std::ifstream spmf_file(cur_trace_filepath);
            if (!spmf_file.is_open())
            {
                oss.clear();
                oss.str("");
                oss << "Failed to open spmf file " << cur_trace_filepath;
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }

            // Parse each line
            std::string cur_line;
            while (std::getline(spmf_file, cur_line))
            {
                // Parse current line to update items_
                parseLine_(cur_line);

                // Check is_terminate_ for recent detection on the fly
                if (this->is_terminate_)
                {
                    oss.clear();
                    oss.str("");
                    oss << "Terminate trace processing on the fly for the trace file " << cur_trace_filepath;
                    Logger::dumpNormalMsg(oss.str());
                    break;
                }
            }

            // Close the spmf file
            spmf_file.close();

            // Dump per-file local duration
            size_t cur_item_idx = this->items_.size() - 1;
            size_t cur_duration_usec = this->items_[cur_item_idx].getTimestampUsec() - this->items_[last_item_idx].getTimestampUsec();
            double cur_duration_sec = static_cast<double>(cur_duration_usec) / US_PERSECOND;
            oss.clear();
            oss.str("");
            oss << "For trace file " << cur_trace_filepath << ", local trace duration is " << cur_duration_sec << " sec; start timestamp is " << this->items_[last_item_idx].getTimestampUsec() / US_PERSECOND << " sec; end timestamp is " << this->items_[cur_item_idx].getTimestampUsec() / US_PERSECOND << " sec";
            Logger::dumpNormalMsg(oss.str());
            last_item_idx = cur_item_idx + 1; // Update last item index for the next file
        
            load_filecnt += 1;
        }

        // Dump global duration
        size_t trace_duration_usec = this->items_.back().getTimestampUsec() - this->items_.front().getTimestampUsec();
        double trace_duration_sec = static_cast<double>(trace_duration_usec) / US_PERSECOND;
        std::ostringstream oss;
        oss << "Global trace duration is " << trace_duration_sec << " sec";
        Logger::dumpNormalMsg(oss.str());

        // Dump loading information
        oss.clear();
        oss.str("");
        oss << "Load " << this->items_.size() << " items from " << load_filecnt << " spmf files";
        Logger::dumpNormalMsg(oss.str());

        return;
    }

    template <typename KeyClass>
    void SpmfLoader<KeyClass>::parseLine_(const std::string& line)
    {
        // Format: id1 id2 ... idn:total_weight:weight1 weight2 ... weightn:timestamp_sec
        // Examples:
        // 21730 22752 71053 8402915 8402917 8440612 8512311:13912:2550 1530 2034 2034 2034 2200 1530:129116328
        // 22632 22633:2220:1110 1110:129116364

        std::istringstream line_iss(line);

        // Read ids
        std::string ids_str = "";
        std::getline(line_iss, ids_str, SPMF_DELIMITER);
        std::istringstream ids_str_iss(ids_str);
        std::string cur_id_str = "";
        std::vector<size_t> ids;
        while (std::getline(ids_str_iss, cur_id_str, ' ')) // NOTE: stop if arrive at the specific char or default chars (e.g., \n, \0, and EOF); return true/false if read sth/nth
        {
            size_t cur_id = std::stoull(cur_id_str);
            ids.push_back(cur_id);
        }

        // Read total weight (NOT used)
        std::string total_weight_str = "";
        std::getline(line_iss, total_weight_str, SPMF_DELIMITER);

        // Read weights
        std::string weights_str = "";
        std::getline(line_iss, weights_str, SPMF_DELIMITER);
        std::istringstream weights_str_iss(weights_str);
        std::string cur_weight_str = "";
        std::vector<size_t> weights;
        while (std::getline(weights_str_iss, cur_weight_str, ' ')) // NOTE: stop if arrive at the specific char or default chars (e.g., \n, \0, and EOF); return true/false if read sth/nth
        {
            size_t cur_weight = std::stoull(cur_weight_str);
            weights.push_back(cur_weight);
        }

        if (ids.size() != weights.size())
        {
            std::ostringstream oss;
            oss << "Unmatched id count " << ids.size() << " and weight count " << weights.size();
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Read timestamp (in the form of "sec")
        std::string timestamp_str = "";
        std::getline(line_iss, timestamp_str, SPMF_DELIMITER);
        size_t timestamp_sec = std::stoull(timestamp_str);
        size_t timestamp_usec = timestamp_sec * US_PERSECOND;

        // Check terminate if recent detection (after getting current time yet before adding current item into items_)
        this->checkTerminateIfRecent_(timestamp_usec);

        // Prepare items for the current transaction
        for (size_t i = 0; i < ids.size(); i++)
        {
            Item<KeyClass> cur_item;

            // Set timestamp
            cur_item.setTimestampUsec(timestamp_usec);

            // Set weight
            if (CLI::isWeighted())
            {
                cur_item.setWeight(weights[i]); // Set weight as the item utility
            }
            else
            {
                cur_item.setWeight(FIXED_WEIGHT); // Set fixed weight for unweighted detection
            }

            // Create key based on identifier
            KeyClass key(ids[i]);
            cur_item.setKey(key);

            this->items_.push_back(cur_item); // Add the item to the items vector
        }

        return;
    }
} // namespace reef

#endif // SPMF_LOADER_H
