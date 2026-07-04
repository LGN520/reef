#include "trace_analyzer/analyzer_factory.h"

#include <sstream> // ostringstream

namespace reef
{
    void AnalyzerFactory::initTraceAnalyzer(AnalyzerPtrVariant& analyzer_ptr_variant_ref)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            initTraceAnalyzer_<IntKey>(analyzer_ptr_variant_ref);
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            initTraceAnalyzer_<SrcipKey>(analyzer_ptr_variant_ref);
        }
        else if (key_type == STR_KEY_TYPE)
        {
            initTraceAnalyzer_<StrKey>(analyzer_ptr_variant_ref);
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            initTraceAnalyzer_<TwotupleKey>(analyzer_ptr_variant_ref);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to init trace analyzer: " << key_type;
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        return;
    }

    void AnalyzerFactory::getTraceAnalyzer(AnalyzerPtrVariant& analyzer_ptr_variant_ref)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            getTraceAnalyzer_<IntKey>(analyzer_ptr_variant_ref);
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            getTraceAnalyzer_<SrcipKey>(analyzer_ptr_variant_ref);
        }
        else if (key_type == STR_KEY_TYPE)
        {
            getTraceAnalyzer_<StrKey>(analyzer_ptr_variant_ref);
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            getTraceAnalyzer_<TwotupleKey>(analyzer_ptr_variant_ref);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to get trace analyzer: " << key_type;
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        return;
    }
} // namespace reef
