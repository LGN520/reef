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

// Measurement-related settings (for temporary metrics)
//#define ENABLE_REEF_MEASUREMENT

// Detector-related settings (controlled by CLI)
#define DEFAULT_GAMMA 1 // Gamma value ONLY for qMAX-like detectors (e.g., q-MAX, SQUID, and qMAX-based ReefCounter)
#define DEFAULT_HEAP_PERKEY_BYTES 100 // Per-key capacity bytes ONLY for sketch-based detectors using heap (e.g., CMS and HeavyKeeper)
#define DEFAULT_PRECISION_ARRAYCNT 6 // Number of arrays ONLY for PRECISION detectors
#define DEFAULT_RECENTO_ARRAYCNT 2 // Number of arrays ONLY for RecenTo detectors
#define DEFAULT_REEFSKETCH_ARRAYCNT 3 // Number of arrays ONLY for ReefSketch detectors
#define DEFAULT_REMOVAL_RATIO 10 // Conditional removal ratio (i.e., eviction factor) for fast eviction (ONLY for ReefCounter detectors)
#define DEFAULT_SLIDING_WINDOW_COUNT 2 // Number of sliding windows ONLY for window-based detectors, e.g., ConQuest
//#define DEFAULT_TRACKING_FACTOR 0.5 // Tracking factor for recent frequency tracking to filter large intervals

// Detector-related settings (uncontrolled by CLI)
#define AVERAGE_STRKEY_SIZE 16 // Use 16 bytes to estimate the average size of string keys
#define CMS_ARRAYCNT 3 // Suggested setting in the original paper of CMS
#define DSKETCH_ARRAYCNT 2 // Suggested setting in the original paper of dSketch (ICNP'21)
#define DSKETCH_AED_UNITSPAN 10 * 1000000 // Suggested setting in the original paper of AED (SIGCOMM'20 poster); 10 s (in units of us)
#define FIXED_WEIGHT 1 // Fixed weight for unweighted HH detection
#define HASHPIPE_ARRAYCNT 6 // Suggested setting in the original paper of HashPipe
#define HEAVYKEEPER_ARRAYCNT 2 // Suggested setting in the original paper of HeavyKeeper
#define HEAVYKEEPER_DECAY_EXPONENT 1.08 // Suggested setting in the original paper of HeavyKeeper
#define RECENTO_FIX_THRESHOLD 0xffe0 // Suggested setting in the original paper of RecenTo
#define RECENTO_INC 4 // Suggested setting in the original paper of RecenTo
#define RECENTO_PERSLOT_P_REGCNT 4 // Suggested setting in the original paper of RecenTo
#define SMED_SAMPLE_COUNT 1024 // Suggested setting in the original paper of SMED
#define SQUID_ALPHA 0.9 // Suggested setting in the original paper of SQUID
#define SQUID_DELTA 0.6 // Suggested setting in the original paper of SQUID
#define SZ_K 3 // Number of sub-intervals in sliding window for Sequential Zeroing (IEEE Networking 2020), default 3
#define SZ_STAGE_NUM 2 // Number of stages for Modulo Sketch in Sequential Zeroing, default 2
#define SZ_THRESHOLD {16} // Thresholds for each stage (size = SZ_STAGE_NUM - 1), default 16
#define MEMENTO_TAU 0.25 // Use the sweetpoint sampling probability (i.e., 2^-2) as evaluated in the original paper of Memento
#define MEMENTO_SPS_MAX_RATIO 0.5 // Max space ratio of SpS over total capacity (avoid exceeding total capacity; yet not triggered)
#define PROMSKETCH_C_F 2 // Constant factor for PromSketch
#define PROMSKETCH_K_EH 20 // Error control parameter for exponential histogram in PromSketch

// Memory-related settings
#define DEFAULT_BUFFER_CAPACITY_BYTES 100 * 1024 // 100 KiB (ONLY for ReefCounter/ReefSketch detectors)
#define DEFAULT_CAPACITY_BYTES 1 * 1048576 // 1 MiB (memory used to track data and metadata for HH detection)

// Query-related settings
#define DEFAULT_DYNAMIC_CHANGEPOINTS {5, 10} // Change intervals at the beginning of period 5 and period 10 (i.e., after 5 periods and 10 periods)
#define DEFAULT_DYNAMIC_INTERVALS {10 * 1000000, 30 * 1000000} // 10 s and 30 s (in units of us) for dynamic recent interval tests
#define DEFAULT_LOOKUP_PERIOD 20 * 1000000 // 20 s (in units of us)
#define DEFAULT_LOOKUP_PERIOD_COUNT 20
#define DEFAULT_RECENT_INTERVAL 20 * 1000000 // 20 s (in units of us)
#define DEFAULT_K 10 // Default value for top-k queries

// Time-related settings
#define SECOND_PRECISION 2 // Number of digits after decimal point for second

// Utils-related settings
#define LATENCY_HIST_BIN_COUNT 10 * 1000 // Latency measurement accuracy (up to 10 ms)
#define UNORDERED_MAP_BUCKET_COUNT 1 * 1000 * 1000 // Number of buckets for the custom hash table (empty buckets are not used to track data/metadata for HH detection; keep the same in all HH detectors for fair comparisons and NOT affect eval conclusions)
