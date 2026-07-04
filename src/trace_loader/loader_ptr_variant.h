/*
 * Created on: 2025-06-04.
 *
 * This file defines the variant class for loader pointers.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef LOADER_PTR_VARIANT_H
#define LOADER_PTR_VARIANT_H

#include <memory> // unique_ptr
#include <variant> // variant and visit

#include "trace_loader/base_loader.h"
#include "key/all_keys.h"

namespace reef
{
    typedef std::variant<
        std::unique_ptr<BaseLoader<IntKey>>,
        std::unique_ptr<BaseLoader<SrcipKey>>,
        std::unique_ptr<BaseLoader<StrKey>>,
        std::unique_ptr<BaseLoader<TwotupleKey>>
    > LoaderPtrVariant;
} // namespace reef

#endif // LOADER_PTR_VARIANT_H
