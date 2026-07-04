/*
 * Created on: 2025-06-11.
 *
 * This file defines two-tuple (i.e., srcip and dstip) keys.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef TWOTUPLE_KEY_H
#define TWOTUPLE_KEY_H

#include "key/base_key.h"

namespace reef
{
    class TwotupleKey : public BaseKey
    {
    public:
        TwotupleKey();
        TwotupleKey(const TwotupleKey& other); // Copy constructor
        ~TwotupleKey();

        // For different trace loaders
        TwotupleKey(const size_t id);
        TwotupleKey(const uint32_t srcip, const uint32_t dstip, const uint16_t srcport, const uint16_t dstport, const uint8_t protocol);

        // Virtual functions
        virtual size_t getSize() const override; // For memory usage calculation
        virtual std::string getKeystr() const override; // For debugging and logging
        virtual void serialize(std::ofstream& ofs_ref) const override; // For serialization
        virtual void deserialize(std::ifstream& ifs_ref) override; // For deserialization
        virtual uint64_t hash(const uint32_t hash_seed) const override; // For unordered structure
        virtual void split(const size_t splitcnt, std::vector<std::vector<uint8_t>>& partial_keys_ref) const override; // For RecenTo sketch
        virtual void merge(const std::vector<std::vector<uint8_t>>& partial_keys) override; // For RecenTo sketch
        
        // Operators
        virtual const TwotupleKey& operator=(const TwotupleKey& other); // For copy assignment
        virtual bool operator<(const TwotupleKey& other) const; // For ordered structure
        virtual bool operator==(const TwotupleKey& other) const; // For unordered structure

        // For memory usage estimation in sketch-based methods
        static size_t getAverageSize();
    protected:
        // Virtual functions
        virtual void assignFrom_(const BaseKey& other) override; // For copy assignment
        virtual bool smallerThan_(const BaseKey& other) const override; // For ordered structure
        virtual bool equalTo_(const BaseKey& other) const override; // For unordered structure
    private:
        uint32_t srcip_;
        uint32_t dstip_;
    };
} // namespace reef

#endif // TWOTUPLE_KEY_H
