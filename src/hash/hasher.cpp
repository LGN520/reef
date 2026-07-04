#include "hash/hasher.h"

#include <cstring> // memset and memcpy
#include <limits> // numeric_limits
#include <sstream> // ostringstream
#include <stdint.h> // uint32_t
#include <string> // string

#include "global/cli.h"
#include "global/constant.h"
#include "hash/mmh3/MurmurHash3.h"
#include "utils/logger.h"

namespace reef
{
    size_t Hasher::hash(const void *data_ptr, const size_t data_size, const uint32_t hash_seed)
    {
        // Determine hash function based on dynamic settings from CLI parameters
        const std::string hash_name = CLI::getHashName();

        size_t hash_value = 0;
        if (hash_name == MMH3_HASH_NAME) // MurmurHash3
        {
            hash_value = mmh3_(data_ptr, data_size, hash_seed);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unsupported hash function: " << hash_name;
            DEBUG_ASSERT(false, oss.str());
        }

        return hash_value;
    }

    size_t Hasher::mmh3_(const void *data_ptr, const size_t data_size, const uint32_t hash_seed)
    {
        const size_t max_size = std::numeric_limits<size_t>::max();
        bool valid_size = (data_size > 0 && data_size <= max_size);
        std::ostringstream oss;
        oss << "Invalid data size for hashing: " << data_size << " (must be in range (0, " << max_size << "])";
        DEBUG_ASSERT(valid_size, oss.str());

        size_t hash_value = 0;

        #if defined(__x86_64__) || defined(__ppc64__)
            // 64-bit architecture
            char value_buffer[16];
            memset(value_buffer, 0, sizeof(value_buffer));
            MurmurHash3_x64_128(data_ptr, static_cast<int>(data_size), hash_seed, static_cast<void *>(value_buffer));

            // Use the first 8 bytes of the 128-bit hash value
            memcpy(&hash_value, value_buffer, sizeof(size_t));
        #elif defined(__i386__) || defined(__ppc__)
            // 32-bit architecture
            MurmurHash3_x86_32(data_ptr, static_cast<int>(data_size), hash_seed, &hash_value);
        #else
            DEBUG_ASSERT(false, "Unsupported architecture for MurmurHash3");
        #endif

        return hash_value;
    }
}
