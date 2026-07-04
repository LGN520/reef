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

#include "global/cli.h"
#include "global/defines.h"
#include "hhd/heavykeeper/ssummary.h"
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

        // For offline query
        struct KvNode {
            KeyClass x;
            int y;
        };
    private:
        const size_t k_;
        size_t M2; // M2 + 5 = width - 1 -> M2 = width - 6; M2 - 1 > 0 -> M2 > 1 -> width > 7

        ssummary<KeyClass> *ss;
        std::vector<std::vector<struct HkCounter>> HK;

        // For offline query
        std::vector<struct KvNode> q;
        static int cmp(KvNode i,KvNode j)
        {
            return i.y>j.y;
        }
    public:
        heavykeeper(const size_t total_capacity_bytes, const size_t heap_capacity_bytes, const size_t k) : k_(k)
        {
            ss = new ssummary<KeyClass>(heap_capacity_bytes, k_);
            ss->clear();

            const size_t remaining_capacity_bytes = total_capacity_bytes - heap_capacity_bytes;
            const size_t width = remaining_capacity_bytes / HEAVYKEEPER_ARRAYCNT / sizeof(struct HkCounter);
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

            std::srand(reef::CLI::getRoundIdx());

            // For offline query
            q.clear();
        }

        void clear()
        {
            ss->clear();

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
            size_t p=ss->find(key);
            if (p) mon=true;

            size_t maxv=0;
            unsigned long long H=Hash(key); int FP=(H>>48);
            for (size_t j=0; j<HEAVYKEEPER_ARRAYCNT; j++)
            {
                size_t Hsh=H%(M2-(2*HEAVYKEEPER_ARRAYCNT)+2*j+3);
                size_t c = HK[j][Hsh].C;
                if (HK[j][Hsh].FP==FP)
                {
                    if (mon || c<=ss->getmin())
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
                // NOTE: for original unit weight update, maxv increased one by one and hence can just achieve ss->getmin() + 1; but for weighted update, maxv should be larger than ss->getmin() for admission into ssummary
                if (maxv-(ss->getmin()) > 0 || ss->tot < static_cast<int>(k_))
                {
                    size_t i=ss->getid();
                    ss->add2(ss->location(key),i);
                    ss->keys[i]=key;
                    ss->sum[i]=maxv;
                    ss->link(i,0);
                    while(ss->tot > static_cast<int>(k_))
                    {
                        size_t t=ss->Right[0];
                        size_t tmp=ss->head[t];
                        ss->cut(ss->head[t]);
                        ss->recycling(tmp);
                    }
                }
            }
            else if (maxv>ss->sum[p]) // Already exist in ssummary, update the value
            {
                size_t tmp=ss->Left[ss->sum[p]];
                ss->cut(p);
                if(ss->head[ss->sum[p]]) tmp=ss->sum[p];
                ss->sum[p]=maxv;
                ss->link(p,tmp);
            }
        }

        void getTopK(size_t k, std::vector<KeyClass>& topk_objects_ref)
        {
            topk_objects_ref.clear();

            if (q.size() == 0)
            {
                for(int i=ss->n_;i;i=ss->Left[i])
                {
                    for(int j=ss->head[i];j;j=ss->Next[j])
                    {
                        struct KvNode tmp_node;
                        tmp_node.x = ss->keys[j];
                        tmp_node.y = ss->sum[j];
                        q.push_back(tmp_node);
                    }
                }
                std::sort(q.begin(), q.end(), cmp); // Descending order
            }

            for (size_t i = 0; i < k && i < q.size(); i++)
            {
                topk_objects_ref.push_back(q[i].x);
            }

            return;
        }

        size_t getFreq(const KeyClass& key)
        {
            if (q.size() == 0)
            {
                for(int i=ss->n_;i;i=ss->Left[i])
                {
                    for(int j=ss->head[i];j;j=ss->Next[j])
                    {
                        struct KvNode tmp_node;
                        tmp_node.x = ss->keys[j];
                        tmp_node.y = ss->sum[j];
                        q.push_back(tmp_node);
                    }
                }
                std::sort(q.begin(), q.end(), cmp); // Descending order
            }

            size_t freq = 0;

            // Check q first
            bool is_found = false;
            for (size_t i = 0; i < q.size(); i++)
            {
                if (q[i].x == key)
                {
                    freq = q[i].y;
                    is_found = true;
                    break;
                }
            }

            // Estimate by heavy keeper if not found in q
            if (!is_found)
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
            size_t size = sizeof(struct HkCounter) * HK.size() * HK[0].size() + ss->getSize();
            return size;
        }
    };
} // namespace hk

#endif // _heavykeeper_H
