/*
 * Created on: 2025-05-22.
 *
 * This file defines the global defines (i.e., static settings) for the project.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

// Version-related settings
#define REEF_VERSION "1.0.0"

// Debug-related settings
//#define ENABLE_DEBUG

// Detector-related settings (controlled by CLI)
#define DEFAULT_GAMMA 1 // Gamma value ONLY for qMAX-like detectors (e.g., q-MAX, SQUID, and qMAX-based ReefCounter)
#define DEFAULT_HEAP_PERKEY_BYTES 100 // Per-key capacity bytes ONLY for sketch-based detectors using heap (e.g., CMS and HeavyKeeper)
#define DEFAULT_REMOVAL_RATIO 1.0 // Conditional removal ratio for accurate eviction (ONLY for Reef detectors)

// Detector-related settings (uncontrolled by CLI)
#define FIXED_WEIGHT 1 // Fixed weight for unweighted HH detection
#define CMS_ARRAYCNT 3 // Suggested setting in the original paper of CMS
#define HEAVYKEEPER_ARRAYCNT 2 // Suggested setting in the original paper of HeavyKeeper
#define HEAVYKEEPER_DECAY_EXPONENT 1.08 // Suggested setting in the original paper of HeavyKeeper
#define HEAVYKEEPER_SSUMMARY_HASHTABLE_BUCKET_COUNT 9973 // Suggested setting in the original paper of HeavyKeeper
#define HEAVYKEEPER_SSUMMARY_MAX_M 1000000 // Suggested setting in the original paper of HeavyKeeper
#define HEAVYKEEPER_SSUMMARY_MAX_N 1000000 // Suggested setting in the
#define SMED_SAMPLE_COUNT 1024 // Suggested setting in the original paper of SMED

// Memory-related settings
#define DEFAULT_BUFFER_CAPACITY_BYTES 100 * 1024 // 100 KiB (ONLY for Reef detectors)
#define DEFAULT_CAPACITY_BYTES 1 * 1048576 // 1 MiB (memory used to track data and metadata for HH detection)

// Query-related settings
#define BASE_FREQUENCY 1 // Heavy hitters must be larger than the base frequency (e.g., 1000 different objects each with 1 frequency within the interval means no heavy hitters)
#define DEFAULT_LOOKUP_PERIOD 10 * 1000000 // 10 s
#define DEFAULT_LOOKUP_PERIOD_COUNT 20
#define DEFAULT_RECENT_INTERVAL 20 * 1000000 // 20 s
#define DEFAULT_K 10 // Default value for top-k queries

// Time-related settings
#define SECOND_PRECISION 2 // Number of digits after decimal point for second

// Utils-related settings
#define LATENCY_HIST_BIN_COUNT 10 * 1000 // Latency measurement accuracy (up to 10 ms)
#define UNORDERED_MAP_BUCKET_COUNT 1 * 1000 * 1000 // Number of buckets for the custom hash table (empty buckets are not used to track data/metadata for HH detection; keep the same in all HH detectors for fair comparisons and NOT affect eval conclusions)
