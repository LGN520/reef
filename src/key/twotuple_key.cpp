#include "key/twotuple_key.h"

#include <arpa/inet.h> // struct in_addr, inet_ntoa, INET_ADDRSTRLEN
#include <cstring> // memset
#include <sstream> // ostringstream

#include "hash/hasher.h"
#include "utils/logger.h"

namespace reef
{
    TwotupleKey::TwotupleKey() : BaseKey()
    {
        srcip_ = 0;
        dstip_ = 0;
    }
    
    TwotupleKey::TwotupleKey(const TwotupleKey& other) : BaseKey()
    {
        srcip_ = other.srcip_;
        dstip_ = other.dstip_;
    }

    TwotupleKey::~TwotupleKey() {}

    // For different trace loaders

    TwotupleKey::TwotupleKey(const size_t id)
    {
        Logger::dumpErrorMsg("TwotupleKey constructor for integer keys is not implemented yet");
        exit(1);
    }

    TwotupleKey::TwotupleKey(const uint32_t srcip, const uint32_t dstip, const uint16_t srcport, const uint16_t dstport, const uint8_t protocol) : BaseKey()
    {
        srcip_ = srcip;
        dstip_ = dstip;
    }

    // Virtual functions

    size_t TwotupleKey::getSize() const
    {
        return sizeof(uint32_t) + sizeof(uint32_t);
    }

