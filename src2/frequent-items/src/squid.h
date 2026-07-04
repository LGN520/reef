// SQUID Sketches for Heavy Hitters detection
// Based on CoNEXT'24 SQUID: Sampling-based Quantile-driven Eviction for Heavy Hitters Detection
//
// This is a high-performance implementation with continuous memory allocation
// for better cache locality.

#ifndef SQUID_h
#define SQUID_h

#include <unordered_map>
#include <vector>
#include "prng.h"

typedef struct SQEntry {
    uint32_t key;            // Hash of the item
    uint32_t frequency;      // Current frequency
} SQEntry;

typedef struct SQMapEntry {
    uint32_t frequency;      // Current frequency
    uint32_t index;          // Index in entries vector
} SQMapEntry;

typedef struct SQ_type {
    int capacity_bytes;      // Maximum capacity in bytes
    int count_bytes;         // Current allocated bytes
    int sample_count;         // Number of samples to take for quantile estimation
    int sample_quantile_idx;  // Index of the quantile in sampled array
    std::unordered_map<uint32_t, SQMapEntry>* map;  // Hash map: key -> (frequency, index)
    std::vector<SQEntry>* entries;  // Vector of all entries (continuous memory for sampling/eviction)
} SQ_type;

extern SQ_type * SQ_Init(int capacity_entries, int sample_count, int sample_quantile_idx, int seed);
extern void SQ_Destroy(SQ_type * sq);
extern int SQ_Size(SQ_type * sq);

extern void SQ_Update(SQ_type * sq, unsigned int item, int diff);
extern int SQ_PointEst(SQ_type * sq, unsigned int query);
extern void SQ_GetTopK(SQ_type * sq, int k, int threshold, std::map<uint32_t, uint32_t>& result);

#endif
