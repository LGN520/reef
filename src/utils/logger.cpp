#include "utils/logger.h"

#include <iostream> // cerr

#include <boost/stacktrace.hpp> // stacktrace

#include "global/defines.h"
#include "utils/timer.h"

namespace reef
{
    std::mutex Logger::msg_mutex_; // Mutex for thread-safe logging

    void Logger::dumpNormalMsg(const std::string& msg)
    {
        std::string cur_timestr = Timer::getCurrentTimeStr();

        msg_mutex_.lock();
        std::cout << cur_timestr << " [NORMAL] " << msg << std::endl;
        msg_mutex_.unlock();

        return;
    }

    void Logger::dumpInfoMsg(const std::string& msg)
    {
        std::string cur_timestr = Timer::getCurrentTimeStr();

        msg_mutex_.lock();
        // \033 means ESC character, 1 means bold, 34 means blue foreground, 0 means reset, and m is end character
        std::cout << "\033[1;34m" << cur_timestr << " [INFO] " << msg << std::endl << "\033[0m";
        msg_mutex_.unlock();

        return;
    }

    void Logger::dumpWarnMsg(const std::string& msg)
    {
        std::string cur_timestr = Timer::getCurrentTimeStr();

        msg_mutex_.lock();
        // \033 means ESC character, 1 means bold, 33 means yellow foreground, 0 means reset, and m is end character
        std::cout << "\033[1;33m" << cur_timestr << " [WARN] " << msg << std::endl << "\033[0m";
        msg_mutex_.unlock();

        return;
    }

    void Logger::dumpErrorMsg(const std::string& msg)
    {
        std::string cur_timestr = Timer::getCurrentTimeStr();

        msg_mutex_.lock();
        // \033 means ESC character, 1 means bold, 31 means red foreground, 0 means reset, and m is end character
        std::cerr << "\033[1;31m" << cur_timestr << " [ERROR] " << msg << std::endl << "\033[0m" << boost::stacktrace::stacktrace();
        msg_mutex_.unlock();

        return;
    }
}