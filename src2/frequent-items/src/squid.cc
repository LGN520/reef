/********************************************************************
SQUID Sketches for Heavy Hitters detection

Based on CoNEXT'24 SQUID: "SQUID: Sampling-based Quantile-driven Eviction
for Heavy Hitters Detection"

Implementation follows the reference squid_detector.h design:
- std::unordered_map for O(1) lookup and update (like reference)
- std::vector for continuous storage of all entries (cache friendly for sampling/eviction)
- When space is full: sample from vector (O(1) access), find quantile, evict from both map and vector
- Vector keeps entries contiguous for better cache during eviction and sampling

*********************************************************************/

#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <vector>
#include <unordered_map>
#include "prng.h"
#include "squid.h"

/************************************************************************/
/* Initialization and destruction                                      */
/************************************************************************/

SQ_type * SQ_Init(int capacity_entries, int sample_count, int sample_quantile_idx, int seed)
{
    SQ_type * sq;
    prng_type * prng;

    sq = (SQ_type *)malloc(sizeof(SQ_type));
    prng = prng_Init(-abs(seed), 2);

    if (sq)
    {
        sq->capacity_bytes = capacity_entries * sizeof(SQEntry);
        sq->count_bytes = 0;
        sq->sample_count = sample_count;
        sq->sample_quantile_idx = sample_quantile_idx;

        // Initialize unordered_map for O(1) key lookup -> stores (frequency, vector index)
        sq->map = new std::unordered_map<uint32_t, SQMapEntry>();
        if (sq->map == NULL) {
            free(sq);
            return NULL;
        }

        // Initialize vector for continuous storage of all entries
        sq->entries = new std::vector<SQEntry>();
        if (sq->entries == NULL) {
            delete sq->map;
            free(sq);
            return NULL;
        }

        prng_Destroy(prng);
        return sq;
    }
    if (prng) prng_Destroy(prng);
    if (sq) free(sq);
    return NULL;
}

void SQ_Destroy(SQ_type * sq)
{
    if (!sq) return;
    if (sq->map) delete sq->map;
    if (sq->entries) delete sq->entries;
    free(sq);
}

int SQ_Size(SQ_type * sq)
{
    int admin;
    if (!sq) return 0;
    admin = sizeof(SQ_type);
    if (sq->map) {
        admin += sizeof(std::unordered_map<uint32_t, uint32_t>) +
                 sq->map->size() * (sizeof(uint32_t) + sizeof(uint32_t) + 16);
    }
    if (sq->entries) {
        admin += sizeof(std::vector<SQEntry>) + sq->capacity_bytes;
    }
    return admin + sq->count_bytes;
}

/************************************************************************/
/* Evict victims with frequency <= quantile                            */
/************************************************************************/

static void SQ_Evict(SQ_type * sq, int increased_size)
{
    int sample_count = sq->sample_count;

    while (sq->count_bytes + increased_size > sq->capacity_bytes)
    {
        size_t sampled_freqs[sample_count];
        static int seed = 0;
        prng_type * prng = prng_Init(-abs(++seed), 2);

        // Step 1: Sample random frequencies directly from vector (O(1) access)
        int n = (int)sq->entries->size();
        for (int i = 0; i < sample_count; i++)
        {
            int idx = prng_int(prng) % n;
            sampled_freqs[i] = (*sq->entries)[idx].frequency;
        }
        prng_Destroy(prng);

        // Step 2: Find the quantile frequency from sample using nth_element
        // This matches Squid paper: find approximate quantile via sampling
        size_t quantile_freq;
        if (sq->sample_quantile_idx >= sample_count - 1)
        {
            // Use the minimum frequency in sample
            quantile_freq = sampled_freqs[0];
            for (int i = 1; i < sample_count; i++)
            {
                if (sampled_freqs[i] < quantile_freq)
                    quantile_freq = sampled_freqs[i];
            }
        }
        else
        {
            // Partial sort to get the quantile (larger at left, smaller at right)
            std::nth_element(sampled_freqs, sampled_freqs + sq->sample_quantile_idx,
                             sampled_freqs + sample_count, std::greater<size_t>());
            quantile_freq = sampled_freqs[sq->sample_quantile_idx];
        }

        // Step 3: Rebuild vector and remove entries with frequency <= quantile_freq
        // This keeps vector contiguous and updates the mapping
        std::vector<SQEntry> new_entries;
        new_entries.reserve(sq->entries->capacity());

        sq->count_bytes = 0;
        for (auto& entry : *sq->entries)
        {
            if (entry.frequency <= (uint32_t)quantile_freq)
            {
                // Evict: remove from hash map too
                sq->map->erase(entry.key);
            }
            else
            {
                // Keep: add to new vector
                new_entries.push_back(entry);
                sq->count_bytes += sizeof(SQEntry);
            }
        }

        // Replace old vector with new compacted vector
        *sq->entries = std::move(new_entries);
    }
}

