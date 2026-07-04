/********************************************************************
ReefSquid Version 4 Sketches for Heavy Hitters detection

Based on SQUID with Reef optimizations:
- Lightweight recent frequency (rfreq) tracking with exponential moving average
- Delayed admission via admit buffer
- Fast eviction of outdated heavy hitters based on rfreq
- Sampling-based quantile-driven eviction for low frequency items

Implementation follows reference reefsquidv4_detector.h design:
- std::unordered_map for O(1) lookup and update (main tracking)
- std::vector for continuous storage of all entries (cache friendly for sampling/eviction)
- Separate admit buffer for delayed admission (only admit when rfreq > last eviction max)

*********************************************************************/

#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <unordered_map>
#include "prng.h"
#include "reefsquidv4.h"

/************************************************************************/
/* Recent frequency calculation using fixed point                       */
/************************************************************************/

extern size_t RSQ4_getRecentFrequency(RSQ4PerkeyMetadata* meta, uint32_t current_time)
{
    uint32_t delta = current_time - meta->last_time;
    uint32_t avg_inter = meta->avg_interarrival >> REEF_FIXED_SHIFT;
    double lambda = 1.0 - exp(-(double)delta / avg_inter);
    size_t rfreq = (size_t)(lambda * (double)meta->weight_sum);
    return rfreq;
}

/************************************************************************/
/* Initialization and destruction                                      */
/************************************************************************/

RSQ4_type * RSQ4_Init(int capacity_entries, int sample_count, int sample_quantile_idx,
                     int removal_threshold, double recent_interval, int seed)
{
    RSQ4_type * rsq;
    prng_type * prng;

    rsq = (RSQ4_type *)malloc(sizeof(RSQ4_type));
    prng = prng_Init(-abs(seed), 2);

    if (rsq)
    {
        rsq->capacity_bytes = capacity_entries * (sizeof(uint32_t) + sizeof(RSQ4MapEntry));
        rsq->count_bytes = 0;
        rsq->sample_count = sample_count;
        rsq->sample_quantile_idx = sample_quantile_idx;
        rsq->removal_threshold = removal_threshold;
        rsq->recent_interval = recent_interval;
        rsq->prev_max_victim_rfreq = 0;
        rsq->untracked_itemcnt = 0;
        rsq->global_start_time = 0;
        rsq->start_removal = false;

        // Main hash map for O(1) lookup: key -> (metadata, rfreq)
        rsq->map = new std::unordered_map<uint32_t, RSQ4MapEntry>();
        if (rsq->map == NULL) {
            free(rsq);
            return NULL;
        }

        // Continuous vector for sampling and eviction
        rsq->entries = new std::vector<std::pair<uint32_t, RSQ4MapEntry>>();
        if (rsq->entries == NULL) {
            delete rsq->map;
            free(rsq);
            return NULL;
        }

        // Admit buffer for delayed admission
        rsq->admit_buffer = new std::unordered_map<uint32_t, RSQ4AdmitEntry>();
        if (rsq->admit_buffer == NULL) {
            delete rsq->entries;
            delete rsq->map;
            free(rsq);
            return NULL;
        }

        prng_Destroy(prng);
        return rsq;
    }
    if (prng) prng_Destroy(prng);
    if (rsq) free(rsq);
    return NULL;
}

void RSQ4_Destroy(RSQ4_type * rsq)
{
    if (!rsq) return;
    if (rsq->map) delete rsq->map;
    if (rsq->entries) delete rsq->entries;
    if (rsq->admit_buffer) delete rsq->admit_buffer;
    free(rsq);
}

int RSQ4_Size(RSQ4_type * rsq)
{
    int admin;
    if (!rsq) return 0;
    admin = sizeof(RSQ4_type);
    if (rsq->map) {
        admin += sizeof(std::unordered_map<uint32_t, RSQ4MapEntry>) +
                 rsq->map->size() * (sizeof(uint32_t) + sizeof(RSQ4MapEntry) + 16);
    }
    if (rsq->entries) {
        admin += sizeof(std::vector<std::pair<uint32_t, RSQ4MapEntry>>) +
                 rsq->entries->capacity() * sizeof(std::pair<uint32_t, RSQ4MapEntry>);
    }
    if (rsq->admit_buffer) {
        admin += sizeof(std::unordered_map<uint32_t, RSQ4AdmitEntry>) +
                 rsq->admit_buffer->size() * (sizeof(uint32_t) + sizeof(RSQ4AdmitEntry) + 16);
    }
    return admin + rsq->count_bytes;
}

