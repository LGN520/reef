/********************************************************************
ReefRecenTo V4 Sketches for Heavy Hitters detection

Based on CoNEXT'24 RecenTo with Reef optimizations:
- Delayed admission for better memory utilization
- Fast eviction of outdated heavy hitters
- Recent frequency (rfreq) based tracking for recency-aware detection

Implementation:
- Continuous memory allocation for better cache locality
- Fixed-size structures for predictable memory access
- Minimal abstraction overhead

*********************************************************************/

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "prng.h"
#include "reefrecentov4.h"

/************************************************************************/
/* Utility: Calculate recent frequency                                 */
/************************************************************************/

size_t RTV4_getRecentFrequency(RTV4PerkeyMetadata* meta, uint32_t current_time)
{
    if (meta->weight_sum == 0)
        return 0;

    uint32_t delta = current_time - meta->last_time;
    if (meta->avg_interarrival == 0)
        return (size_t)meta->weight_sum;

    // avg_interarrival is stored in fixed point: avg_interarrival = actual_avg << 8
    double lambda = 256.0 / (double)meta->avg_interarrival;
    double decay = exp(-lambda * (double)delta);
    return (size_t)(meta->weight_sum * decay);
}

/************************************************************************/
/* Initialization and destruction                                      */
/************************************************************************/

RTV4_type * RTV4_Init(int width, int depth, int partial_key_len, 
                      int removal_threshold, double recent_interval, int seed)
{
    RTV4_type * rt;
    int i, j, p;
    prng_type * prng;
    size_t total_slots = depth * width;
    size_t total_partial_keys = total_slots * RECENTO_PERSLOT_P_REGCNT * partial_key_len;

    rt = (RTV4_type *)malloc(sizeof(RTV4_type));
    prng = prng_Init(-abs(seed), 2);

    if (rt && prng)
    {
        rt->depth = depth;
        rt->width = width;
        rt->partial_key_len = partial_key_len;
        rt->removal_threshold = removal_threshold;
        rt->recent_interval = recent_interval;

        // Allocate all slots in one contiguous block for better cache locality
        rt->slots = (RTV4Slot **)malloc(sizeof(RTV4Slot*) * depth);
        if (rt->slots == NULL) {
            free(rt);
            return NULL;
        }

        // Allocate all slots contiguously
        RTV4Slot* all_slots = (RTV4Slot *)calloc(total_slots, sizeof(RTV4Slot));
        if (all_slots == NULL) {
            free(rt->slots);
            free(rt);
            return NULL;
        }

        // Allocate all partial keys in one contiguous block
        uint8_t* all_partial_keys = (uint8_t *)calloc(total_partial_keys, sizeof(uint8_t));
        if (all_partial_keys == NULL) {
            free(all_slots);
            free(rt->slots);
            free(rt);
            return NULL;
        }

        // Set up pointers into the contiguous block
        for (i = 0; i < depth; i++)
        {
            rt->slots[i] = all_slots + (i * width);
        }

        // Point each partial key into the contiguous partial key buffer
        uint8_t* pk_ptr = all_partial_keys;
        for (i = 0; i < depth; i++)
        {
            for (j = 0; j < width; j++)
            {
                RTV4Slot* slot = &rt->slots[i][j];
                for (p = 0; p < RECENTO_PERSLOT_P_REGCNT; p++)
                {
                    slot->p_registers[p].partial_key = pk_ptr;
                    slot->p_registers[p].place_counter = 0;
                    pk_ptr += partial_key_len;
                }
                // Initialize per-key metadata to empty
                slot->f_register.weight_sum = 0;
                slot->f_register.last_time = 0;
                slot->f_register.avg_interarrival = 0;
            }
        }

        // Allocate hash parameters
        rt->hasha = (unsigned int *)malloc(sizeof(unsigned int) * depth);
        rt->hashb = (unsigned int *)malloc(sizeof(unsigned int) * depth);
        if (rt->hasha == NULL || rt->hashb == NULL) {
            free(all_partial_keys);
            free(all_slots);
            free(rt->slots);
            free(rt);
            return NULL;
        }

        for (i = 0; i < depth; i++)
        {
            rt->hasha[i] = prng_int(prng) & MOD;
            rt->hashb[i] = prng_int(prng) & MOD;
        }

        prng_Destroy(prng);
        return rt;
    }
    if (prng) prng_Destroy(prng);
    if (rt) free(rt);
    return NULL;
}

