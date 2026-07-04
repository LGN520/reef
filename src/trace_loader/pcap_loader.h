/*
 * Created on: 2025-06-03.
 *
 * This file defines the class to parse pcap trace files for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef PCAP_LOADER_H
#define PCAP_LOADER_H

#include <pcap.h> // libpcap-dev: u_char, struct pcap_pkthdr, pcap_open_offline, PCAP_ERRBUF_SIZE, pcap_t, pcap_loop, and pcap_close

#include "trace_loader/base_loader.h"

namespace reef
{
    template <typename KeyClass>
    class PcapLoader : public BaseLoader<KeyClass>
    {
    public:
        PcapLoader(const bool is_recent_detection);
        ~PcapLoader();
    private:
        pcap_t *cur_pcap_handler_;
        std::string cur_pcap_filepath_;

        virtual void loadItems_() override;
        static void packetHandler_(u_char *user_data, const struct pcap_pkthdr* pkthdr, const u_char* packet);
    };
} // namespace reef

#include <cstring> // memset
#include <sstream> // ostringstream

#include <arpa/inet.h> // ntohl
#include <net/ethernet.h> // struct ether_header
#include <netinet/in.h> // IPPROTO_TCP, IPPROTO_UDP
#include <netinet/ip.h> // struct ip
#include <netinet/tcp.h> // struct tcphdr
#include <netinet/udp.h> // struct udphdr

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    PcapLoader<KeyClass>::PcapLoader(const bool is_recent_detection) : BaseLoader<KeyClass>(is_recent_detection), cur_pcap_handler_(nullptr), cur_pcap_filepath_("")
    {
        loadItems_();
    }

    template <typename KeyClass>
    PcapLoader<KeyClass>::~PcapLoader()
    {
        // NOTE: cur_pcap_handler_ is managed inside loadItems_()
    }

    template <typename KeyClass>
    void PcapLoader<KeyClass>::loadItems_()
    {
        // Load items from each pcap file
        // NOTE: if is_terminate_ becomes true, the current pcap file will be terminated immediately
        char errbuf[PCAP_ERRBUF_SIZE]; // Buffer for error messages
        size_t last_item_idx = 0;
        size_t load_filecnt = 0;
        for (size_t i = 0; i < this->trace_filepaths_.size() && !this->is_terminate_; i++)
        {
            std::ostringstream oss;
            oss << "Start to load trace_filepaths_[" << i << "] " << this->trace_filepaths_[i] << "...";
            Logger::dumpNormalMsg(oss.str());

            // Clear the error buffer
            memset(errbuf, 0, PCAP_ERRBUF_SIZE);

            // Open the pcap file
            const std::string& cur_trace_filepath = this->trace_filepaths_[i];
            this->cur_pcap_handler_ = pcap_open_offline(cur_trace_filepath.c_str(), errbuf);
            this->cur_pcap_filepath_ = cur_trace_filepath;
            if (this->cur_pcap_handler_ == nullptr)
            {
                oss.clear();
                oss.str("");
                oss << "Failed to open pcap file " << cur_trace_filepath << ": " << errbuf;
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }

            // Process packets in the pcap file
            pcap_loop(this->cur_pcap_handler_, 0, packetHandler_, reinterpret_cast<u_char*>(this)); // Pass this instance as user data

            // Close the pcap file
            pcap_close(this->cur_pcap_handler_);
            this->cur_pcap_handler_ = nullptr;
            this->cur_pcap_filepath_ = "";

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
        oss << "Load " << this->items_.size() << " items from " << load_filecnt << " pcap files";
        Logger::dumpNormalMsg(oss.str());

        return;
    }

    template <typename KeyClass>
    void PcapLoader<KeyClass>::packetHandler_(u_char *user_data, const struct pcap_pkthdr* pkthdr, const u_char* packet)
    {
        // Convert PcapLoader pointer back
        PcapLoader<KeyClass>* pcap_loader_ptr = reinterpret_cast<PcapLoader<KeyClass>*>(user_data); // Point to this instance

        // Prepare an item for the current packet
        Item<KeyClass> cur_item;

        // Get timestamp
        const size_t timestamp_usec = pkthdr->ts.tv_sec * US_PERSECOND + pkthdr->ts.tv_usec;
        cur_item.setTimestampUsec(timestamp_usec);

        // Check terminate if recent detection (after getting current time yet before adding current item into items_)
        pcap_loader_ptr->checkTerminateIfRecent_(timestamp_usec);
        if (pcap_loader_ptr->is_terminate_)
        {
            pcap_breakloop(pcap_loader_ptr->cur_pcap_handler_); // Mark to not process subsequent packets

            std::ostringstream oss;
            oss << "Terminate trace processing on the fly for the trace file " << pcap_loader_ptr->cur_pcap_filepath_;
            Logger::dumpNormalMsg(oss.str());
        }

        // Get packet size
        const size_t packet_size = pkthdr->len; // Length of the packet captured
        if (CLI::isWeighted())
        {
            cur_item.setWeight(packet_size); // Set weight as the packet size
        }
        else
        {
            cur_item.setWeight(FIXED_WEIGHT); // Set fixed weight for unweighted detection
        }

        // Get srcip, dstip, and protocol
        const struct ip *iphdr_ptr = reinterpret_cast<const struct ip*>(packet + sizeof(struct ether_header)); // Move past the Ethernet header (14 bytes)
        const uint32_t srcip = ntohl(iphdr_ptr->ip_src.s_addr);
        const uint32_t dstip = ntohl(iphdr_ptr->ip_dst.s_addr);
        const uint8_t protocol = iphdr_ptr->ip_p;
        
        // Get srcport and dstport based on protocol
        const u_char* transport_hdr_ptr = packet + sizeof(struct ether_header) + sizeof(struct ip);
        uint16_t srcport = 0;
        uint16_t dstport = 0;
        switch (protocol)
        {
            case IPPROTO_TCP:
            {
                const struct tcphdr *tcphdr_ptr = reinterpret_cast<const struct tcphdr*>(transport_hdr_ptr);
                srcport = ntohs(tcphdr_ptr->th_sport);
                dstport = ntohs(tcphdr_ptr->th_dport);
                break;
            }
            case IPPROTO_UDP:
            {
                const struct udphdr *udphdr_ptr = reinterpret_cast<const struct udphdr*>(transport_hdr_ptr);
                srcport = ntohs(udphdr_ptr->uh_sport);
                dstport = ntohs(udphdr_ptr->uh_dport);
                break;
            }
            default:
            {
                // Do nothing (use 0 for srcport and dstport)
                break;
            }
        } // switch (protocol)

        // Create key based on packet headers
        KeyClass key(srcip, dstip, srcport, dstport, protocol);
        cur_item.setKey(key);

        pcap_loader_ptr->items_.push_back(cur_item); // Add the item to the items vector

        return;
    }
} // namespace reef

#endif // PCAP_LOADER_H
