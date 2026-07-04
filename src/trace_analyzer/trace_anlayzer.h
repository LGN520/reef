/*
 * Created on: 2025-08-05.
 *
 * This file defines the class for trace analyzer, which analyzes each trace for overall trace statistics, recent frequency distribution, inter-arrival distribution, and outdated heavy hitter distribution.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef TRACE_ANALYZER_H
#define TRACE_ANALYZER_H

#include <cstddef> // size_t
#include <functional> // less
#include <map> // multimap
#include <unordered_map> // unordered_map
#include <unordered_set> // unordered_set

#include "key/base_key.h"
#include "trace_loader/loader_ptr_variant.h"

namespace reef
{
    template <typename KeyClass>
    class TraceAnalyzer
    {
    public:
        TraceAnalyzer();
        ~TraceAnalyzer();

        void analyze(const LoaderPtrVariant& loader_ptr_variant); // Analyze the given trace

        void dump() const; // Dump trace analysis results
    private:
        // For overall trace statistics
        double avg_weight_;
        size_t item_count_; // Number of items for selected part
        size_t period_count_; // Number of lookup periods for selected part
        size_t interval_count_; // Number of recent intervals for selected part
        std::unordered_map<KeyClass, size_t, KeyHash> key_freq_map_; // Key-frequency map for selected part
        size_t duration_us_; // Duration of the selected part in microseconds

        // For recent frequency distribution (aggregate per-interval results)
        std::vector<std::unordered_map<KeyClass, size_t, KeyHash>> perinterval_key_rfreq_map_; // Key-rfreq map for each recent interval
        std::multimap<size_t, size_t, std::less<size_t>> rfreq_objcnt_map_; // Rfreq-objcnt map for all recent intervals (ascending order by recent frequency)

        // For inter-arrival distribution (ONLY for multi-item objects)
        std::unordered_map<KeyClass, size_t, KeyHash> key_lat_map_; // Key-last_arrival_time map for selected part
        std::multimap<size_t, size_t, std::less<size_t>> iat_iac_map_; // inter_arrival_time-inter_arrival_count map for selected part (ascending order by inter-arrival time)

        // For outdated heavy hitter distribution
        // NOTE: Use ascending order rather than descending order for LatSortedMap, as std::multimap only supports erase for iterator/const_iterator rather reverse_iterator
        typedef std::multimap<size_t, KeyClass, std::less<size_t>> LatSortedMap;
        std::unordered_map<KeyClass, typename LatSortedMap::iterator, KeyHash> lat_lookup_table_; // Lookup table for lat_sorted_map_
        LatSortedMap lat_sorted_map_; // Sorted map of last arrival time (ascending order by last arrival time)
        std::unordered_set<KeyClass, KeyHash> ohh_set_; // Set of outdated heavy hitters by current time
        std::vector<size_t> perperiod_ohh_aggcnt_; // Aggregated # of outdated heavy hitters by the end of each period
        std::vector<size_t> perperiod_obj_aggcnt_; // Aggregated # of objects by the end of each period

        void clear_(); // Clear all statistics
    };
} // namespace reef

#include <fstream> // ofstream
#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "item/item_factory.h"
#include "utils/logger.h"
#include "utils/path_utils.h"

namespace reef
{
    template <typename KeyClass>
    TraceAnalyzer<KeyClass>::TraceAnalyzer()
    {
        clear_();
    }

    template <typename KeyClass>
    TraceAnalyzer<KeyClass>::~TraceAnalyzer()
    {
        // Nothing to do
    }

    template <typename KeyClass>
    void TraceAnalyzer<KeyClass>::analyze(const LoaderPtrVariant& loader_ptr_variant)
    {
        clear_();

        // Prepare CLI settings
        const size_t recent_interval = CLI::getRecentInterval();
        const size_t lookup_period = CLI::getLookupPeriod();
        const size_t lookup_period_count = CLI::getLookupPeriodCount();

        // Get item count of all trace files
        const size_t total_item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);

        Logger::dumpInfoMsg("Start trace analysis...");

        // Stream processing
        size_t global_start_timestamp = 0;
        size_t current_interval_idx = 0;
        size_t prev_interval_idx = 0;
        size_t current_period_idx = 0;
        size_t prev_period_idx = 0;
        size_t prev_timestamp = 0;
        for (size_t item_idx = 0; item_idx < total_item_count; ++item_idx)
        {
            // (1) Get item information

            // Get current item variant
            ItemVariant item_variant;
            ItemFactory::initItem(item_variant);
            std::visit([item_idx, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(item_idx, item_variant); }, loader_ptr_variant);
            
            // Get key, weight, and timestamp from current item
            SingleKeyVariant key_variant;
            std::visit([&key_variant](auto&& item) { item.getKey(key_variant); }, item_variant);
            const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
            if (keyptr == nullptr)
            {
                std::ostringstream oss;
                oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }
            const KeyClass& key = *keyptr;
            const size_t weight = std::visit([](auto&& item) { return item.getWeight(); }, item_variant);
            const size_t current_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant);

            // (2) Locate current lookup period and recent interval

            if (item_idx == 0) // First item
            {
                global_start_timestamp = current_timestamp;
                current_interval_idx = 0;
                current_period_idx = 0;

                // Create key-rfreq hash table for the first interval
                perinterval_key_rfreq_map_.push_back(std::unordered_map<KeyClass, size_t, KeyHash>());
            }
            // else // Subsequent items
            {
                std::ostringstream oss;
                oss << "The current timestamp " << current_timestamp << " should not be smaller than the global start timestamp " << global_start_timestamp;
                DEBUG_ASSERT(current_timestamp >= global_start_timestamp, oss.str());

                if (current_timestamp > global_start_timestamp)
                {
                    current_interval_idx = (current_timestamp - global_start_timestamp - 1) / recent_interval;
                    current_period_idx = (current_timestamp - global_start_timestamp - 1) / lookup_period;
                }
                else
                {
                    current_interval_idx = 0;
                    current_period_idx = 0;
                }
            }

            // (3) Process previous item if period switches

            // Enter a new interval
            if (current_interval_idx != prev_interval_idx)
            {
                // Clear key_lat_map to focus on IATs within the current measurement interval
                key_lat_map_.clear();

                // Create key-rfreq hash table for the current measurement interval
                perinterval_key_rfreq_map_.push_back(std::unordered_map<KeyClass, size_t, KeyHash>());
            }

            // Enter a new period or process the last item -> update outdated heavy hitter for the **previous** period
            if (current_period_idx != prev_period_idx || item_idx == total_item_count - 1)
            {
                // Update outdated heavy hitter statistics for the previous period

                // Enumerate last arrival time from smallest to largest to count outdated heavy hitters within the previous period
                size_t prev_period_ohhcnt = 0;
                for (typename LatSortedMap::iterator iter = lat_sorted_map_.begin(); iter != lat_sorted_map_.end();)
                {
                    // Preserve next iterator
                    typename LatSortedMap::iterator next_iter = std::next(iter);

                    // Check if it is an outdated HH
                    const size_t lat = iter->first;
                    const KeyClass& tmpkey = iter->second;
                    bool is_outdated = ((prev_timestamp - lat) > recent_interval);

                    // Update outdated count for previous period
                    if (is_outdated) // Outdated
                    {
                        prev_period_ohhcnt += 1;

                        // Insert into oudated-HH set
                        ohh_set_.insert(tmpkey);

                        // Remove from lookup table
                        lat_lookup_table_.erase(tmpkey);

                        // Remove from last-arrival-time sorted map
                        lat_sorted_map_.erase(iter);

                        // Switch to next iterator
                        iter = next_iter;
                    }
                    else // Not outdated
                    {
                        break;
                    }
                }

                // Update aggregated outdated HH count by the end of previous period
                const size_t prev_period_ohh_aggcnt = ohh_set_.size();
                perperiod_ohh_aggcnt_.push_back(prev_period_ohh_aggcnt);

                // Update aggregated object count by the end of previos period
                const size_t prev_period_obj_aggcnt = key_freq_map_.size(); // NOTE: current item has not been processed and key_freq_map_ only processes until the previous item
                DEBUG_ASSERT(prev_period_obj_aggcnt >= perperiod_obj_aggcnt_.back(), "The aggregated object count should not be smaller than the aggregated outdated heavy hitter count");
                perperiod_obj_aggcnt_.push_back(prev_period_obj_aggcnt);
            }

            // (4) Check if need to process current item

            // Enter the period after the last one
            if (current_period_idx >= lookup_period_count)
            {
                // Excluding current item
                item_count_ = item_idx;
                period_count_ = prev_period_idx + 1;
                interval_count_ = prev_interval_idx + 1;

                break;
            }

            // (5) Process current item

            // Update avg weight
            avg_weight_ += static_cast<double>(weight);

            // Update key-freq map
            typename std::unordered_map<KeyClass, size_t, KeyHash>::iterator key_freq_map_iter = key_freq_map_.find(key);
            if (key_freq_map_iter == key_freq_map_.end())
            {
                key_freq_map_.insert(std::make_pair(key, weight)); // Insert new key with its weight
            }
            else
            {
                key_freq_map_iter->second += weight; // Update frequency
            }

            // Update per-interval key-rfreq map
            typename std::unordered_map<KeyClass, size_t, KeyHash>::iterator curinterval_key_rfreq_map_iter = perinterval_key_rfreq_map_[current_interval_idx].find(key);
            if (curinterval_key_rfreq_map_iter == perinterval_key_rfreq_map_[current_interval_idx].end())
            {
                perinterval_key_rfreq_map_[current_interval_idx].insert(std::make_pair(key, weight)); // Insert new key with its weight
            }
            else
            {
                curinterval_key_rfreq_map_iter->second += weight; // Update recent frequency
            }

            // Update for inter-arrival distribution
            typename std::unordered_map<KeyClass, size_t, KeyHash>::iterator key_lat_map_iter = key_lat_map_.find(key);
            if (key_lat_map_iter == key_lat_map_.end())
            {
                // The first item -> no inter-arrival time
                key_lat_map_.insert(std::make_pair(key, current_timestamp)); // Insert new key with its last arrival time
            }
            else
            {
                // Calculate inter-arrival time
                const size_t last_arrival_time = key_lat_map_iter->second;
                const size_t inter_arrival_time = current_timestamp - last_arrival_time;

                // Update iat-iac map
                typename std::multimap<size_t, size_t, std::less<size_t>>::iterator iat_iac_map_iter = iat_iac_map_.find(inter_arrival_time);
                if (iat_iac_map_iter == iat_iac_map_.end())
                {
                    iat_iac_map_.insert(std::make_pair(inter_arrival_time, 1));
                }
                else
                {
                    iat_iac_map_iter->second += 1;
                }

                // Update last arrival time
                key_lat_map_iter->second = current_timestamp;
            }

            // Update sorted map of last arrival time for the current item
            typename std::unordered_map<KeyClass, typename LatSortedMap::iterator, KeyHash>::iterator lat_lookup_table_iter = lat_lookup_table_.find(key);
            if (lat_lookup_table_iter != lat_lookup_table_.end()) // Key is a recent object
            {
                // Remove old entry from lat_sorted_map_
                lat_sorted_map_.erase(lat_lookup_table_iter->second);

                // Insert new entry into sorted_lat_map_, and update iterator in lat_lookup_table_
                lat_lookup_table_iter->second = lat_sorted_map_.insert(std::make_pair(current_timestamp, key));
            }
            else // Key first appears or become outdated before
            {
                // Insert new entry into lat_sorted_map_
                typename LatSortedMap::iterator iter = lat_sorted_map_.insert(std::make_pair(current_timestamp, key));

                // Insert new entry into lat_lookup_table_
                lat_lookup_table_.insert(std::make_pair(key, iter));
            }

            // (6) Update prev statistcs
            
            prev_interval_idx = current_interval_idx;
            prev_period_idx = current_period_idx;
            prev_timestamp = current_timestamp;

            // (7) Process the last item

            // Arrive the end of all trace files
            if (item_idx == total_item_count - 1)
            {
                // Including current item
                item_count_ = total_item_count;
                period_count_ = current_period_idx + 1;
                interval_count_ = current_interval_idx + 1;

                // Update outdated heavy hitter statistics for the **current** period

                // Enumerate last arrival time from smallest to largest to count outdated heavy hitters within the current period
                size_t cur_period_ohhcnt = 0;
                for (typename LatSortedMap::iterator iter = lat_sorted_map_.begin(); iter != lat_sorted_map_.end();)
                {
                    // Preserve next iterator
                    typename LatSortedMap::iterator next_iter = std::next(iter);

                    // Check if it is an outdated HH
                    const size_t lat = iter->first;
                    const KeyClass& tmpkey = iter->second;
                    bool is_outdated = ((current_timestamp - lat) > recent_interval);

                    // Update outdated count for current period
                    if (is_outdated) // Outdated
                    {
                        cur_period_ohhcnt += 1;

                        // Insert into oudated-HH set
                        ohh_set_.insert(tmpkey);

                        // Remove from lookup table
                        lat_lookup_table_.erase(tmpkey);

                        // Remove from last-arrival-time sorted map
                        lat_sorted_map_.erase(iter);

                        // Switch to next iterator
                        iter = next_iter;
                    }
                    else // Not outdated
                    {
                        break;
                    }
                }

                // Update aggregated outdated HH count by the end of current period
                const size_t cur_period_ohh_aggcnt = ohh_set_.size();
                perperiod_ohh_aggcnt_.push_back(cur_period_ohh_aggcnt);

                // Update aggregated object count by the end of current period
                const size_t cur_period_obj_aggcnt = key_freq_map_.size(); // NOTE: current item has been processed and key_freq_map_ considers the current item
                DEBUG_ASSERT(cur_period_obj_aggcnt >= cur_period_ohh_aggcnt, "The aggregated object count should not be smaller than the aggregated outdated heavy hitter count");
                perperiod_obj_aggcnt_.push_back(cur_period_obj_aggcnt);
            }
        }

        // Update avg weight
        avg_weight_ /= item_count_;

        // Update duration of the selected part
        duration_us_ = prev_timestamp - global_start_timestamp;

        // Update first-interval recent frequency distribution
        for (size_t i = 0; i< perinterval_key_rfreq_map_.size(); ++i)
        {
            const std::unordered_map<KeyClass, size_t, KeyHash>& curinterval_key_rfreq_map_ref = perinterval_key_rfreq_map_[i];

            for (typename std::unordered_map<KeyClass, size_t, KeyHash>::const_iterator const_iter = curinterval_key_rfreq_map_ref.cbegin(); const_iter != curinterval_key_rfreq_map_ref.cend(); ++const_iter)
            {
                const size_t rfreq = const_iter->second;
                
                typename std::multimap<size_t, size_t, std::less<size_t>>::iterator rfreq_objcnt_map_iter = rfreq_objcnt_map_.find(rfreq);
                if (rfreq_objcnt_map_iter == rfreq_objcnt_map_.end())
                {
                    rfreq_objcnt_map_.insert(std::make_pair(rfreq, 1)); // Insert new rfreq with its object count
                }
                else
                {
                    rfreq_objcnt_map_iter->second += 1; // Update object count
                }
            }
        }

        Logger::dumpInfoMsg("Finish trace analysis");

        return;
    }

    template <typename KeyClass>
    void TraceAnalyzer<KeyClass>::dump() const
    {
        // For overall trace statistics
        std::ostringstream oss;
        oss << "Overall trace statistics for selected part:" << std::endl;
        oss << "Avg weight: " << avg_weight_ << std::endl;
        oss << "Item count: " << item_count_ << std::endl;
        oss << "Period count: " << period_count_ << std::endl;
        oss << "Interval count: " << interval_count_ << std::endl;
        oss << "Object count: " << key_freq_map_.size() << std::endl;
        const double duration_sec = static_cast<double>(duration_us_) / US_PERSECOND;
        oss << "Duration: " << duration_us_ << " us = " << duration_sec << " s" << std::endl;
        oss << "Arrival rate: " << static_cast<double>(item_count_) / duration_sec << " item/s" << std::endl;
        oss << "obj/item ratio: " << static_cast<double>(key_freq_map_.size()) / item_count_;
        Logger::dumpInfoMsg(oss.str());

        // Create the directory if not exist
        std::string trace_analysis_dirpath = "";
        PathUtils::getTraceAnalysisDirpath(trace_analysis_dirpath);
        PathUtils::createDirectoryIfNot(trace_analysis_dirpath);

        // For first-interval recent frequency distribution
        std::string rfreq_dist_filepath = "";
        PathUtils::getTraceAnalysisRfreqDistFilepath(rfreq_dist_filepath);
        if (PathUtils::isFileExist(rfreq_dist_filepath))
        {
            oss.clear();
            oss.str("");
            oss << "The recent frequency distribution file " << rfreq_dist_filepath << " already exists -> skip dumping";
            Logger::dumpWarnMsg(oss.str());
        }
        else
        {
            std::ofstream ofs(rfreq_dist_filepath);
            if (!ofs.is_open())
            {
                oss.clear();
                oss.str("");
                oss << "Failed to open the recent frequency distribution file " << rfreq_dist_filepath;
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }

            // Dump header
            ofs << "rfreq,objcnt" << std::endl;

            // Dump body
            for (typename std::multimap<size_t, size_t, std::less<size_t>>::const_iterator const_iter = rfreq_objcnt_map_.cbegin(); const_iter != rfreq_objcnt_map_.cend(); ++const_iter)
            {
                ofs << const_iter->first << "," << const_iter->second << std::endl;
            }

            ofs.close();
        }

        // For inter-arrival distribution
        std::string iat_dist_filepath = "";
        PathUtils::getTraceAnalysisIatDistFilepath(iat_dist_filepath);
        if (PathUtils::isFileExist(iat_dist_filepath))
        {
            oss.clear();
            oss.str("");
            oss << "The inter-arrival distribution file " << iat_dist_filepath << " already exists -> skip dumping";
            Logger::dumpWarnMsg(oss.str());
        }
        else
        {
            std::ofstream ofs(iat_dist_filepath);
            if (!ofs.is_open())
            {
                oss.clear();
                oss.str("");
                oss << "Failed to open the inter-arrival distribution file " << iat_dist_filepath;
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }

            // Dump header
            ofs << "iat,iac" << std::endl;

            // Dump body
            for (typename std::multimap<size_t, size_t, std::less<size_t>>::const_iterator const_iter = iat_iac_map_.cbegin(); const_iter != iat_iac_map_.cend(); ++const_iter)
            {
                ofs << const_iter->first << "," << const_iter->second << std::endl;
            }

            ofs.close();
        }

        // For outdated-heavy-hitter distribution
        std::string ohh_dist_filepath = "";
        PathUtils::getTraceAnalysisOhhDistFilepath(ohh_dist_filepath);
        if (PathUtils::isFileExist(ohh_dist_filepath))
        {
            oss.clear();
            oss.str("");
            oss << "The outdated heavy hitter distribution file " << ohh_dist_filepath << " already exists -> skip dumping";
            Logger::dumpWarnMsg(oss.str());
        }
        else
        {
            std::ofstream ofs(ohh_dist_filepath);
            if (!ofs.is_open())
            {
                oss.clear();
                oss.str("");
                oss << "Failed to open the outdated heavy hitter distribution file " << ohh_dist_filepath;
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }

            // Dump header
            ofs << "ohh_aggcnt,obj_aggcnt,ohh_ratio" << std::endl;

            // Dump body
            for (size_t i = 0; i < perperiod_ohh_aggcnt_.size(); i++)
            {
                const size_t ohh_aggcnt = perperiod_ohh_aggcnt_[i];
                const size_t obj_aggcnt = perperiod_obj_aggcnt_[i];
                const double ohh_ratio = static_cast<double>(ohh_aggcnt) / obj_aggcnt;

                ofs << ohh_aggcnt << "," << obj_aggcnt << "," << ohh_ratio << std::endl;
            }

            ofs.close();
        }

        return;
    }

    template <typename KeyClass>
    void TraceAnalyzer<KeyClass>::clear_()
    {
        // For overall trace statistics
        avg_weight_ = 0.0;
        item_count_ = 0;
        period_count_ = 0;
        interval_count_ = 0;
        key_freq_map_.clear();
        duration_us_ = 0;

        // For first-interval recent frequency distribution
        perinterval_key_rfreq_map_.clear();
        rfreq_objcnt_map_.clear();

        // For inter-arrival distribution
        key_lat_map_.clear();
        iat_iac_map_.clear();

        // For outdated heavy hitter detection
        lat_lookup_table_.clear();
        lat_sorted_map_.clear();
        ohh_set_.clear();
        perperiod_ohh_aggcnt_.clear();
        perperiod_obj_aggcnt_.clear();

        return;
    }
} // namespace reef

#endif // TRACE_ANALYZER_H
