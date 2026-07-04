/*
 * Created on: 2025-05-22.
 *
 * This file defines the helper class for time operations (running time instead of timestamps in traces).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef TIMER_H
#define TIMER_H

#include <string> // string
#include <time.h> // struct timespec

namespace reef
{
    class Timer
    {
    public:
        static struct timespec getCurrentTimespec();
        static size_t getCurrentTimeNs();
        static std::string getCurrentTimeStr();
    };
} // namespace reef

#endif // TIMER_H