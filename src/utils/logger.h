/*
 * Created on: 2025-05-22.
 *
 * This file defines the helper class for logging.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef LOGGER_H
#define LOGGER_H

#include <assert.h> // assert
#include <mutex> // mutex
#include <string> // string

#include "global/defines.h"
#include "utils/macro.h"

namespace reef
{
    class Logger
    {
    public:
        static void dumpNormalMsg(const std::string& msg);
        static void dumpInfoMsg(const std::string& msg);
        static void dumpWarnMsg(const std::string& msg);
        static void dumpErrorMsg(const std::string& msg);
    private:
        static std::mutex msg_mutex_; // Mutex for thread-safe logging
    };
} // namespace reef

#ifdef ENABLE_DEBUG
#define DEBUG_INFO(msg) \
    do { \
        reef::Logger::dumpInfoMsg(msg); \
    } while (0)
#else
#define DEBUG_INFO(msg) \
    do { \
        UNUSED(msg); \
    } while (0)
#endif // ENABLE_DEBUG

#ifdef ENABLE_DEBUG
#define DEBUG_ASSERT(condition, msg) \
    do { \
        if (!(condition)) { \
            reef::Logger::dumpErrorMsg(msg); \
            assert(condition); \
        } \
    } while (0)
#else
#define DEBUG_ASSERT(condition, msg) \
    do { \
        UNUSED(condition); \
        UNUSED(msg); \
    } while (0)
#endif // ENABLE_DEBUG

#endif // LOGGER_H
