/*
 * Created on: 2025-07-25.
 *
 * This file defines the main function to make a test for recent HH detection with dynamic recent intervals.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#include <cstddef> // size_t
#include <sstream> // ostringstream
#include <unordered_map> // unordered_map
#include <unordered_set> // unordered_set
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
    const size_t initial_recent_interval = reef::CLI::getRecentInterval();
    const size_t initial_lookup_period = reef::CLI::getLookupPeriod();
    const size_t initial_lookup_period_count = reef::CLI::getLookupPeriodCount();
    const size_t total_duration = initial_lookup_period * initial_lookup_period_count;

    const std::vector<size_t> dynamic_changepoints = reef::CLI::getDynamicChangepoints();
    const std::vector<size_t> dynamic_intervals = reef::CLI::getDynamicIntervals();

    // (2) Prepare groundtruth detectors for both recent interval and dynamic intervals

    // Prepare all intervals
    std::unordered_set<size_t> interval_set;
    interval_set.insert(initial_recent_interval);
    for (size_t i = 0; i < dynamic_intervals.size(); ++i)
    {
        interval_set.insert(dynamic_intervals[i]);
    }

    // Prepare validflag_vec for each interval
    std::unordered_map<size_t, std::vector<bool>> perinterval_groundtruth_validflag_vec;
    // (a) Initialize validflag_vec
    for (std::unordered_set<size_t>::const_iterator set_iter = interval_set.cbegin(); set_iter != interval_set.cend(); ++set_iter)
    {
        const size_t cur_interval = *set_iter;
        const size_t cur_lookup_period_count = total_duration / cur_interval;
        perinterval_groundtruth_validflag_vec.insert(std::make_pair(cur_interval, std::vector<bool>(cur_lookup_period_count, false)));
    } 
    // (b) Enable validflags for initial_recent_interval
    size_t cur_duration = 0;
    for (size_t gt_period_idx = 0; gt_period_idx < dynamic_changepoints[0]; gt_period_idx++)
    {
        // Groundtruth period index is the same as runtime period index for initial recent interval
        perinterval_groundtruth_validflag_vec[initial_recent_interval][gt_period_idx] = true;
        cur_duration += initial_recent_interval;
    }
    // (c) Enable validflags for dynamic intervals
    for (size_t i = 0; i < dynamic_intervals.size(); i++)
    {
        size_t cur_interval = dynamic_intervals[i];

        // Groundtruth period index != runtime period index (based on the period count over the past duration for the given recent interval)
        const size_t cur_base_gt_period_idx = cur_duration / cur_interval;

        if (i < dynamic_intervals.size() - 1) // NOT the last dynamic interval
        {
            const size_t cur_valid_period_count = dynamic_changepoints[i + 1] - dynamic_changepoints[i];
            for (size_t gt_period_idx = cur_base_gt_period_idx; gt_period_idx < cur_base_gt_period_idx + cur_valid_period_count; gt_period_idx++)
            {
                perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] = true;
                cur_duration += cur_interval;
            }
        }
        else // The last dynamic interval
        {
            const size_t cur_valid_period_count = initial_lookup_period_count - dynamic_changepoints[i];
            for (size_t gt_period_idx = cur_base_gt_period_idx; gt_period_idx < cur_base_gt_period_idx + cur_valid_period_count; gt_period_idx++)
            {
                perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] = true;
                cur_duration += cur_interval;
            }
        }
    }

    // Prepare groundtruth detectors for each interval
    std::unordered_map<size_t, std::vector<std::string>> perinterval_groundtruth_filepath_vec;
    std::unordered_map<size_t, std::vector<reef::DetectorPtrVariant>> perinterval_groundtruth_detector_ptr_variant_vec; // NOTE: we load a groundtruth detector ONLY if perinterval_groundtruth_validflag_vec[interval][period_idx] = true
    for (std::unordered_set<size_t>::const_iterator set_iter = interval_set.cbegin(); set_iter != interval_set.cend(); ++set_iter)
    {
        const size_t cur_interval = *set_iter;
        const size_t cur_lookup_period_count = total_duration / cur_interval;

        // Get all groundtruth filepaths for the current interval
        perinterval_groundtruth_filepath_vec.insert(std::make_pair(cur_interval, std::vector<std::string>()));
        std::vector<std::string>& cur_groundtruth_filepath_vec_ref = perinterval_groundtruth_filepath_vec[cur_interval];
        reef::PathUtils::getRecentGroundtruthFilepaths(cur_groundtruth_filepath_vec_ref, cur_interval, cur_interval, cur_lookup_period_count);

        std::ostringstream oss;
#ifdef ENABLE_DEBUG
        oss << "The number of groundtruth filepaths " << cur_groundtruth_filepath_vec_ref.size() << " does not match current lookup period count " << cur_lookup_period_count << " for interval " << cur_interval;
        DEBUG_ASSERT(cur_groundtruth_filepath_vec_ref.size() == cur_lookup_period_count, oss.str());
#endif

        // Create groundtruth detector instances for the current interval
        perinterval_groundtruth_detector_ptr_variant_vec.insert(std::make_pair(cur_interval, std::vector<reef::DetectorPtrVariant>(cur_lookup_period_count)));
        std::vector<reef::DetectorPtrVariant>& cur_groundtruth_detector_ptr_variant_vec_ref = perinterval_groundtruth_detector_ptr_variant_vec[cur_interval];
        for (size_t gt_period_idx = 0; gt_period_idx < cur_lookup_period_count; ++gt_period_idx)
        {
            // Init and get the current groundtruth instance
            reef::DetectorPtrVariant& groundtruth_detector_ptr_variant_ref = cur_groundtruth_detector_ptr_variant_vec_ref[gt_period_idx];
            reef::HhdFactory::initHhdDetector(groundtruth_detector_ptr_variant_ref);
            reef::HhdFactory::getHhdDetector(groundtruth_detector_ptr_variant_ref, GROUNDTRUTH_HHD_NAME);

            // Load per-object frequency from the current groundtruth file ONLY if validflag is true
            if (perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] == true)
            {
                const std::string& groundtruth_filepath = cur_groundtruth_filepath_vec_ref[gt_period_idx];
                std::visit([&groundtruth_filepath](auto&& groundtruth_detector_ptr) {
                    groundtruth_detector_ptr->deserialize(groundtruth_filepath);
                }, groundtruth_detector_ptr_variant_ref);

                // Dump memory usage of the current groundtruth detector
                size_t groundtruth_memory_usage = std::visit([](auto&& groundtruth_detector_ptr) { return groundtruth_detector_ptr->getMemoryUsage(); }, groundtruth_detector_ptr_variant_ref);
                oss.clear();
                oss.str("");
                oss << "Memory usage of " << gt_period_idx << "th groundtruth detector: " << groundtruth_memory_usage << " bytes for interval " << cur_interval;
                reef::Logger::dumpNormalMsg(oss.str());
            }
        }
    }

    // (3) Query groundtruth detectors for each interval
    
    // NOTE: lookup time is NOT used by groundtruth detector
    const size_t groundtruth_lookup_time = 0;

    // Query groundtruth detectors for each interval
    std::unordered_map<size_t, std::vector<reef::MultiKeyVariant>> perinterval_groundtruth_multi_key_variant_vec; // NOTE: we conduct top-k queries ONLY if perinterval_groundtruth_validflag_vec[interval][period_idx] = true
    std::unordered_map<size_t, std::vector<reef::KeySetVariant>> perinterval_groundtruth_key_set_variant_vec; // NOTE: we conduct top-k queries ONLY if perinterval_groundtruth_validflag_vec[interval][period_idx] = true
    std::unordered_map<size_t, std::vector<std::vector<size_t>>> perinterval_groundtruth_freq_vector_vec; // NOTE: we conduct point queries ONLY if perinterval_groundtruth_validflag_vec[interval][period_idx] = true
    for (std::unordered_set<size_t>::const_iterator set_iter = interval_set.cbegin(); set_iter != interval_set.cend(); ++set_iter)
    {
        const size_t cur_interval = *set_iter;
        const size_t cur_lookup_period_count = total_duration / cur_interval;
        std::vector<reef::DetectorPtrVariant>& cur_groundtruth_detector_ptr_variant_vec_ref = perinterval_groundtruth_detector_ptr_variant_vec[cur_interval];

        // Query top-k HHs for precision and recall
        perinterval_groundtruth_multi_key_variant_vec.insert(std::make_pair(cur_interval, std::vector<reef::MultiKeyVariant>(cur_lookup_period_count)));
        std::vector<reef::MultiKeyVariant>& cur_groundtruth_multi_key_variant_vec_ref = perinterval_groundtruth_multi_key_variant_vec[cur_interval]; // With ranking information (used for ARE calculation)
        perinterval_groundtruth_key_set_variant_vec.insert(std::make_pair(cur_interval, std::vector<reef::KeySetVariant>(cur_lookup_period_count)));
        std::vector<reef::KeySetVariant>& cur_groundtruth_key_set_variant_vec_ref = perinterval_groundtruth_key_set_variant_vec[cur_interval]; // Without ranking information (used for precision and recall calculation)
        for (size_t gt_period_idx = 0; gt_period_idx < cur_lookup_period_count; ++gt_period_idx)
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Groundtruth period " << gt_period_idx << " to query groundtruth top-k objects for interval " << cur_interval;
            reef::Logger::dumpInfoMsg(oss.str());
#endif

            reef::MultiKeyVariant& groundtruth_multi_key_variant_ref = cur_groundtruth_multi_key_variant_vec_ref[gt_period_idx];
            reef::KeySetVariant& groundtruth_key_set_variant_ref = cur_groundtruth_key_set_variant_vec_ref[gt_period_idx];
            reef::KeyFactory::initMultiKey(groundtruth_multi_key_variant_ref);
            reef::KeySetFactory::initKeySet(groundtruth_key_set_variant_ref);

            // Conduct top-k queries ONLY if validflag is true
            if (perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] == true)
            {
                const reef::DetectorPtrVariant& groundtruth_detector_ptr_variant = cur_groundtruth_detector_ptr_variant_vec_ref[gt_period_idx];
                std::visit([&groundtruth_multi_key_variant_ref, &groundtruth_key_set_variant_ref, k, groundtruth_lookup_time](auto&& groundtruth_detector_ptr) {
                    groundtruth_detector_ptr->getTopK(k, groundtruth_multi_key_variant_ref, groundtruth_key_set_variant_ref, groundtruth_lookup_time, false);
                }, groundtruth_detector_ptr_variant);
            }
        }

        // Query frequencies of groundtruth top-k objects for ARE
        perinterval_groundtruth_freq_vector_vec.insert(std::make_pair(cur_interval, std::vector<std::vector<size_t>>(cur_lookup_period_count)));
        std::vector<std::vector<size_t>>& cur_groundtruth_freq_vector_vec_ref = perinterval_groundtruth_freq_vector_vec[cur_interval];
        for (size_t gt_period_idx = 0; gt_period_idx < cur_lookup_period_count; ++gt_period_idx)
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "Groundtruth period " << gt_period_idx << " to query groundtruth frequencies for interval " << cur_interval;
            reef::Logger::dumpInfoMsg(oss.str());
#endif

            std::vector<size_t>& groundtruth_freq_vector_ref = cur_groundtruth_freq_vector_vec_ref[gt_period_idx];
            groundtruth_freq_vector_ref.clear();

            // Conduct point queries ONLY if validflag is true
            if (perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] == true)
            {
                const reef::DetectorPtrVariant& groundtruth_detector_ptr_variant = cur_groundtruth_detector_ptr_variant_vec_ref[gt_period_idx];
                const reef::MultiKeyVariant& groundtruth_multi_key_variant = cur_groundtruth_multi_key_variant_vec_ref[gt_period_idx];
                std::visit([&groundtruth_multi_key_variant, &groundtruth_freq_vector_ref, groundtruth_lookup_time](auto&& groundtruth_detector_ptr) {
                    groundtruth_detector_ptr->getFreqVector(groundtruth_multi_key_variant, groundtruth_freq_vector_ref, groundtruth_lookup_time);
                }, groundtruth_detector_ptr_variant);
            }
        }
    }

    // (4) Prepare HH detector

    // Create HH detector instance
    reef::DetectorPtrVariant detector_ptr_variant;
    reef::HhdFactory::initHhdDetector(detector_ptr_variant);
    reef::HhdFactory::getHhdDetector(detector_ptr_variant);

    // Prepare metrics for HH detector
    std::vector<reef::MultiKeyVariant> multi_key_variant_vec(initial_lookup_period_count);
    std::vector<reef::KeySetVariant> key_set_variant_vec(initial_lookup_period_count);
    std::vector<std::vector<size_t>> freq_vector_vec(initial_lookup_period_count);
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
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
    size_t curinterval_start_timestamp = 0;
    size_t base_period_count = 0; // # of runtime periods before current interval
    size_t base_duration = 0; // Duration before current interval
    size_t prev_period_idx = 0; // Runtime period index of previous item
    size_t cur_dynamic_idx = 0;
    size_t cur_interval = initial_recent_interval;
    size_t cur_lookup_period = initial_lookup_period;
    for (size_t item_idx = 0; item_idx < item_count; ++item_idx)
    {
        // Get current item
        reef::ItemVariant item_variant;
        reef::ItemFactory::initItem(item_variant);
        std::visit([item_idx, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(item_idx, item_variant); }, loader_ptr_variant);

        // Check time to determine whether to query the HH detector before updating for the current item
        const size_t current_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant);
        size_t current_period_idx = 0;
        bool is_curperiod_first_item = false;
        if (item_idx == 0)
        {
            curinterval_start_timestamp = current_timestamp;
            base_period_count = 0;
            base_duration = 0;
            prev_period_idx = 0;

            current_period_idx = 0;
            is_curperiod_first_item = true;
        }
        else
        {
#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "The current timestamp " << current_timestamp << " should not be smaller than the current-interval start timestamp " << curinterval_start_timestamp;
            DEBUG_ASSERT(current_timestamp >= curinterval_start_timestamp, oss.str());
#endif
            
            if (current_timestamp > curinterval_start_timestamp)
            {
                current_period_idx = base_period_count + (current_timestamp - curinterval_start_timestamp - 1) / cur_lookup_period;
            }
            else
            {
                current_period_idx = base_period_count;
            }

            if (current_period_idx != prev_period_idx) // Runtime period switching
            {
                is_curperiod_first_item = true;

#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "The current runtime period index " << current_period_idx << " must be greater than the previous runtime period index " << prev_period_idx;
                DEBUG_ASSERT(current_period_idx > prev_period_idx, oss.str());
            
                oss.clear();
                oss.str("");
                oss << "The previous runtime period index " << prev_period_idx << " exceeds the initial lookup period count " << initial_lookup_period_count;
                DEBUG_ASSERT(prev_period_idx < initial_lookup_period_count, oss.str());
#endif

                const size_t prev_relative_gt_period_idx = prev_period_idx - base_period_count;
                const size_t lookup_time_for_prev_period = curinterval_start_timestamp + (prev_relative_gt_period_idx + 1) * cur_lookup_period;
                const size_t prev_gt_period_idx = base_duration / cur_lookup_period + prev_relative_gt_period_idx;

                std::ostringstream lookup_oss;
                lookup_oss << "Runtime period " << prev_period_idx << " with lookup time " << lookup_time_for_prev_period << " for groundtruth period " << prev_gt_period_idx << " under current interval " << cur_interval << " and lookup period " << cur_lookup_period;
                reef::Logger::dumpInfoMsg(lookup_oss.str());
                
                // Query top-k HHs within the previous period
                reef::MultiKeyVariant& multi_key_variant_ref = multi_key_variant_vec[prev_period_idx];
                reef::KeySetVariant& key_set_variant_ref = key_set_variant_vec[prev_period_idx];
                std::visit([&multi_key_variant_ref, &key_set_variant_ref, k, lookup_time_for_prev_period](auto&& detector_ptr) { detector_ptr->getTopK(k, multi_key_variant_ref, key_set_variant_ref, lookup_time_for_prev_period, false); }, detector_ptr_variant);

                // Query frequencies of groundtruth top-k objects within the previous period
                DEBUG_ASSERT(perinterval_groundtruth_validflag_vec[reef::CLI::getRecentInterval()][prev_gt_period_idx] == true, "validflag should be true to retrieve top-k objects from the corresponding groundtruth for point queries");
                const reef::MultiKeyVariant& groundtruth_multi_key_variant = perinterval_groundtruth_multi_key_variant_vec[reef::CLI::getRecentInterval()][prev_gt_period_idx]; // NOTE: CLI::recent_interval_ will not be changed before queries for the previous period
                std::vector<size_t>& freq_vector_ref = freq_vector_vec[prev_period_idx];;
                std::visit([&groundtruth_multi_key_variant, &freq_vector_ref, lookup_time_for_prev_period](auto&& detector_ptr) { detector_ptr->getFreqVector(groundtruth_multi_key_variant, freq_vector_ref, lookup_time_for_prev_period); }, detector_ptr_variant);

                // Update period index
                prev_period_idx = current_period_idx;
            }
        }

        DEBUG_ASSERT(current_period_idx == prev_period_idx, "Current runtime period index must be equal to the previous runtime period index after lookups if any");

        // Finish the last period
        if (current_period_idx >= initial_lookup_period_count)
        {
            std::ostringstream oss;
            oss << "Arrive at the end of the last lookup period with " << item_idx << " items -> stop stream processing";
            reef::Logger::dumpWarnMsg(oss.str());
            break;
        }

        // Change recent interval if needed (NOTE: after X lookup periods -> conduct queries with the original recent interval for the previous period)
        // Conditions: (i) the first time enter the current period; (ii) still exist unapplied dynamic intervals/changepoints; (iii) the closest changepoint matches the current period
        if (is_curperiod_first_item && cur_dynamic_idx < dynamic_changepoints.size() && dynamic_changepoints[cur_dynamic_idx] == current_period_idx)
        {
            std::ostringstream oss;
            oss << "Change recent interval from " << reef::CLI::getRecentInterval() << " to " << dynamic_intervals[cur_dynamic_idx] << " at the beginning of runtime period " << current_period_idx;
            reef::Logger::dumpInfoMsg(oss.str());

            reef::CLI::updateForDynamicIntervalAndPeriod(dynamic_intervals[cur_dynamic_idx]);

            curinterval_start_timestamp = current_timestamp;
            const size_t prev_interval = cur_interval;
            const size_t prev_base_period_count = base_period_count; // # of periods before previous interval
            base_period_count = current_period_idx; // # of periods before current interval
            base_duration += prev_interval * (base_period_count - prev_base_period_count); // Increase with the duration under previous interval

            cur_dynamic_idx += 1;
            cur_interval = reef::CLI::getRecentInterval();
            cur_lookup_period = reef::CLI::getLookupPeriod();
        }

        // Update HH detector
        std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant);

        // Arrive at the last item (including the current item)
        if (item_idx == item_count - 1)
        {
            const size_t cur_relative_gt_period_idx = current_period_idx - base_period_count;
            size_t lookup_time_for_cur_period = curinterval_start_timestamp + (cur_relative_gt_period_idx + 1) * cur_lookup_period;
            const size_t cur_gt_period_idx = base_duration / cur_lookup_period + cur_relative_gt_period_idx;

            std::ostringstream lookup_oss;
            lookup_oss << "Runtime period " << current_period_idx << " with lookup time " << lookup_time_for_cur_period << " for groundtruth period " << cur_gt_period_idx << " under current interval " << cur_interval << " and lookup period " << cur_lookup_period;
            reef::Logger::dumpInfoMsg(lookup_oss.str());
            
            // Query top-k HHs within the current period
            reef::MultiKeyVariant& multi_key_variant_ref = multi_key_variant_vec[current_period_idx];
            reef::KeySetVariant& key_set_variant_ref = key_set_variant_vec[current_period_idx];
            std::visit([&multi_key_variant_ref, &key_set_variant_ref, k, lookup_time_for_cur_period](auto&& detector_ptr) { detector_ptr->getTopK(k, multi_key_variant_ref, key_set_variant_ref, lookup_time_for_cur_period, false); }, detector_ptr_variant);

            // Query frequencies of groundtruth top-k objects within the current period
            DEBUG_ASSERT(perinterval_groundtruth_validflag_vec[reef::CLI::getRecentInterval()][cur_gt_period_idx] == true, "validflag should be true to retrieve top-k objects from the corresponding groundtruth for point queries");
            const reef::MultiKeyVariant& groundtruth_multi_key_variant = perinterval_groundtruth_multi_key_variant_vec[reef::CLI::getRecentInterval()][cur_gt_period_idx]; // NOTE: CLI::recent_interval_ will not be changed before queries for the current period
            std::vector<size_t>& freq_vector_ref = freq_vector_vec[current_period_idx];;
            std::visit([&groundtruth_multi_key_variant, &freq_vector_ref, lookup_time_for_cur_period](auto&& detector_ptr) { detector_ptr->getFreqVector(groundtruth_multi_key_variant, freq_vector_ref, lookup_time_for_cur_period); }, detector_ptr_variant);
        }
    }

    // Dump memory usage of HH detector
    size_t memory_usage = std::visit([](auto&& detector_ptr) { return detector_ptr->getMemoryUsage(); }, detector_ptr_variant);
    std::ostringstream oss;
    oss << "Memory usage of HH detector: " << memory_usage << " bytes";
    reef::Logger::dumpNormalMsg(oss.str());

    // (7) Dump metrics
    
    reef::Logger::dumpInfoMsg("Query HH detectors...");

    // Calculate precision and recall
    cur_dynamic_idx = 0;
    cur_interval = initial_recent_interval;
    std::vector<double> precision_vec(initial_lookup_period_count);
    std::vector<double> recall_vec(initial_lookup_period_count);
    cur_duration = 0;
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        const reef::KeySetVariant& key_set_variant = key_set_variant_vec[period_idx];

        // Update cur_interval if necessary
        if (cur_dynamic_idx < dynamic_changepoints.size() && dynamic_changepoints[cur_dynamic_idx] == period_idx)
        {
            cur_interval = dynamic_intervals[cur_dynamic_idx];
            cur_dynamic_idx += 1;
        }
        const size_t gt_period_idx = cur_duration / cur_interval;

        DEBUG_ASSERT(perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] == true, "validflag should be true to retrieve top-k objects from the corresponding groundtruth for precision and recall");

        const reef::KeySetVariant& groundtruth_key_set_variant = perinterval_groundtruth_key_set_variant_vec[cur_interval][gt_period_idx];

        size_t groundtruth_hh_count = std::visit([](auto&& groundtruth_key_set) { return groundtruth_key_set.getKeycnt(); }, groundtruth_key_set_variant);
        size_t hh_count = std::visit([](auto&& key_set) { return key_set.getKeycnt(); }, key_set_variant);

        precision_vec[period_idx] = reef::MetricUtils::calcPrecision(key_set_variant, groundtruth_key_set_variant);
        recall_vec[period_idx] = reef::MetricUtils::calcRecall(key_set_variant, groundtruth_key_set_variant);

        oss.clear();
        oss.str("");
        oss << "Runtime period " << period_idx << " with interval " << cur_interval << " for groundtruth period " << gt_period_idx << " - Groundtruth HH count: " << groundtruth_hh_count << "; HH count: " << hh_count << "; Precision: " << precision_vec[period_idx] << "; Recall: " << recall_vec[period_idx];
        reef::Logger::dumpNormalMsg(oss.str());

        cur_duration += cur_interval;
    }

    // Calculate ARE
    cur_interval = initial_recent_interval;
    cur_dynamic_idx = 0;
    std::vector<double> ARE_vec(initial_lookup_period_count);
    cur_duration = 0;
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        const std::vector<size_t>& freq_vector = freq_vector_vec[period_idx];

        // Update cur_interval if necessary
        if (cur_dynamic_idx < dynamic_changepoints.size() && dynamic_changepoints[cur_dynamic_idx] == period_idx)
        {
            cur_interval = dynamic_intervals[cur_dynamic_idx];
            cur_dynamic_idx += 1;
        }
        const size_t gt_period_idx = cur_duration / cur_interval;

        DEBUG_ASSERT(perinterval_groundtruth_validflag_vec[cur_interval][gt_period_idx] == true, "validflag should be true to retrieve freqs from the corresponding groundtruth for ARE");

        const std::vector<size_t>& groundtruth_freq_vector = perinterval_groundtruth_freq_vector_vec[cur_interval][gt_period_idx];

        ARE_vec[period_idx] = reef::MetricUtils::calcARE(freq_vector, groundtruth_freq_vector);
        oss.clear();
        oss.str("");
        oss << "Runtime period " << period_idx << " with interval " << cur_interval << " for groundtruth period " << gt_period_idx << " - ARE: " << ARE_vec[period_idx] * 100 << "%";
        reef::Logger::dumpNormalMsg(oss.str());

        cur_duration += cur_interval;
    }

    // Calculate overall average metrics
    double avg_precision = 0.0;
    double avg_recall = 0.0;
    double avg_ARE = 0.0;
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        avg_precision += precision_vec[period_idx];
        avg_recall += recall_vec[period_idx];
        avg_ARE += ARE_vec[period_idx];
    }
    avg_precision /= initial_lookup_period_count;
    avg_recall /= initial_lookup_period_count;
    avg_ARE /= initial_lookup_period_count;
    oss.clear();
    oss.str("");
    oss << "Average Precision: " << avg_precision << "; Average Recall: " << avg_recall << "; Average ARE: " << avg_ARE * 100 << "%";
    reef::Logger::dumpNormalMsg(oss.str());

    // Dump per-period metrics to simplify result collection
    oss.clear();
    oss.str("");
    oss << "Per-period precision: ";
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        oss << precision_vec[period_idx];
        if (period_idx < initial_lookup_period_count - 1)
        {
            oss << ", ";
        }
    }
    oss << std::endl;
    oss << "Per-period recall: ";
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        oss << recall_vec[period_idx];
        if (period_idx < initial_lookup_period_count - 1)
        {
            oss << ", ";
        }
    }
    oss << std::endl;
    oss << "Per-period ARE: ";
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        oss << ARE_vec[period_idx] * 100 << "%";
        if (period_idx < initial_lookup_period_count - 1)
        {
            oss << ", ";
        }
    }
    reef::Logger::dumpNormalMsg(oss.str());

    // Dump ranging average metrics (before/after each dynamic change point)
    const size_t dynamic_changepoint_cnt = dynamic_changepoints.size();
    std::vector<double> ranging_precision_vec;
    std::vector<double> ranging_recall_vec;
    std::vector<double> ranging_ARE_vec;
    double cur_avg_precision = 0.0;
    double cur_avg_recall = 0.0;
    double cur_avg_ARE = 0.0;
    cur_dynamic_idx = 0;
    size_t cur_range_startidx = 0;
    for (size_t period_idx = 0; period_idx < initial_lookup_period_count; ++period_idx)
    {
        if (cur_dynamic_idx < dynamic_changepoint_cnt) // Still with dynamic changepoints
        {
            if (period_idx < dynamic_changepoints[cur_dynamic_idx])
            {
                cur_avg_precision += precision_vec[period_idx];
                cur_avg_recall += recall_vec[period_idx];
                cur_avg_ARE += ARE_vec[period_idx];
            }
            else // period_idx == dynamic_changepoints[cur_dynamic_idx]
            {
                // Update metrics for range [cur_range_startidx, period_idx)
                const double cur_range_periodcnt = period_idx - cur_range_startidx;
                if (cur_range_periodcnt == 0)
                {
                    cur_avg_precision = 0;
                    cur_avg_recall = 0;
                    cur_avg_ARE = 0;
                }
                else
                {
                    cur_avg_precision /= cur_range_periodcnt;
                    cur_avg_recall /= cur_range_periodcnt;
                    cur_avg_ARE /= cur_range_periodcnt;
                }
                ranging_precision_vec.push_back(cur_avg_precision);
                ranging_recall_vec.push_back(cur_avg_recall);
                ranging_ARE_vec.push_back(cur_avg_ARE);

                // Initialize metrics for period_idx
                cur_avg_precision = precision_vec[period_idx];
                cur_avg_recall = recall_vec[period_idx];
                cur_avg_ARE = ARE_vec[period_idx];

                cur_range_startidx = period_idx;
                cur_dynamic_idx += 1;
            }
        }
        else // Finish all dynamic changepoints
        {
            cur_avg_precision += precision_vec[period_idx];
            cur_avg_recall += recall_vec[period_idx];
            cur_avg_ARE += ARE_vec[period_idx];
        }

        if (period_idx == initial_lookup_period_count - 1) // Arrive at the last lookup period
        {
            // Update metrics for range [cur_range_startidx, initial_lookup_period_count]
            const double cur_range_periodcnt = period_idx - cur_range_startidx + 1; // NOTE: period_idx >= cur_range_startidx -> cur_range_periodcnt >= 1
            cur_avg_precision /= cur_range_periodcnt;
            cur_avg_recall /= cur_range_periodcnt;
            cur_avg_ARE /= cur_range_periodcnt;
            ranging_precision_vec.push_back(cur_avg_precision);
            ranging_recall_vec.push_back(cur_avg_recall);
            ranging_ARE_vec.push_back(cur_avg_ARE);
        }
    }
    const size_t rangecnt = ranging_precision_vec.size();
    oss.clear();
    oss.str("");
    oss << "Per-range precision: ";
    for (size_t range_idx = 0; range_idx < rangecnt; ++range_idx)
    {
        oss << ranging_precision_vec[range_idx];
        if (range_idx < rangecnt - 1)
        {
            oss << ", ";
        }
    }
    oss << std::endl;
    oss << "Per-range recall: ";
    for (size_t range_idx = 0; range_idx < rangecnt; ++range_idx)
    {
        oss << ranging_recall_vec[range_idx];
        if (range_idx < rangecnt - 1)
        {
            oss << ", ";
        }
    }
    oss << std::endl;
    oss << "Per-range ARE: ";
    for (size_t range_idx = 0; range_idx < rangecnt; ++range_idx)
    {
        oss << ranging_ARE_vec[range_idx];
        if (range_idx < rangecnt - 1)
        {
            oss << ", ";
        }
    }
    reef::Logger::dumpNormalMsg(oss.str());

    return 0;
}
