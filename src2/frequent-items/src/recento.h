// RecenTo Sketches for Heavy Hitters detection
// Based on CoNEXT'24 RecenTo
//
// This is a high-performance implementation with continuous memory allocation
// for better cache locality.

#ifndef RECENTO_h
#define RECENTO_h

#include "prng.h"

#define RECENTO_ARRAYCNT       2       // Number of hash tables
#define RECENTO_PERSLOT_P_REGCNT  4   // Number of partial registers per slot
#define RECENTO_FIX_THRESHOLD  0xffe0 // Threshold for duplicate detection
#define RECENTO_INC            4       // Increment multiplier

typedef struct PRegister {
    uint8_t* partial_key;     // Partial key (variable length)
    uint16_t place_counter;   // Placement counter
} PRegister;

typedef struct Slot {
    PRegister p_registers[RECENTO_PERSLOT_P_REGCNT];
    uint32_t f_register;      // Frequency counter
} Slot;

typedef struct RT_type {
    int depth;                // Number of hash tables (depth = RECENTO_ARRAYCNT)
    int width;                // Number of slots per hash table
    int partial_key_len;      // Length of each partial key in bytes
    Slot** slots;             // Array of slots for each depth
    unsigned int *hasha, *hashb;  // Hash function parameters
} RT_type;

extern RT_type * RT_Init(int width, int depth, int partial_key_len, int seed);
extern void RT_Destroy(RT_type * rt);
extern int RT_Size(RT_type * rt);

extern void RT_Update(RT_type * rt, unsigned int item, int diff);
extern int RT_PointEst(RT_type * rt, unsigned int query);

#endif