void RTV4_Destroy(RTV4_type * rt)
{
    if (!rt) return;
    uint8_t* pk_start = NULL;

    if (rt->slots && rt->depth > 0 && rt->width > 0)
    {
        // Save the pointer to the beginning of partial keys block
        pk_start = rt->slots[0][0].p_registers[0].partial_key;

        // Free the contiguous slots block
        if (rt->slots[0] != NULL)
        {
            free(rt->slots[0]);
        }
        free(rt->slots);
    }

    // Free the contiguous partial keys block
    if (pk_start != NULL)
    {
        free(pk_start);
    }

    if (rt->hasha) free(rt->hasha);
    if (rt->hashb) free(rt->hashb);
    free(rt);
}

int RTV4_Size(RTV4_type * rt)
{
    int admin, slots, partial_keys, hashes;
    if (!rt) return 0;
    admin = sizeof(RTV4_type);
    slots = rt->depth * rt->width * sizeof(RTV4Slot);
    partial_keys = rt->depth * rt->width * RECENTO_PERSLOT_P_REGCNT * rt->partial_key_len * sizeof(uint8_t);
    hashes = rt->depth * 2 * sizeof(unsigned int);
    return admin + slots + partial_keys + hashes;
}

/************************************************************************/
/* Helper: Compare partial keys                                        */
/************************************************************************/

