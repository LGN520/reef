#include "key/key_set_factory.h"

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "utils/logger.h"

namespace reef
{
    void KeySetFactory::initKeySet(KeySetVariant& key_set_variant_ref)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            key_set_variant_ref = KeySet<IntKey>();
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            key_set_variant_ref = KeySet<SrcipKey>();
        }
        else if (key_type == STR_KEY_TYPE)
        {
            key_set_variant_ref = KeySet<StrKey>();
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            key_set_variant_ref = KeySet<TwotupleKey>();
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to init key set: " << key_type;
            DEBUG_ASSERT(false, oss.str());
        }

        return;
    }
} // namespace reef
