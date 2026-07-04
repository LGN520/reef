/*
 * Created on: 2025-07-25.
 *
 * This file defines the main function to make a performance test for recent HH detection with dynamic recent intervals.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#include <cstddef> // size_t
#include <sstream> // ostringstream
#include <vector> // vector

#include "global/constant.h"
#include "global/cli.h"
#include "hhd/hhd_factory.h"
#include "item/item_factory.h"
#include "key/key_factory.h"
#include "key/key_set_factory.h"
#include "trace_loader/loader_factory.h"
#include "utils/latency_hist.h"
#include "utils/logger.h"
#include "utils/timer.h"

int main(int argc, char **argv)
{
    // Parse CLI parameters (also load the profile JSON file)
    reef::CLI::parseParameters(argc, argv);
    
    if (reef::CLI::getHhdName() == GROUNDTRUTH_HHD_NAME)
    {
        std::ostringstream oss;
        oss << "hhd_name in CLI parameters should not be " << GROUNDTRUTH_HHD_NAME;
        reef::Logger::dumpErrorMsg(oss.str());
        exit(1);
    }

    reef::Logger::dumpInfoMsg("Prepare detector and workload...");

    // (1) Prepare constants

    const size_t k = reef::CLI::getK();
    const size_t lookup_period = reef::CLI::getLookupPeriod();
    const size_t lookup_period_count = reef::CLI::getLookupPeriodCount();

    // (2) Prepare HH detector

    // Create HH detector instance
    reef::DetectorPtrVariant detector_ptr_variant;
    reef::HhdFactory::initHhdDetector(detector_ptr_variant);
    reef::HhdFactory::getHhdDetector(detector_ptr_variant);

    const std::vector<size_t> dynamic_changepoints = reef::CLI::getDynamicChangepoints();
    const std::vector<size_t> dynamic_intervals = reef::CLI::getDynamicIntervals();

    // (3) Prepare workloads

    // Load trace files
    reef::LoaderPtrVariant loader_ptr_variant;
    reef::LoaderFactory::initTraceLoader(loader_ptr_variant);
    reef::LoaderFactory::getTraceLoader(loader_ptr_variant, true);

    // (4) Stream processing
    
    reef::Logger::dumpInfoMsg("Start stream processing...");

    // Update HH detector for each item in the workload
    // For stream processing
    size_t global_start_timestamp = 0;
    size_t global_lookup_timestamp = 0;
    size_t current_period_idx = 0;
    size_t prev_period_idx = 0;
    size_t cur_dynamic_idx = 0;
    const size_t item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);
    // For performance evaluation
    size_t update_start_time_ns = 0; // For overall throughput
    size_t update_end_time_ns = 0; // For throughput
    size_t update_item_count = 0; // For overall throughput
    std::vector<size_t> perperiod_update_end_time_ns(lookup_period_count, 0); // For per-period throughput
    std::vector<size_t> perperiod_update_item_index(lookup_period_count, 0); // For per-period throughput
    size_t prev_update_time_ns = 0; // For per-item latency
    reef::LatencyHist update_latency_hist; // For overall per-item latency
    std::vector<reef::LatencyHist> perperiod_update_latency_hist(lookup_period_count, reef::LatencyHist()); // For per-period per-item latency
    // Set start time for throughput and latency
    update_start_time_ns = reef::Timer::getCurrentTimeNs();
    prev_update_time_ns = update_start_time_ns;
    for (size_t i = 0; i < item_count; ++i)
    {
        // Get current item
        reef::ItemVariant item_variant;
        reef::ItemFactory::initItem(item_variant);
        std::visit([i, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(i, item_variant); }, loader_ptr_variant);

        // Update start timestamp and current period index
        const size_t current_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant);
        bool is_curperiod_first_item = false;
        if (i == 0)
        {
            global_start_timestamp = current_timestamp;
            current_period_idx = 0;
            prev_period_idx = 0;

            is_curperiod_first_item = true;
        }
        else
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "The current timestamp " << current_timestamp << " should not be smaller than the global start timestamp " << global_start_timestamp;
            DEBUG_ASSERT(current_timestamp >= global_start_timestamp, oss.str());
#endif
            
            if (current_timestamp > global_start_timestamp)
            {
                current_period_idx = (current_timestamp - global_start_timestamp - 1) / lookup_period;
            }
            else
            {
                current_period_idx = 0;
            }

            if (current_period_idx != prev_period_idx) // Period switching
            {
                is_curperiod_first_item = true;

                prev_period_idx = current_period_idx;
            }
        }

        DEBUG_ASSERT(current_period_idx == prev_period_idx, "Current period index must be equal to the previous period index after lookups if any");

        // Finish the last period (excluding current item)
        if (current_period_idx >= lookup_period_count)
        {
            // For overall throughput
            update_end_time_ns = prev_update_time_ns;
            update_item_count = i;

            // For per-period throughput
            perperiod_update_end_time_ns[current_period_idx - 1] = prev_update_time_ns;
            perperiod_update_item_index[current_period_idx - 1] = i;
            
            std::ostringstream oss;
            oss << "Arrive at the end of the last lookup period with " << update_item_count << " items -> stop stream processing";
            reef::Logger::dumpWarnMsg(oss.str());
            break;
        }

        // Change recent interval if needed
        // Conditions: (i) the first time enter the current period; (ii) still exist unapplied dynamic intervals/changepoints; (iii) the closest changepoint matches the current period
        if (is_curperiod_first_item && cur_dynamic_idx < dynamic_changepoints.size() && dynamic_changepoints[cur_dynamic_idx] == current_period_idx)
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Change recent interval from " << reef::CLI::getRecentInterval() << " to " << dynamic_intervals[cur_dynamic_idx] << " at the beginning of period " << current_period_idx;
            reef::Logger::dumpInfoMsg(oss.str());
#endif

            reef::CLI::updateForDynamicIntervalAndPeriod(dynamic_intervals[cur_dynamic_idx]);

            cur_dynamic_idx += 1;
        }

        // Update per-period performance metrics for the previsou period if needed
        if (is_curperiod_first_item && current_period_idx > 0) // Period switching
        {
            // For per-period throughput
            perperiod_update_end_time_ns[current_period_idx - 1] = prev_update_time_ns;
            perperiod_update_item_index[current_period_idx - 1] = i;
        }

        // Update HH detector
        std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant);

        // Update the global lookup timestamp
        global_lookup_timestamp = current_timestamp;

        // Update latency histogram
        size_t current_update_time_ns = reef::Timer::getCurrentTimeNs();
        size_t latency_ns = current_update_time_ns - prev_update_time_ns; // Latency of current processed item
        // For overall latency
        update_latency_hist.update(latency_ns);
        // For per-period latency
        perperiod_update_latency_hist[current_period_idx].update(latency_ns);
        // Update for next item
        prev_update_time_ns = current_update_time_ns;

        // Arrive at the last item (including the current item)
        if (i == item_count - 1)
        {
            // For overall throughput
            update_end_time_ns = current_update_time_ns;
            update_item_count = item_count;

            // For per-period throughput
            perperiod_update_end_time_ns[current_period_idx] = current_update_time_ns;
            perperiod_update_item_index[current_period_idx] = item_count;
        }
    }

    // Calculate overall performance statistics of stream processing
    size_t update_time_ns = update_end_time_ns - update_start_time_ns;
    double update_thpt = static_cast<double>(update_item_count) / update_time_ns * NS_PERSECOND; // items per second
    const std::string update_latency_str = update_latency_hist.getLatencyStr();

    // Dump overall performance statistics of stream processing
    std::ostringstream oss;
    oss << "Stream processing finished with " << update_item_count << " items in " << update_time_ns / NS_PERUS << " us" << std::endl;
    oss << "Update throughput: " << update_thpt << " items/s" << std::endl;
    oss << "Update latency: " << update_latency_str;
    reef::Logger::dumpNormalMsg(oss.str());

    // Dump per-period performance statistics
    size_t prev_period_start_time_ns = update_start_time_ns;
    size_t prev_period_update_item_idx = 0;
#ifdef ENABLE_DEBUG
    size_t perperiod_item_count_sum = 0;
    size_t perperiod_update_time_ns_sum = 0;
#endif
    std::vector<double> perperiod_update_thpt;
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        // Calculate per-period performance statistics
        size_t cur_period_update_time_ns = perperiod_update_end_time_ns[period_idx] - prev_period_start_time_ns;
        size_t cur_period_update_item_count = perperiod_update_item_index[period_idx] - prev_period_update_item_idx;
        double cur_period_update_thpt = static_cast<double>(cur_period_update_item_count) / cur_period_update_time_ns * NS_PERSECOND; // items per second
        const std::string cur_period_update_latency_str = perperiod_update_latency_hist[period_idx].getLatencyStr();

#ifdef ENABLE_DEBUG
        perperiod_item_count_sum += cur_period_update_item_count;
        perperiod_update_time_ns_sum += cur_period_update_time_ns;
#endif

        perperiod_update_thpt.push_back(cur_period_update_thpt);

        // Dump per-period performance statistics
        oss.clear();
        oss.str("");
        oss << "Period " << period_idx << " with " << cur_period_update_item_count << " items in " << cur_period_update_time_ns / NS_PERUS << " us" << std::endl;
        oss << "Period throughput: " << cur_period_update_thpt << " items/s" << std::endl;
        oss << "Period latency: " << cur_period_update_latency_str;
        reef::Logger::dumpNormalMsg(oss.str());

        prev_period_start_time_ns = perperiod_update_end_time_ns[period_idx];
        prev_period_update_item_idx = perperiod_update_item_index[period_idx];
    }
#ifdef ENABLE_DEBUG
    DEBUG_ASSERT(perperiod_item_count_sum == update_item_count, "perperiod_item_count_sum should be equal to update_item_count");
    DEBUG_ASSERT(perperiod_update_time_ns_sum == update_time_ns, "perperiod_update_time_ns_sum should be equal to update_time_ns");
#endif

    // Dump ranging average performance statistics
    const size_t dynamic_changepoint_cnt = dynamic_changepoints.size();
    std::vector<double> ranging_update_thpt_vec;
    double cur_avg_thpt = 0.0;
    cur_dynamic_idx = 0;
    size_t cur_range_startidx = 0;
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        if (cur_dynamic_idx < dynamic_changepoint_cnt) // Still with dynamic changepoints
        {
            if (period_idx < dynamic_changepoints[cur_dynamic_idx])
            {
                cur_avg_thpt += perperiod_update_thpt[period_idx];
            }
            else // period_idx == dynamic_changepoints[cur_dynamic_idx]
            {
                // Update metrics for range [cur_range_startidx, period_idx)
                const double cur_range_periodcnt = period_idx - cur_range_startidx;
                if (cur_range_periodcnt == 0)
                {
                    cur_avg_thpt = 0;
                }
                else
                {
                    cur_avg_thpt /= cur_range_periodcnt;
                }
                ranging_update_thpt_vec.push_back(cur_avg_thpt);

                // Initialize metrics for period_idx
                cur_avg_thpt = perperiod_update_thpt[period_idx];

                cur_range_startidx = period_idx;
                cur_dynamic_idx += 1;
            }
        }
        else // Finish all dynamic changepoints
        {
            cur_avg_thpt += perperiod_update_thpt[period_idx];
        }

        if (period_idx == lookup_period_count - 1) // Arrive at the last lookup period
        {
            // Update metrics for range [cur_range_startidx, lookup_period_count]
            const double cur_range_periodcnt = period_idx - cur_range_startidx + 1; // NOTE: period_idx >= cur_range_startidx -> cur_range_periodcnt >= 1
            cur_avg_thpt /= cur_range_periodcnt;
            ranging_update_thpt_vec.push_back(cur_avg_thpt);
        }
    }
    oss.clear();
    oss.str("");
    const size_t rangecnt = ranging_update_thpt_vec.size();
    oss << "Per-range update thpt: ";
    for (size_t range_idx = 0; range_idx < rangecnt; ++range_idx)
    {
        oss << ranging_update_thpt_vec[range_idx];
        if (range_idx < rangecnt - 1)
        {
            oss << ", ";
        }
    }
    reef::Logger::dumpNormalMsg(oss.str());

    // (5) Query HH detector and dump performance metrics
    // NOTE: as queries occur offline and not our focus, here we simply repeat top-k and point queries multiple times with the same interval and lookup time to take a glimpse of the query performance
    
    reef::Logger::dumpInfoMsg("Query HH detector...");

    // Measure top-k queries
    size_t topk_start_time_ns = reef::Timer::getCurrentTimeNs(); // For throughput
    size_t prev_topk_start_time_ns = topk_start_time_ns; // For latency
    reef::LatencyHist topk_latency_hist; // For latency
    reef::MultiKeyVariant multi_key_variant_for_getfreq; // For getFreq query
    for (size_t i = 0; i < lookup_period_count; i++)
    {
        // Query top-k HHs for precision and recall
        reef::MultiKeyVariant multi_key_variant; // With ranking information (used for ARE calculation)
        reef::KeyFactory::initMultiKey(multi_key_variant);
        reef::KeySetVariant key_set_variant;
        reef::KeySetFactory::initKeySet(key_set_variant);
        std::visit([&multi_key_variant, &key_set_variant, k, global_lookup_timestamp](auto&& detector_ptr) { detector_ptr->getTopK(k, multi_key_variant, key_set_variant, global_lookup_timestamp, true); }, detector_ptr_variant);

        if (i == 0)
        {
            multi_key_variant_for_getfreq = multi_key_variant; // Save the top-k result for getFreq query
        }

        // Update latency histogram
        size_t current_topk_end_time_ns = reef::Timer::getCurrentTimeNs();
        size_t latency_ns = current_topk_end_time_ns - prev_topk_start_time_ns;
        topk_latency_hist.update(latency_ns);
        prev_topk_start_time_ns = current_topk_end_time_ns; // Update for next query
    }
    size_t topk_end_time_ns = reef::Timer::getCurrentTimeNs(); // For throughput

    // Dump performance statistics of top-k query
    size_t topk_time_ns = topk_end_time_ns - topk_start_time_ns;
    double topk_thpt = static_cast<double>(lookup_period_count) / topk_time_ns * NS_PERSECOND; // lookup periods per second
    const std::string topk_latency_str = topk_latency_hist.getLatencyStr();
    oss.clear();
    oss.str("");
    oss << "Top-k query finished with " << lookup_period_count << " lookup periods in " << topk_time_ns / NS_PERUS << " us" << std::endl;
    oss << "Top-k query throughput: " << topk_thpt << " queries/s" << std::endl;
    oss << "Top-k query latency: " << topk_latency_str;
    reef::Logger::dumpNormalMsg(oss.str());

    // Measure getFreq queries
    size_t getfreq_start_time_ns = reef::Timer::getCurrentTimeNs(); // For throughput
    size_t prev_getfreq_start_time_ns = getfreq_start_time_ns; // For latency
    reef::LatencyHist getfreq_latency_hist; // For latency
    for (size_t i = 0; i < lookup_period_count; i++)
    {
        // Query frequencies of groundtruth top-k objects for ARE
        std::vector<size_t> freq_vector;
        std::visit([&multi_key_variant_for_getfreq, &freq_vector, global_lookup_timestamp](auto&& detector_ptr) { detector_ptr->getFreqVector(multi_key_variant_for_getfreq, freq_vector, global_lookup_timestamp); }, detector_ptr_variant);

        // Update latency histogram
        size_t current_getfreq_end_time_ns = reef::Timer::getCurrentTimeNs();
        size_t latency_ns = current_getfreq_end_time_ns - prev_getfreq_start_time_ns;
        getfreq_latency_hist.update(latency_ns);
        prev_getfreq_start_time_ns = current_getfreq_end_time_ns; // Update for next query
    }
    size_t getfreq_end_time_ns = reef::Timer::getCurrentTimeNs(); // For throughput

    // Dump performance statistics of getFreq query
    size_t getfreq_time_ns = getfreq_end_time_ns - getfreq_start_time_ns;
    double getfreq_thpt = static_cast<double>(lookup_period_count) / getfreq_time_ns * NS_PERSECOND; // lookup periods per second
    const std::string getfreq_latency_str = getfreq_latency_hist.getLatencyStr();
    oss.clear();
    oss.str("");
    oss << "GetFreq query finished with " << lookup_period_count << " lookup periods in " << getfreq_time_ns / NS_PERUS << " us" << std::endl;
    oss << "GetFreq query throughput: " << getfreq_thpt << " queries/s" << std::endl;
    oss << "GetFreq query latency: " << getfreq_latency_str;
    reef::Logger::dumpNormalMsg(oss.str());

    return 0;
}
