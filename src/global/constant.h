/*
 * Created on: 2025-05-22.
 *
 * This file defines the global constants for the project.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

// Arrival-related constants
#define POISSON_ARRIVAL_DISTNAME "poisson" // Poisson arrival distribution
#define UNIFORM_ARRIVAL_DISTNAME "uniform" // Uniform arrival distribution

// Hash-related constants
#define MMH3_HASH_NAME "mmh3" // MurmurHash3

// HHD-related constants
#define CMS_HHD_NAME "cms" // Count-Min Sketch algorithm with SketchHeap
#define CONQUEST_HHD_NAME "conquest" // ConQuest algorithm (CoNEXT'19)
#define DSKETCH_HHD_NAME "dsketch" // D-Sketch algorithm (SIGCOMM'20 poster and ICNP'21)
#define GROUNDTRUTH_HHD_NAME "groundtruth" // Ground truth algorithm
#define HASHPIPE_HHD_NAME "hashpipe" // HashPipe algorithm (SOSR'17)
#define HEAVYKEEPER_HHD_NAME "heavykeeper" // HeavyKeeper algorithm (ATC'18 TON'19)
#define MG_HHD_NAME "mg" // Misra-Gries algorithm (Reduce-By-Min-Counter extension of MG for weighted HH detection)
#define QMAX_HHD_NAME "qmax" // q-MAX algorithm (IMC'19)
#define RECENTO_HHD_NAME "recento" // Recento algorithm (CoNEXT'24)
#define REEFRECENTOV1_HHD_NAME "reefrecentov1" // ReefRecento v1 algorithm (lightweight recent frequency update)
#define REEFRECENTOV2_HHD_NAME "reefrecentov2" // ReefRecento v2 algorithm (lightweight recent frequency update and delayed admission)
#define REEFRECENTOV3_HHD_NAME "reefrecentov3" // ReefRecento v3 algorithm (lightweight recent frequency update and fast eviction)
#define REEFRECENTOV4_HHD_NAME "reefrecentov4" // ReefRecento v4 algorithm (lightweight recent frequency update, delayed admission, and fast eviction)
#define REEFSKETCHV4_HHD_NAME "reefsketchv4" // ReefSketch v4 algorithm (recent frequency update, delayed admission, and fast eviction)
#define REEFSQUIDV1_HHD_NAME "reefsquidv1" // ReefSquid v1 algorithm (lightweight recent frequency update)
#define REEFSQUIDV2_HHD_NAME "reefsquidv2" // ReefSquid v2 algorithm (recent frequency update and delayed admission)
#define REEFSQUIDV3_HHD_NAME "reefsquidv3" // ReefSquid v3 algorithm (recent frequency update and fast eviction)
#define REEFSQUIDV4_HHD_NAME "reefsquidv4" // ReefSquid v3 algorithm (recent frequency update, delayed admission, and fast eviction)
#define SMED_HHD_NAME "smed" // Reduce-By-Sample-Median extension of MG
#define SPS_HHD_NAME "sps" // Space-Saving algorithm
#define SQUID_HHD_NAME "squid" // SQUID algorithm (CoNEXT'24)
#define SZ_HHD_NAME "sequentialzeroing" // Sequential Zeroing algorithm (IEEE Networking 2020)
#define MEMENTO_HHD_NAME "memento" // Memento algorithm (ACM SIGMETRICS 2017)
#define PRECISION_HHD_NAME "precision" // PRECISION algorithm (ICNP'18)
#define PROMSKETCH_HHD_NAME "promsketch" // PromSketch with EHUniv algorithm (VLDB'25)

// Key-related constants
#define INT_KEY_TYPE "int"
#define SRCIP_KEY_TYPE "srcip"
#define STR_KEY_TYPE "str"
#define TWOTUPLE_KEY_TYPE "twotuple"

// Memory-related constants
#define KiB 1024 // 1 KiB = 1024 bytes
#define MiB 1048576 // 1 MiB = 1024 KiB = 1048576 bytes
#define GiB 1073741824 // 1 GiB = 1024 MiB = 1073741824 bytes

// Time-related constants
#define START_YEAR 1900
#define US_PERMS 1000 // Microseconds in a millisecond
#define US_PERSECOND 1000000 // Microseconds in a second
#define NS_PERSECOND 1000000000 // Nanoseconds in a second
#define NS_PERUS 1000 // Nanoseconds in a microsecond

// TraceName-related constants
#define ECOMMERCE_TRACE_NAME "ecommerce" // e-commerce trace name (online retail transaction measurement)
#define FACEBOOK_TRACE_NAME "facebook" // Facebook trace name (network measurement - enterprise data center)
#define MAWI_TRACE_NAME "mawi" // MAWI trace name (network measurement - WAN traffic)
#define SIPSCAN_TRACE_NAME "sipscan" // Sipscan trace name (network security - port scanner)
#define TRAGENVIDEO_TRACE_NAME "tragenvideo" // Tragen video trace name (storage management)
#define TRAGENWEB_TRACE_NAME "tragenweb" // Tragen web trace name (storage management)
#define UNIV1_TRACE_NAME "univ1" // Univ1 trace name (network measurement - university data center)
#define WITTY_TRACE_NAME "witty" // Witty trace name (network security - worm spreader)
#define ZIPF_TRACE_NAME "zipf" // Zipf trace name (synthetic)

// TraceFileType-related constants
#define CSV_TRACE_FILE_TYPE "csv" // CSV trace file type
#define PCAP_TRACE_FILE_TYPE "pcap" // PCAP trace file type
#define SPMF_TRACE_FILE_TYPE "spmf" // SPMF trace file type

// TraceLoader-related constants
#define CSV_DELIMITER ',' // Delimiter for CSV files
#define SPMF_DELIMITER ':' // Delimiter for SPMF files