#include "global/cli.h"

#include <sstream> // ostringstream

#include "global/constant.h"
#include "global/profile.h"
#include "hhd/hhd_factory.h"
#include "utils/logger.h"

namespace reef
{
    bool CLI::is_valid_ = false;
    std::string CLI::profile_filepath_ = "profile.json";

    // CLI parameters
    std::string CLI::arrival_distribution_(UNIFORM_ARRIVAL_DISTNAME);
    size_t CLI::buffer_capacity_bytes_ = DEFAULT_BUFFER_CAPACITY_BYTES; // ONLY for Reef detectors
    size_t CLI::capacity_bytes_ = DEFAULT_CAPACITY_BYTES;
    std::string CLI::hash_name_(MMH3_HASH_NAME);
    std::string CLI::hhd_name_(SPS_HHD_NAME);
    bool CLI::is_weighted_(false);
    size_t CLI::lookup_period_(DEFAULT_LOOKUP_PERIOD);
    size_t CLI::lookup_period_count_(DEFAULT_LOOKUP_PERIOD_COUNT);
    size_t CLI::ltime_capacity_bytes_(DEFAULT_LTIME_CAPACITY_BYTES); // ONLY for Reef detectors
    size_t CLI::recent_interval_(DEFAULT_RECENT_INTERVAL);
    size_t CLI::rfreq_capacity_bytes_(DEFAULT_RFREQ_CAPACITY_BYTES); // ONLY for Reef detectors
    uint32_t CLI::round_idx_(0);
    size_t CLI::k_(DEFAULT_K);
    std::string CLI::trace_name_(WITTY_TRACE_NAME);
    std::string CLI::trace_file_type_(PCAP_TRACE_FILE_TYPE);
    std::string CLI::trace_key_type_(TWOTUPLE_KEY_TYPE);

    boost::program_options::options_description CLI::argument_desc_("Allowed CLI parameters:");
    boost::program_options::variables_map CLI::argument_info_;

