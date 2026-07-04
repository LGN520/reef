/*
 * Created on: 2025-05-31.
 *
 * This file defines the variant class for detector pointers.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef DETECTOR_PTR_VARIANT_H
#define DETECTOR_PTR_VARIANT_H

#include <memory> // unique_ptr
#include <variant> // variant and visit

#include "hhd/base_detector.h"
#include "key/all_keys.h"

namespace reef
{
    typedef std::variant<
        std::unique_ptr<BaseDetector<IntKey>>,
        std::unique_ptr<BaseDetector<SrcipKey>>,
        std::unique_ptr<BaseDetector<StrKey>>,
        std::unique_ptr<BaseDetector<TwotupleKey>>
    > DetectorPtrVariant;
} // namespace reef

#endif // DETECTOR_PTR_VARIANT_H
