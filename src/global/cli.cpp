#include "global/cli.h"

#include <sstream> // ostringstream

#include "global/constant.h"
#include "global/defines.h"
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
    std::vector<size_t> CLI::dynamic_changepoints_ = DEFAULT_DYNAMIC_CHANGEPOINTS; // ONLY for dynamic recent interval tests
    std::vector<size_t> CLI::dynamic_intervals_ = DEFAULT_DYNAMIC_INTERVALS; // ONLY for dynamic recent interval tests
    double CLI::gamma_ = DEFAULT_GAMMA; // ONLY for q-MAX and SQUID-like detectors (e.g., q-MAX, SQUID, and SQUID-based ReefCounter)
    std::string CLI::hash_name_(MMH3_HASH_NAME);
    size_t CLI::heap_perkey_bytes_(DEFAULT_HEAP_PERKEY_BYTES);
    std::string CLI::hhd_name_(SPS_HHD_NAME);
    bool CLI::is_weighted_(false);
    size_t CLI::k_(DEFAULT_K);
    size_t CLI::lookup_period_(DEFAULT_LOOKUP_PERIOD);
    size_t CLI::lookup_period_count_(DEFAULT_LOOKUP_PERIOD_COUNT);
    size_t CLI::precision_arraycnt_(DEFAULT_PRECISION_ARRAYCNT); // ONLY for PRECISION detectors
    size_t CLI::recent_interval_(DEFAULT_RECENT_INTERVAL);
    size_t CLI::recento_arraycnt_(DEFAULT_RECENTO_ARRAYCNT); // ONLY for RecenTo detectors
    size_t CLI::reefsketch_arraycnt_(DEFAULT_REEFSKETCH_ARRAYCNT); // ONLY for ReefSketch detectors
    double CLI::removal_ratio_(DEFAULT_REMOVAL_RATIO); // ONLY for ReefCounter detectors
    uint32_t CLI::round_idx_(0);
    size_t CLI::sliding_window_count_(DEFAULT_SLIDING_WINDOW_COUNT); // ONLY for window-based detectors, e.g., ConQuest
    std::string CLI::trace_name_(WITTY_TRACE_NAME);
    std::string CLI::trace_file_type_(PCAP_TRACE_FILE_TYPE);
    std::string CLI::trace_key_type_(TWOTUPLE_KEY_TYPE);
    double CLI::flow_rate_(0.0); // Flow rate in items per second (ONLY for Memento)
    //double CLI::tracking_factor_(DEFAULT_TRACKING_FACTOR);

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
            oss << "gamma value (e.g., " << DEFAULT_GAMMA << ") to calculate a quantile ratio (ONLY for q-MAX and SQUID-like detectors, e.g., q-MAX, SQUID, and SQUID-based ReefCounter)";
            const std::string gamma_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "per-key capacity bytes in sketch heap (e.g., " << DEFAULT_HEAP_PERKEY_BYTES << "), ONLY for sketch-based detectors using heap (e.g., CMS and HeavyKeeper)";
            const std::string heap_perkey_bytes_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "name of heavy hitter detector (e.g., " << CMS_HHD_NAME << ", " << CONQUEST_HHD_NAME << ", " << DSKETCH_HHD_NAME << ", " << GROUNDTRUTH_HHD_NAME << ", " << HASHPIPE_HHD_NAME << ", " << HEAVYKEEPER_HHD_NAME << ", " << MG_HHD_NAME << ", " << MEMENTO_HHD_NAME << ", " << PRECISION_HHD_NAME << ", " << PROMSKETCH_HHD_NAME << ", " << QMAX_HHD_NAME << ", " << RECENTO_HHD_NAME << ", " << REEFRECENTOV1_HHD_NAME << ", " << REEFRECENTOV2_HHD_NAME << ", " << REEFRECENTOV3_HHD_NAME << ", " << REEFRECENTOV4_HHD_NAME << ", " << REEFSQUIDV1_HHD_NAME << ", " << REEFSQUIDV2_HHD_NAME << ", " << REEFSQUIDV3_HHD_NAME << ", " << REEFSQUIDV4_HHD_NAME << ", " << SMED_HHD_NAME << ", " << SPS_HHD_NAME << ", " << SQUID_HHD_NAME << ", and " << SZ_HHD_NAME << ")";
            const std::string hhd_name_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "k value for heavy hitter detection (e.g., " << DEFAULT_K << ")";
            const std::string k_desc = oss.str();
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
            oss << "interval for recent HH detection (define recent HHs; in units of us) (e.g., " << DEFAULT_RECENT_INTERVAL << ")";
            const std::string recent_interval_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "number of arrays ONLY for PRECISION detectors (e.g., " << DEFAULT_PRECISION_ARRAYCNT << ")";
            const std::string precision_arraycnt_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "number of arrays ONLY for RecenTo detectors (e.g., " << DEFAULT_RECENTO_ARRAYCNT << ")";
            const std::string recento_arraycnt_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "number of arrays ONLY for ReefSketch detectors (e.g., " << DEFAULT_REEFSKETCH_ARRAYCNT << ")";
            const std::string reefsketch_arraycnt_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "conditional removal ratio (i.e., eviction factor) for fast eviction (ONLY for ReefCounter detectors; e.g., " << DEFAULT_REMOVAL_RATIO << ")";
            const std::string removal_ratio_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "number of sliding windows (ONLY for window-based detectors, e.g., ConQuest), e.g., " << DEFAULT_SLIDING_WINDOW_COUNT;
            const std::string sliding_window_count_desc = oss.str();
            oss.clear();
            oss.str("");
            oss << "name of evaluation trace, e.g., " << FACEBOOK_TRACE_NAME << ", " << SIPSCAN_TRACE_NAME << ", " << UNIV1_TRACE_NAME << ", " << WITTY_TRACE_NAME;
            const std::string trace_name_desc = oss.str();
            //oss.clear();
            //oss.str("");
            //oss << "tracking factor for recent frequency tracking (ONLY for Reef detectors; e.g., " << DEFAULT_TRACKING_FACTOR << ")";
            //const std::string tracking_factor_desc = oss.str();

            // Add CLI parameters
            argument_desc_.add_options()
                ("profile_filepath", boost::program_options::value<std::string>()->default_value("profile.json"), "path to profile JSON file (e.g., profile.json)")
                ("arrival_distribution", boost::program_options::value<std::string>()->default_value(UNIFORM_ARRIVAL_DISTNAME), "item arrival distribution (e.g., uniform)")
                ("buffer_capacity_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_BUFFER_CAPACITY_BYTES), buffer_capacity_bytes_desc.c_str())
                ("capacity_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_CAPACITY_BYTES), capacity_bytes_desc.c_str())
                ("dynamic_changepoints", boost::program_options::value<std::vector<size_t>>()->multitoken(), "dynamic changepoints (i.e., at the beginning of period X or after X periods) for dynamic recent intervals (e.g., 5 10)")
                ("dynamic_intervals", boost::program_options::value<std::vector<size_t>>()->multitoken(), "dynamic recent intervals in units of us (e.g., 10000000, 30000000) for dynamic recent interval tests")
                ("gamma", boost::program_options::value<double>()->default_value(DEFAULT_GAMMA), gamma_desc.c_str())
                ("hash_name", boost::program_options::value<std::string>()->default_value(MMH3_HASH_NAME), "hash function used for heavy hitter detection (including mmh3)")
                ("heap_perkey_bytes", boost::program_options::value<size_t>()->default_value(DEFAULT_HEAP_PERKEY_BYTES), heap_perkey_bytes_desc.c_str())
                ("hhd_name", boost::program_options::value<std::string>()->default_value(SPS_HHD_NAME), hhd_name_desc.c_str())
                ("is_weighted", boost::program_options::value<bool>()->default_value(false), "whether to use weighted heavy hitter detection")
                ("k", boost::program_options::value<size_t>()->default_value(DEFAULT_K), k_desc.c_str())
                ("lookup_period", boost::program_options::value<size_t>()->default_value(DEFAULT_LOOKUP_PERIOD), lookup_period_desc.c_str())
                ("lookup_period_count", boost::program_options::value<size_t>()->default_value(DEFAULT_LOOKUP_PERIOD_COUNT), lookup_period_count_desc.c_str())
                ("precision_arraycnt", boost::program_options::value<size_t>()->default_value(DEFAULT_PRECISION_ARRAYCNT), precision_arraycnt_desc.c_str())
                ("recent_interval", boost::program_options::value<size_t>()->default_value(DEFAULT_RECENT_INTERVAL), recent_interval_desc.c_str())
                ("recento_arraycnt", boost::program_options::value<size_t>()->default_value(DEFAULT_RECENTO_ARRAYCNT), recento_arraycnt_desc.c_str())
                ("reefsketch_arraycnt", boost::program_options::value<size_t>()->default_value(DEFAULT_REEFSKETCH_ARRAYCNT), reefsketch_arraycnt_desc.c_str())
                ("removal_ratio", boost::program_options::value<double>()->default_value(DEFAULT_REMOVAL_RATIO), removal_ratio_desc.c_str())
                ("round_idx", boost::program_options::value<uint32_t>()->default_value(0), "index of running round (e.g., 0)")
                ("sliding_window_count", boost::program_options::value<size_t>()->default_value(DEFAULT_SLIDING_WINDOW_COUNT), sliding_window_count_desc.c_str())
                ("trace_name", boost::program_options::value<std::string>()->default_value(WITTY_TRACE_NAME), trace_name_desc.c_str())
                ("trace_file_type", boost::program_options::value<std::string>()->default_value(PCAP_TRACE_FILE_TYPE), "file type of evaluation trace (including pcap, csv, and spmf)")
                ("trace_key_type", boost::program_options::value<std::string>()->default_value(TWOTUPLE_KEY_TYPE), "key type of evaluation trace (including int, srcip, str, and twptuple)")
                ("flow_rate", boost::program_options::value<double>()->default_value(0.0), "flow rate in items per second (ONLY for Memento)")
                //("tracking_factor", boost::program_options::value<double>()->default_value(DEFAULT_TRACKING_FACTOR), tracking_factor_desc.c_str())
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
            if (argument_info_.count("dynamic_changepoints")) // Pass --dynamic_changepoints
            {
                dynamic_changepoints_ = argument_info_["dynamic_changepoints"].as<std::vector<size_t>>();
            }
            if (argument_info_.count("dynamic_intervals")) // Pass --dynamic_intervals
            {
                dynamic_intervals_ = argument_info_["dynamic_intervals"].as<std::vector<size_t>>();
            }
            gamma_ = argument_info_["gamma"].as<double>();
            hash_name_ = argument_info_["hash_name"].as<std::string>();
            heap_perkey_bytes_ = argument_info_["heap_perkey_bytes"].as<size_t>();
            hhd_name_ = argument_info_["hhd_name"].as<std::string>();
            is_weighted_ = argument_info_["is_weighted"].as<bool>();
            k_ = argument_info_["k"].as<size_t>();
            lookup_period_ = argument_info_["lookup_period"].as<size_t>();
            lookup_period_count_ = argument_info_["lookup_period_count"].as<size_t>();
            precision_arraycnt_ = argument_info_["precision_arraycnt"].as<size_t>();
            recent_interval_ = argument_info_["recent_interval"].as<size_t>();
            recento_arraycnt_ = argument_info_["recento_arraycnt"].as<size_t>();
            reefsketch_arraycnt_ = argument_info_["reefsketch_arraycnt"].as<size_t>();
            removal_ratio_ = argument_info_["removal_ratio"].as<double>();
            round_idx_ = argument_info_["round_idx"].as<uint32_t>();
            sliding_window_count_ = argument_info_["sliding_window_count"].as<size_t>();
            trace_name_ = argument_info_["trace_name"].as<std::string>();
            trace_file_type_ = argument_info_["trace_file_type"].as<std::string>();
            trace_key_type_ = argument_info_["trace_key_type"].as<std::string>();
            flow_rate_ = argument_info_["flow_rate"].as<double>();
            //tracking_factor_ = argument_info_["tracking_factor"].as<double>();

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

    std::vector<size_t> CLI::getDynamicChangepoints()
    {
        checkIsValid_();
        return dynamic_changepoints_;
    }

    std::vector<size_t> CLI::getDynamicIntervals()
    {
        checkIsValid_();
        return dynamic_intervals_;
    }

    const std::string CLI::getHashName()
    {
        checkIsValid_();
        return hash_name_;
    }

    size_t CLI::getHeapCapacityBytes()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::useHeapHhd(), "getHeapCapacityBytes() is only for sketch-based detectors using heap");

        size_t heap_capacity_bytes = heap_perkey_bytes_ * k_;
        return heap_capacity_bytes;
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

    const size_t CLI::getK()
    {
        checkIsValid_();
        return k_;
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

    const size_t CLI::getPrecisionArraycnt()
    {
        checkIsValid_();
        DEBUG_ASSERT(CLI::getHhdName() == PRECISION_HHD_NAME, "getPrecisionArraycnt() is only for PRECISION detectors");
        return precision_arraycnt_;
    }

    const double CLI::getQmaxQuantileRatio()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::qmaxLikeHhd(), "getQmaxQuantileRatio() is only for q-MAX detector");

        // Quantile ratio: 1 / (1 + gamma_)
        const double quantile_ratio = 1.0 / (1.0 + gamma_);
        DEBUG_ASSERT(quantile_ratio > 0.0 && quantile_ratio < 1.0, "Quantile ratio must be in (0, 1)");
        return quantile_ratio;
    }

    const size_t CLI::getRecentInterval()
    {
        checkIsValid_();
        return recent_interval_;
    }

    const size_t CLI::getRecentoArraycnt()
    {
        checkIsValid_();
        DEBUG_ASSERT(CLI::getHhdName() == RECENTO_HHD_NAME, "getRecentoArraycnt() is only for RecenTo detectors");
        return recento_arraycnt_;
    }

    const size_t CLI::getReefsketchArraycnt()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::isReefSketchHhd(), "getReefsketchArraycnt() is only for ReefSketch detectors");
        return reefsketch_arraycnt_;
    }
    
    const double CLI::getRemovalRatio()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::isReefHhd(), "getRemovalRatio() is only for Reef detectors");
        return removal_ratio_;
    }

    const uint32_t CLI::getRoundIdx()
    {
        checkIsValid_();
        return round_idx_;
    }

    const size_t CLI::getSlidingWindowCount()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::windowBasedHhd(), "getSlidingWindowCount() is only for window-based detectors, e.g., ConQuest");
        return sliding_window_count_;
    }

    const size_t CLI::getSquidSampleCount()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::squidLikeHhd(), "getSquidSampleCount() is only for SQUID-like detectors");

        // Refer to https://github.com/SQUID12/SQUID/blob/main/src/Squid.hpp
        int _k = ceil(((SQUID_ALPHA * gamma_ * (2 + gamma_ - SQUID_ALPHA * gamma_)) / (pow(gamma_ - SQUID_ALPHA * gamma_, 2))) * log(1 / SQUID_DELTA));
        int _Z = (int)((_k * (1 + gamma_)) / (SQUID_ALPHA * gamma_));
        if (_Z & 0b111) // integer multiple of 8
            _Z = _Z - (_Z & 0b111) + 8;
        _k = _Z * (SQUID_ALPHA * gamma_) / (1 + gamma_) + 0.5;

        DEBUG_ASSERT(_Z > 0, "Sample count must be greater than 0");
        return static_cast<size_t>(_Z);
    }

    const size_t CLI::getSquidSampleQuantile()
    {
        checkIsValid_();
        DEBUG_ASSERT(HhdFactory::squidLikeHhd(), "getSquidSampleQuantile() is only for SQUID-like detectors");

        // Refer to https://github.com/SQUID12/SQUID/blob/main/src/Squid.hpp
        int _k = ceil(((SQUID_ALPHA * gamma_ * (2 + gamma_ - SQUID_ALPHA * gamma_)) / (pow(gamma_ - SQUID_ALPHA * gamma_, 2))) * log(1 / SQUID_DELTA));
        int _Z = (int)((_k * (1 + gamma_)) / (SQUID_ALPHA * gamma_));
        if (_Z & 0b111) // integer multiple of 8
            _Z = _Z - (_Z & 0b111) + 8;
        _k = _Z * (SQUID_ALPHA * gamma_) / (1 + gamma_) + 0.5;

        DEBUG_ASSERT(_k > 0, "Sample quantile must be greater than 0");
        DEBUG_ASSERT(_k < _Z, "Sample quantile must be less than sample count");
        return static_cast<size_t>(_k);
    }

    std::string CLI::getTraceName()
    {
        checkIsValid_();
        return trace_name_;
    }

    std::string CLI::getTraceFileType()
    {
        checkIsValid_();
        return trace_file_type_;
    }

    std::string CLI::getTraceKeyType()
    {
        checkIsValid_();
        return trace_key_type_;
    }

    double CLI::getFlowRate()
    {
        checkIsValid_();
        return flow_rate_;
    }

    //const double CLI::getTrackingFactor()
    //{
    //    checkIsValid_();
    //    DEBUG_ASSERT(HhdFactory::isReefHhd(), "getTrackingFactor() is only for Reef detectors");
    //    return tracking_factor_;
    //}

    void CLI::updateForDynamicIntervalAndPeriod(size_t recent_interval)
    {
        checkIsValid_();
        DEBUG_ASSERT(recent_interval > 0, "Recent interval must be positive");
        recent_interval_ = recent_interval;
        lookup_period_ = recent_interval;
        return;
    }

    void CLI::verifyParameters_()
    {
        // Verify CLI parameters
        std::ostringstream oss;
        oss << "Unsupported arrival distribution: " << arrival_distribution_;
        DEBUG_ASSERT(arrival_distribution_ == UNIFORM_ARRIVAL_DISTNAME || arrival_distribution_ == POISSON_ARRIVAL_DISTNAME, oss.str());
        DEBUG_ASSERT(capacity_bytes_ > 0, "Capacity bytes must be greater than 0");
        DEBUG_ASSERT(dynamic_changepoints_.size() > 0, "Dynamic changepoints must not be empty");
        size_t previous_changepoint = 0;
        for (size_t i = 0; i < dynamic_changepoints_.size(); ++i)
        {
            size_t current_changepoint = dynamic_changepoints_[i];
            // DEBUG_ASSERT(current_changepoint < lookup_period_count_, "Dynamic changepoints must be less than lookup period count");

            if (i == 0)
            {
                previous_changepoint = current_changepoint;
            }
            else
            {
                DEBUG_ASSERT(current_changepoint > previous_changepoint, "Dynamic changepoints must be in ascending order");

                previous_changepoint = current_changepoint;
            }
        }
        DEBUG_ASSERT(dynamic_intervals_.size() == dynamic_changepoints_.size(), "Dynamic intervals and changepoints must have the same size");
        DEBUG_ASSERT(gamma_ > 0.0, "Gamma value must be greater than 0.0");
        oss.clear();
        oss.str("");
        oss << "Unsupported hash name: " << hash_name_;
        DEBUG_ASSERT(hash_name_ == MMH3_HASH_NAME, oss.str());
        DEBUG_ASSERT(heap_perkey_bytes_ > 0 && heap_perkey_bytes_ * k_ < capacity_bytes_, "Heap per-key bytes must be greater than 0 and heap size must be less than capacity bytes");
        oss.clear();
        oss.str("");
        oss << "Unsupported HHD name: " << hhd_name_;
        DEBUG_ASSERT(hhd_name_ == CMS_HHD_NAME || hhd_name_ == CONQUEST_HHD_NAME || hhd_name_ == DSKETCH_HHD_NAME || hhd_name_ == GROUNDTRUTH_HHD_NAME || hhd_name_ == HASHPIPE_HHD_NAME || hhd_name_ == HEAVYKEEPER_HHD_NAME || hhd_name_ == MG_HHD_NAME || hhd_name_ == PROMSKETCH_HHD_NAME || hhd_name_ == MEMENTO_HHD_NAME || hhd_name_ == PRECISION_HHD_NAME || hhd_name_ == QMAX_HHD_NAME || hhd_name_ == RECENTO_HHD_NAME || hhd_name_ == REEFSKETCHV4_HHD_NAME || hhd_name_ == REEFRECENTOV1_HHD_NAME || hhd_name_ == REEFRECENTOV2_HHD_NAME || hhd_name_ == REEFRECENTOV3_HHD_NAME || hhd_name_ == REEFRECENTOV4_HHD_NAME || hhd_name_ == REEFSQUIDV1_HHD_NAME || hhd_name_ == REEFSQUIDV2_HHD_NAME || hhd_name_ == REEFSQUIDV3_HHD_NAME || hhd_name_ == REEFSQUIDV4_HHD_NAME || hhd_name_ == SMED_HHD_NAME || hhd_name_ == SPS_HHD_NAME || hhd_name_ == SQUID_HHD_NAME || hhd_name_ == SZ_HHD_NAME, oss.str());
        DEBUG_ASSERT(k_ > 0, "Top-k value must be greater than 0");
        DEBUG_ASSERT(lookup_period_ > 0, "Lookup period must be positive");
        DEBUG_ASSERT(lookup_period_count_ > 0, "Lookup period count must be greater than 0");
        DEBUG_ASSERT(recent_interval_ > 0, "Recent interval must be positive");
        if (recent_interval_ != lookup_period_)
        {
            Logger::dumpErrorMsg("recent interval should equal to lookup period!");
            exit(1);
        }
        DEBUG_ASSERT(reefsketch_arraycnt_ > 0, "Number of arrays for ReefSketch detectors must be positive");
        DEBUG_ASSERT(removal_ratio_ >= 1.0, "Removal ratio must >= 1.0");
        DEBUG_ASSERT(round_idx_ >= 0, "Round index must be non-negative");
        DEBUG_ASSERT(sliding_window_count_ >= 1, "Sliding window count must >= 1");
        oss.clear();
        oss.str("");
        oss << "Unsupported trace name: " << trace_name_;
        DEBUG_ASSERT(trace_name_ == ECOMMERCE_TRACE_NAME || trace_name_ == FACEBOOK_TRACE_NAME || trace_name_ == MAWI_TRACE_NAME || trace_name_ == SIPSCAN_TRACE_NAME || trace_name_ == TRAGENVIDEO_TRACE_NAME || trace_name_ == TRAGENWEB_TRACE_NAME || trace_name_ == UNIV1_TRACE_NAME || trace_name_ == WITTY_TRACE_NAME || trace_name_ == ZIPF_TRACE_NAME, oss.str());
        oss.clear();
        oss.str("");
        oss << "Unsupported trace file type: " << trace_file_type_;
        DEBUG_ASSERT(trace_file_type_ == CSV_TRACE_FILE_TYPE || trace_file_type_ == PCAP_TRACE_FILE_TYPE || trace_file_type_ == SPMF_TRACE_FILE_TYPE, oss.str());
        oss.clear();
        oss.str("");
        oss << "Unsupported trace key type: " << trace_key_type_;
        DEBUG_ASSERT(trace_key_type_ == INT_KEY_TYPE || trace_key_type_ == SRCIP_KEY_TYPE || trace_key_type_ == STR_KEY_TYPE || trace_key_type_ == TWOTUPLE_KEY_TYPE, oss.str());
        //DEBUG_ASSERT(tracking_factor_ > 0 && tracking_factor_ <= 1, "tracking factor should be (0, 1]");

        // Check capacity bytes for Reef detectors
        if (hhd_name_ == REEFSQUIDV1_HHD_NAME || hhd_name_ == REEFSQUIDV3_HHD_NAME || hhd_name_ == REEFRECENTOV1_HHD_NAME || hhd_name_ == REEFRECENTOV3_HHD_NAME)
        {
            // Check nothing: V1 and V3 do not have delayed admission
        }
        else if (hhd_name_ == REEFSQUIDV2_HHD_NAME || hhd_name_ == REEFSQUIDV4_HHD_NAME || hhd_name_ == REEFRECENTOV2_HHD_NAME || hhd_name_ == REEFRECENTOV4_HHD_NAME)
        {
            // V2 and V4 have delayed admission
            DEBUG_ASSERT(buffer_capacity_bytes_ > 0 && buffer_capacity_bytes_ < capacity_bytes_, "Buffer capacity bytes must be greater than 0 and less than capacity bytes");
        }

        return;
    }

    void CLI::checkIsValid_()
    {
        DEBUG_ASSERT(is_valid_, "Invalid profile (json file has not been loaded)!");
        return;
    }
} // namespace reef
