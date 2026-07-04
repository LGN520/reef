/*
 * Refer to https://github.com/papergitkeeper/heavy-keeper-project/blob/master/ssummary.h.
 *
 * Make the following changes:
 * (1) Add namespace to avoid conflicts.
 * (2) Use template KeyClass to replace string for generality (use mmh3 for fair comparisons).
 * (3) Replace hard-coded defines (including len2, max M, and max N) by static settings; replace some variables (including K, M, and N) by dynamic settings; rename some variables (including str and rep) for readability.
 * (4) Replace static arrays by dynamic vectors.
 * (5) Use size_t to track frequencies for fair comparisons.
 */

#ifndef _ssummary_H
#define _ssummary_H

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <algorithm>
#include <vector>

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace hk
{
    template <typename KeyClass>
    class ssummary
    {
    public:
        const size_t heap_capacity_;
        const size_t k_;
        const size_t hashtable_bucketcnt_;
        size_t len2_; // len2_ + 10 = hashtable_bucketcnt_, where len2_ - 1 >= 0 -> len2_ >= 1 -> hashtable_bucketcnt_ >= 11

        // Calculated based on the heap capacity
        // NOTE: 8*5*(m_+10) + 8*3*(n_+10) + KeyClass::getAverageSize()*1*(m_+10) = 56*m_ + 24*n_ + 800 = heap capacity bytes, where m_ = n_ = 1M before scaling
        size_t m_;
        size_t n_;

        int tot;

        std::vector<size_t> sum;
        std::vector<size_t> last;
        std::vector<size_t> Next;
        std::vector<size_t> ID;

        std::vector<size_t> head;
        std::vector<size_t> Left;
        std::vector<size_t> Right;
        int num;

        std::vector<KeyClass> keys;

        std::vector<size_t> head2;
        std::vector<size_t> Next2;

        ssummary(const size_t heap_capacity, const size_t k) : heap_capacity_(heap_capacity), k_(k), hashtable_bucketcnt_(HEAVYKEEPER_SSUMMARY_HASHTABLE_BUCKET_COUNT)
        {
            DEBUG_ASSERT(hashtable_bucketcnt_ >= 11, "Hash table bucket count must be larger than or equal to 11");
            len2_ = hashtable_bucketcnt_ - 10;

            DEBUG_ASSERT(heap_capacity_ >= 800, "Heap capacity must be larger than or equal to 800 bytes");
            const double tmp_unit = (static_cast<double>(heap_capacity_) - 800) / (56.0 * HEAVYKEEPER_SSUMMARY_MAX_M + 24.0 * HEAVYKEEPER_SSUMMARY_MAX_N);
            m_ = static_cast<size_t>(HEAVYKEEPER_SSUMMARY_MAX_M * tmp_unit);
            n_ = static_cast<size_t>(HEAVYKEEPER_SSUMMARY_MAX_N * tmp_unit);

            tot = 0;

            sum.resize(m_ + 10, 0);
            last.resize(m_ + 10, 0);
            Next.resize(m_ + 10, 0);
            ID.resize(m_ + 10, 0);

            head.resize(n_ + 10, 0);
            Left.resize(n_ + 10, 0);
            Right.resize(n_ + 10, 0);
            num = 0;

            keys.resize(m_ + 10, KeyClass());

            head2.resize(len2_ + 10, 0);
            Next2.resize(m_ + 10, 0);

            // NOTE: clear() will be invoked after new ssummary in heavykeeper
        }

        void clear()
        {
            for (size_t i = 0; i < sum.size(); i++)
            {
                sum[i] = 0;
            }
            for (size_t i = 0; i < last.size(); i++)
            {
                last[i] = 0;
            }
            for (size_t i = 0; i < Next2.size(); i++)
            {
                Next2[i] = 0;
            }
            for (size_t i = 0; i <= n_; i++)
            {
                head[i] = 0;
                Left[i] = 0;
                Right[i] = 0;
            }
            for (size_t i = 0; i <= len2_ - 1; i++)
            {
                head2[i] = 0;
            }
            tot=0;
            for (size_t i = 1; i <= m_ + 2; i++)
            {
                ID[i] = i;
            }
            num = static_cast<int>(m_ + 2);
            Right[0] = n_;
            Left[n_] = 0;
        }

        size_t getid()
        {
            size_t i=ID[num--];
            last[i]=Next[i]=sum[i]=Next2[i]=0;
            return i;
        }

        size_t location(const KeyClass& key)
        {
            return (key.hash(reef::CLI::getRoundIdx()))%len2_;
        }

        void add2(size_t x, size_t y)
        {
            Next2[y]=head2[x];
            head2[x]=y;
        }

        size_t find(const KeyClass& key)
        {
            for(size_t i=head2[location(key)];i;i=Next2[i])
                if(keys[i]==key) return i;
            return 0;
        }

        void linkhead(size_t i,size_t j)
        {
            Left[i]=j;
            Right[i]=Right[j];
            Right[j]=i;
            Left[Right[i]]=i;
        }

        void cuthead(size_t i)
        {
            size_t t1=Left[i],t2=Right[i];
            Right[t1]=t2;
            Left[t2]=t1;
        }

        size_t getmin()
        {
            if (tot < static_cast<int>(k_)) return 0;
            if (Right[0] == n_) return 1;
            return Right[0];
        }

        void link(size_t i,size_t ww)
        {
            ++tot;
            bool flag=(head[sum[i]]==0);
            Next[i]=head[sum[i]];
            if(Next[i])last[Next[i]]=i;
            last[i]=0;
            head[sum[i]]=i;
            if(flag)
            {
                int tmp_sumi = static_cast<int>(sum[i]);
                for(int j=tmp_sumi-1;j>0 && j>tmp_sumi-10;j--)
                {
                    if(head[j])
                    {
                        linkhead(sum[i],j);
                        return;
                    }
                }
                linkhead(sum[i],ww);
            }
        }

        void cut(size_t i)
        {
            --tot;
            if(head[sum[i]]==i)head[sum[i]]=Next[i];
            if(head[sum[i]]==0)cuthead(sum[i]);
            int t1=last[i],t2=Next[i];
            if(t1)Next[t1]=t2;
            if(t2)last[t2]=t1;
        }

        void recycling(size_t i)
        {
            size_t w=location(keys[i]);
            if (head2[w]==i)
            head2[w]=Next2[i];
            else
            {
                for(int j=head2[w];j;j=Next2[j])
                if(Next2[j]==i)
                {
                        Next2[j]=Next2[i];
                        break;
                }
            }
            ID[++num]=i;
        }

        size_t getSize() const
        {
            size_t size = sizeof(size_t) * 5 * (m_ + 10) + sizeof(size_t) * 3 * (n_ + 10) + KeyClass::getAverageSize() * 1 * (m_ + 10);
            return size;
        }
    };
} // namespace hk
#endif
