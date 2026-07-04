/*
 * Created on: 2025-08-27.
 *
 * This file defines the class to parse Tragen csv trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef TRAGEN_CSV_LOADER_H
#define TRAGEN_CSV_LOADER_H

#include <cstring> // memset
#include <string> // string, stoull, stoul
#include <vector> // vector

#include "trace_loader/base_csv_loader.h"

namespace reef
{
    template <typename KeyClass>
    class TragenCsvLoader : public BaseCsvLoader<KeyClass>
    {
    public:
        TragenCsvLoader(const bool is_recent_detection, const bool with_header_line);
        ~TragenCsvLoader();
    private:
        virtual void lineHandler_(const std::vector<std::string>& tokens) override;
    };
} // namespace reef

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    TragenCsvLoader<KeyClass>::TragenCsvLoader(const bool is_recent_detection, const bool with_header_line) : BaseCsvLoader<KeyClass>(is_recent_detection, with_header_line)
    {
        this->loadItems_();
    }

    template <typename KeyClass>
    TragenCsvLoader<KeyClass>::~TragenCsvLoader()
    {
    }

    template <typename KeyClass>
    void TragenCsvLoader<KeyClass>::lineHandler_(const std::vector<std::string>& tokens)
    {
        // Example data lines (each includes: timestamp, object_id, object_size (KB)):
        // 1532702631,0,26624
        // 1532702631,1,12288
        // 1532702631,2,26624

        DEBUG_ASSERT(tokens.size() == 3, "Tragen csv line should have 3 tokens");

        // Prepare an item for the current packet
        Item<KeyClass> cur_item;

        // Get timestamp (in the form of "sec")
        const size_t timestamp_sec = std::stoull(tokens[0]);
        const size_t timestamp_usec = timestamp_sec * US_PERSECOND;
        cur_item.setTimestampUsec(timestamp_usec);

        // Check terminate if recent detection (after getting current time yet before adding current item into items_)
        this->checkTerminateIfRecent_(timestamp_usec);

        // Get request weight
        const size_t request_weight = FIXED_WEIGHT; // Count # of requests for recent hot object detection
        if (CLI::isWeighted())
        {
            cur_item.setWeight(request_weight); // Set weight as the request weight

            Logger::dumpWarnMsg(std::string("Count # of requests for recent hot object detection, use fixed weight"));
        }
        else
        {
            cur_item.setWeight(FIXED_WEIGHT); // Set fixed weight for unweighted detection
        }

        // Create key based on packet headers
        const size_t objid = std::stoull(tokens[1]);
        KeyClass key(objid);
        cur_item.setKey(key);

        this->items_.push_back(cur_item); // Add the item to the items vector

        return;
    }
} // namespace reef

#endif // TRAGEN_CSV_LOADER_H
