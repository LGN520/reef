/*
 * Created on: 2025-06-05.
 *
 * This file defines the main function to make a test for global HH detection.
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
#include "utils/logger.h"
#include "utils/metric_utils.h"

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

    // (2) Prepare groundtruth detector

    // Create groundtruth detector instance
    reef::DetectorPtrVariant groundtruth_detector_ptr_variant;
    reef::HhdFactory::initHhdDetector(groundtruth_detector_ptr_variant);
    reef::HhdFactory::getHhdDetector(groundtruth_detector_ptr_variant, GROUNDTRUTH_HHD_NAME);

    // Load per-object frequenty from groundtruth file
    std::string groundtruth_filepath;
    reef::PathUtils::getGlobalGroundtruthFilepath(groundtruth_filepath);
    std::visit([&groundtruth_filepath](auto&& groundtruth_detector_ptr) {
        groundtruth_detector_ptr->deserialize(groundtruth_filepath);
    }, groundtruth_detector_ptr_variant);

    // Dump memory usage of groundtruth detector
    size_t groundtruth_memory_usage = std::visit([](auto&& groundtruth_detector_ptr) { return groundtruth_detector_ptr->getMemoryUsage(); }, groundtruth_detector_ptr_variant);
    std::ostringstream oss;
    oss << "Memory usage of groundtruth detector: " << groundtruth_memory_usage << " bytes";
    reef::Logger::dumpNormalMsg(oss.str());

    // (3) Query groundtruth detector
    
    // NOTE: lookup time is NOT used by groundtruth detector
    const size_t groundtruth_lookup_time = 0;

    // Query top-k HHs for precision and recall
    reef::MultiKeyVariant groundtruth_multi_key_variant; // With ranking information (used for ARE calculation)
    reef::KeyFactory::initMultiKey(groundtruth_multi_key_variant);
    reef::KeySetVariant groundtruth_key_set_variant;
    reef::KeySetFactory::initKeySet(groundtruth_key_set_variant);
    std::visit([&groundtruth_multi_key_variant, &groundtruth_key_set_variant, k, groundtruth_lookup_time](auto&& groundtruth_detector_ptr) { groundtruth_detector_ptr->getTopK(k, groundtruth_multi_key_variant, groundtruth_key_set_variant, groundtruth_lookup_time, false); }, groundtruth_detector_ptr_variant);

    // Query frequencies of groundtruth top-k objects for ARE
    std::vector<size_t> groundtruth_freq_vector;
    std::visit([&groundtruth_multi_key_variant, &groundtruth_freq_vector, groundtruth_lookup_time](auto&& groundtruth_detector_ptr) { groundtruth_detector_ptr->getFreqVector(groundtruth_multi_key_variant, groundtruth_freq_vector, groundtruth_lookup_time); }, groundtruth_detector_ptr_variant);

    // (4) Prepare HH detector

    // Create HH detector instance
    reef::DetectorPtrVariant detector_ptr_variant;
    reef::HhdFactory::initHhdDetector(detector_ptr_variant);
    reef::HhdFactory::getHhdDetector(detector_ptr_variant);

    // (5) Prepare workloads

    // Load trace files
    reef::LoaderPtrVariant loader_ptr_variant;
    reef::LoaderFactory::initTraceLoader(loader_ptr_variant);
    reef::LoaderFactory::getTraceLoader(loader_ptr_variant, false);

    // (6) Stream processing
    
    reef::Logger::dumpInfoMsg("Start stream processing...");

    // Update HH detector for each item in the workload
    size_t global_start_timestamp = 0;
    size_t global_lookup_timestamp = 0;
    const size_t item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);
    for (size_t i = 0; i < item_count; ++i)
    {
        reef::ItemVariant item_variant;
        reef::ItemFactory::initItem(item_variant);
        std::visit([i, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(i, item_variant); }, loader_ptr_variant);
        std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant);

        if (i == 0)
        {
            global_start_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant); 
        }
        else if (i == item_count - 1)
        {
            global_lookup_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant);
        }
    }

    // Dump memory usage of HH detector
    size_t memory_usage = std::visit([](auto&& detector_ptr) { return detector_ptr->getMemoryUsage(); }, detector_ptr_variant);
    oss.str("");
    oss.clear();
    oss << "Memory usage of HH detector: " << memory_usage << " bytes";
    reef::Logger::dumpNormalMsg(oss.str());

    // Check correct recent interval if use recent HHDs for global HH detection
    if (reef::HhdFactory::useRecencyHhd())
    {
        const size_t recent_interval = reef::CLI::getRecentInterval();
        const size_t global_duration = global_lookup_timestamp - global_start_timestamp;

        oss.str("");
        oss.clear();
        oss << "Recent interval " << recent_interval << " should not be smaller than global duration " << global_duration << " if use a recent HH detector " << reef::CLI::getHhdName() << " for global HH detection";
        DEBUG_ASSERT(recent_interval >= global_duration, oss.str());

        if (reef::HhdFactory::windowBasedHhd())
        {
            const size_t sliding_window_count = reef::CLI::getSlidingWindowCount();

            oss.str("");
            oss.clear();
            oss << "Sliding window count " << sliding_window_count << " should be 1 if use a window-based HH detector " << reef::CLI::getHhdName() << " for global HH detection";
            DEBUG_ASSERT(sliding_window_count == 1, oss.str());
        }
    }

    // (7) Query HH detector and dump metrics
    
    reef::Logger::dumpInfoMsg("Query HH detector...");

    // Query top-k HHs for precision and recall
    reef::MultiKeyVariant multi_key_variant; // With ranking information (used for ARE calculation)
    reef::KeyFactory::initMultiKey(multi_key_variant);
    reef::KeySetVariant key_set_variant;
    reef::KeySetFactory::initKeySet(key_set_variant);
    std::visit([&multi_key_variant, &key_set_variant, k, global_lookup_timestamp](auto&& detector_ptr) { detector_ptr->getTopK(k, multi_key_variant, key_set_variant, global_lookup_timestamp, false); }, detector_ptr_variant);

    // Calculate precision and recall
    size_t groundtruth_hh_count = std::visit([](auto&& groundtruth_key_set) { return groundtruth_key_set.getKeycnt(); }, groundtruth_key_set_variant);
    size_t hh_count = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, key_set_variant);
    double precision = reef::MetricUtils::calcPrecision(key_set_variant, groundtruth_key_set_variant);
    double recall = reef::MetricUtils::calcRecall(key_set_variant, groundtruth_key_set_variant);
    oss.str("");
    oss.clear();
    oss << "Groundtruth HH count: " << groundtruth_hh_count << "; HH count: " << hh_count << std::endl;
    oss << "Precision: " << precision << std::endl;
    oss << "Recall: " << recall;
    reef::Logger::dumpNormalMsg(oss.str());

    // Query frequencies of groundtruth top-k objects for ARE
    std::vector<size_t> freq_vector;
    std::visit([&groundtruth_multi_key_variant, &freq_vector, global_lookup_timestamp](auto&& detector_ptr) { detector_ptr->getFreqVector(groundtruth_multi_key_variant, freq_vector, global_lookup_timestamp); }, detector_ptr_variant);

    // Calculate ARE
    double ARE = reef::MetricUtils::calcARE(freq_vector, groundtruth_freq_vector);
    oss.str("");
    oss.clear();
    oss << "ARE: " << ARE * 100 << "%";
    reef::Logger::dumpNormalMsg(oss.str());

    return 0;
}