/************************************************************************/
/* Update routine                                                      */
/************************************************************************/

void SQ_Update(SQ_type * sq, unsigned int item, int diff)
{
    if (!sq || !sq->map || !sq->entries) return;

    // Search in hash map - O(1) average
    auto it = sq->map->find((uint32_t)item);
    if (it != sq->map->end())
    {
        // Key exists - update frequency in both map and vector (O(1) using index)
        it->second.frequency += (uint32_t)diff;
        (*sq->entries)[it->second.index].frequency = it->second.frequency;
        return;
    }

    // Key not found - check if we have space
    const size_t entry_size = sizeof(SQEntry);
    if ((size_t)(sq->count_bytes + entry_size) <= (size_t)sq->capacity_bytes)
    {
        // There is space - insert new entry into both map and vector
    int new_index = (int)sq->entries->size();
    SQMapEntry map_entry;
    map_entry.frequency = (uint32_t)diff;
    map_entry.index = (uint32_t)new_index;
    (*sq->map)[(uint32_t)item] = map_entry;
    sq->entries->push_back(SQEntry{(uint32_t)item, (uint32_t)diff});
    sq->count_bytes += (int)entry_size;
    return;
    }

    // No space - need to evict victims to make room
    SQ_Evict(sq, (int)entry_size);

    // Insert new entry into both map and vector
    int new_index = (int)sq->entries->size();
    SQMapEntry map_entry;
    map_entry.frequency = (uint32_t)diff;
    map_entry.index = (uint32_t)new_index;
    (*sq->map)[(uint32_t)item] = map_entry;
    sq->entries->push_back(SQEntry{(uint32_t)item, (uint32_t)diff});
    sq->count_bytes += (int)entry_size;
}

/************************************************************************/
/* Point query: get frequency for an item                               */
/************************************************************************/

int SQ_PointEst(SQ_type * sq, unsigned int query)
{
    if (!sq || !sq->map) return 0;

    auto it = sq->map->find((uint32_t)query);
    if (it != sq->map->end())
        return (int)it->second.frequency;
    else
        return 0;
}

/************************************************************************/
/* Get top-k heavy hitters with frequency > threshold                     */
/************************************************************************/

void SQ_GetTopK(SQ_type * sq, int k, int threshold, std::map<uint32_t, uint32_t>& result)
{
    result.clear();
    if (!sq || !sq->entries) return;

    std::vector<SQEntry>& entries = *sq->entries;

    // Partial sort to get top k frequencies descending (uses contiguous memory)
    int n = (int)entries.size();
    if (n > k && k > 0)
    {
        std::nth_element(entries.begin(), entries.begin() + k, entries.end(),
            [](const SQEntry& a, const SQEntry& b) {
                return a.frequency > b.frequency;
            });
    }

    // Add entries with frequency > threshold (up to k entries)
    int count = 0;
    for (int i = 0; i < n && count < k; i++)
    {
        if ((int)entries[i].frequency > threshold)
        {
            result[entries[i].key] = entries[i].frequency;
            count++;
        }
    }
}
