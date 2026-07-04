/*
 * Created on: 2025-06-11.
 *
 * This file defines the factory class for items.
 *
 * NOTE: only initialize item variants without generation, which is done by trace loaders.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ITEM_FACTORY_H
#define ITEM_FACTORY_H

#include "item/item_variant.h"

namespace reef
{
    class ItemFactory
    {
    public:
        static void initItem(ItemVariant& item_variant_ref);
    };
} // namespace reef

#endif // ITEM_FACTORY_H
