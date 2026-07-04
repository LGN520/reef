/*
 * Created on: 2025-05-29.
 *
 * This file defines the factory class for HHD detectors.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef HHD_FACTORY_H
#define HHD_FACTORY_H

#include "hhd/detector_ptr_variant.h"

namespace reef
{
    class HhdFactory
    {
    public:
        static void initHhdDetector(DetectorPtrVariant& detector_ptr_variant_ref);
        static void getHhdDetector(DetectorPtrVariant& detector_ptr_variant_ref, const std::string& specified_hhd_name = "");

        static bool useHeapHhd(const std::string& specified_hhd_name = "");
        static bool useRecencyHhd(const std::string& specified_hhd_name = "");
        static bool qmaxLikeHhd(const std::string& specified_hhd_name = "");
        static bool squidLikeHhd(const std::string& specified_hhd_name = "");
        static bool windowBasedHhd(const std::string& specified_hhd_name = "");
        static bool isReefHhd(const std::string& specified_hhd_name = "");
        static bool isReefSquidHhd(const std::string& specified_hhd_name = ""); // Reef + SQUID
        static bool isReefRecentoHhd(const std::string& specified_hhd_name = ""); // Reef + RecenTo
        static bool isReefSketchHhd(const std::string& specified_hhd_name = ""); // Reef + custom sketch
    private:
        template <typename KeyClass>
        static void initHhdDetector_(DetectorPtrVariant& detector_ptr_variant_ref);

        template <typename KeyClass>
        static void getHhdDetector_(DetectorPtrVariant& detector_ptr_variant_ref, const std::string& specified_hhd_name);
    };
} // namespace reef

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "hhd/cms_detector.h"
#include "hhd/conquest_detector.h"
#include "hhd/dsketch_detector.h"
#include "hhd/groundtruth_detector.h"
#include "hhd/hashpipe_detector.h"
#include "hhd/heavykeeper_detector.h"
#include "hhd/mg_detector.h"
#include "hhd/qmax_detector.h"
#include "hhd/recento_detector.h"
#include "hhd/reefrecentov1_detector.h"
#include "hhd/reefrecentov2_detector.h"
#include "hhd/reefrecentov3_detector.h"
#include "hhd/reefrecentov4_detector.h"
#include "hhd/reefsketchv4_detector.h"
#include "hhd/reefsquidv1_detector.h"
#include "hhd/reefsquidv2_detector.h"
#include "hhd/reefsquidv3_detector.h"
#include "hhd/reefsquidv4_detector.h"
#include "hhd/smed_detector.h"
#include "hhd/sps_detector.h"
#include "hhd/squid_detector.h"
#include "hhd/sequential_zeroing_detector.h"
#include "hhd/memento_detector.h"
#include "hhd/precision_detector.h"
#include "hhd/promsketch_detector.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    void HhdFactory::initHhdDetector_(DetectorPtrVariant& detector_ptr_variant_ref)
    {
        detector_ptr_variant_ref = std::unique_ptr<BaseDetector<KeyClass>>(nullptr);
        return;
    }

    template <typename KeyClass>
    void HhdFactory::getHhdDetector_(DetectorPtrVariant& detector_ptr_variant_ref, const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        // Create HH detector
        initHhdDetector_<KeyClass>(detector_ptr_variant_ref);
        if (hhd_name == CMS_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<CmsDetector<KeyClass>>();
        }
        else if (hhd_name == CONQUEST_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<ConquestDetector<KeyClass>>();
        }
        else if (hhd_name == DSKETCH_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<DsketchDetector<KeyClass>>();
        }
        else if (hhd_name == GROUNDTRUTH_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<GroundtruthDetector<KeyClass>>();
        }
        else if (hhd_name == HASHPIPE_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<HashpipeDetector<KeyClass>>();
        }
        else if (hhd_name == HEAVYKEEPER_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<HeavykeeperDetector<KeyClass>>();
        }
        else if (hhd_name == MG_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<MgDetector<KeyClass>>();
        }
        else if (hhd_name == QMAX_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<QmaxDetector<KeyClass>>();
        }
        else if (hhd_name == RECENTO_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<RecentoDetector<KeyClass>>();
        }
        else if (hhd_name == REEFRECENTOV1_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefrecentov1Detector<KeyClass>>();
        }
        else if (hhd_name == REEFRECENTOV2_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefrecentov2Detector<KeyClass>>();
        }
        else if (hhd_name == REEFRECENTOV3_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefrecentov3Detector<KeyClass>>();
        }
        else if (hhd_name == REEFRECENTOV4_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefrecentov4Detector<KeyClass>>();
        }
        else if (hhd_name == REEFSKETCHV4_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefsketchv4Detector<KeyClass>>();
        }
        else if (hhd_name == REEFSQUIDV1_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefsquidv1Detector<KeyClass>>();
        }
        else if (hhd_name == REEFSQUIDV2_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefsquidv2Detector<KeyClass>>();
        }
        else if (hhd_name == REEFSQUIDV3_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefsquidv3Detector<KeyClass>>();
        }
        else if (hhd_name == REEFSQUIDV4_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<Reefsquidv4Detector<KeyClass>>();
        }
        else if (hhd_name == SMED_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<SmedDetector<KeyClass>>();
        }
        else if (hhd_name == SPS_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<SpsDetector<KeyClass>>();
        }
        else if (hhd_name == SQUID_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<SquidDetector<KeyClass>>();
        }
        else if (hhd_name == SZ_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<SequentialZeroingDetector<KeyClass>>();
        }
        else if (hhd_name == MEMENTO_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<MementoDetector<KeyClass>>();
        }
        else if (hhd_name == PRECISION_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<PrecisionDetector<KeyClass>>();
        }
        else if (hhd_name == PROMSKETCH_HHD_NAME)
        {
            detector_ptr_variant_ref = std::make_unique<PromsketchDetector<KeyClass>>();
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported HHD name: " << hhd_name;
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

#ifdef ENABLE_DEBUG
        bool not_nullptr = std::visit([](auto&& detector_ptr) { return detector_ptr != nullptr; }, detector_ptr_variant_ref);
        std::ostringstream oss;
        oss << "Failed to create HHD detector for name: " << hhd_name;
        DEBUG_ASSERT(not_nullptr, oss.str());
#endif

        return;
    }
} // namespace reef

#endif // HHD_FACTORY_H