static int partial_key_equal(uint8_t* a, uint8_t* b, int len)
{
    for (int i = 0; i < len; i++)
    {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

/************************************************************************/
/* Update metadata with new observation                                */
/************************************************************************/

static void RTV4_updateMetadata(RTV4PerkeyMetadata* meta, int weight, uint32_t current_time)
{
    if (meta->weight_sum == 0)
    {
        // First observation
        meta->weight_sum = weight;
        meta->last_time = current_time;
        meta->avg_interarrival = 0;
    }
    else
    {
        // Update running average of inter-arrival time
        uint32_t delta = current_time - meta->last_time;
        if (meta->avg_interarrival == 0)
        {
            meta->avg_interarrival = delta << 8;  // Fixed point: 8 bits fraction
        }
        else
        {
            // Exponential moving average in fixed point arithmetic
            // alpha = 1/(n+1), stored as fixed point: alpha = 256/(n+1)
            // new_avg = ((n * old_avg) + delta) / (n+1)
            // In fixed point: new_avg << 8 = ((n * (old_avg << 8)) + delta << 8) / (n+1)
            // Simplifies to: new_avg = (n * old_avg + delta) / (n+1)
            uint32_t n = meta->weight_sum;
            meta->avg_interarrival = (meta->avg_interarrival * n + delta) / (n + 1);
        }
        meta->weight_sum += weight;
        meta->last_time = current_time;
    }
}

/************************************************************************/
/* Clear a slot (remove outdated entry)                                */
/************************************************************************/

static void RTV4_clearSlot(RTV4Slot* slot, int partial_key_len)
{
    for (int p = 0; p < RECENTO_PERSLOT_P_REGCNT; p++)
    {
        slot->p_registers[p].place_counter = 0;
        memset(slot->p_registers[p].partial_key, 0, partial_key_len);
    }
    slot->f_register.weight_sum = 0;
    slot->f_register.last_time = 0;
    slot->f_register.avg_interarrival = 0;
}

/************************************************************************/
/* Update routine                                                      */
/************************************************************************/

void RTV4_Update(RTV4_type * rt, unsigned int item, int diff, uint32_t current_time)
{
    int i, j, k;
    int pklen;

    if (!rt) return;
    pklen = rt->partial_key_len;

    // Generate partial keys from the item
    unsigned int partial_keys[RECENTO_PERSLOT_P_REGCNT];
    for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
    {
        partial_keys[j] = hash31(rt->hasha[0] + j, rt->hashb[0] + j, item);
    }

    bool is_tracked = false;
    int first_tracked_depth = 0;
    int hash_values[RECENTO_ARRAYCNT];
    struct MismatchPos { int d; int b; int p; };
    struct MismatchPos mismatch_buf[RECENTO_ARRAYCNT * RECENTO_PERSLOT_P_REGCNT];
    int mismatch_count = 0;
    RTV4PerkeyMetadata duplicate_metas[RECENTO_ARRAYCNT];
    int duplicate_count = 0;

    for (i = 0; i < rt->depth; i++)
    {
        // Get bucket index via hashing
        int bucket_idx = hash31(rt->hasha[i], rt->hashb[i], item) % rt->width;
        hash_values[i] = bucket_idx;
        RTV4Slot* slot = &rt->slots[i][bucket_idx];

        bool is_replace = false;
        bool is_mismatch = false;

        // Update all p-registers in the slot
        for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
        {
            RTV4PRegister* preg = &slot->p_registers[j];
            unsigned int pk = partial_keys[j];

            // Compare partial key
            int match = 1;
            for (k = 0; k < pklen; k++)
            {
                if (preg->partial_key[k] != (uint8_t)(pk >> (8*k)))
                {
                    match = 0;
                    break;
                }
            }

            if (match)
            {
                // Partial key matches - increment the place counter
                if ((uint32_t)preg->place_counter + (uint32_t)(diff * RECENTO_INC) > 0xffff)
                {
                    preg->place_counter = 0xffff;
                }
                else
                {
                    preg->place_counter += (uint16_t)(diff * RECENTO_INC);
                }
            }
            else if (preg->place_counter == 0)
            {
                // Empty register - insert the new partial key
                for (k = 0; k < pklen; k++)
                {
                    preg->partial_key[k] = (uint8_t)(pk >> (8*k));
                }
                is_replace = true;
            }
            else
            {
                // Mismatch - delay decaying, record position for later
                mismatch_buf[mismatch_count++] = (struct MismatchPos){i, bucket_idx, j};
                is_mismatch = true;
            }
        }

        // Update f-register with metadata
        bool is_current_tracked = false;
        if (!is_replace && !is_mismatch)
        {
            // Full match - update metadata
            RTV4_updateMetadata(&slot->f_register, diff, current_time);
            is_current_tracked = true;
        }
        else if (is_replace && !is_mismatch)
        {
            // After replacement, we now track the key
            RTV4_clearSlot(slot, pklen);
            RTV4_updateMetadata(&slot->f_register, diff, current_time);
            is_current_tracked = true;
        }
        // else: mismatch only - no change to f-register

        // Check for duplicate tracking
        if (is_current_tracked)
        {
            if (is_tracked)
            {
                // Already tracked in an earlier table - duplicate
                if ((int)slot->f_register.weight_sum > RECENTO_FIX_THRESHOLD)
                {
                    duplicate_metas[duplicate_count++] = slot->f_register;
                }
                // Clear the duplicate slot
                RTV4_clearSlot(slot, pklen);
            }
            else
            {
                is_tracked = true;
                first_tracked_depth = i;
            }
        }
    }

    // Recirculation: update the first tracked slot with duplicate weights
    if (duplicate_count > 0)
    {
        int total_duplicate = 0;
        RTV4PerkeyMetadata aggregate;
        aggregate.weight_sum = 0;
        aggregate.last_time = 0;
        aggregate.avg_interarrival = 0;

        for (int d = 0; d < duplicate_count; d++)
        {
            total_duplicate += duplicate_metas[d].weight_sum;
            // Keep the latest timestamp
            if (duplicate_metas[d].last_time > aggregate.last_time)
            {
                aggregate.last_time = duplicate_metas[d].last_time;
            }
        }

        int bucket_idx = hash31(rt->hasha[first_tracked_depth], rt->hashb[first_tracked_depth], item) % rt->width;
        RTV4Slot* slot = &rt->slots[first_tracked_depth][bucket_idx];

        for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
        {
            RTV4PRegister* preg = &slot->p_registers[j];
            if ((uint32_t)preg->place_counter + (uint32_t)(total_duplicate * RECENTO_INC) > 0xffff)
            {
                preg->place_counter = 0xffff;
            }
            else
            {
                preg->place_counter += (uint16_t)(total_duplicate * RECENTO_INC);
            }
        }

        // Update metadata with aggregated information
        for (int d = 0; d < duplicate_count; d++)
        {
            RTV4_updateMetadata(&slot->f_register, duplicate_metas[d].weight_sum, 
                               duplicate_metas[d].last_time);
        }
    }

    // Delayed admission: process mismatches after comparing with admit buffer
    // In this standalone implementation, we apply decay directly
    if (mismatch_count > 0)
    {
        for (int m = 0; m < mismatch_count; m++)
        {
            int d = mismatch_buf[m].d;
            int b = mismatch_buf[m].b;
            int p = mismatch_buf[m].p;
            RTV4Slot* slot = &rt->slots[d][b];
            RTV4PRegister* preg = &slot->p_registers[p];

            if (preg->place_counter >= (uint16_t)diff)
            {
                preg->place_counter -= (uint16_t)diff;
            }
            else
            {
                preg->place_counter = 0;
            }
        }
    }
}

/************************************************************************/
/* Garbage collection: remove outdated entries with rfreq = 0          */
/************************************************************************/

void RTV4_OutdatedRemoval(RTV4_type * rt, uint32_t current_time)
{
    for (int d = 0; d < rt->depth; d++)
    {
        for (int b = 0; b < rt->width; b++)
        {
            RTV4Slot* slot = &rt->slots[d][b];
            if (slot->f_register.weight_sum > 0)
            {
                size_t rfreq = RTV4_getRecentFrequency(&slot->f_register, current_time);
                if (rfreq == 0)
                {
                    RTV4_clearSlot(slot, rt->partial_key_len);
                }
            }
        }
    }
}

/************************************************************************/
/* Point query: estimate recent frequency for an item                  */
/************************************************************************/

int RTV4_PointEst(RTV4_type * rt, unsigned int query, uint32_t lookup_time)
{
    int i, j, k;
    int pklen;

    if (!rt) return 0;
    pklen = rt->partial_key_len;

    unsigned int partial_keys[RECENTO_PERSLOT_P_REGCNT];
    for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
    {
        partial_keys[j] = hash31(rt->hasha[0] + j, rt->hashb[0] + j, query);
    }

    for (i = 0; i < rt->depth; i++)
    {
        int bucket_idx = hash31(rt->hasha[i], rt->hashb[i], query) % rt->width;
        RTV4Slot* slot = &rt->slots[i][bucket_idx];

        int full_match = 1;
        for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
        {
            RTV4PRegister* preg = &slot->p_registers[j];
            unsigned int pk = partial_keys[j];
            for (k = 0; k < pklen; k++)
            {
                if (preg->partial_key[k] != (uint8_t)(pk >> (8*k)))
                {
                    full_match = 0;
                    break;
                }
            }
            if (!full_match) break;
        }

        if (full_match && slot->f_register.weight_sum > 0)
        {
            return (int)RTV4_getRecentFrequency(&slot->f_register, lookup_time);
        }
    }

    return 0;
}
