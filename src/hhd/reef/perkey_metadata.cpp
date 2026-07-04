#include "hhd/reef/perkey_metadata.h"

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    PerkeyMetadata::PerkeyMetadata()
        : global_itemcnt_(0), avg_interarrival_time_(0), last_time_(0), avg_weight_(0.0)
    {
    }

    PerkeyMetadata::PerkeyMetadata(const size_t global_itemcnt, const size_t avg_interarrival_time, const size_t last_time, const double avg_weight)
        : global_itemcnt_(global_itemcnt), avg_interarrival_time_(avg_interarrival_time), last_time_(last_time), avg_weight_(avg_weight)
    {
        if (!CLI::isWeighted() && avg_weight != static_cast<double>(FIXED_WEIGHT))
        {
            std::ostringstream oss;
            oss << "avg_weight " << avg_weight << " should be equal to " << FIXED_WEIGHT << " for unweighted HH detection";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
    }

    PerkeyMetadata::PerkeyMetadata(const PerkeyMetadata& other)
        : global_itemcnt_(other.global_itemcnt_), avg_interarrival_time_(other.avg_interarrival_time_), last_time_(other.last_time_), avg_weight_(other.avg_weight_)
    {
    }

    PerkeyMetadata::~PerkeyMetadata() {}

    void PerkeyMetadata::update(const size_t weight, const size_t current_time)
    {
        // Calculate current inter-arrival time
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "last_time_ " << last_time_ << " should not be larger than current_time " << current_time;
        DEBUG_ASSERT(last_time_ <= current_time, oss.str());
#endif
        const size_t current_interarrival_time = current_time - last_time_;

        // NOTE: remove the effect of IAT between outdated items and current item
        if (current_interarrival_time > CLI::getRecentInterval())
        {
            // Initialize metadata
            global_itemcnt_ = 1;
            avg_interarrival_time_ = 0;
            last_time_ = current_time;
            avg_weight_ = static_cast<double>(weight);
            return;
        }

        // By now, previous items are valid, i.e., within a measurement interval

        // Reserve previous item count
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "global_itemcnt_ " << global_itemcnt_ << " should not be less than 1";
        DEBUG_ASSERT(global_itemcnt_ >= 1, oss.str());
#endif
        const size_t prev_item_count = global_itemcnt_;
        const size_t prev_interarrival_count = prev_item_count - 1;

        // Update frequency-related metadata
        global_itemcnt_ += 1;
        if (CLI::isWeighted())
        {
            avg_weight_ = (static_cast<double>(prev_item_count) * avg_weight_ + weight) / global_itemcnt_;
        }
        else if (weight != FIXED_WEIGHT) // Unweighted case
        {
            std::ostringstream tmposs;
            tmposs << "weight " << weight << " should be equal to " << FIXED_WEIGHT << " for unweighted HH detection";
            Logger::dumpErrorMsg(tmposs.str());
            exit(1);
        }

        // Update recency-related metadata
        last_time_ = current_time;
        avg_interarrival_time_ = (static_cast<double>(prev_interarrival_count) * avg_interarrival_time_ + current_interarrival_time) / (prev_interarrival_count + 1);

        /*const size_t iat_tracking_threshold = static_cast<size_t>(CLI::getTrackingFactor() * static_cast<double>(CLI::getRecentInterval()));
        if (current_interarrival_time < iat_tracking_threshold)
        {
            avg_interarrival_time_ = (static_cast<double>(prev_interarrival_count) * avg_interarrival_time_ + current_interarrival_time) / (prev_interarrival_count + 1);
        }
        else
        {
            // Keep original average IAT to remove the effect of large IATs
        }*/

        return;
    }

    void PerkeyMetadata::update(const PerkeyMetadata& other)
    {
        if (other.global_itemcnt_ == 0)
        {
            return;
        }

        if (global_itemcnt_ == 0)
        {
            *this = other;
        }

        // By now, both global_itemcnt_ and other.global_itemcnt_ >= 1

        const size_t prev_itemcnt = global_itemcnt_;
        global_itemcnt_ = prev_itemcnt + other.global_itemcnt_;
        avg_interarrival_time_ = (static_cast<double>(prev_itemcnt - 1) * avg_interarrival_time_ + static_cast<double>(other.global_itemcnt_ - 1) * other.avg_interarrival_time_) / global_itemcnt_;
        if (other.last_time_ > last_time_)
        {
            last_time_ = other.last_time_;
        }
        avg_weight_ = (static_cast<double>(prev_itemcnt) * avg_weight_ + static_cast<double>(other.global_itemcnt_) * other.avg_weight_) / global_itemcnt_;

        return;
    }

    size_t PerkeyMetadata::getRecentFrequency(const size_t lookup_time) const
    {
#ifdef ENABLE_DEBUG
        std::ostringstream oss;
        oss << "last_time_ " << last_time_ << " should not be greater than lookup_time " << lookup_time;
        DEBUG_ASSERT(last_time_ <= lookup_time, oss.str());
#endif

        // Calculate the earliest timestamp (i.e., the boundary time) for current interval of recent HH detection
        // NOTE: use CLI::getRecentInterval() to always get the lastest recent interval to support dynamic interval tests
        size_t boundary_time = 0;
        const size_t recent_interval = CLI::getRecentInterval();
        if (lookup_time > recent_interval)
        {
            boundary_time = lookup_time - recent_interval;
        }

        // Special case: NO items arrived before
        if (global_itemcnt_ == 0)
        {
            return 0;
        }

        // Special case: the last item is arrived out of recent interval
        if (last_time_ < boundary_time)
        {
            return 0;
        }

        // From now on, at least one item is arrived within recent interval

        // Special case: NO inter-arrival time (i.e., ONLY a single item or multiple items arrive at the same time)
        if (avg_interarrival_time_ == 0)
        {
            if (CLI::isWeighted())
            {
#ifdef ENABLE_DEBUG
                oss.clear();
                oss.str("");
                oss << "avg_weight_ " << avg_weight_ << " should not be less than 0";
                DEBUG_ASSERT(avg_weight_ > 0, oss.str());
#endif

                return static_cast<size_t>(avg_weight_) * global_itemcnt_;
            }
            else
            {
                return FIXED_WEIGHT * global_itemcnt_; // Unweighted case
            }
        }

        // Fron now on, there must exist inter-arrival time (i.e., multiple items arrive at different time)

        // Calculate max possible recent item count
        const std::string arrival_distribution = CLI::getArrivalDistribution();
        size_t max_recent_itemcnt = 0;
        if (arrival_distribution == UNIFORM_ARRIVAL_DISTNAME) // # of arrived items follow uniform -> inter-arrival time follow uniform -> expectation of # of arrived items = t / duration
        {
            max_recent_itemcnt = (last_time_ - boundary_time) / avg_interarrival_time_ + 1;
        }
        else if (arrival_distribution == POISSON_ARRIVAL_DISTNAME) // # of arrived items follow Poisson -> inter-arrival time follow exponential -> expectation of # of arrived items = t * lambda
        {
            // NOTE: expectation of Poisson distribution is lambda * t, where lambda is the arrival rate and t is the time duration
            const double poisson_lambda = 1.0 / avg_interarrival_time_; // Arrival rate
            const size_t poisson_duration = last_time_ - boundary_time; // [boundary_time, last_time_]
            max_recent_itemcnt = static_cast<size_t>(poisson_lambda * poisson_duration + 1); // Round to the ceil integer
        }
        else
        {
            std::ostringstream tmposs;
            tmposs << "Unsupported arrival distribution: " << arrival_distribution;
            Logger::dumpErrorMsg(tmposs.str());
            exit(1);
        }
        
        // Calculate final recent item count
        // NOTE: recent item count should not be greater than global item count
        size_t recent_itemcnt = max_recent_itemcnt > global_itemcnt_ ? global_itemcnt_ : max_recent_itemcnt;
#ifdef ENABLE_DEBUG
        oss.clear();
        oss.str("");
        oss << "recent_itemcnt " << recent_itemcnt << " should not be greater than global_itemcnt_ " << global_itemcnt_;
        DEBUG_ASSERT(recent_itemcnt <= global_itemcnt_, oss.str());
#endif

        // Calculate recent frequency (consider weight if necessary)
        size_t recent_frequency = recent_itemcnt;
        if (CLI::isWeighted())
        {
#ifdef ENABLE_DEBUG
            oss.clear();
            oss.str("");
            oss << "avg_weight_ " << avg_weight_ << " should not be less than 0";
            DEBUG_ASSERT(avg_weight_ > 0, oss.str());
#endif
            
            // Scale up each item with avg_weight_ to get recent frequency
            recent_frequency = static_cast<size_t>(static_cast<double>(recent_itemcnt) * avg_weight_);
        }

        return recent_frequency;
    }

    size_t PerkeyMetadata::getLastTime() const
    {
        return last_time_;
    }

    size_t PerkeyMetadata::getWeightSum() const
    {
        return static_cast<size_t>(static_cast<double>(global_itemcnt_) * avg_weight_);
    }

    size_t PerkeyMetadata::getSize()
    {
        // NOTE: avg_weight_ is ONLY used for weighted HH detection
        if (CLI::isWeighted())
        {
            return sizeof(global_itemcnt_) + sizeof(avg_interarrival_time_) + sizeof(last_time_) + sizeof(avg_weight_);
        }
        else
        {
            return sizeof(global_itemcnt_) + sizeof(avg_interarrival_time_) + sizeof(last_time_);
        }
    }

    const PerkeyMetadata& PerkeyMetadata::operator=(const PerkeyMetadata& other)
    {
        if (this != &other)
        {
            global_itemcnt_ = other.global_itemcnt_;
            avg_interarrival_time_ = other.avg_interarrival_time_;
            last_time_ = other.last_time_;
            avg_weight_ = other.avg_weight_;
        }
        return *this;
    }
} // namespace reef
