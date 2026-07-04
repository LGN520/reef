/*
 * Created on: 2025-06-06.
 *
 * This file defines the class for a set of keys.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef KEY_SET_H
#define KEY_SET_H

namespace reef
{
    // Forward declaration
    template <typename KeyClass>
    class KeySet;
} // namespace reef

#include <unordered_set> // unordered_set
#include <variant> // variant

#include "key/all_keys.h"

namespace reef
{
    // NOTE: use KeySet in KeySetVariant in order to calculate metrics in a lightweight way
    // -> NOT use unordered_set, as unordered_set does not provide any interface to count common objects with another KeySetVariant, which will incur recursive visit and hence compilation error
    // -> use KeySet, which is a wrapper of unordered_set, yet provides an interface to count common objects with another KeySetVariant
    // NOTE: std::variant accepts forward declaration of KeySet due to delayed compilation, which generates code of KeySetVariant after ensuring that which alternatives are used
    // -> Similar to KeySet* or unique_ptr<KeySet>, which also accept forward declaration
    // -> But if we need to create instances of KeySet, e.g., generate code of std::vector<KeySet<IntKey>>, which requires complete definition of KeySet so as to compile the constructors
    typedef std::variant<
        KeySet<IntKey>,
        KeySet<SrcipKey>,
        KeySet<StrKey>,
        KeySet<TwotupleKey>
    > KeySetVariant;

    template <typename KeyClass>
    class KeySet
    {
    public:
        KeySet();
        ~KeySet();

        size_t countCommonKeys(const KeySetVariant& other_variant) const;

        // Interfaces wrapped for unordered_set
        void insert(const KeyClass& key);
        void clear();
        size_t getKeycnt() const;
    private:
        std::unordered_set<KeyClass, KeyHash> key_set_; // Use unordered_set to store keys
    };
} // namespace reef

#include <sstream> // ostringstream

#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    KeySet<KeyClass>::KeySet()
    {
        key_set_.clear();
    }

    template <typename KeyClass>
    KeySet<KeyClass>::~KeySet() {}

    template <typename KeyClass>
    size_t KeySet<KeyClass>::countCommonKeys(const KeySetVariant& other_variant) const
    {
        const KeySet<KeyClass>* other_ptr = std::get_if<KeySet<KeyClass>>(&other_variant);
        if (other_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key set of KeyClass " << typeid(KeyClass).name() << " from key_set_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        DEBUG_ASSERT(other_ptr != this, "other_ptr in KeySetVariant should not be this");
        const KeySet<KeyClass>& other = *other_ptr;

        size_t common_count = 0;
        for (typename std::unordered_set<KeyClass>::const_iterator const_iter = key_set_.begin(); const_iter != key_set_.end(); const_iter++)
        {
            if (other.key_set_.find(*const_iter) != other.key_set_.end())
            {
                common_count++;
            }
        }
        return common_count;
    }

    // Interfaces wrapped for unordered_set

    template <typename KeyClass>
    void KeySet<KeyClass>::insert(const KeyClass& key)
    {
        key_set_.insert(key);
        return;
    }

    template <typename KeyClass>
    void KeySet<KeyClass>::clear()
    {
        key_set_.clear();
        return;
    }

    template <typename KeyClass>
    size_t KeySet<KeyClass>::getKeycnt() const
    {
        return key_set_.size();
    }
} // namespace reef

#endif // KEY_SET_H
