/*
 * Created on: 2025-08-06.
 *
 * This file defines the factory class for trace analyzer.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ANALYZER_FACTORY_H
#define ANALYZER_FACTORY_H

#include "trace_analyzer/analyzer_ptr_variant.h"

namespace reef
{
    class AnalyzerFactory
    {
    public:
        static void initTraceAnalyzer(AnalyzerPtrVariant& analyzer_ptr_variant_ref);
        static void getTraceAnalyzer(AnalyzerPtrVariant& analyzer_ptr_variant_ref);
    private:
        template <typename KeyClass>
        static void initTraceAnalyzer_(AnalyzerPtrVariant& analyzer_ptr_variant_ref);

        template <typename KeyClass>
        static void getTraceAnalyzer_(AnalyzerPtrVariant& analyzer_ptr_variant_ref);
    };
} // namespace reef

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "trace_analyzer/trace_anlayzer.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    void AnalyzerFactory::initTraceAnalyzer_(AnalyzerPtrVariant& analyzer_ptr_variant_ref)
    {
        analyzer_ptr_variant_ref = std::unique_ptr<TraceAnalyzer<KeyClass>>(nullptr);
        return;
    }

    template <typename KeyClass>
    void AnalyzerFactory::getTraceAnalyzer_(AnalyzerPtrVariant& analyzer_ptr_variant_ref)
    {
        // Create trace analyzer
        initTraceAnalyzer_<KeyClass>(analyzer_ptr_variant_ref);
        analyzer_ptr_variant_ref = std::make_unique<TraceAnalyzer<KeyClass>>();

#ifdef ENABLE_DEBUG
        bool not_nullptr = std::visit([](auto&& analyzer_ptr) { return analyzer_ptr != nullptr; }, analyzer_ptr_variant_ref);
        std::ostringstream oss;
        oss << "Failed to create trace analyzer";
        DEBUG_ASSERT(not_nullptr, oss.str());
#endif

        return;
    }
} // namespace reef

#endif // ANALYZER_FACTORY_H