    void CLI::parseParameters(int argc, char **argv)
    {
        if (!is_valid_)
        {
            // Add options
            argument_desc_.add_options()
                ("help,h", "dump help information")
                ("version,v", "dump version information")
            ;

            // Build default strings
            std::ostringstream oss;
            oss << "memory in bytes for the small admit buffer (ONLY for Reef detectors; e.g., " << DEFAULT_BUFFER_CAPACITY_BYTES << ")";
            const std::string buffer_capacity_bytes_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "memory in bytes for heavy hitter detection (e.g., " << DEFAULT_CAPACITY_BYTES << ")";
            const std::string capacity_bytes_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "lookup recent HHs for every period (in units of us) (e.g., " << DEFAULT_LOOKUP_PERIOD << ")";
            const std::string lookup_period_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "number of lookup periods (e.g., " << DEFAULT_LOOKUP_PERIOD_COUNT << ")";
            const std::string lookup_period_count_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "memory in bytes for max heap of smallest last access times (ONLY for Reef detectors; e.g., " << DEFAULT_LTIME_CAPACITY_BYTES << ")";
            const std::string ltime_capacity_bytes_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "interval for recent HH detection (define recent HHs; in units of us) (e.g., " << DEFAULT_RECENT_INTERVAL << ")";
            const std::string recent_interval_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "memory in bytes for max heap of smallest recent frequencies (ONLY for Reef detectors; e.g., " << DEFAULT_RFREQ_CAPACITY_BYTES << ")";
            const std::string rfreq_capacity_bytes_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "k value for heavy hitter detection (e.g., " << DEFAULT_K << ")";
            const std::string k_desc = oss.str();

            // Add CLI parameters
            argument_desc_.add_options()
                ("profile_filepath", boost::program_options::value<std::string>()->default_value("profile.json"), "path to profile JSON file (e.g., profile.json)")
                ("arrival_distribution", boost::program_options::value<std::string>()->default_value(UNIFORM_ARRIVAL_DISTNAME), "item arrival distribution (e.g., uniform)")
                ("buffer_capacity_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_BUFFER_CAPACITY_BYTES), buffer_capacity_bytes_desc.c_str())
                ("capacity_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_CAPACITY_BYTES), capacity_bytes_desc.c_str())
                ("hash_name", boost::program_options::value<std::string>()->default_value(MMH3_HASH_NAME), "hash function used for heavy hitter detection (including mmh3)")
                ("hhd_name", boost::program_options::value<std::string>()->default_value(SPS_HHD_NAME), "name of heavy hitter detector (including sps and reefv1)")
                ("is_weighted", boost::program_options::value<bool>()->default_value(false), "whether to use weighted heavy hitter detection")
                ("lookup_period", boost::program_options::value<size_t>()->default_value(DEFAULT_LOOKUP_PERIOD), lookup_period_desc.c_str())
                ("lookup_period_count", boost::program_options::value<size_t>()->default_value(DEFAULT_LOOKUP_PERIOD_COUNT), lookup_period_count_desc.c_str())
                ("ltime_capacity_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_LTIME_CAPACITY_BYTES), ltime_capacity_bytes_desc.c_str()))
                ("recent_interval", boost::program_options::value<size_t>()->default_value(DEFAULT_RECENT_INTERVAL), recent_interval_desc.c_str())
                ("rfreq_capacity_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_RFREQ_CAPACITY_BYTES), rfreq_capacity_bytes_desc.c_str()
                ("round_idx", boost::program_options::value<uint32_t>()->default_value(0), "index of running round (e.g., 0)")
                ("k", boost::program_options::value<size_t>()->default_value(DEFAULT_K), k_desc.c_str())
                ("trace_name", boost::program_options::value<std::string>()->default_value(WITTY_TRACE_NAME), "name of evaluation trace (including witty)")
                ("trace_file_type", boost::program_options::value<std::string>()->default_value(PCAP_TRACE_FILE_TYPE), "file type of evaluation trace (including pcap)")
                ("trace_key_type", boost::program_options::value<std::string>()->default_value(TWOTUPLE_KEY_TYPE), "key type of evaluation trace (including int, srcip, str, and twptuple)")
            ;

            // Parse CLI parameters
            boost::program_options::store(boost::program_options::parse_command_line(argc, argv, argument_desc_), argument_info_);
            boost::program_options::notify(argument_info_);

            // Process options
            if (argument_info_.count("help")) // Dump help information
            {
                std::ostringstream oss;
                oss << argument_desc_;
                Logger::dumpNormalMsg(oss.str());
                exit(0);
            }
            if (argument_info_.count("version"))
            {
                std::ostringstream oss;
                oss << "Current version of Reef: " << REEF_VERSION;
                Logger::dumpNormalMsg(oss.str());
                exit(0);
            }

            // Overwrite CLI parameters
            profile_filepath_ = argument_info_["profile_filepath"].as<std::string>();
            arrival_distribution_ = argument_info_["arrival_distribution"].as<std::string>();
            buffer_capacity_bytes_ = argument_info_["buffer_capacity_bytes"].as<size_t>();
            capacity_bytes_ = argument_info_["capacity_bytes"].as<size_t>();
            hash_name_ = argument_info_["hash_name"].as<std::string>();
            hhd_name_ = argument_info_["hhd_name"].as<std::string>();
            is_weighted_ = argument_info_["is_weighted"].as<bool>();
            lookup_period_ = argument_info_["lookup_period"].as<size_t>();
            lookup_period_count_ = argument_info_["lookup_period_count"].as<size_t>();
            ltime_capacity_bytes_ = argument_info_["ltime_capacity_bytes"].as<size_t>();
            recent_interval_ = argument_info_["recent_interval"].as<size_t>();
            rfreq_capacity_bytes_ = argument_info_["rfreq_capacity_bytes"].as<size_t>();
            round_idx_ = argument_info_["round_idx"].as<uint32_t>();
            k_ = argument_info_["k"].as<size_t>();
            trace_name_ = argument_info_["trace_name"].as<std::string>();
            trace_file_type_ = argument_info_["trace_file_type"].as<std::string>();
            trace_key_type_ = argument_info_["trace_key_type"].as<std::string>();

            verifyParameters_();

            // Load profile
            Profile::loadJson(profile_filepath_);

            is_valid_ = true;
        }

        return;
    }

    // Getters for CLI parameters

    std::string CLI::getArrivalDistribution()
    {
        checkIsValid_();
        return arrival_distribution_;
    }

    size_t CLI::getBufferCapacityBytes()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::isReefHhd(), "getBufferCapacityBytes() is only for Reef detectors");
        return buffer_capacity_bytes_;
    }

    size_t CLI::getCapacityBytes()
    {
        checkIsValid_();
        return capacity_bytes_;
    }

    const std::string CLI::getHashName()
    {
        checkIsValid_();
        return hash_name_;
    }

    const std::string CLI::getHhdName()
    {
        checkIsValid_();
        return hhd_name_;
    }

    const bool CLI::isWeighted()
    {
        checkIsValid_();
        return is_weighted_;
    }

    const size_t CLI::getLookupPeriod()
    {
        checkIsValid_();
        return lookup_period_;
    }

    const size_t CLI::getLookupPeriodCount()
    {
        checkIsValid_();
        return lookup_period_count_;
    }

    const size_t CLI::getLtimeCapacityBytes()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::isReefHhd(), "getLtimeCapacityBytes() is only for Reef detectors");
        return ltime_capacity_bytes_;
    }

    const size_t CLI::getRecentInterval()
    {
        checkIsValid_();
        return recent_interval_;
    }

