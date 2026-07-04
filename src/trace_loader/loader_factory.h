/*
 * Created on: 2025-06-04.
 *
 * This file defines the factory class for trace loaders.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef LOADER_FACTORY_H
#define LOADER_FACTORY_H

#include "trace_loader/loader_ptr_variant.h"

namespace reef
{
    class LoaderFactory
    {
    public:
        static void initTraceLoader(LoaderPtrVariant& loader_ptr_variant_ref);
        static void getTraceLoader(LoaderPtrVariant& loader_ptr_variant_ref, const bool is_recent_detection);
    private:
        template<typename KeyClass>
        static void getTraceLoader_(LoaderPtrVariant& loader_ptr_variant_ref, const bool is_recent_detection);
    };
} // namespace reef

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "trace_loader/facebook_csv_loader.h"
#include "trace_loader/pcap_loader.h"
#include "trace_loader/sipscan_csv_loader.h"
#include "trace_loader/spmf_loader.h"
#include "trace_loader/tragen_csv_loader.h"
#include "trace_loader/zipf_csv_loader.h"
#include "utils/logger.h"

namespace reef
{
    template<typename KeyClass>
    void LoaderFactory::getTraceLoader_(LoaderPtrVariant& loader_ptr_variant_ref, const bool is_recent_detection)
    {
        // Get trace file type from CLI parameters
        const std::string trace_file_type = CLI::getTraceFileType();

        if (trace_file_type == PCAP_TRACE_FILE_TYPE)
        {
            loader_ptr_variant_ref = std::make_unique<PcapLoader<KeyClass>>(is_recent_detection);
        }
        else if (trace_file_type == CSV_TRACE_FILE_TYPE)
        {
            const std::string trace_name = CLI::getTraceName();
            if (trace_name == FACEBOOK_TRACE_NAME)
            {
                loader_ptr_variant_ref = std::make_unique<FacebookCsvLoader<KeyClass>>(is_recent_detection, true); // Facebook has header line
            }
            else if (trace_name == SIPSCAN_TRACE_NAME)
            {
                loader_ptr_variant_ref = std::make_unique<SipscanCsvLoader<KeyClass>>(is_recent_detection, true); // Sipscan has header line
            }
            else if (trace_name == TRAGENWEB_TRACE_NAME || trace_name == TRAGENVIDEO_TRACE_NAME)
            {
                loader_ptr_variant_ref = std::make_unique<TragenCsvLoader<KeyClass>>(is_recent_detection, false); // Tragen has NO header line
            }
            else if (trace_name == ZIPF_TRACE_NAME)
            {
                loader_ptr_variant_ref = std::make_unique<ZipfCsvLoader<KeyClass>>(is_recent_detection, true); // Zipf has header line
            }
            else
            {
                std::ostringstream oss;
                oss << "Unsupported CSV trace name: " << trace_name;
                DEBUG_ASSERT(false, oss.str());
            }
        }
        else if (trace_file_type == SPMF_TRACE_FILE_TYPE)
        {
            loader_ptr_variant_ref = std::make_unique<SpmfLoader<KeyClass>>(is_recent_detection);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported trace file type to get trace loader: " << trace_file_type;
            DEBUG_ASSERT(false, oss.str());
        }

        return;
    }
} // namespace reef

#endif // LOADER_FACTORY_H
