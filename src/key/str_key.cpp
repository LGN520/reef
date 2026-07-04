#include "key/str_key.h"

#include "global/defines.h"
#include "hash/hasher.h"
#include "utils/logger.h"

namespace reef
{
    StrKey::StrKey() : BaseKey()
    {
        skey_ = "";
    }

    StrKey::StrKey(const StrKey& other) : BaseKey(other)
    {
        skey_ = other.skey_;
    }

    StrKey::~StrKey() {}

    // For different trace loaders

    StrKey::StrKey(const size_t id)
    {
        Logger::dumpErrorMsg("StrKey constructor for integer keys is not implemented yet");
        exit(1);
    }

    StrKey::StrKey(const uint32_t srcip, const uint32_t dstip, const uint16_t srcport, const uint16_t dstport, const uint8_t protocol) : BaseKey()
    {
        Logger::dumpErrorMsg("StrKey constructor for networking keys is not implemented yet");
        exit(1);
    }

    // Virtual functions

    size_t StrKey::getSize() const
    {
        return skey_.length();
    }

    std::string StrKey::getKeystr() const
    {
        return skey_;
    }

    void StrKey::serialize(std::ofstream& ofs_ref) const
    {
        DEBUG_ASSERT(ofs_ref.is_open(), "Output file stream is not open for serialization");

        size_t skey_size = skey_.length();
        ofs_ref.write(reinterpret_cast<const char*>(&skey_size), sizeof(size_t));
        ofs_ref.write(skey_.data(), skey_size);
        return;
    }

    void StrKey::deserialize(std::ifstream& ifs_ref)
    {
        DEBUG_ASSERT(ifs_ref.is_open(), "Input file stream is not open for deserialization");

        size_t skey_size = 0;
        ifs_ref.read(reinterpret_cast<char*>(&skey_size), sizeof(size_t));
        DEBUG_ASSERT(static_cast<size_t>(ifs_ref.gcount()) == sizeof(size_t), "Failed to read skey_size from input file stream");

        skey_.resize(skey_size);
        ifs_ref.read(&skey_[0], skey_size);
        DEBUG_ASSERT(static_cast<size_t>(ifs_ref.gcount()) == skey_size, "Failed to read skey_ from input file stream");
        return;
    }

    uint64_t StrKey::hash(const uint32_t hash_seed) const
    {
        const void *key_ptr = static_cast<const void *>(skey_.data());
        uint64_t hash_value = Hasher::hash(key_ptr, skey_.length(), hash_seed);
        return hash_value;
    }

    void StrKey::split(const size_t splitcnt, std::vector<std::vector<uint8_t>>& partial_keys_ref) const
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

        size_t cur_partial_key_idx = 0;
        for (size_t cur_key_byte_idx = 0; cur_key_byte_idx < key_size; ++cur_key_byte_idx)
        {
            const uint8_t cur_key_byte = static_cast<uint8_t>(skey_[cur_key_byte_idx]);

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

    void StrKey::merge(const std::vector<std::vector<uint8_t>>& partial_keys)
    {
        // Clear current key
        skey_.clear();

        for (size_t i = 0; i < partial_keys.size(); ++i)
        {
            const std::vector<uint8_t>& cur_partial_key = partial_keys[i];

            // Add current partial key to the key
            for (size_t j = 0; j < cur_partial_key.size(); ++j)
            {
                skey_.push_back(static_cast<char>(cur_partial_key[j]));
            }
        }

        return;
    }

    // Operators

    const StrKey& StrKey::operator=(const StrKey& other)
    {
        assignFrom_(other);
        return *this;
    }

    bool StrKey::operator<(const StrKey& other) const
    {
        return smallerThan_(other);
    }

    bool StrKey::operator==(const StrKey& other) const
    {
        return equalTo_(other);
    }

    // For memory usage estimation in sketch-based methods
    
    size_t StrKey::getAverageSize()
    {
        return AVERAGE_STRKEY_SIZE;
    }

    // Virtual functions
    
    void StrKey::assignFrom_(const BaseKey& other)
    {
        if (this != &other)
        {
            const StrKey *other_strkey = dynamic_cast<const StrKey *>(&other);
            DEBUG_ASSERT(other_strkey != nullptr, "Failed to cast BaseKey to StrKey in assignment operator");

            skey_ = other_strkey->skey_;
        }
        return;
    }

    bool StrKey::smallerThan_(const BaseKey& other) const
    {
        const StrKey *other_strkey = dynamic_cast<const StrKey *>(&other);
        DEBUG_ASSERT(other_strkey != nullptr, "Failed to cast BaseKey to StrKey in less than operator");

        return this->skey_ < other_strkey->skey_;
    }

    bool StrKey::equalTo_(const BaseKey& other) const
    {
        const StrKey *other_strkey = dynamic_cast<const StrKey *>(&other);
        DEBUG_ASSERT(other_strkey != nullptr, "Failed to cast BaseKey to StrKey in equality operator");

        return this->skey_ == other_strkey->skey_;
    }
} // namespace reef
