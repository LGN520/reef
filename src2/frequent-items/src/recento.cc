/********************************************************************
RecenTo Sketches for Heavy Hitters detection

Based on CoNEXT'24 RecenTo: "RecenTo: Lightweight Heavy Hitter Detection
for Programmable Switches with Recirculation"

Implementation:
- Continuous memory allocation for better cache locality
- Fixed-size structures for predictable memory access
- Minimal abstraction overhead

G. Cormode style for counting/min sketch is adapted here.

*********************************************************************/

#include <stdlib.h>
#include <string.h>
#include "prng.h"
#include "recento.h"

/************************************************************************/
/* Initialization and destruction                                      */
/************************************************************************/

RT_type * RT_Init(int width, int depth, int partial_key_len, int seed)
{
    RT_type * rt;
    int i, j;
    prng_type * prng;
    size_t total_slots = depth * width;
    size_t total_partial_keys = total_slots * RECENTO_PERSLOT_P_REGCNT * partial_key_len;

    rt = (RT_type *)malloc(sizeof(RT_type));
    prng = prng_Init(-abs(seed), 2);

    if (rt && prng)
    {
        rt->depth = depth;
        rt->width = width;
        rt->partial_key_len = partial_key_len;

        // Allocate all slots in one contiguous block for better cache locality
        rt->slots = (Slot **)malloc(sizeof(Slot*) * depth);
        if (rt->slots == NULL) {
            free(rt);
            return NULL;
        }

        // Allocate all slots contiguously
        Slot* all_slots = (Slot *)calloc(total_slots, sizeof(Slot));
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
                Slot* slot = &rt->slots[i][j];
                for (int p = 0; p < RECENTO_PERSLOT_P_REGCNT; p++)
                {
                    slot->p_registers[p].partial_key = pk_ptr;
                    slot->p_registers[p].place_counter = 0;
                    pk_ptr += partial_key_len;
                }
                slot->f_register = 0;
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

void RT_Destroy(RT_type * rt)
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

int RT_Size(RT_type * rt)
{
    int admin, slots, partial_keys, hashes;
    if (!rt) return 0;
    admin = sizeof(RT_type);
    slots = rt->depth * rt->width * sizeof(Slot);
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
/* Update routine                                                      */
/************************************************************************/

/************************************************************************/
/* Clear a slot (remove duplicate or outdated entry)                    */
/************************************************************************/

static void RT_clearSlot(Slot* slot, int partial_key_len)
{
    slot->f_register = 0;
    for (int j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
    {
        slot->p_registers[j].place_counter = 0;
        memset(slot->p_registers[j].partial_key, 0, partial_key_len);
    }
}

/************************************************************************/
/* Update routine                                                      */
/************************************************************************/

void RT_Update(RT_type * rt, unsigned int item, int diff)
{
    int i, j;
    int pklen;

    if (!rt) return;
    pklen = rt->partial_key_len;

    // Split full item into RECENTO_PERSLOT_P_REGCNT partial keys
    // We use rehashing to generate independent partial keys from the item
    unsigned int partial_keys[RECENTO_PERSLOT_P_REGCNT];
    for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
    {
        partial_keys[j] = hash31(rt->hasha[0] + j, rt->hashb[0] + j, item);
    }

    bool is_tracked = false;
    int first_tracked_depth = 0;
    int duplicate_weights[RECENTO_ARRAYCNT];
    int duplicate_count = 0;

    // Mismatch positions collected for delayed decaying-based admission
    struct MismatchPos { int d; int b; int p; };
    struct MismatchPos mismatch_buf[RECENTO_ARRAYCNT * RECENTO_PERSLOT_P_REGCNT];
    int mismatch_count = 0;

    for (i = 0; i < rt->depth; i++)
    {
        // Get bucket index via hashing
        int bucket_idx = hash31(rt->hasha[i], rt->hashb[i], item) % rt->width;
        Slot* slot = &rt->slots[i][bucket_idx];

        bool is_replace = false;
        bool is_mismatch = false;

        // Update all p-registers in the current slot
        for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
        {
            PRegister* preg = &slot->p_registers[j];
            unsigned int pk = partial_keys[j];

            // Compare partial key - store lower bytes of hash as partial key
            int match = 1;
            for (int k = 0; k < pklen; k++)
            {
                if (preg->partial_key[k] != (uint8_t)(pk >> (8*k)))
                {
                    match = 0;
                    break;
                }
            }

            if (match)
            {
                // Partial key matches - increment placement counter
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
                // Empty register - admit the new partial key by replacement
                for (int k = 0; k < pklen; k++)
                {
                    preg->partial_key[k] = (uint8_t)(pk >> (8*k));
                }
                is_replace = true;
            }
            else
            {
                // Mismatch - collect position for delayed decaying
                mismatch_buf[mismatch_count++] = (struct MismatchPos){i, bucket_idx, j};
                is_mismatch = true;
            }
        }

        // Update f-register for frequency counting
        bool is_current_tracked = false;
        if (!is_replace && !is_mismatch)
        {
            // Full match - all partial keys match, track frequency
            slot->f_register += diff;
            is_current_tracked = true;
        }
        else if (is_replace && !is_mismatch)
        {
            // After replacement, all partial keys match - now track the key
            RT_clearSlot(slot, pklen);
            slot->f_register = diff;
            is_current_tracked = true;
        }
        // else: mismatch exists - do not change f-register, key not tracked yet

        // Check for duplicate tracking across multiple hash tables
        if (is_current_tracked)
        {
            if (is_tracked)
            {
                // Already tracked in an earlier hash table - this is a duplicate
                // Accumulate if exceeds threshold for recirculation
                if (slot->f_register > RECENTO_FIX_THRESHOLD)
                {
                    duplicate_weights[duplicate_count++] = slot->f_register;
                }
                // Clear the duplicate slot to free up space
                RT_clearSlot(slot, pklen);
            }
            else
            {
                // First time this key is tracked
                is_tracked = true;
                first_tracked_depth = i;
            }
        }
    }

    // Recirculation: update the first tracked slot with accumulated duplicate weights
    if (duplicate_count > 0)
    {
        int total_duplicate = 0;
        for (int d = 0; d < duplicate_count; d++)
        {
            total_duplicate += duplicate_weights[d];
        }

        int bucket_idx = hash31(rt->hasha[first_tracked_depth], rt->hashb[first_tracked_depth], item) % rt->width;
        Slot* slot = &rt->slots[first_tracked_depth][bucket_idx];

        // Update placement counters with aggregated duplicate weight
        for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
        {
            PRegister* preg = &slot->p_registers[j];
            if ((uint32_t)preg->place_counter + (uint32_t)(total_duplicate * RECENTO_INC) > 0xffff)
            {
                preg->place_counter = 0xffff;
            }
            else
            {
                preg->place_counter += (uint16_t)(total_duplicate * RECENTO_INC);
            }
        }
        // Update frequency with aggregated duplicate weight
        slot->f_register += total_duplicate;
    }

    // Delayed decaying-based admission control:
    // Apply decay to mismatched p-registers after collecting all mismatches
    // This follows the original RecenTo design for better admission accuracy
    if (mismatch_count > 0)
    {
        for (int m = 0; m < mismatch_count; m++)
        {
            int d = mismatch_buf[m].d;
            int b = mismatch_buf[m].b;
            int p = mismatch_buf[m].p;
            Slot* slot = &rt->slots[d][b];
            PRegister* preg = &slot->p_registers[p];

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
/* Point query: estimate frequency for an item                          */
/************************************************************************/

int RT_PointEst(RT_type * rt, unsigned int query)
{
    int i, j;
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
        Slot* slot = &rt->slots[i][bucket_idx];

        int full_match = 1;
        for (j = 0; j < RECENTO_PERSLOT_P_REGCNT; j++)
        {
            PRegister* preg = &slot->p_registers[j];
            unsigned int pk = partial_keys[j];
            for (int k = 0; k < pklen; k++)
            {
                if (preg->partial_key[k] != (uint8_t)(pk >> (8*k)))
                {
                    full_match = 0;
                    break;
                }
            }
            if (!full_match) break;
        }

        if (full_match && slot->f_register > 0)
        {
            return (int)slot->f_register;
        }
    }

    return 0;
}
