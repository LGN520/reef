/*
 * Created on: 2025-07-30.
 *
 * This file defines the base class to parse csv trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef BASE_CSV_LOADER_H
#define BASE_CSV_LOADER_H

#include <string> // string
#include <vector> // vector

#include "trace_loader/base_loader.h"

namespace reef
{
    template <typename KeyClass>
    class BaseCsvLoader : public BaseLoader<KeyClass>
    {
    public:
        BaseCsvLoader(const bool is_recent_detection, const bool with_header_line);
        ~BaseCsvLoader();
    protected:
        virtual void loadItems_() override;

        virtual void lineHandler_(const std::vector<std::string>& tokens) = 0;
    private:
        bool with_header_line_;

        static void splitLine_(const std::string& line, std::vector<std::string>& tokens_ref);
    };
} // namespace reef

#include <fstream> // ifstream
#include <sstream> // istringstream, ostringstream

#include "global/constant.h"

namespace reef
{
    template <typename KeyClass>
    BaseCsvLoader<KeyClass>::BaseCsvLoader(const bool is_recent_detection, const bool with_header_line) : BaseLoader<KeyClass>(is_recent_detection), with_header_line_(with_header_line)
    {
        // NOTE: cannot invoke loadItems_() here, as the instance of derivative class has not been initialized and no implementation of lineHandler_()
    }

    template <typename KeyClass>
    BaseCsvLoader<KeyClass>::~BaseCsvLoader()
    {
    }

    template <typename KeyClass>
    void BaseCsvLoader<KeyClass>::loadItems_()
    {
        // Load items from each csv file
        // NOTE: if is_terminate_ becomes true, the current csv file will be terminated immediately
        size_t last_item_idx = 0;
        size_t load_filecnt = 0;
        for (size_t i = 0; i < this->trace_filepaths_.size() && !this->is_terminate_; i++)
        {
            const std::string& cur_trace_filepath = this->trace_filepaths_[i];

            std::ostringstream oss;
            oss << "Start to load trace_filepaths_[" << i << "] " << cur_trace_filepath << "...";
            Logger::dumpNormalMsg(oss.str());

            // Open the csv file
            std::ifstream csv_file(cur_trace_filepath);
            if (!csv_file.is_open())
            {
                oss.clear();
                oss.str("");
                oss << "Failed to open csv file " << cur_trace_filepath;
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }

            size_t tokencnt = 0;
            if (this->with_header_line_)
            {
                Logger::dumpInfoMsg("with_header_line is true -> parse header line ...");

                // Read header line
                std::string header_line;
                if (!std::getline(csv_file, header_line))
                {
                    oss.clear();
                    oss.str("");
                    oss << "Failed to read header line from csv file " << cur_trace_filepath;
                    Logger::dumpErrorMsg(oss.str());
                    exit(1);
                }

                // Parse header line
                std::vector<std::string> header_tokens;
                splitLine_(header_line, header_tokens);

                tokencnt = header_tokens.size();
            }

            // Parse each subsequent line
            std::string cur_line;
            std::vector<std::string> cur_tokens;
            while (std::getline(csv_file, cur_line))
            {
                splitLine_(cur_line, cur_tokens);

                if (tokencnt == 0)
                {
                    tokencnt = cur_tokens.size();
                }
                else
                {
                    DEBUG_ASSERT(cur_tokens.size() == tokencnt, "Each line should have a fixed token count");
                }

                lineHandler_(cur_tokens); // Update items_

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

            // Close the csv file
            csv_file.close();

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
        oss << "Load " << this->items_.size() << " items from " << load_filecnt << " csv files";
        Logger::dumpNormalMsg(oss.str());

        return;
    }

    template <typename KeyClass>
    void BaseCsvLoader<KeyClass>::splitLine_(const std::string& line, std::vector<std::string>& tokens_ref)
    {
        tokens_ref.clear(); // Clear previous tokens

        std::istringstream line_iss(line);
        std::string token;

        // Split the line by comma
        // NOTE: stop if arrive at the specific char or default chars (e.g., \n, \0, and EOF); return true/false if read sth/nth
        while (std::getline(line_iss, token, CSV_DELIMITER))
        {
            tokens_ref.push_back(token); // Add each token to the vector
        }

        return;
    }
} // namespace reef

#endif // BASE_CSV_LOADER_H
