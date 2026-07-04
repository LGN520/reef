/*
 * Created on: 2025-08-06.
 *
 * This file defines the variant class for analyzer pointers.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ANALYZER_PTR_VARIANT_H
#define ANALYZER_PTR_VARIANT_H

#include <memory> // unique_ptr
#include <variant> // variant and visit

#include "key/all_keys.h"
#include "trace_analyzer/trace_anlayzer.h"

namespace reef
{
    typedef std::variant<
        std::unique_ptr<TraceAnalyzer<IntKey>>,
        std::unique_ptr<TraceAnalyzer<SrcipKey>>,
        std::unique_ptr<TraceAnalyzer<StrKey>>,
        std::unique_ptr<TraceAnalyzer<TwotupleKey>>
    > AnalyzerPtrVariant;
} // namespace reef

#endif // ANALYZER_PTR_VARIANT_H
