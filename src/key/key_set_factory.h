/*
 * Created on: 2025-06-11.
 *
 * This file defines the factory class for key sets.
 *
 * NOTE: only initialize key set variants without generation, which is done by detectors.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef KEY_SET_FACTORY_H
#define KEY_SET_FACTORY_H

#include "key/key_set.h"

namespace reef
{
    class KeySetFactory
    {
    public:
        static void initKeySet(KeySetVariant& key_set_variant_ref);
    };
} // namespace reef

#endif // KEY_SET_FACTORY_H
