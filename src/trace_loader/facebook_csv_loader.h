/*
 * Created on: 2025-08-14.
 *
 * This file defines the class to parse Facebook csv trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef FACEBOOK_CSV_LOADER_H
#define FACEBOOK_CSV_LOADER_H

#include <cstring> // memset
#include <string> // string, stoull, stoul
#include <vector> // vector

#include "trace_loader/base_csv_loader.h"

namespace reef
{
    template <typename KeyClass>
    class FacebookCsvLoader : public BaseCsvLoader<KeyClass>
    {
    public:
        FacebookCsvLoader(const bool is_recent_detection, const bool with_header_line);
        ~FacebookCsvLoader();
    private:
        virtual void lineHandler_(const std::vector<std::string>& tokens) override;
    };
} // namespace reef

#include <arpa/inet.h> // struct in_addr, ntohl
#include <netinet/in.h> // IPPROTO_UDP

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    FacebookCsvLoader<KeyClass>::FacebookCsvLoader(const bool is_recent_detection, const bool with_header_line) : BaseCsvLoader<KeyClass>(is_recent_detection, with_header_line)
    {
        this->loadItems_();
    }

    template <typename KeyClass>
    FacebookCsvLoader<KeyClass>::~FacebookCsvLoader()
    {
    }

    template <typename KeyClass>
    void FacebookCsvLoader<KeyClass>::lineHandler_(const std::vector<std::string>& tokens)
    {
        // Example header and data lines:
        // timestamp,srcip,dstip
        // 1475305136,22878bb7c8e36cee,04564634a13cfe18
        // 1475305138,22878bb7c8e36cee,fd8aab26d9d60fa9
        // 1475305138,1cc3c636b852dd3a,7f32e99a32fc1c1c

        DEBUG_ASSERT(tokens.size() == 3, "Facebook csv line should have 3 tokens");

        // Prepare an item for the current packet
        Item<KeyClass> cur_item;

        // Get timestamp (in the form of "sec")
        const size_t timestamp_sec = std::stoull(tokens[0]);
        const size_t timestamp_usec = timestamp_sec * US_PERSECOND;
        cur_item.setTimestampUsec(timestamp_usec);

        // Check terminate if recent detection (after getting current time yet before adding current item into items_)
        this->checkTerminateIfRecent_(timestamp_usec);

        // Get packet size
        const size_t packet_size = FIXED_WEIGHT;
        if (CLI::isWeighted())
        {
            cur_item.setWeight(packet_size); // Set weight as the packet size

            Logger::dumpWarnMsg(std::string("Facebook csv trace files do not provide packet size, go back to fixed weight"));
        }
        else
        {
            cur_item.setWeight(FIXED_WEIGHT); // Set fixed weight for unweighted detection
        }

        // Get network-side bytes of srcip and dstip
        struct in_addr srcip_addr;
        memset(&srcip_addr, 0, sizeof(srcip_addr));
        srcip_addr.s_addr = std::stoul(tokens[1], nullptr, 16);
        struct in_addr dstip_addr;
        memset(&dstip_addr, 0, sizeof(dstip_addr));
        dstip_addr.s_addr = std::stoul(tokens[2], nullptr, 16);

        // Convert srcip and dstip to host-side bytes
        uint32_t srcip = ntohl(srcip_addr.s_addr);
        uint32_t dstip = ntohl(dstip_addr.s_addr);

        // Get srcport, dstport, and protocol
        uint16_t srcport = 0; // No src port in Facebook csv
        uint16_t dstport = 0; // No dst port in Facebook csv
        uint8_t protocol = IPPROTO_UDP; // No protocol in Facebook csv

        // Create key based on packet headers
        KeyClass key(srcip, dstip, srcport, dstport, protocol);
        cur_item.setKey(key);

        this->items_.push_back(cur_item); // Add the item to the items vector

        return;
    }
} // namespace reef

#endif // FACEBOOK_CSV_LOADER_H
