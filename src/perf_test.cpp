/*
 * Created on: 2025-06-24.
 *
 * This file defines the main function to make a test for performance.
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
    const size_t item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);
    // For performance evaluation
    size_t update_start_time_ns = 0; // For throughput
    size_t update_end_time_ns = 0; // For throughput
    size_t update_item_count = 0; // For throughput
    size_t prev_update_time_ns = 0; // For latency
    reef::LatencyHist update_latency_hist; // For latency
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
        if (i == 0)
        {
            global_start_timestamp = current_timestamp;
            current_period_idx = 0;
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
        }

        // Finish the last lookup period (excluding current item)
        if (current_period_idx >= lookup_period_count)
        {
            update_item_count = i;
            update_end_time_ns = prev_update_time_ns;
            
            std::ostringstream oss;
            oss << "Arrive at the end of the last lookup period with " << update_item_count << " items -> stop stream processing";
            reef::Logger::dumpWarnMsg(oss.str());
            break;
        }

        // Update HH detector
        std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant);

        // Update the global lookup timestamp
        global_lookup_timestamp = current_timestamp;

        // Update latency histogram
        size_t current_update_time_ns = reef::Timer::getCurrentTimeNs();
        size_t latency_ns = current_update_time_ns - prev_update_time_ns; // Latency of current processed item
        update_latency_hist.update(latency_ns);
        prev_update_time_ns = current_update_time_ns; // Update for next item

        // Arrive at the last item (including the current item)
        if (i == item_count - 1)
        {
            update_item_count = item_count;
            update_end_time_ns = current_update_time_ns;
        }
    }

    // Dump performance statistics of stream processing
    size_t update_time_ns = update_end_time_ns - update_start_time_ns;
    double update_thpt = static_cast<double>(update_item_count) / update_time_ns * NS_PERSECOND; // items per second
    const std::string update_latency_str = update_latency_hist.getLatencyStr();
    std::ostringstream oss;
    oss << "Stream processing finished with " << update_item_count << " items in " << update_time_ns / NS_PERUS << " us" << std::endl;
    oss << "Update throughput: " << update_thpt << " items/s" << std::endl;
    oss << "Update latency: " << update_latency_str;
    reef::Logger::dumpNormalMsg(oss.str());

    // (5) Query HH detector and dump performance metrics
    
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
