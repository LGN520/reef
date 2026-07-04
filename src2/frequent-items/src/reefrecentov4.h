// ReefRecenTo V4 Sketches for Heavy Hitters detection
// Based on CoNEXT'24 RecenTo with Reef optimizations:
// - Delayed admission via admit buffer
// - Fast eviction of outdated heavy hitters
// - Recent frequency (rfreq) based tracking
//
// This is a high-performance implementation with continuous memory allocation
// for better cache locality.

#ifndef REEFRECENTOV4_h
#define REEFRECENTOV4_h

#include "prng.h"

#define RECENTO_ARRAYCNT       2       // Number of hash tables
#define RECENTO_PERSLOT_P_REGCNT  4   // Number of partial registers per slot
#define RECENTO_FIX_THRESHOLD  0xffe0 // Threshold for duplicate detection
#define RECENTO_INC            4       // Increment multiplier

typedef struct RTV4PerkeyMetadata {
    uint32_t weight_sum;        // Total weight sum (global item count)
    uint32_t last_time;         // Last access time
    uint32_t avg_interarrival;  // Average inter-arrival time (fixed point for better performance
} RTV4PerkeyMetadata;

typedef struct RTV4PRegister {
    uint8_t* partial_key;       // Partial key (variable length)
    uint16_t place_counter;     // Placement counter
} RTV4PRegister;

typedef struct RTV4Slot {
    RTV4PRegister p_registers[RECENTO_PERSLOT_P_REGCNT];
    RTV4PerkeyMetadata f_register;  // Frequency metadata with recency info
} RTV4Slot;

typedef struct RTV4_type {
    int depth;                  // Number of hash tables (depth = RECENTO_ARRAYCNT)
    int width;                  // Number of slots per hash table
    int partial_key_len;        // Length of each partial key in bytes
    int removal_threshold;      // Removal trigger threshold
    double recent_interval;      // Time interval after which removal starts
    RTV4Slot** slots;               // Array of slots for each depth
    unsigned int *hasha, *hashb;// Hash function parameters
} RTV4_type;

extern RTV4_type * RTV4_Init(int width, int depth, int partial_key_len, int removal_threshold, double recent_interval, int seed);
extern void RTV4_Destroy(RTV4_type * rt);
extern int RTV4_Size(RTV4_type * rt);

extern void RTV4_Update(RTV4_type * rt, unsigned int item, int diff, uint32_t current_time);
extern int RTV4_PointEst(RTV4_type * rt, unsigned int query, uint32_t lookup_time);
extern size_t RTV4_getRecentFrequency(RTV4PerkeyMetadata* meta, uint32_t current_time);

#endif
