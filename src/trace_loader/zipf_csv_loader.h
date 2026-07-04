/*
 * Created on: 2025-09-02.
 *
 * This file defines the class to parse Zipf csv trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ZIPF_CSV_LOADER_H
#define ZIPF_CSV_LOADER_H

#include <cstring> // memset
#include <string> // string, stoull, stoul
#include <vector> // vector

#include "trace_loader/base_csv_loader.h"

namespace reef
{
    template <typename KeyClass>
    class ZipfCsvLoader : public BaseCsvLoader<KeyClass>
    {
    public:
        ZipfCsvLoader(const bool is_recent_detection, const bool with_header_line);
        ~ZipfCsvLoader();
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
    ZipfCsvLoader<KeyClass>::ZipfCsvLoader(const bool is_recent_detection, const bool with_header_line) : BaseCsvLoader<KeyClass>(is_recent_detection, with_header_line)
    {
        this->loadItems_();
    }

    template <typename KeyClass>
    ZipfCsvLoader<KeyClass>::~ZipfCsvLoader()
    {
    }

    template <typename KeyClass>
    void ZipfCsvLoader<KeyClass>::lineHandler_(const std::vector<std::string>& tokens)
    {
        // Example header and data lines
        // Timestamp (ms), id
        // 0, 0
        // 1, 0
        // 2, 1

        DEBUG_ASSERT(tokens.size() == 2, "Zipf csv line should have 2 tokens");

        // Prepare an item for the current packet
        Item<KeyClass> cur_item;

        // Get timestamp (in the form of "msec")
        const size_t timestamp_msec = std::stoull(tokens[0]);
        const size_t timestamp_usec = timestamp_msec * US_PERMS;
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

#endif // ZIPF_CSV_LOADER_H
