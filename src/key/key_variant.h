/*
 * Created on: 2025-06-04.
 *
 * This file defines the variant class for single key or multiple keys.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef KEY_VARIANT_H
#define KEY_VARIANT_H

#include <variant> // variant and visit
#include <vector> // vector

#include "key/all_keys.h"

namespace reef
{
    typedef std::variant<
        IntKey,
        SrcipKey,
        StrKey,
        TwotupleKey
    > SingleKeyVariant;

    // NOTE: use vector in MultiKeyVariant in order to keep the ranking information
    typedef std::variant<
        std::vector<IntKey>,
        std::vector<SrcipKey>,
        std::vector<StrKey>,
        std::vector<TwotupleKey>
    > MultiKeyVariant;
} // namespace reef

#endif // KEY_VARIANT_H
