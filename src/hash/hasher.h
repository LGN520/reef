/*
 * Created on: 2025-05-27.
 *
 * This file defines the hasher class for hashing.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef HASHER_H
#define HASHER_H

#include <cstddef> // size_t
#include <stdint.h> // uint32_t

namespace reef
{
    class Hasher
    {
    public:
        static size_t hash(const void *data_ptr, const size_t data_size, const uint32_t hash_seed);
    private:
        static size_t mmh3_(const void *data_ptr, const size_t data_size, const uint32_t hash_seed);
    };
} // namespace reef

#endif // HASHER_H