/************************************************************************/
/* Update metadata when a new arrival occurs                           */
/************************************************************************/

static void RSQ4_UpdateMetadata(RSQ4PerkeyMetadata* meta, int diff, uint32_t current_time)
{
    if (meta->weight_sum == 0)
    {
        // First arrival
        meta->weight_sum = (uint32_t)diff;
        meta->last_time = current_time;
        meta->avg_interarrival = 0;
    }
    else
    {
        uint32_t delta = current_time - meta->last_time;
        // Fixed point average: avg = (avg * n + delta) / (n + 1)
        // All operations are integer arithmetic - no floating point on hot path
        uint32_t n = meta->weight_sum;
        uint32_t delta_fixed = delta << REEF_FIXED_SHIFT;
        meta->avg_interarrival = (meta->avg_interarrival * n + delta_fixed) / (n + 1);
        meta->weight_sum += (uint32_t)diff;
        meta->last_time = current_time;
    }
}

/************************************************************************/
/* Evict victims with rfreq <= quantile                                  */
/************************************************************************/

static void RSQ4_FindAndEvictVictims(RSQ4_type * rsq, int increased_size, uint32_t current_time)
{
    int sample_count = rsq->sample_count;

    // First: do outdated removal if we have enough untracked items
    if (rsq->start_removal && rsq->untracked_itemcnt >= (size_t)rsq->removal_threshold)
    {
        // Rebuild entries with only non-outdated items
        std::vector<std::pair<uint32_t, RSQ4MapEntry>> new_entries;
        new_entries.reserve(rsq->entries->capacity());

        int new_count_bytes = 0;
        uint32_t max_victim_rfreq = 0;

        auto it = rsq->map->begin();
        while (it != rsq->map->end())
        {
            size_t rfreq = RSQ4_getRecentFrequency(&it->second.meta, current_time);
            if (rfreq == 0)
            {
                // Outdated - evict it
                size_t entry_size = sizeof(uint32_t) + sizeof(RSQ4MapEntry);
                if (rsq->count_bytes >= (int)entry_size)
                    rsq->count_bytes -= (int)entry_size;
                if (rfreq > max_victim_rfreq)
                    max_victim_rfreq = (uint32_t)rfreq;
                it = rsq->map->erase(it);
            }
            else
            {
                // Keep - copy to new entries
                new_entries.push_back(*it);
                new_count_bytes += sizeof(uint32_t) + sizeof(RSQ4MapEntry);
                ++it;
            }
        }

        // Replace old entries with new compacted list
        *rsq->entries = std::move(new_entries);
        rsq->count_bytes = new_count_bytes;
        rsq->prev_max_victim_rfreq = std::max(rsq->prev_max_victim_rfreq, max_victim_rfreq);
        rsq->untracked_itemcnt = 0;
    }

    // Now do frequency-based eviction (Squid algorithm) if still need space
    while (rsq->count_bytes + increased_size > rsq->capacity_bytes)
    {
        size_t sampled_rfreqs[sample_count];
        static int seed = 0;
        prng_type * prng = prng_Init(-abs(++seed), 2);

        // Step 1: Sample random entries from vector (O(1) access)
        int n = (int)rsq->entries->size();
        for (int i = 0; i < sample_count; i++)
        {
            int idx = prng_int(prng) % n;
            sampled_rfreqs[i] = (*rsq->entries)[idx].second.rfreq;
        }
        prng_Destroy(prng);

        // Step 2: Find the quantile rfreq from sample using nth_element
        size_t quantile_rfreq;
        if (rsq->sample_quantile_idx >= sample_count - 1)
        {
            // Use the minimum rfreq in sample
            quantile_rfreq = sampled_rfreqs[0];
            for (int i = 1; i < sample_count; i++)
            {
                if (sampled_rfreqs[i] < quantile_rfreq)
                    quantile_rfreq = sampled_rfreqs[i];
            }
        }
        else
        {
            // Partial sort to get the quantile (larger at left, smaller at right)
            std::nth_element(sampled_rfreqs, sampled_rfreqs + rsq->sample_quantile_idx,
                             sampled_rfreqs + sample_count, std::greater<size_t>());
            quantile_rfreq = sampled_rfreqs[rsq->sample_quantile_idx];
        }

        uint32_t max_victim_rfreq = 0;

        // Step 3: Enumerate all entries and evict those with rfreq <= quantile_rfreq
        std::vector<std::pair<uint32_t, RSQ4MapEntry>> new_entries;
        new_entries.reserve(rsq->entries->capacity());

        int new_count_bytes = 0;
        auto it = rsq->map->begin();
        while (it != rsq->map->end())
        {
            if (it->second.rfreq <= (uint32_t)quantile_rfreq)
            {
                // Evict this victim
                size_t entry_size = sizeof(uint32_t) + sizeof(RSQ4MapEntry);
                if (rsq->count_bytes >= (int)entry_size)
                    rsq->count_bytes -= (int)entry_size;
                if (it->second.rfreq > max_victim_rfreq)
                    max_victim_rfreq = it->second.rfreq;
                it = rsq->map->erase(it);
            }
            else
            {
                // Keep this entry - add to new vector
                new_entries.push_back(*it);
                new_count_bytes += sizeof(uint32_t) + sizeof(RSQ4MapEntry);
                ++it;
            }
        }

        // Replace old entries with new compacted vector
        *rsq->entries = std::move(new_entries);
        rsq->count_bytes = new_count_bytes;
        rsq->prev_max_victim_rfreq = std::max(rsq->prev_max_victim_rfreq, max_victim_rfreq);
    }
}

