/*
 * Created on: 2025-05-22.
 *
 * This file defines the global constants for the project.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#define REEF_VERSION "1.0.0"

// Arrival-related constants
#define UNIFORM_ARRIVAL_DISTNAME "uniform"

// Hash-related constants
#define MMH3_HASH_NAME "mmh3" // MurmurHash3

// HHD-related constants
#define GROUNDTRUTH_HHD_NAME "groundtruth" // Ground truth algorithm
#define REEFV1_HHD_NAME "reefv1" // Reef v1 algorithm (lightweight recent frequency update)
#define REEFV2_HHD_NAME "reefv2" // Reef v2 algorithm (recent frequency update and delayed admission)
#define REEFV3_HHD_NAME "reefv3" // Reef v3 algorithm (recent frequency update and accurate eviction)
#define REEFV4_HHD_NAME "reefv4" // Reef v3 algorithm (recent frequency update, delayed admission, and accurate eviction)
#define SPS_HHD_NAME "sps" // Space-Saving algorithm

// Key-related constants
#define INT_KEY_TYPE "int"
#define SRCIP_KEY_TYPE "srcip"
#define STR_KEY_TYPE "str"
#define TWOTUPLE_KEY_TYPE "twotuple"

// Memory-related constants
#define KiB 1024 // 1 KiB = 1024 bytes
#define MiB 1048576 // 1 MiB = 1024 KiB = 1048576 bytes
#define GiB 1073741824 // 1 GiB = 1024 MiB = 1073741824 bytes
#define DEFAULT_BUFFER_CAPACITY_BYTES 100 * 1024 // 100 KiB
#define DEFAULT_CAPACITY_BYTES 1 * 1048576 // 1 MiB
#define DEFAULT_LTIME_CAPACITY_BYTES 1 * 1024 // 1 KiB
#define DEFAULT_RFREQ_CAPACITY_BYTES 1 * 1024 // 1 KiB

// Query-related constants
#define BASE_FREQUENCY 1 // Heavy hitters must be larger than the base frequency (e.g., 1000 different objects each with 1 frequency within the interval means no heavy hitters)
#define DEFAULT_LOOKUP_PERIOD 10 * 1000000 // 10 s
#define DEFAULT_LOOKUP_PERIOD_COUNT 20
#define DEFAULT_RECENT_INTERVAL 20 * 1000000 // 20 s
#define DEFAULT_K 10 // Default value for top-k queries

// Time-related constants
#define START_YEAR 1900
#define US_PERSECOND 1000000 // Microseconds in a second
#define NS_PERSECOND 1000000000 // Nanoseconds in a second
#define SECOND_PRECISION 2 // Number of digits after decimal point for second

// TraceName-related constants
#define WITTY_TRACE_NAME "witty" // Witty trace name

// TraceFileType-related constants
#define PCAP_TRACE_FILE_TYPE "pcap" // PCAP trace file type
