/*
 * Created on: 2025-06-13.
 *
 * This file defines the main function to make a test for recent HH detection.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#include <cstddef> // size_t
#include <sstream> // ostringstream
#include <vector> // vector

#include "global/constant.h"
#include "global/cli.h"
#include "global/defines.h"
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

    reef::Logger::dumpInfoMsg("Prepare detectors and workload...");

    // (1) Prepare constants

    // Get CLI parameters
    const size_t k = reef::CLI::getK();
    //const size_t recent_interval = reef::CLI::getRecentInterval();
    const size_t lookup_period = reef::CLI::getLookupPeriod();
    const size_t lookup_period_count = reef::CLI::getLookupPeriodCount();

    // (2) Prepare groundtruth detectors

    // Get all groundtruth filepaths
    std::vector<std::string> groundtruth_filepath_vec;
    reef::PathUtils::getRecentGroundtruthFilepaths(groundtruth_filepath_vec); // For CLI::getRecentInterval()
    std::ostringstream oss;
    oss << "The number of groundtruth filepaths " << groundtruth_filepath_vec.size() << " does not match the lookup period count " << lookup_period_count;
    DEBUG_ASSERT(groundtruth_filepath_vec.size() == lookup_period_count, oss.str());

    // Create groundtruth detector instances
    std::vector<reef::DetectorPtrVariant> groundtruth_detector_ptr_variant_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        // Init and get the current groundtruth instance
        reef::DetectorPtrVariant& groundtruth_detector_ptr_variant_ref = groundtruth_detector_ptr_variant_vec[period_idx];
        reef::HhdFactory::initHhdDetector(groundtruth_detector_ptr_variant_ref);
        reef::HhdFactory::getHhdDetector(groundtruth_detector_ptr_variant_ref, GROUNDTRUTH_HHD_NAME);

        // Load per-object frequenty from the current groundtruth file
        const std::string& groundtruth_filepath = groundtruth_filepath_vec[period_idx];
        std::visit([&groundtruth_filepath](auto&& groundtruth_detector_ptr) {
            groundtruth_detector_ptr->deserialize(groundtruth_filepath);
        }, groundtruth_detector_ptr_variant_ref);

        // Dump memory usage of the current groundtruth detector
        size_t groundtruth_memory_usage = std::visit([](auto&& groundtruth_detector_ptr) { return groundtruth_detector_ptr->getMemoryUsage(); }, groundtruth_detector_ptr_variant_ref);
        oss.clear();
        oss.str("");
        oss << "Memory usage of " << period_idx << "th groundtruth detector: " << groundtruth_memory_usage << " bytes";
        reef::Logger::dumpNormalMsg(oss.str());
    }

    // (3) Query groundtruth detectors
    
    // NOTE: lookup time is NOT used by groundtruth detector
    const size_t groundtruth_lookup_time = 0;

    // Query top-k HHs for precision and recall
    std::vector<reef::MultiKeyVariant> groundtruth_multi_key_variant_vec(lookup_period_count); // With ranking information (used for ARE calculation)
    std::vector<reef::KeySetVariant> groundtruth_key_set_variant_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Period " << period_idx << " to query groundtruth top-k objects";
        reef::Logger::dumpInfoMsg(oss.str());
#endif

        reef::MultiKeyVariant& groundtruth_multi_key_variant_ref = groundtruth_multi_key_variant_vec[period_idx];
        reef::KeySetVariant& groundtruth_key_set_variant_ref = groundtruth_key_set_variant_vec[period_idx];
        reef::KeyFactory::initMultiKey(groundtruth_multi_key_variant_ref);
        reef::KeySetFactory::initKeySet(groundtruth_key_set_variant_ref);

        const reef::DetectorPtrVariant& groundtruth_detector_ptr_variant = groundtruth_detector_ptr_variant_vec[period_idx];
        std::visit([&groundtruth_multi_key_variant_ref, &groundtruth_key_set_variant_ref, k, groundtruth_lookup_time](auto&& groundtruth_detector_ptr) {
            groundtruth_detector_ptr->getTopK(k, groundtruth_multi_key_variant_ref, groundtruth_key_set_variant_ref, groundtruth_lookup_time, false);
        }, groundtruth_detector_ptr_variant);
    }

    // Query frequencies of groundtruth top-k objects for ARE
    std::vector<std::vector<size_t>> groundtruth_freq_vector_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "Period " << period_idx << " to query groundtruth frequencies";
        reef::Logger::dumpInfoMsg(oss.str());
#endif

        std::vector<size_t>& groundtruth_freq_vector_ref = groundtruth_freq_vector_vec[period_idx];
        groundtruth_freq_vector_ref.clear();

        const reef::DetectorPtrVariant& groundtruth_detector_ptr_variant = groundtruth_detector_ptr_variant_vec[period_idx];
        const reef::MultiKeyVariant& groundtruth_multi_key_variant = groundtruth_multi_key_variant_vec[period_idx];
        std::visit([&groundtruth_multi_key_variant, &groundtruth_freq_vector_ref, groundtruth_lookup_time](auto&& groundtruth_detector_ptr) {
            groundtruth_detector_ptr->getFreqVector(groundtruth_multi_key_variant, groundtruth_freq_vector_ref, groundtruth_lookup_time);
        }, groundtruth_detector_ptr_variant);
    }

    // (4) Prepare HH detector

    // Create HH detector instance
    reef::DetectorPtrVariant detector_ptr_variant;
    reef::HhdFactory::initHhdDetector(detector_ptr_variant);
    reef::HhdFactory::getHhdDetector(detector_ptr_variant);

    // Prepare metrics for HH detector
    std::vector<reef::MultiKeyVariant> multi_key_variant_vec(lookup_period_count);
    std::vector<reef::KeySetVariant> key_set_variant_vec(lookup_period_count);
    std::vector<std::vector<size_t>> freq_vector_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        reef::KeyFactory::initMultiKey(multi_key_variant_vec[period_idx]);
        reef::KeySetFactory::initKeySet(key_set_variant_vec[period_idx]);
        freq_vector_vec[period_idx].clear();
    }

    // (5) Prepare workloads

    // Load trace files
    reef::LoaderPtrVariant loader_ptr_variant;
    reef::LoaderFactory::initTraceLoader(loader_ptr_variant);
    reef::LoaderFactory::getTraceLoader(loader_ptr_variant, true);

    // (6) Stream processing (as well as query HH detector for recent statistics)
    
    reef::Logger::dumpInfoMsg("Start stream processing...");

    // Update HH detector for each item in the workload
    const size_t item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);
    size_t global_start_timestamp = 0;
    size_t current_period_idx = 0;
    size_t prev_period_idx = 0;
    for (size_t item_idx = 0; item_idx < item_count; ++item_idx)
    {
        // Get current item
        reef::ItemVariant item_variant;
        reef::ItemFactory::initItem(item_variant);
        std::visit([item_idx, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(item_idx, item_variant); }, loader_ptr_variant);

        // Check time to determine whether to query the HH detector before updating for the current item
        const size_t current_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant);
        if (item_idx == 0)
        {
            global_start_timestamp = current_timestamp;
            current_period_idx = 0;
            prev_period_idx = 0;
        }
        else
        {
            oss.clear();
            oss.str("");
            oss << "The current timestamp " << current_timestamp << " should not be smaller than the global start timestamp " << global_start_timestamp;
            DEBUG_ASSERT(current_timestamp >= global_start_timestamp, oss.str());
            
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
                oss.clear();
                oss.str("");
                oss << "The current period index " << current_period_idx << " must be greater than the previous period index " << prev_period_idx;
                DEBUG_ASSERT(current_period_idx > prev_period_idx, oss.str());
            
                oss.clear();
                oss.str("");
                oss << "The previous period index " << prev_period_idx << " exceeds the lookup period count " << lookup_period_count;
                DEBUG_ASSERT(prev_period_idx < lookup_period_count, oss.str());

                size_t lookup_time_for_prev_period = global_start_timestamp + (prev_period_idx + 1) * lookup_period;

#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "Period " << prev_period_idx << " with lookup time " << lookup_time_for_prev_period;
                reef::Logger::dumpInfoMsg(oss.str());
#endif
                
                // Query top-k HHs within the previous period
                reef::MultiKeyVariant& multi_key_variant_ref = multi_key_variant_vec[prev_period_idx];
                reef::KeySetVariant& key_set_variant_ref = key_set_variant_vec[prev_period_idx];
                std::visit([&multi_key_variant_ref, &key_set_variant_ref, k, lookup_time_for_prev_period](auto&& detector_ptr) { detector_ptr->getTopK(k, multi_key_variant_ref, key_set_variant_ref, lookup_time_for_prev_period, false); }, detector_ptr_variant);

                // Query frequencies of groundtruth top-k objects within the previous period
                const reef::MultiKeyVariant& groundtruth_multi_key_variant = groundtruth_multi_key_variant_vec[prev_period_idx];
                std::vector<size_t>& freq_vector_ref = freq_vector_vec[prev_period_idx];;
                std::visit([&groundtruth_multi_key_variant, &freq_vector_ref, lookup_time_for_prev_period](auto&& detector_ptr) { detector_ptr->getFreqVector(groundtruth_multi_key_variant, freq_vector_ref, lookup_time_for_prev_period); }, detector_ptr_variant);

                // Update period index
                prev_period_idx = current_period_idx;
            }
        }

        if (current_period_idx >= lookup_period_count)
        {
            oss.clear();
            oss.str("");
            oss << "Arrive at the end of the last lookup period with " << item_idx << " items -> stop stream processing";
            reef::Logger::dumpWarnMsg(oss.str());
            break;
        }

        // Update HH detector
        std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant);

        // Arrive at the last item (including the current item)
        if (item_idx == item_count - 1)
        {
            size_t lookup_time_for_cur_period = global_start_timestamp + (current_period_idx + 1) * lookup_period;

#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "Period " << current_period_idx << " with lookup time " << lookup_time_for_cur_period;
            reef::Logger::dumpInfoMsg(oss.str());
#endif
            
            // Query top-k HHs within the current period
            reef::MultiKeyVariant& multi_key_variant_ref = multi_key_variant_vec[current_period_idx];
            reef::KeySetVariant& key_set_variant_ref = key_set_variant_vec[current_period_idx];
            std::visit([&multi_key_variant_ref, &key_set_variant_ref, k, lookup_time_for_cur_period](auto&& detector_ptr) { detector_ptr->getTopK(k, multi_key_variant_ref, key_set_variant_ref, lookup_time_for_cur_period, false); }, detector_ptr_variant);

            // Query frequencies of groundtruth top-k objects within the current period
            const reef::MultiKeyVariant& groundtruth_multi_key_variant = groundtruth_multi_key_variant_vec[current_period_idx];
            std::vector<size_t>& freq_vector_ref = freq_vector_vec[current_period_idx];;
            std::visit([&groundtruth_multi_key_variant, &freq_vector_ref, lookup_time_for_cur_period](auto&& detector_ptr) { detector_ptr->getFreqVector(groundtruth_multi_key_variant, freq_vector_ref, lookup_time_for_cur_period); }, detector_ptr_variant);
        }
    }

    // Dump memory usage of HH detector
    size_t memory_usage = std::visit([](auto&& detector_ptr) { return detector_ptr->getMemoryUsage(); }, detector_ptr_variant);
    oss.clear();
    oss.str("");
    oss << "Memory usage of HH detector: " << memory_usage << " bytes";
    reef::Logger::dumpNormalMsg(oss.str());

    // (7) Dump metrics
    
    reef::Logger::dumpInfoMsg("Query HH detectors...");

    // Calculate precision and recall
    std::vector<double> precision_vec(lookup_period_count);
    std::vector<double> recall_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        const reef::KeySetVariant& key_set_variant = key_set_variant_vec[period_idx];
        const reef::KeySetVariant& groundtruth_key_set_variant = groundtruth_key_set_variant_vec[period_idx];

        size_t groundtruth_hh_count = std::visit([](auto&& groundtruth_key_set) { return groundtruth_key_set.getKeycnt(); }, groundtruth_key_set_variant);
        size_t hh_count = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, key_set_variant);

        precision_vec[period_idx] = reef::MetricUtils::calcPrecision(key_set_variant, groundtruth_key_set_variant);
        recall_vec[period_idx] = reef::MetricUtils::calcRecall(key_set_variant, groundtruth_key_set_variant);

        oss.clear();
        oss.str("");
        oss << "Period " << period_idx << " - Groundtruth HH count: " << groundtruth_hh_count << "; HH count: " << hh_count << "; Precision: " << precision_vec[period_idx] << "; Recall: " << recall_vec[period_idx];
        reef::Logger::dumpNormalMsg(oss.str());
    }

    // Calculate ARE
    std::vector<double> ARE_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        const std::vector<size_t>& freq_vector = freq_vector_vec[period_idx];
        const std::vector<size_t>& groundtruth_freq_vector = groundtruth_freq_vector_vec[period_idx];

        ARE_vec[period_idx] = reef::MetricUtils::calcARE(freq_vector, groundtruth_freq_vector);
        oss.clear();
        oss.str("");
        oss << "Period " << period_idx << " - ARE: " << ARE_vec[period_idx] * 100 << "%";
        reef::Logger::dumpNormalMsg(oss.str());
    }

    // Calculate average metrics
    double avg_precision = 0.0;
    double avg_recall = 0.0;
    double avg_ARE = 0.0;
    for (size_t period_idx = 0; period_idx < lookup_period_count; ++period_idx)
    {
        avg_precision += precision_vec[period_idx];
        avg_recall += recall_vec[period_idx];
        avg_ARE += ARE_vec[period_idx];
    }
    avg_precision /= lookup_period_count;
    avg_recall /= lookup_period_count;
    avg_ARE /= lookup_period_count;
    oss.clear();
    oss.str("");
    oss << "Average Precision: " << avg_precision << "; Average Recall: " << avg_recall << "; Average ARE: " << avg_ARE * 100 << "%";
    reef::Logger::dumpNormalMsg(oss.str());

    return 0;
}
