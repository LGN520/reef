/*
 * Refer to https://github.com/papergitkeeper/heavy-keeper-project/blob/master/heavykeeper.h.
 *
 * Make the following changes:
 * (1) Add namespace to avoid conflicts.
 * (2) Use template KeyClass to replace string for generality (use mmh3 for fair comparisons).
 * (3) Define structs for better readability.
 * (4) Replace hard-coded defines (including Hk_d and Hk_b) by static settings; replace some variables (includnig K and M2) by dynamic settings.
 * (5) Replace static arrays by dynamic vectors.
 * (6) Fix a clear bug (NOT clear ssummary).
 * (7) Set random seed of rand() for reproducibility.
 * (8) Use size_t to track frequencies for fair comparisons.
 * (9) Update query functions to support top-k and point queries.
 * (10) Support weighted update.
 * (11) Replace static ssummary by a dynamic heap, as ssummary cannot support dynamic memory settings and uses too large memory cost (not a fair comparison).
 * -> NOTE: this is just an impl trick, as ssummary just works as a min heap and is not the contribution of heavy keeper, which should be applying exponential decaying into hash tables.
 */

#ifndef _heavykeeper_H
#define _heavykeeper_H

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <algorithm>
#include <cstring>
#include <vector>
#include <memory>

#include "global/cli.h"
#include "global/defines.h"
#include "hhd/cms/sketch_heap.h"
#include "utils/logger.h"

namespace hk
{
    template <typename KeyClass>
    class heavykeeper
    {
    private:
        struct HkCounter {
            size_t C; // Count
            int FP; // Fingerprint
        };
    private:
        const size_t k_;
        size_t M2; // M2 + 5 = width - 1 -> M2 = width - 6; M2 - 1 > 0 -> M2 > 1 -> width > 7

        std::vector<std::vector<HkCounter>> HK;
        std::unique_ptr<reef::SketchHeap<KeyClass>> min_heap_ptr;
    public:
        heavykeeper(const size_t total_capacity_bytes, const size_t heap_capacity_bytes, const size_t k) : k_(k)
        {
            const size_t remaining_capacity_bytes = total_capacity_bytes - heap_capacity_bytes;
            const size_t width = remaining_capacity_bytes / HEAVYKEEPER_ARRAYCNT / sizeof(HkCounter);
            DEBUG_ASSERT(width > 7, "Width must be larger than 7 for HeavyKeeper");
            M2 = width - 6;

            HK.resize(HEAVYKEEPER_ARRAYCNT);
            for (size_t i=0; i<HEAVYKEEPER_ARRAYCNT; i++)
            {
                HK[i].resize(width);
                for (size_t j=0; j<width; j++)
                {
                    HK[i][j].C = 0;
                    HK[i][j].FP = 0;
                }
            }

            min_heap_ptr = std::make_unique<reef::SketchHeap<KeyClass>>(heap_capacity_bytes);

            std::srand(reef::CLI::getRoundIdx());
        }

        void clear()
        {
            min_heap_ptr->clear();

            for (size_t i=0; i<HEAVYKEEPER_ARRAYCNT; i++)
            {
                for (size_t j=0; j<=M2+5; j++)
                {
                    HK[i][j].C = 0;
                    HK[i][j].FP = 0;
                }
            }
        }

        uint64_t Hash(const KeyClass& key)
        {
            return key.hash(reef::CLI::getRoundIdx());
        }

        void Insert(const KeyClass& key, const size_t weight)
        {
            bool mon=false;
            typename reef::SketchHeap<KeyClass>::LookupTable::Iterator heap_iter = min_heap_ptr->find(key);
            if (heap_iter != min_heap_ptr->end()) mon=true;

            size_t maxv=0;
            unsigned long long H=Hash(key); int FP=(H>>48);
            const size_t heap_min_freq = min_heap_ptr->getMin();
            for (size_t j=0; j<HEAVYKEEPER_ARRAYCNT; j++)
            {
                size_t Hsh=H%(M2-(2*HEAVYKEEPER_ARRAYCNT)+2*j+3);
                size_t c = HK[j][Hsh].C;
                if (HK[j][Hsh].FP==FP)
                {
                    if (mon || c<=heap_min_freq)
                        HK[j][Hsh].C += weight;
                    maxv=std::max(maxv, HK[j][Hsh].C);
                }
                else
                {
                    if (!(std::rand() % size_t(pow(HEAVYKEEPER_DECAY_EXPONENT, HK[j][Hsh].C))))
                    {
                        if (HK[j][Hsh].C > weight)
                        {
                            HK[j][Hsh].C -= weight;
                        }
                        else
                        {
                            HK[j][Hsh].FP=FP;
                            HK[j][Hsh].C=weight;
                            maxv=std::max(maxv,weight);
                        }
                    }
                }
            }

            if (!mon) // Insert into ssummary if necessary
            {
                // NOTE: for original unit weight update, maxv increased one by one and hence can just achieve heap_min_freq + 1; but for weighted update, maxv should be larger than heap_min_freq for admission into ssummary
                if (maxv-(heap_min_freq) > 0 || min_heap_ptr->getObjcnt() < k_)
                {
                    min_heap_ptr->insert(key, maxv);
                }
            }
            else if (maxv>min_heap_ptr->getFreq(heap_iter)) // Already exist in ssummary, update the value
            {
                min_heap_ptr->update(heap_iter, maxv);
            }
        }

        void getTopK(size_t k, std::vector<KeyClass>& topk_objects_ref)
        {
            min_heap_ptr->getTopK(k, topk_objects_ref); // Consider keys if with equal freqs
            return;
        }

        size_t getFreq(const KeyClass& key)
        {
            // Check min heap first
            size_t freq = min_heap_ptr->getFreq(key);

            // Estimate by heavy keeper if not found in min heap
            if (freq == 0)
            {
                unsigned long long H=Hash(key);
                int FP=(H>>48);
                for (size_t i=0; i<HEAVYKEEPER_ARRAYCNT; i++)
                {
                    size_t Hsh=H%(M2-(2*HEAVYKEEPER_ARRAYCNT)+2*i+3);
                    size_t c = HK[i][Hsh].C;
                    if (HK[i][Hsh].FP==FP)
                    {
                        freq = std::max(freq, c);
                    }
                }
            }

            return freq;
        }

        size_t getSize() const
        {
            size_t size = sizeof(HkCounter) * HK.size() * HK[0].size() + min_heap_ptr->getSize();
            return size;
        }
    };
} // namespace hk

#endif // _heavykeeper_H
