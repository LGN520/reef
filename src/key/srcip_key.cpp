#include "key/srcip_key.h"

#include <arpa/inet.h> // struct in_addr, inet_ntoa, INET_ADDRSTRLEN
#include <cstring> // memset
#include <sstream> // ostringstream

#include "hash/hasher.h"
#include "utils/logger.h"

namespace reef
{
    SrcipKey::SrcipKey() : BaseKey()
    {
        srcip_ = 0;
    }
    
    SrcipKey::SrcipKey(const SrcipKey& other) : BaseKey()
    {
        srcip_ = other.srcip_;
    }

    SrcipKey::~SrcipKey() {}

    // For different trace loaders

    SrcipKey::SrcipKey(const size_t id)
    {
        Logger::dumpErrorMsg("SrcipKey constructor for integer keys is not implemented yet");
        exit(1);
    }

    SrcipKey::SrcipKey(const uint32_t srcip, const uint32_t dstip, const uint16_t srcport, const uint16_t dstport, const uint8_t protocol) : BaseKey()
    {
        srcip_ = srcip;
    }

    // Virtual functions

    size_t SrcipKey::getSize() const
    {
        return sizeof(uint32_t);
    }

    std::string SrcipKey::getKeystr() const
    {
        // Convert to big-endian format
        struct in_addr addr;
        addr.s_addr = htonl(srcip_);

        // Get the string representation of the IP address
        char ip_str[INET_ADDRSTRLEN];
        memset(ip_str, '\0', sizeof(ip_str));
        if (inet_ntop(AF_INET, &addr, ip_str, INET_ADDRSTRLEN) == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to convert IP address " << srcip_ << " to string";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        else
        {
            std::ostringstream oss;
            oss << ip_str << "(" << srcip_ << ")";
            return oss.str();
        }
    }

    void SrcipKey::serialize(std::ofstream& ofs_ref) const
    {
        DEBUG_ASSERT(ofs_ref.is_open(), "Output file stream is not open for serialization");

        ofs_ref.write(reinterpret_cast<const char*>(&srcip_), sizeof(uint32_t));
        return;
    }

    void SrcipKey::deserialize(std::ifstream& ifs_ref)
    {
        DEBUG_ASSERT(ifs_ref.is_open(), "Input file stream is not open for deserialization");

        ifs_ref.read(reinterpret_cast<char*>(&srcip_), sizeof(uint32_t));
        DEBUG_ASSERT(static_cast<size_t>(ifs_ref.gcount()) == sizeof(uint32_t), "Failed to read srcip_ from input file stream");
        return;
    }

    uint64_t SrcipKey::hash(const uint32_t hash_seed) const
    {
        const void *key_ptr = static_cast<const void *>(&srcip_);
        uint64_t hash_value = Hasher::hash(key_ptr, sizeof(uint32_t), hash_seed);
        return hash_value;
    }

    void SrcipKey::split(const size_t splitcnt, std::vector<std::vector<uint8_t>>& partial_keys_ref) const
    {
        // Calculate per-partial-key size
        const size_t key_size = getSize();
        const size_t per_partial_key_size = (key_size - 1) / splitcnt + 1;

        // Initialize partial_keys_ref
        partial_keys_ref.clear();
        partial_keys_ref.resize(splitcnt);
        for (size_t i = 0; i < splitcnt; ++i)
        {
            partial_keys_ref[i].reserve(per_partial_key_size);
        }

        // Convert key to uint8_t array
        const uint8_t *key_ptr = reinterpret_cast<const uint8_t*>(&srcip_);

        size_t cur_partial_key_idx = 0;
        for (size_t cur_key_byte_idx = 0; cur_key_byte_idx < key_size; ++cur_key_byte_idx)
        {
            const uint8_t cur_key_byte = key_ptr[cur_key_byte_idx];

            // Switch to next partial key if current one is full
            if (partial_keys_ref[cur_partial_key_idx].size() >= per_partial_key_size)
            {
                cur_partial_key_idx += 1;
            }

            // Add current key byte to the current partial key
            DEBUG_ASSERT(cur_partial_key_idx < splitcnt, "Current partial key index exceeds split count");
            partial_keys_ref[cur_partial_key_idx].push_back(cur_key_byte);
        }

        return;
    }

    void SrcipKey::merge(const std::vector<std::vector<uint8_t>>& partial_keys)
    {
        // Clear current key
        srcip_ = 0;

        // Convert key to uint8_t array
        const size_t key_size = getSize();
        uint8_t *key_ptr = reinterpret_cast<uint8_t*>(&srcip_);

        size_t cur_key_byte_idx = 0;
        for (size_t i = 0; i < partial_keys.size() && cur_key_byte_idx < key_size; ++i)
        {
            const std::vector<uint8_t>& cur_partial_key = partial_keys[i];

            // Add current partial key to the key
            for (size_t j = 0; j < cur_partial_key.size(); ++j)
            {
                key_ptr[cur_key_byte_idx] = cur_partial_key[j];

                cur_key_byte_idx += 1;
            }
        }

        return;
    }

    // Operators

    const SrcipKey& SrcipKey::operator=(const SrcipKey& other)
    {
        assignFrom_(other);
        return *this;
    }

    bool SrcipKey::operator<(const SrcipKey& other) const
    {
        return smallerThan_(other);
    }

    bool SrcipKey::operator==(const SrcipKey& other) const
    {
        return equalTo_(other);
    }

    // For memory usage estimation in sketch-based methods

    size_t SrcipKey::getAverageSize()
    {
        return sizeof(uint32_t);
    }

    // Virtual functions
    
    void SrcipKey::assignFrom_(const BaseKey& other)
    {
        if (this != &other)
        {
            const SrcipKey* other_ptr = dynamic_cast<const SrcipKey*>(&other);
            DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to SrcipKey in assignment operator");
            
            srcip_ = other_ptr->srcip_;
        }
        return;
    }

    bool SrcipKey::smallerThan_(const BaseKey& other) const
    {
        const SrcipKey* other_ptr = dynamic_cast<const SrcipKey*>(&other);
        DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to SrcipKey in less than operator");

        return this->srcip_ < other_ptr->srcip_;
    }

    bool SrcipKey::equalTo_(const BaseKey& other) const
    {
        const SrcipKey* other_ptr = dynamic_cast<const SrcipKey*>(&other);
        DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to SrcipKey in equality operator");

        return this->srcip_ == other_ptr->srcip_;
    }
}
