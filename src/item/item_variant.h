/*
 * Created on: 2025-05-31.
 *
 * This file defines the variant class for workload items.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ITEM_VARIANT_H
#define ITEM_VARIANT_H

#include <variant> // variant and visit

#include "item/item.h"
#include "key/all_keys.h"

namespace reef
{
    typedef std::variant<
        Item<IntKey>,
        Item<SrcipKey>,
        Item<StrKey>,
        Item<TwotupleKey>
    > ItemVariant;
} // namespace reef

#endif // ITEM_VARIANT_H
