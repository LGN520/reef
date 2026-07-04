/*
 * Created on: 2025-06-06.
 *
 * This file defines the main function to preprocess groundtruth for global HH detection.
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

    reef::Logger::dumpInfoMsg("Prepare detector and workload...");

    // (1) Prepare groundtruth detector

    // Check the groundtruth file of global HH detection
    std::string groundtruth_filepath;
    reef::PathUtils::getGlobalGroundtruthFilepath(groundtruth_filepath);

    if (reef::PathUtils::isFileExist(groundtruth_filepath))
    {
        std::ostringstream oss;
        oss << "Groundtruth file " << groundtruth_filepath << " already exists -> no need to preprocess traces again";
        reef::Logger::dumpWarnMsg(oss.str());
        return 0;
    }

    // Create groundtruth HH detector instance
    // NOTE: hhd_name in CLI parameters is not used during preprocess, which must use groundtruth detector
    reef::DetectorPtrVariant detector_ptr_variant;
    reef::HhdFactory::initHhdDetector(detector_ptr_variant);
    reef::HhdFactory::getHhdDetector(detector_ptr_variant, GROUNDTRUTH_HHD_NAME);

    // (2) Prepare workloads

    // Load trace files
    reef::LoaderPtrVariant loader_ptr_variant;
    reef::LoaderFactory::initTraceLoader(loader_ptr_variant);
    reef::LoaderFactory::getTraceLoader(loader_ptr_variant, false);

    // (3) Stream processing

    reef::Logger::dumpInfoMsg("Start stream processing...");

    // Update groundtruth HH detector for each item in the workload
    const size_t item_count = std::visit([](auto&& loader_ptr) { return loader_ptr->getItemCount(); }, loader_ptr_variant);
    for (size_t i = 0; i < item_count; ++i)
    {
        reef::ItemVariant item_variant;
        reef::ItemFactory::initItem(item_variant);
        std::visit([i, &item_variant](auto&& loader_ptr) { loader_ptr->getItem(i, item_variant); }, loader_ptr_variant);
        std::visit([&item_variant](auto&& detector_ptr) { detector_ptr->update(item_variant); }, detector_ptr_variant);
    }

    // Dump memory usage of groundtruth detector
    size_t groundtruth_memory_usage = std::visit([](auto&& detector_ptr) { return detector_ptr->getMemoryUsage(); }, detector_ptr_variant);
    std::ostringstream oss;
    oss << "Memory usage of groundtruth detector: " << groundtruth_memory_usage << " bytes";
    reef::Logger::dumpNormalMsg(oss.str());

    // (4) Serialize groundtruth
    
    reef::Logger::dumpInfoMsg("Serialize groundtruth...");

    // Dump per-object frequency to the groundtruth file
    // NOTE: we do NOT only dump top-k objects and their frequencies, to avoid duplicate preprocessing for different values of k
    std::visit([&groundtruth_filepath](auto&& detector_ptr) {
        detector_ptr->serialize(groundtruth_filepath);
    }, detector_ptr_variant);

    return 0;
}