/************************************************************************/
/* Insert new object into main storage                                  */
/************************************************************************/

static void RSQ4_InsertNew(RSQ4_type * rsq, uint32_t key, RSQ4PerkeyMetadata meta, uint32_t rfreq)
{
    RSQ4MapEntry entry;
    entry.meta = meta;
    entry.rfreq = rfreq;

    (*rsq->map)[key] = entry;
    rsq->entries->push_back(std::make_pair(key, entry));
    rsq->count_bytes += sizeof(uint32_t) + sizeof(RSQ4MapEntry);
}

/************************************************************************/
/* Main update routine                                                 */
/************************************************************************/

void RSQ4_Update(RSQ4_type * rsq, unsigned int item, int diff, uint32_t current_time)
{
    if (!rsq || !rsq->map || !rsq->entries || !rsq->admit_buffer) return;

    uint32_t key = (uint32_t)item;

    // Initialize global start time
    if (rsq->global_start_time == 0)
    {
        rsq->global_start_time = (int)current_time;
    }
    else if (!rsq->start_removal)
    {
        // Start outdated removal after recent_interval has passed
        if ((double)(current_time - rsq->global_start_time) > rsq->recent_interval)
        {
            rsq->start_removal = true;
        }
    }

    // Count untracked items for outdated removal triggering
    if (rsq->start_removal)
    {
        rsq->untracked_itemcnt += 1;
    }

    // Check if already tracked
    auto it = rsq->map->find(key);
    if (it != rsq->map->end())
    {
        // Already tracked - update metadata and rfreq
        RSQ4_UpdateMetadata(&it->second.meta, diff, current_time);
        it->second.rfreq = (uint32_t)RSQ4_getRecentFrequency(&it->second.meta, current_time);

        // Update entry in vector (find by index is not needed since vector is only for sampling)
        // Vector order doesn't affect sampling - so no need to update
        return;
    }

    // Not tracked - check space
    const size_t entry_size = sizeof(uint32_t) + sizeof(RSQ4MapEntry);

    // Check admit buffer
    auto admit_it = rsq->admit_buffer->find(key);
    if ((size_t)(rsq->count_bytes + entry_size) <= (size_t)rsq->capacity_bytes)
    {
        // Have space - admit immediately
        if (admit_it == rsq->admit_buffer->end())
        {
            // Not in admit buffer - create new metadata
            RSQ4PerkeyMetadata meta;
            meta.weight_sum = 0;
            meta.last_time = 0;
            meta.avg_interarrival = 0;
            RSQ4_UpdateMetadata(&meta, diff, current_time);
            uint32_t rfreq = (uint32_t)RSQ4_getRecentFrequency(&meta, current_time);
            RSQ4_InsertNew(rsq, key, meta, rfreq);
        }
        else
        {
            // Already in admit buffer - update with new weight
            RSQ4AdmitEntry* admit_entry = &admit_it->second;
            RSQ4_UpdateMetadata(&admit_entry->meta, diff, current_time);
            admit_entry->rfreq = (uint32_t)RSQ4_getRecentFrequency(&admit_entry->meta, current_time);

            // Remove from admit buffer and admit to main
            RSQ4PerkeyMetadata meta = admit_entry->meta;
            uint32_t rfreq = admit_entry->rfreq;
            rsq->admit_buffer->erase(admit_it);
            RSQ4_InsertNew(rsq, key, meta, rfreq);
        }
    }
    else
    {
        // No space - delayed admission
        uint32_t new_rfreq = 0;
        if (admit_it == rsq->admit_buffer->end())
        {
            // Not in admit buffer - insert
            RSQ4AdmitEntry admit_entry;
            admit_entry.meta.weight_sum = 0;
            admit_entry.meta.last_time = 0;
            admit_entry.meta.avg_interarrival = 0;
            RSQ4_UpdateMetadata(&admit_entry.meta, diff, current_time);
            new_rfreq = (uint32_t)RSQ4_getRecentFrequency(&admit_entry.meta, current_time);
            (*rsq->admit_buffer)[key] = admit_entry;
        }
        else
        {
            // Already in admit buffer - update
            RSQ4AdmitEntry* admit_entry = &admit_it->second;
            RSQ4_UpdateMetadata(&admit_entry->meta, diff, current_time);
            new_rfreq = (uint32_t)RSQ4_getRecentFrequency(&admit_entry->meta, current_time);
            admit_entry->rfreq = new_rfreq;
        }

        // Check if we should admit now (new_rfreq > prev_max_victim_rfreq)
        if (new_rfreq > rsq->prev_max_victim_rfreq)
        {
            // Need to evict to make space
            RSQ4_FindAndEvictVictims(rsq, (int)entry_size, current_time);

            // Admit the new key from admit buffer
            RSQ4AdmitEntry* admit_entry = &admit_it->second;
            RSQ4_InsertNew(rsq, key, admit_entry->meta, admit_entry->rfreq);
            rsq->admit_buffer->erase(admit_it);
        }
    }
}

