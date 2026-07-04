/*
 * Created on: 2025-05-20.
 *
 * This file defines the base class for object keys.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef BASE_KEY_H
#define BASE_KEY_H

#include <cstddef> // size_t
#include <fstream> // ofstream, ifstream
#include <vector> // vector
#include <stdint.h> // uin64_t, uint32_t, uint16_t, uint8_t
#include <string> // string

namespace reef
{
    class BaseKey
    {
    public:
        BaseKey();
        ~BaseKey();

        // Pure virtual functions
        virtual size_t getSize() const = 0; // For memory usage calculation
        virtual std::string getKeystr() const = 0; // For debugging and logging
        virtual void serialize(std::ofstream& ofs_ref) const = 0; // For serialization
        virtual void deserialize(std::ifstream& ifs_ref) = 0; // For deserialization
        virtual uint64_t hash(const uint32_t hash_seed) const = 0; // For unordered structure
        virtual void split(const size_t splitcnt, std::vector<std::vector<uint8_t>>& partial_keys_ref) const = 0; // For RecenTo sketch
        virtual void merge(const std::vector<std::vector<uint8_t>>& partial_keys) = 0; // For RecenTo sketch
        
        // Operators
        // NOTE: cannot be pure virtual functions
        // -> E.g., for IntKey, only IntKey::operator=(const BaseKey& other) can override BaseKey::operator=(const BaseKey& other), but IntKey::operator=(const IntKey& other) will be automatically generated and invoked, which will invoke BaseKey::operator=(const BaseKey& other) and incur undefined reference error if it is pure virtual
        const BaseKey& operator=(const BaseKey& other); // For copy assignment
        bool operator<(const BaseKey& other) const; // For ordered structure
        bool operator==(const BaseKey& other) const; // For unordered structure
    protected:
        // Pure virtual functions
        virtual void assignFrom_(const BaseKey& other) = 0; // For copy assignment
        virtual bool smallerThan_(const BaseKey& other) const = 0; // For ordered structure
        virtual bool equalTo_(const BaseKey& other) const = 0; // For unordered structure
    };

    // NOTE: use CLI::round_index_ as the hash seed to get the hash value of key for unordered structures
    class KeyHash
    {
    public:
        uint64_t operator()(const BaseKey& key) const;
    };
} // namespace reef

#endif // BASE_KEY_H
