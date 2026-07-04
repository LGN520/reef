#include "key/base_key.h"

#include "global/cli.h"

namespace reef
{
    BaseKey::BaseKey() {}

    BaseKey::~BaseKey() {}

    const BaseKey& BaseKey::operator=(const BaseKey& other)
    {
        assignFrom_(other);
        return *this;
    }

    bool BaseKey::operator<(const BaseKey& other) const
    {
        return smallerThan_(other);
    }

    bool BaseKey::operator==(const BaseKey& other) const
    {
        return equalTo_(other);
    }

    uint64_t KeyHash::operator()(const BaseKey& key) const
    {
        return key.hash(CLI::getRoundIdx());
    }
} // namespace reef
