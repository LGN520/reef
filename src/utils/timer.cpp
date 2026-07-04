#include "utils/timer.h"

#include <cmath> // pow
#include <sstream> // ostringstream

#include "global/constant.h"
#include "global/defines.h"

namespace reef
{
    struct timespec Timer::getCurrentTimespec()
    {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        return ts;
    }

    size_t Timer::getCurrentTimeNs()
    {
        struct timespec ts = getCurrentTimespec();
        return ts.tv_sec * NS_PERSECOND + ts.tv_nsec;
    }

    std::string Timer::getCurrentTimeStr()
    {
        // Calculate reuiqred data
        struct timespec current_timespec = getCurrentTimespec();
        struct tm* current_datetime = localtime(&(current_timespec.tv_sec));
        int year = current_datetime->tm_year + START_YEAR;
        int month = current_datetime->tm_mon + 1;
        int day = current_datetime->tm_mday;
        int hour = current_datetime->tm_hour;
        int minute = current_datetime->tm_min;
        double second = static_cast<double>(current_datetime->tm_sec);
        double nanosecond = static_cast<double>(current_timespec.tv_nsec) / static_cast<double>(NS_PERSECOND);
        if (nanosecond >= (double(1.0) / pow(10, static_cast<double>(SECOND_PRECISION))))
        {
            second += nanosecond;
        }

        // Dump time string in a fixed format (keep the first several digits after decimal point for second)
        std::ostringstream oss;
        std::streamsize default_precision = oss.precision();
        oss << year << "." << month << "." << day << " " << hour << ":" << minute << ":";
        oss.setf(std::ios_base::fixed);
        oss.precision(SECOND_PRECISION);
        oss << second;
        oss.unsetf(std::ios_base::fixed);
        oss.precision(default_precision);
        return oss.str();
    }
} // namespace reef
