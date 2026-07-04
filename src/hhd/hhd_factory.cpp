#include "hhd/hhd_factory.h"

#include <sstream> // ostringstream

namespace reef
{
    void HhdFactory::initHhdDetector(DetectorPtrVariant& detector_ptr_variant_ref)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            initHhdDetector_<IntKey>(detector_ptr_variant_ref);
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            initHhdDetector_<SrcipKey>(detector_ptr_variant_ref);
        }
        else if (key_type == STR_KEY_TYPE)
        {
            initHhdDetector_<StrKey>(detector_ptr_variant_ref);
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            initHhdDetector_<TwotupleKey>(detector_ptr_variant_ref);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to init detector: " << key_type;
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        return;
    }

    void HhdFactory::getHhdDetector(DetectorPtrVariant& detector_ptr_variant_ref, const std::string& specified_hhd_name)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            getHhdDetector_<IntKey>(detector_ptr_variant_ref, specified_hhd_name);
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            getHhdDetector_<SrcipKey>(detector_ptr_variant_ref, specified_hhd_name);
        }
        else if (key_type == STR_KEY_TYPE)
        {
            getHhdDetector_<StrKey>(detector_ptr_variant_ref, specified_hhd_name);
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            getHhdDetector_<TwotupleKey>(detector_ptr_variant_ref, specified_hhd_name);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to get detector: " << key_type;
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        return;
    }

    bool HhdFactory::useHeapHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        // Use heap capacity bytes
        if (hhd_name == CMS_HHD_NAME || hhd_name == CONQUEST_HHD_NAME || hhd_name == DSKETCH_HHD_NAME || hhd_name == HEAVYKEEPER_HHD_NAME || hhd_name == SZ_HHD_NAME || hhd_name == PROMSKETCH_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::useRecencyHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        // Use recent interval
        if (isReefHhd(hhd_name) || windowBasedHhd(hhd_name) || hhd_name == DSKETCH_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::qmaxLikeHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        // Use q-max (exact) quantile ratio
        if (hhd_name == QMAX_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::squidLikeHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        // Use squid sample count
        if (isReefSquidHhd(hhd_name) || hhd_name == SQUID_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::windowBasedHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        // Use sliding window count
        if (hhd_name == CONQUEST_HHD_NAME || hhd_name == SZ_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::isReefHhd(const std::string& specified_hhd_name)
    {
        return isReefSquidHhd(specified_hhd_name) || isReefRecentoHhd(specified_hhd_name) || isReefSketchHhd(specified_hhd_name);
    }

    bool HhdFactory::isReefSquidHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        if (hhd_name == REEFSQUIDV1_HHD_NAME || hhd_name == REEFSQUIDV2_HHD_NAME || hhd_name == REEFSQUIDV3_HHD_NAME || hhd_name == REEFSQUIDV4_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::isReefRecentoHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        if (hhd_name == REEFRECENTOV1_HHD_NAME || hhd_name == REEFRECENTOV2_HHD_NAME || hhd_name == REEFRECENTOV3_HHD_NAME || hhd_name == REEFRECENTOV4_HHD_NAME)
        {
            return true;
        }

        return false;
    }

    bool HhdFactory::isReefSketchHhd(const std::string& specified_hhd_name)
    {
        // Get HH detector name from CLI parameters
        std::string hhd_name;
        if (specified_hhd_name.empty())
        {
            hhd_name = CLI::getHhdName();
        }
        else
        {
            hhd_name = specified_hhd_name;
        }

        if (hhd_name == REEFSKETCHV4_HHD_NAME) // TODO: Add ReefSketch v1 - v3
        {
            return true;
        }

        return false;
    }
} // namespace reef
