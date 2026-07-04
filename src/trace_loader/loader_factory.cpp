#include "trace_loader/loader_factory.h"

namespace reef
{
    void LoaderFactory::initTraceLoader(LoaderPtrVariant& loader_ptr_variant_ref)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            loader_ptr_variant_ref = std::unique_ptr<BaseLoader<IntKey>>(nullptr);
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            loader_ptr_variant_ref = std::unique_ptr<BaseLoader<SrcipKey>>(nullptr);
        }
        else if (key_type == STR_KEY_TYPE)
        {
            loader_ptr_variant_ref = std::unique_ptr<BaseLoader<StrKey>>(nullptr);
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            loader_ptr_variant_ref = std::unique_ptr<BaseLoader<TwotupleKey>>(nullptr);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to init trace loader: " << key_type;
            DEBUG_ASSERT(false, oss.str());
        }

        return;
    }

    void LoaderFactory::getTraceLoader(LoaderPtrVariant& loader_ptr_variant_ref, const bool is_recent_detection)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Create trace loader
        initTraceLoader(loader_ptr_variant_ref);
        if (key_type == INT_KEY_TYPE)
        {
            getTraceLoader_<IntKey>(loader_ptr_variant_ref, is_recent_detection);
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            getTraceLoader_<SrcipKey>(loader_ptr_variant_ref, is_recent_detection);
        }
        else if (key_type == STR_KEY_TYPE)
        {
            getTraceLoader_<StrKey>(loader_ptr_variant_ref, is_recent_detection);
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            getTraceLoader_<TwotupleKey>(loader_ptr_variant_ref, is_recent_detection);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to get trace loader: " << key_type;
            DEBUG_ASSERT(false, oss.str());
        }

        bool not_nullptr = std::visit([](auto&& loader_ptr) { return loader_ptr != nullptr; }, loader_ptr_variant_ref);
        std::ostringstream oss;
        oss << "Failed to create trace loader for key type: " << key_type;
        DEBUG_ASSERT(not_nullptr, oss.str());

        return;
    }
} // namespace reef