    const size_t CLI::getRfreqCapacityBytes()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::isReefHhd(), "getRfreqCapacityBytes() is only for Reef detectors");
        return rfreq_capacity_bytes_;
    }

    const uint32_t CLI::getRoundIdx()
    {
        checkIsValid_();
        return round_idx_;
    }

    const size_t CLI::getK()
    {
        checkIsValid_();
        return k_;
    }

    const std::string CLI::getTraceName()
    {
        checkIsValid_();
        return trace_name_;
    }

    const std::string CLI::getTraceFileType()
    {
        checkIsValid_();
        return trace_file_type_;
    }

    const std::string CLI::getTraceKeyType()
    {
        checkIsValid_();
        return trace_key_type_;
    }

    void CLI::verifyParameters_()
    {
        // Verify CLI parameters
        DEBUG_ASSERT(arrival_distribution_ == UNIFORM_ARRIVAL_DISTNAME, "Unsupported arrival distribution: " + arrival_distribution_);
        DEBUG_ASSERT(capacity_bytes_ > 0, "Capacity bytes must be greater than 0");
        DEBUG_ASSERT(hash_name_ == MMH3_HASH_NAME, "Unsupported hash name: " + hash_name_);
        DEBUG_ASSERT(hhd_name_ == GROUNDTRUTH_HHD_NAME || hhd_name_ == REEFV1_HHD_NAME || hhd_name_ == REEFV2_HHD_NAME || hhd_name_ == REEFV3_HHD_NAME || hhd_name_ == REEFV4_HHD_NAME || hhd_name_ == SPS_HHD_NAME, "Unsupported HHD name: " + hhd_name_);
        DEBUG_ASSERT(lookup_period_ > 0, "Lookup period must be positive");
        DEBUG_ASSERT(lookup_period_count_ > 0, "Lookup period count must be greater than 0");
        DEBUG_ASSERT(recent_interval_ > 0, "Recent interval must be positive");
        DEBUG_ASSERT(round_idx_ >= 0, "Round index must be non-negative");
        DEBUG_ASSERT(k_ > 0, "Top-k value must be greater than 0");
        DEBUG_ASSERT(trace_name_ == WITTY_TRACE_NAME, "Unsupported trace name: " + trace_name_);
        DEBUG_ASSERT(trace_file_type_ == PCAP_TRACE_FILE_TYPE, "Unsupported trace file type: " + trace_file_type_);
        DEBUG_ASSERT(trace_key_type_ == INT_KEY_TYPE || trace_key_type_ == SRCIP_KEY_TYPE || trace_key_type_ == STR_KEY_TYPE || trace_key_type_ == TWOTUPLE_KEY_TYPE, "Unsupported trace key type: " + trace_key_type_);

        // Check capacity bytes for Reef detectors
        if (hhd_name_ == REEFV1_HHD_NAME)
        {
            // Check nothing: V1 does not have delayed admission and accurate eviction
        }
        else if (hhd_name_ == REEFV2_HHD_NAME)
        {
            // V2 has delayed admission
            DEBUG_ASSERT(buffer_capacity_bytes_ > 0 && buffer_capacity_bytes_ < capacity_bytes_, "Buffer capacity bytes must be greater than 0 and less than capacity bytes");
        }
        else if (hhd_name_ == REEFV3_HHD_NAME)
        {
            // V3 has accurate eviction
            DEBUG_ASSERT(ltime_capacity_bytes_ > 0 && ltime_capacity_bytes_ < capacity_bytes_, "Last access time capacity bytes must be greater than 0 and less than capacity bytes");
            DEBUG_ASSERT(rfreq_capacity_bytes_ > 0 && rfreq_capacity_bytes_ < capacity_bytes_, "Recent frequency capacity bytes must be greater than 0 and less than capacity bytes");
            DEBUG_ASSERT(ltime_capacity_bytes_ + rfreq_capacity_bytes_ < capacity_bytes_, "Last access time capacity bytes plus recent frequency capacity bytes must be less than capacity bytes");
        }
        else if (hhd_name_ == REEFV4_HHD_NAME)
        {
            // V4 has both delayed admission and accurate eviction
            DEBUG_ASSERT(buffer_capacity_bytes_ > 0 && buffer_capacity_bytes_ < capacity_bytes_, "Buffer capacity bytes must be greater than 0 and less than capacity bytes");
            DEBUG_ASSERT(ltime_capacity_bytes_ > 0 && ltime_capacity_bytes_ < capacity_bytes_, "Last access time capacity bytes must be greater than 0 and less than capacity bytes");
            DEBUG_ASSERT(rfreq_capacity_bytes_ > 0 && rfreq_capacity_bytes_ < capacity_bytes_, "Recent frequency capacity bytes must be greater than 0 and less than capacity bytes");
            DEBUG_ASSERT(buffer_capacity_bytes_ + ltime_capacity_bytes_ + rfreq_capacity_bytes_ < capacity_bytes_, "Buffer capacity bytes plus last access time capacity bytes plus recent frequency capacity bytes must be less than capacity bytes");
        }

        return;
    }

    void CLI::checkIsValid_()
    {
        DEBUG_ASSERT(is_valid_, "Invalid profile (json file has not been loaded)!");
        return;
    }
} // namespace reef
