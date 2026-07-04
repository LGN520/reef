#include "key/key_factory.h"

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "utils/logger.h"

namespace reef
{
        void KeyFactory::initSingleKey(SingleKeyVariant& single_key_variant_ref)
        {
            // Get key type from CLI parameters
            const std::string key_type = CLI::getTraceKeyType();

            // Init the variant (anonymous variable is already rvalue)
            if (key_type == INT_KEY_TYPE)
            {
                single_key_variant_ref = IntKey();
            }
            else if (key_type == SRCIP_KEY_TYPE)
            {
                single_key_variant_ref = SrcipKey();
            }
            else if (key_type == STR_KEY_TYPE)
            {
                single_key_variant_ref = StrKey();
            }
            else if (key_type == TWOTUPLE_KEY_TYPE)
            {
                single_key_variant_ref = TwotupleKey();
            }
            else
            {
                std::ostringstream oss;
                oss << "Unsupported key type to init single key: " << key_type;
                DEBUG_ASSERT(false, oss.str());
            }

            return;
        }

        void KeyFactory::initMultiKey(MultiKeyVariant& multi_key_variant_ref)
        {
            // Get key type from CLI parameters
            const std::string key_type = CLI::getTraceKeyType();

            // Init the variant (anonymous variable is already rvalue)
            if (key_type == INT_KEY_TYPE)
            {
                multi_key_variant_ref = std::vector<IntKey>();
            }
            else if (key_type == SRCIP_KEY_TYPE)
            {
                multi_key_variant_ref = std::vector<SrcipKey>();
            }
            else if (key_type == STR_KEY_TYPE)
            {
                multi_key_variant_ref = std::vector<StrKey>();
            }
            else if (key_type == TWOTUPLE_KEY_TYPE)
            {
                multi_key_variant_ref = std::vector<TwotupleKey>();
            }
            else
            {
                std::ostringstream oss;
                oss << "Unsupported key type to init multi key: " << key_type;
                DEBUG_ASSERT(false, oss.str());
            }

            return;
        }
} // namespace reef
