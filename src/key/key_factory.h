/*
 * Created on: 2025-06-11.
 *
 * This file defines the factory class for single and multi keys.
 *
 * NOTE: only initialize key variants without generation, which is done by trace loaders (single keys) and detectors (multi keys).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef KEY_FACTORY_H
#define KEY_FACTORY_H

#include "key/key_variant.h"

namespace reef
{
    class KeyFactory
    {
    public:
        static void initSingleKey(SingleKeyVariant& single_key_variant_ref);
        static void initMultiKey(MultiKeyVariant& multi_key_variant_ref);
    };
} // namespace reef

#endif // KEY_FACTORY_H