    std::string TwotupleKey::getKeystr() const
    {
        std::string srcip_str = "";
        std::string dstip_str = "";

        // Convert to big-endian format
        struct in_addr addr;
        addr.s_addr = htonl(srcip_);

        // Get the string representation of the source IP address
        char ip_str[INET_ADDRSTRLEN];
        memset(ip_str, '\0', sizeof(ip_str));
        if (inet_ntop(AF_INET, &addr, ip_str, INET_ADDRSTRLEN) == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to convert source IP address " << srcip_ << " to string";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        else
        {
            srcip_str = std::string(ip_str);
        }

        // Get the string representation of the destination IP address
        addr.s_addr = htonl(dstip_);
        memset(ip_str, '\0', sizeof(ip_str));
        if (inet_ntop(AF_INET, &addr, ip_str, INET_ADDRSTRLEN) == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to convert destination IP address " << dstip_ << " to string";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        else
        {
            dstip_str = std::string(ip_str);
        }

        std::ostringstream oss;
        oss << srcip_str << "(" << srcip_ << ")" << "-" << dstip_str << "(" << dstip_ << ")";
        return oss.str();
    }

    void TwotupleKey::serialize(std::ofstream& ofs_ref) const
    {
        DEBUG_ASSERT(ofs_ref.is_open(), "Output file stream is not open for serialization");

        ofs_ref.write(reinterpret_cast<const char*>(&srcip_), sizeof(uint32_t));
        ofs_ref.write(reinterpret_cast<const char*>(&dstip_), sizeof(uint32_t));

        return;
    }

    void TwotupleKey::deserialize(std::ifstream& ifs_ref)
    {
        DEBUG_ASSERT(ifs_ref.is_open(), "Input file stream is not open for deserialization");

        ifs_ref.read(reinterpret_cast<char*>(&srcip_), sizeof(uint32_t));
        DEBUG_ASSERT(static_cast<size_t>(ifs_ref.gcount()) == sizeof(uint32_t), "Failed to read srcip_ from input file stream");

        ifs_ref.read(reinterpret_cast<char*>(&dstip_), sizeof(uint32_t));
        DEBUG_ASSERT(static_cast<size_t>(ifs_ref.gcount()) == sizeof(uint32_t), "Failed to read dstip_ from input file stream");

        return;
    }

    uint64_t TwotupleKey::hash(const uint32_t hash_seed) const
    {
        const size_t keysize = getSize();
        char bytes[keysize];
        memset(bytes, 0, keysize);
        memcpy(bytes, &srcip_, sizeof(uint32_t));
        memcpy(bytes + sizeof(uint32_t), &dstip_, sizeof(uint32_t));

        const void *bytes_ptr = static_cast<const void *>(bytes);
        uint64_t hash_value = Hasher::hash(bytes_ptr, keysize, hash_seed);
        return hash_value;
    }

    void TwotupleKey::split(const size_t splitcnt, std::vector<std::vector<uint8_t>>& partial_keys_ref) const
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
        const uint8_t *srcip_ptr = reinterpret_cast<const uint8_t*>(&srcip_);
        const uint8_t *dstip_ptr = reinterpret_cast<const uint8_t*>(&dstip_);

        size_t cur_partial_key_idx = 0;
        for (size_t cur_key_byte_idx = 0; cur_key_byte_idx < key_size; ++cur_key_byte_idx)
        {
            // Get current key byte
            uint8_t cur_key_byte = 0;
            if (cur_key_byte_idx < sizeof(uint32_t))
            {
                cur_key_byte = srcip_ptr[cur_key_byte_idx];
            }
            else
            {
                cur_key_byte = dstip_ptr[cur_key_byte_idx - sizeof(uint32_t)];
            }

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

    void TwotupleKey::merge(const std::vector<std::vector<uint8_t>>& partial_keys)
    {
        // Clear current key
        srcip_ = 0;
        dstip_ = 0;

        // Convert key to uint8_t array
        const size_t key_size = getSize();
        uint8_t *srcip_ptr = reinterpret_cast<uint8_t*>(&srcip_);
        uint8_t *dstip_ptr = reinterpret_cast<uint8_t*>(&dstip_);

        size_t cur_key_byte_idx = 0;
        for (size_t i = 0; i < partial_keys.size() && cur_key_byte_idx < key_size; ++i)
        {
            const std::vector<uint8_t>& cur_partial_key = partial_keys[i];

            // Add current partial key to the key
            for (size_t j = 0; j < cur_partial_key.size(); ++j)
            {
                if (cur_key_byte_idx < sizeof(uint32_t))
                {
                    srcip_ptr[cur_key_byte_idx] = cur_partial_key[j];
                }
                else
                {
                    dstip_ptr[cur_key_byte_idx - sizeof(uint32_t)] = cur_partial_key[j];
                }

                cur_key_byte_idx += 1;
            }
        }

        return;
    }

    // Operators

    const TwotupleKey& TwotupleKey::operator=(const TwotupleKey& other)
    {
        assignFrom_(other);
        return *this;
    }

    bool TwotupleKey::operator<(const TwotupleKey& other) const
    {
        return smallerThan_(other);
    }

    bool TwotupleKey::operator==(const TwotupleKey& other) const
    {
        return equalTo_(other);
    }

    // For memory usage estimation in sketch-based methods

    size_t TwotupleKey::getAverageSize()
    {
        return sizeof(uint32_t) + sizeof(uint32_t);
    }

    // Virtual functions
    
    void TwotupleKey::assignFrom_(const BaseKey& other)
    {
        if (this != &other)
        {
            const TwotupleKey* other_ptr = dynamic_cast<const TwotupleKey*>(&other);
            DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to TwotupleKey in assignment operator");
            
            srcip_ = other_ptr->srcip_;
            dstip_ = other_ptr->dstip_;
        }
        return;
    }

    bool TwotupleKey::smallerThan_(const BaseKey& other) const
    {
        const TwotupleKey* other_ptr = dynamic_cast<const TwotupleKey*>(&other);
        DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to TwotupleKey in less than operator");

        return this->srcip_ < other_ptr->srcip_ || (this->srcip_ == other_ptr->srcip_ && this->dstip_ < other_ptr->dstip_);
    }

    bool TwotupleKey::equalTo_(const BaseKey& other) const
    {
        const TwotupleKey* other_ptr = dynamic_cast<const TwotupleKey*>(&other);
        DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to TwotupleKey in equality operator");

        return this->srcip_ == other_ptr->srcip_ && this->dstip_ == other_ptr->dstip_;
    }
}
