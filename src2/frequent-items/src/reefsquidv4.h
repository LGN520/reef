// ReefSquid Version 4 Sketches for Heavy Hitters detection
// Based on SQUID with Reef optimizations:
// - Lightweight recent frequency (rfreq) tracking with exponential moving average
// - Delayed admission via admit buffer
// - Fast eviction of outdated heavy hitters based on rfreq
// - Sampling-based quantile-driven eviction
//
// This is a high-performance implementation following src2 style.

#ifndef REEFSQUIDV4_h
#define REEFSQUIDV4_h

#include <unordered_map>
#include <vector>
#include "prng.h"

// Fixed point format: 8 bits fraction, 24 bits integer
#define REEF_FIXED_SHIFT     8

typedef struct RSQ4PerkeyMetadata {
    uint32_t weight_sum;        // Total weight sum (global item count)
    uint32_t last_time;         // Last access time
    uint32_t avg_interarrival;  // Average inter-arrival time (fixed point)
} RSQ4PerkeyMetadata;

typedef struct RSQ4MapEntry {
    RSQ4PerkeyMetadata meta;    // Per-key metadata for rfreq calculation
    uint32_t rfreq;             // Cached recent frequency (for admission control)
} RSQ4MapEntry;

typedef struct RSQ4AdmitEntry {
    RSQ4PerkeyMetadata meta;    // Per-key metadata accumulated
    uint32_t rfreq;             // Current aggregated recent frequency
};

typedef struct RSQ4_type {
    int capacity_bytes;         // Maximum capacity in bytes for main structure
    int count_bytes;            // Current allocated bytes
    int sample_count;           // Number of samples for quantile estimation
    int sample_quantile_idx;    // Index of the quantile in sampled array
    int removal_threshold;      // Trigger outdated removal after this many untracked items
    double recent_interval;     // Time interval after which removal starts
    uint32_t prev_max_victim_rfreq;  // Previous max victim rfreq for admission control
    int untracked_itemcnt;      // Number of untracked items since last removal
    int global_start_time;      // Global start time (for outdated removal)
    bool start_removal;         // Whether outdated removal has started

    std::unordered_map<uint32_t, RSQ4MapEntry>* map;  // Main hash map: key -> (metadata, rfreq)
    std::vector<std::pair<uint32_t, RSQ4MapEntry>>* entries;  // Continuous vector for sampling/eviction
    std::unordered_map<uint32_t, RSQ4AdmitEntry>* admit_buffer;  // Delayed admission buffer

} RSQ4_type;

extern RSQ4_type * RSQ4_Init(int capacity_entries, int sample_count, int sample_quantile_idx,
                             int removal_threshold, double recent_interval, int seed);
extern void RSQ4_Destroy(RSQ4_type * rsq);
extern int RSQ4_Size(RSQ4_type * rsq);

extern void RSQ4_Update(RSQ4_type * rsq, unsigned int item, int diff, uint32_t current_time);
extern int RSQ4_PointEst(RSQ4_type * rsq, unsigned int query, uint32_t lookup_time);
extern void RSQ4_GetTopK(RSQ4_type * rsq, int k, int threshold, uint32_t lookup_time,
                         std::map<uint32_t, uint32_t>& result);

extern size_t RSQ4_getRecentFrequency(RSQ4PerkeyMetadata* meta, uint32_t current_time);

#endif
