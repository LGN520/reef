/*
 * Created on: 2025-06-12.
 *
 * This file defines the main function to preprocess groundtruth for recent HH detection.
 * 
 * NOTE: for each lookup time after a lookup period, prepare the groundtruth tracking the items from lookup time - recent interval to lookup time.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "hhd/hhd_factory.h"
#include "item/item_factory.h"
#include "trace_loader/loader_factory.h"
#include "utils/logger.h"
#include "utils/path_utils.h"

int main(int argc, char **argv)
{
    // Parse CLI parameters (also load the profile JSON file)
    reef::CLI::parseParameters(argc, argv);

    reef::Logger::dumpInfoMsg("Prepare detectors and workload...");

    // (1) Prepare constants

    // Get CLI parameters
    const size_t recent_interval = reef::CLI::getRecentInterval();
    const size_t lookup_period = reef::CLI::getLookupPeriod();
    const size_t lookup_period_count = reef::CLI::getLookupPeriodCount();

    // Calculate the maximum number of corresponding periods for an item
    const size_t max_per_interval_period_count = (recent_interval - 1) / lookup_period + 1; // E.g., 2 for interval of 10 and period of 5
    const size_t max_corresponding_period_count = max_per_interval_period_count + 1; // NOTE: add one more +1 for boundary item, as the recent interval refers to a perioid is bidirection-inclusive, i.e., [t - interval, t]

    // (2) Prepare groundtruth detectors

    // Check the groundtruth directory of recent HH detection
    std::string groundtruth_dirpath;
    reef::PathUtils::getRecentGroundtruthDirpath(groundtruth_dirpath); // For CLI::getRecentInterval()

    if (reef::PathUtils::isDirExist(groundtruth_dirpath))
    {
        std::ostringstream oss;
        oss << "The groundtruth directory " << groundtruth_dirpath << " already exists -> assume all groundtruth files exist and hence no need to preprocess traces again";
        reef::Logger::dumpWarnMsg(oss.str());
        return 0;
    }

    // Get all groundtruth filepaths
    std::vector<std::string> groundtruth_filepath_vec;
    reef::PathUtils::getRecentGroundtruthFilepaths(groundtruth_filepath_vec); // For CLI::getRecentInterval()
    std::ostringstream oss;
    oss << "The number of groundtruth filepaths " << groundtruth_filepath_vec.size() << " does not match the lookup period count " << lookup_period_count;
    DEBUG_ASSERT(groundtruth_filepath_vec.size() == lookup_period_count, oss.str());

    // Create all groundtruth detector instances in advance, as an item could update multiple corresponding groundtruth detectors
    // NOTE: hhd_name in CLI parameters is not used during preprocess, which must use groundtruth detector
    std::vector<reef::DetectorPtrVariant> detector_ptr_variant_vec(lookup_period_count);
    for (size_t period_idx = 0; period_idx < lookup_period_count; period_idx++)
    {
        reef::HhdFactory::initHhdDetector(detector_ptr_variant_vec[period_idx]);
        reef::HhdFactory::getHhdDetector(detector_ptr_variant_vec[period_idx], GROUNDTRUTH_HHD_NAME);
    }

    // (3) Prepare workloads

    // Load trace files
    reef::LoaderPtrVariant loader_ptr_variant;
    reef::LoaderFactory::initTraceLoader(loader_ptr_variant);
    reef::LoaderFactory::getTraceLoader(loader_ptr_variant, true);

    // (4) Stream processing
    
    reef::Logger::dumpInfoMsg("Start stream processing...");

    // Update corresponding groundtruth detectors for each item in the workload
    const size_t item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);
    size_t global_start_timestamp = 0;
    for (size_t item_idx = 0; item_idx < item_count; ++item_idx)
    {
        // Get current item
        reef::ItemVariant item_variant;
        reef::ItemFactory::initItem(item_variant);
        std::visit([item_idx, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(item_idx, item_variant); }, loader_ptr_variant);

        // Locate the start period for the current item
        size_t start_period_idx = 0;
        const size_t current_timestamp = std::visit([](auto&& item) { return item.getTimestampUsec(); }, item_variant);
        if (item_idx == 0)
        {
            // Get the start timestamp of the first item
            global_start_timestamp = current_timestamp;
        }
        else
        {
            // Get the start period index of the current item
            oss.clear();
            oss.str("");
            oss << "The current timestamp " << current_timestamp << " should not be smaller than the global start timestamp " << global_start_timestamp;
            DEBUG_ASSERT(current_timestamp >= global_start_timestamp, oss.str());
            
            if (current_timestamp > global_start_timestamp)
            {
                start_period_idx = (current_timestamp - global_start_timestamp - 1) / lookup_period;
            }
            else
            {
                start_period_idx = 0;
            }
        }

        // Finish the last lookup period (excluding the current item)
        if (start_period_idx >= lookup_period_count)
        {
            break;
        }

        // Update correpsonding groundtruth detectors
        for (size_t relative_period_idx = 0; relative_period_idx < max_corresponding_period_count; relative_period_idx++)
        {
            const size_t current_period_idx = start_period_idx + relative_period_idx;

            // The current period index exceeds the lookup period count, so we stop updating for the current item
            if (current_period_idx >= lookup_period_count)
            {
                break;
            }

            // Check if the current item is located in the current_period_idx
            // NOTE: recent_interval can be either larger or smaller than lookup_period
            // -> (1) detector_ptr_variant_vec[current_period_idx] is used to track the items within the recent interval until current_period_right_rtime, instead of those within the lookup period until current_period_right_rtime
            // -> (2) so current_period_left_rtime = current_period_right_rtime - recent_interval instead of current_period_right_rtime - lookup_period
            size_t current_period_right_rtime = (current_period_idx + 1) * lookup_period + global_start_timestamp;
            size_t current_period_left_rtime = 0;
            if (current_period_right_rtime > recent_interval)
            {
                current_period_left_rtime = current_period_right_rtime - recent_interval;
            }
            if (current_timestamp >= current_period_left_rtime && current_timestamp <= current_period_right_rtime)
            {
                // Update the current groundtruth detector
                reef::DetectorPtrVariant& detector_ptr_variant_ref = detector_ptr_variant_vec[current_period_idx];
                std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant_ref);
            }
        }
    }

    // (5) Serialize groundtruth
    
    reef::Logger::dumpInfoMsg("Serialize groundtruth...");

    // Dump information of groundtruth detectors
    for (size_t period_idx = 0; period_idx < lookup_period_count; period_idx++)
    {
        reef::DetectorPtrVariant& detector_ptr_variant_ref = detector_ptr_variant_vec[period_idx];
        const std::string& groundtruth_filepath = groundtruth_filepath_vec[period_idx];

        // Dump memory usage of current groundtruth detector
        size_t groundtruth_memory_usage = std::visit([](auto&& detector_ptr) { return detector_ptr->getMemoryUsage(); }, detector_ptr_variant_ref);
        oss.clear();
        oss.str("");
        oss << "Memory usage of " << period_idx << "th groundtruth detector: " << groundtruth_memory_usage << " bytes";
        reef::Logger::dumpNormalMsg(oss.str());

        // Dump per-object frequency to the current groundtruth file
        // NOTE: we do NOT only dump top-k objects and their frequencies, to avoid duplicate preprocessing for different values of k
        std::visit([&groundtruth_filepath](auto&& detector_ptr) {
            detector_ptr->serialize(groundtruth_filepath);
        }, detector_ptr_variant_ref);
    }
    
    return 0;
}
