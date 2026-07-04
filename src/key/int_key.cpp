#include "key/int_key.h"

#include "hash/hasher.h"
#include "utils/logger.h"

namespace reef
{
    IntKey::IntKey() : BaseKey()
    {
        ikey_ = 0;
    }
    
    IntKey::IntKey(const IntKey& other) : BaseKey()
    {
        ikey_ = other.ikey_;
    }

    IntKey::~IntKey() {}

    // For different trace loaders

    IntKey::IntKey(const size_t id) : BaseKey()
    {
        ikey_ = id;
    }

    IntKey::IntKey(const uint32_t srcip, const uint32_t dstip, const uint16_t srcport, const uint16_t dstport, const uint8_t protocol) : BaseKey()
    {
        Logger::dumpErrorMsg("IntKey constructor for networking keys is not implemented yet");
        exit(1);
    }

    // Virtual functions

    size_t IntKey::getSize() const
    {
        return sizeof(size_t);
    }

    std::string IntKey::getKeystr() const
    {
        return std::to_string(ikey_);
    }

    void IntKey::serialize(std::ofstream& ofs_ref) const
    {
        DEBUG_ASSERT(ofs_ref.is_open(), "Output file stream is not open for serialization");

        ofs_ref.write(reinterpret_cast<const char*>(&ikey_), sizeof(size_t));
        return;
    }

    void IntKey::deserialize(std::ifstream& ifs_ref)
    {
        DEBUG_ASSERT(ifs_ref.is_open(), "Input file stream is not open for deserialization");
        
        ifs_ref.read(reinterpret_cast<char*>(&ikey_), sizeof(size_t));
        DEBUG_ASSERT(static_cast<size_t>(ifs_ref.gcount()) == sizeof(size_t), "Failed to read ikey_ from input file stream");
        return;
    }

    uint64_t IntKey::hash(const uint32_t hash_seed) const
    {
        const void *key_ptr = static_cast<const void *>(&ikey_);
        uint64_t hash_value = Hasher::hash(key_ptr, sizeof(size_t), hash_seed);
        return hash_value;
    }

    void IntKey::split(const size_t splitcnt, std::vector<std::vector<uint8_t>>& partial_keys_ref) const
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
        const uint8_t *key_ptr = reinterpret_cast<const uint8_t*>(&ikey_);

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

    void IntKey::merge(const std::vector<std::vector<uint8_t>>& partial_keys)
    {
        // Clear current key
        ikey_ = 0;

        // Convert key to uint8_t array
        const size_t key_size = getSize();
        uint8_t *key_ptr = reinterpret_cast<uint8_t*>(&ikey_);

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

    const IntKey& IntKey::operator=(const IntKey& other)
    {
        assignFrom_(other);
        return *this;
    }

    bool IntKey::operator<(const IntKey& other) const
    {
        return smallerThan_(other);
    }

    bool IntKey::operator==(const IntKey& other) const
    {
        return equalTo_(other);
    }

    // For memory usage estimation in sketch-based methods

    size_t IntKey::getAverageSize()
    {
        return sizeof(size_t);
    }

    // Virtual functions
    
    void IntKey::assignFrom_(const BaseKey& other)
    {
        if (this != &other)
        {
            const IntKey* other_ptr = dynamic_cast<const IntKey*>(&other);
            DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to IntKey in assignment operator");

            this->ikey_ = other_ptr->ikey_;
        }
        return;
    }

    bool IntKey::smallerThan_(const BaseKey& other) const
    {
        const IntKey* other_ptr = dynamic_cast<const IntKey*>(&other);
        DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to IntKey in less than operator");

        return this->ikey_ < other_ptr->ikey_;
    }

    bool IntKey::equalTo_(const BaseKey& other) const
    {
        const IntKey* other_ptr = dynamic_cast<const IntKey*>(&other);
        DEBUG_ASSERT(other_ptr != nullptr, "Failed to cast BaseKey to IntKey in equality operator");
        
        return this->ikey_ == other_ptr->ikey_;
    }
}
