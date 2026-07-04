/*
 * Created on: 2025-07-30.
 *
 * This file defines the class to parse sipscan csv trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef SIPSCAN_CSV_LOADER_H
#define SIPSCAN_CSV_LOADER_H

#include <cstring> // memset
#include <string> // string
#include <vector> // vector

#include "trace_loader/base_csv_loader.h"

namespace reef
{
    template <typename KeyClass>
    class SipscanCsvLoader : public BaseCsvLoader<KeyClass>
    {
    public:
        SipscanCsvLoader(const bool is_recent_detection, const bool with_header_line);
        ~SipscanCsvLoader();
    private:
        virtual void lineHandler_(const std::vector<std::string>& tokens) override;
    };
} // namespace reef

#include <arpa/inet.h> // struct in_addr, inet_pton or inet_addr (both get network-side bytes), ntohl
#include <netinet/in.h> // IPPROTO_UDP

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    SipscanCsvLoader<KeyClass>::SipscanCsvLoader(const bool is_recent_detection, const bool with_header_line) : BaseCsvLoader<KeyClass>(is_recent_detection, with_header_line)
    {
        this->loadItems_();
    }

    template <typename KeyClass>
    SipscanCsvLoader<KeyClass>::~SipscanCsvLoader()
    {
    }

    template <typename KeyClass>
    void SipscanCsvLoader<KeyClass>::lineHandler_(const std::vector<std::string>& tokens)
    {
        // Example header and data lines:
        // time,src_id,cntry,lat,long,asn,dst_ip,src_port
        // 1296508040.272657,0.0.0.1,IL,32.0667,34.7667,1680,1.1.0.0,59405
        // 1296508052.161459,0.0.0.2,VN,21.0333,105.85,45899,1.5.0.0,29021

        DEBUG_ASSERT(tokens.size() == 8, "Sipscan csv line should have 8 tokens");

        // Prepare an item for the current packet
        Item<KeyClass> cur_item;

        // Get timestamp (in the form of "sec.usec")
        const std::string& timestamp_str = tokens[0];
        const size_t dot_pos = timestamp_str.find('.');
        DEBUG_ASSERT(dot_pos != std::string::npos, "Timestamp string should contain a dot");
        const size_t tv_sec = std::stoull(timestamp_str.substr(0, dot_pos));
        const size_t tv_usec = std::stoull(timestamp_str.substr(dot_pos + 1));
        const size_t timestamp_usec = tv_sec * US_PERSECOND + tv_usec;
        cur_item.setTimestampUsec(timestamp_usec);

        // Check terminate if recent detection (after getting current time yet before adding current item into items_)
        this->checkTerminateIfRecent_(timestamp_usec);

        // Get packet size
        const size_t packet_size = FIXED_WEIGHT;
        if (CLI::isWeighted())
        {
            cur_item.setWeight(packet_size); // Set weight as the packet size

            Logger::dumpWarnMsg(std::string("Sipscan csv trace files do not provide packet size, go back to fixed weight"));
        }
        else
        {
            cur_item.setWeight(FIXED_WEIGHT); // Set fixed weight for unweighted detection
        }
        
        // Get presentation strings of srcip and dstip
        const std::string& srcip_str = tokens[1];
        const std::string& dstip_str = tokens[6];

        // Get network-side bytes of srcip and dstip
        struct in_addr srcip_addr;
        memset(&srcip_addr, 0, sizeof(srcip_addr));
        struct in_addr dstip_addr;
        memset(&dstip_addr, 0, sizeof(dstip_addr));
        inet_pton(AF_INET, srcip_str.c_str(), &srcip_addr);
        inet_pton(AF_INET, dstip_str.c_str(), &dstip_addr);

        // Convert srcip and dstip to host-side bytes
        uint32_t srcip = ntohl(srcip_addr.s_addr);
        uint32_t dstip = ntohl(dstip_addr.s_addr);

        // Get srcport, dstport, and protocol
        uint16_t srcport = 0; // No src port in sipscan csv
        uint16_t dstport = std::stoul(tokens[7]); // dstport is the last token
        uint8_t protocol = IPPROTO_UDP; // No protocol in sipscan csv

        // Create key based on packet headers
        KeyClass key(srcip, dstip, srcport, dstport, protocol);
        cur_item.setKey(key);

        this->items_.push_back(cur_item); // Add the item to the items vector

        return;
    }
} // namespace reef

#endif // SIPSCAN_CSV_LOADER_H