/************************************************************************/
/* Point query: get recent frequency                                    */
/************************************************************************/

int RSQ4_PointEst(RSQ4_type * rsq, unsigned int query, uint32_t lookup_time)
{
    if (!rsq || !rsq->map) return 0;

    auto it = rsq->map->find((uint32_t)query);
    if (it != rsq->map->end())
        return (int)RSQ4_getRecentFrequency(&it->second.meta, lookup_time);
    else
        return 0;
}

/************************************************************************/
/* Get top-k heavy hitters with rfreq > threshold                        */
/************************************************************************/

void RSQ4_GetTopK(RSQ4_type * rsq, int k, int threshold, uint32_t lookup_time,
                 std::map<uint32_t, uint32_t>& result)
{
    result.clear();
    if (!rsq || !rsq->entries) return;

    std::vector<std::pair<uint32_t, size_t>> rfreqs;
    rfreqs.reserve(rsq->entries->size());

    // Collect all current rfreqs
    for (auto& pair : *rsq->entries)
    {
        size_t rfreq = RSQ4_getRecentFrequency(&pair.second.meta, lookup_time);
        rfreqs.emplace_back(pair.first, rfreq);
    }

    // Partial sort to get top k rfreqs descending
    int n = (int)rfreqs.size();
    if (n > k && k > 0)
    {
        std::nth_element(rfreqs.begin(), rfreqs.begin() + k, rfreqs.end(),
            [](const std::pair<uint32_t, size_t>& a, const std::pair<uint32_t, size_t>& b) {
                return a.second > b.second;
            });
    }

    // Add entries with rfreq > threshold (up to k entries)
    int count = 0;
    for (int i = 0; i < n && count < k; i++)
    {
        if ((int)rfreqs[i].second > threshold)
        {
            result[rfreqs[i].first] = (uint32_t)rfreqs[i].second;
            count++;
        }
    }
}
