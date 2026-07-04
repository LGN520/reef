/*
 * Created on: 2025-05-31.
 *
 * This file defines the item class including a key (unique identifier for an object), a weight, and a timestamp.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef ITEM_H
#define ITEM_H

#include <cstddef> // size_t

#include "key/key_variant.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    class Item
    {
    public:
        Item();
        Item(const KeyClass& key, const size_t weight, const size_t timestamp_usec);
        Item(const Item& other);
        ~Item();

        // Getters
        void getKey(SingleKeyVariant& key_variant_ref) const;
        size_t getWeight() const;
        size_t getTimestampUsec() const;

        // Setters
        void setKey(const SingleKeyVariant& key_variant);
        void setWeight(const size_t weight);
        void setTimestampUsec(const size_t timestamp_usec);

        const Item& operator=(const Item& other);
    private:
        KeyClass key_;
        size_t weight_;
        size_t timestamp_usec_;
    };
} // namespace reef

#include <sstream> // ostringstream

namespace reef
{
    template <typename KeyClass>
    Item<KeyClass>::Item() : key_(), weight_(0), timestamp_usec_(0)
    {
    }

    template <typename KeyClass>
    Item<KeyClass>::Item(const KeyClass& key, const size_t weight, const size_t timestamp_usec)
        : key_(key), weight_(weight), timestamp_usec_(timestamp_usec)
    {
    }

    template <typename KeyClass>
    Item<KeyClass>::Item(const Item& other)
        : key_(other.key_), weight_(other.weight_), timestamp_usec_(other.timestamp_usec_)
    {
    }

    template <typename KeyClass>
    Item<KeyClass>::~Item()
    {
    }

    template <typename KeyClass>
    void Item<KeyClass>::getKey(SingleKeyVariant& key_variant_ref) const
    {
        key_variant_ref = key_;
        return;
    }

    template <typename KeyClass>
    size_t Item<KeyClass>::getWeight() const
    {
        return weight_;
    }

    template <typename KeyClass>
    size_t Item<KeyClass>::getTimestampUsec() const
    {
        return timestamp_usec_;
    }

    template <typename KeyClass>
    void Item<KeyClass>::setKey(const SingleKeyVariant& key_variant)
    {
        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        this->key_ = *keyptr;
        return;
    }

    template <typename KeyClass>
    void Item<KeyClass>::setWeight(const size_t weight)
    {
        weight_ = weight;
        return;
    }

    template <typename KeyClass>
    void Item<KeyClass>::setTimestampUsec(const size_t timestamp_usec)
    {
        timestamp_usec_ = timestamp_usec;
        return;
    }

    template <typename KeyClass>
    const Item<KeyClass>& Item<KeyClass>::operator=(const Item& other)
    {
        if (this != &other) {
            key_ = other.key_;
            weight_ = other.weight_;
            timestamp_usec_ = other.timestamp_usec_;
        }
        return *this;
    }
} // namespace reef

#endif // ITEM_H
