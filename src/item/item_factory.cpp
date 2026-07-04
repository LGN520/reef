#include "item/item_factory.h"

#include <sstream> // ostringstream

#include "global/cli.h"
#include "global/constant.h"
#include "utils/logger.h"

namespace reef
{
    void ItemFactory::initItem(ItemVariant& item_variant_ref)
    {
        // Get key type from CLI parameters
        const std::string key_type = CLI::getTraceKeyType();

        // Init the variant (anonymous variable is already rvalue)
        if (key_type == INT_KEY_TYPE)
        {
            item_variant_ref = Item<IntKey>();
        }
        else if (key_type == SRCIP_KEY_TYPE)
        {
            item_variant_ref = Item<SrcipKey>();
        }
        else if (key_type == STR_KEY_TYPE)
        {
            item_variant_ref = Item<StrKey>();
        }
        else if (key_type == TWOTUPLE_KEY_TYPE)
        {
            item_variant_ref = Item<TwotupleKey>();
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported key type to init item: " << key_type;
            DEBUG_ASSERT(false, oss.str());
        }

        return;
    }
} // namespace reef
