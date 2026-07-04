/*
 * Refer to https://github.com/SQUID12/SQUID/blob/main/src/Squid.hpp.
 *
 * NOTE: the original implementation has poor performance, optimize yet not change logics.
 * (1) Use median of three instead of always left to select pivot.
 * (2) Use three-way partition (i.e., Dutch National Flag partitioning) instead of two-way parition to cope with duplicate values.
 * (3) Disable sampling if values_ref already contains sampled objects.
 */

#ifndef SQUID_UTILS_H
#define SQUID_UTILS_H

#include <cstddef> // size_t
#include <immintrin.h> // AVX2 intrinsics (e.g., __m256i, _mm256_set_epi64x, _mm256_mul_epu32, etc.)
#include <utility> // pair
#include <vector> // vector

#include "hhd/squid/RngFast.h" // rng::rng128

namespace reef
{
    // NOTE: if comparator(a, pivot) returns true, place a at the right side of the pivot
    // NOTE: LessClass is used to create the max heap for ValueClass by std::priority_queue
    // NOTE: EqualClass is used to findValueIndex
    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    class SquidUtils
    {
    public:
        static void initSquidUtils();

        static size_t partitionByKthQuantile(const size_t k, std::vector<ValueClass>& values_ref, const bool already_sampled = false);
    private:
        union U256 {
            int32_t i[8];
            __m256i ymm;
        };

        static double _gamma;

        static int _phi;
        static double _delta;
        static double _alpha;
        static double _psi;

        static int _k; // Quantile in the sampled count
        static int _Z; // Sampled count

        static rng::rng128 gen_arr;
        static int counter;

        static __m256i m1; // multiplier used in fast division
        static __m256i d1;
        static uint32_t shf1;
        static uint32_t shf2;
        static U256 eight_samples;

        static int _correctness_threshold;

        // (1) SQUID functions
        
        static void initFastMod_(const uint32_t d);
        static void get8samples_(); // Generate 8 samples once by SIMD instructions
        static int checkPivot_(const ValueClass& value, const CompareClass& comparator, const EqualClass& equal, std::vector<ValueClass>& values_ref);

        // (2) q-MAX functions

        // Pivot selection
        static size_t medianOfThree_(const size_t left, const size_t mid, const size_t right, const CompareClass& comparator, const std::vector<ValueClass>& values);

        // Partition values_ref[left:right] by values_ref[pivot_idx] as the pivot
        static size_t twoWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref);
        static std::pair<size_t, size_t> threeWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref);
        static void swap_(const size_t idx1, const size_t idx2, std::vector<ValueClass>& values_ref);
    };
} // namespace reef

#include <cmath> // ceil, pow, log
#include <queue> // priority_queue

#include "global/cli.h"
#include "utils/logger.h"

namespace reef
{
    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    double SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_gamma = 0.0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    int SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_phi = 0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    double SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_delta = 0.0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    double SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_alpha = 0.0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    double SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_psi = 0.0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    int SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_k = 0;
    
    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    int SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_Z = 0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    rng::rng128 SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::gen_arr;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    int SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::counter = 0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    __m256i SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::m1 = _mm256_setzero_si256();

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    __m256i SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::d1 = _mm256_setzero_si256();

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    uint32_t SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::shf1 = 0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    uint32_t SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::shf2 = 0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    int SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::_correctness_threshold = 0;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    typename SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::U256 SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::eight_samples;

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    void SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::initSquidUtils()
    {
        const double quantile_ratio = CLI::getQmaxQuantileRatio();
        const double _gamma = 1.0 / quantile_ratio - 1.0;
        DEBUG_ASSERT(_gamma > 0, "Gamma must be positive");

        _phi = 0;
        _delta = 0.6;
        _alpha = 0.9;
        _psi = 1.0 / 5.0;

        _k = ceil(((_alpha * _gamma * (2 + _gamma - _alpha * _gamma)) / (pow(_gamma - _alpha * _gamma, 2))) * log(1 / _delta));
        _Z = (int)((_k * (1 + _gamma)) / (_alpha * _gamma));
        if (_Z & 0b111) // integer multiple of 8
            _Z = _Z - (_Z & 0b111) + 8;
        _k = _Z * (_alpha * _gamma) / (1 + _gamma) + 0.5;

        counter = 0;

        _correctness_threshold = 0;
    }

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    size_t SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::partitionByKthQuantile(const size_t k, std::vector<ValueClass>& values_ref, const bool already_sampled)
    {
        DEBUG_ASSERT(values_ref.size() > 0, "Values vector is empty, cannot get k-th quantile");
        DEBUG_ASSERT(k >=0 && k < values_ref.size(), "k is out of range");

        CompareClass comparator;
        LessClass less;
        EqualClass equal;

        // Initialize parameters for SIMD instructions
        initFastMod_(static_cast<uint32_t>(values_ref.size()));

        // Initialize other parameters
        _correctness_threshold = int(_gamma * k);

        // (1) Try sampling up to twice first

        if (!already_sampled) // if values_ref is original objects, try sampling first
        {
            int tries = 2;
            while (tries != 0)
            {
                // p should contain the smallest _k values from the _Z sampled random values from _A
                // -> generate _k sampled values first into a _k-sized max heap
                // -> generate _Z - _k sampled values and insert each value into the max heap only if it is smaller than the top value
                // -> by now the max heap has the smallest _k values from _Z sampled values, and the top value is the _k-th quantile of _Z sampled values

                std::priority_queue<ValueClass, std::vector<ValueClass>, LessClass> p; // max heap
                int left_to_fill = _k;
                while (left_to_fill > 0)
                {
                    // Update eight_samples with 8 32-bit random integers based on initialized parameters by SIMD instructions
                    get8samples_();

                    for (int i = 0; i < 8; ++i)
                    {
                        p.push(values_ref[eight_samples.i[i] % values_ref.size()]);
                    }
                    left_to_fill -= 8;
                }

                int left_to_sample = _Z - _k + left_to_fill;
                while (left_to_fill++ < 0)
                {
                    p.pop();
                }
                
                ValueClass top = p.top(); // The largest sampled value in the max heap

                // Update the max heap with the remaining _Z - _k sampled values
                while (left_to_sample > 0)
                {
                    // Update eight_samples with 8 32-bit random integers based on initialized parameters by SIMD instructions
                    get8samples_();

                    for (int i = 0; i < 8; ++i)
                    {
                        // Update only if the random value is smaller than the top value
                        const ValueClass& tmp_value = values_ref[eight_samples.i[i] % values_ref.size()];
                        if (less(tmp_value, top))
                        {
                            p.pop();
                            p.push(tmp_value);
                            top = p.top();
                        }
                    }
                    left_to_sample -= 8;
                }

                // By now, top refers to the _k-th quantile of the _Z sampled values

                // check if the conditions holds for the possible pivot B[Kth_minimal_idx]
                int idx = checkPivot_(top, comparator, equal, values_ref); // NOTE: may change values_ref
                if (idx > 0) // A valid pivot index within the correctness threshold
                {
                    return static_cast<size_t>(idx);
                }
                else if (idx < -1)
                {
                    int l = - idx - _correctness_threshold;
                    int pop = ( (_k - 1) - _k * ( (k * _gamma * _alpha)/(l + (k * _gamma)) ) );
                    for (int i = 0; i < pop; i++)
                    {
                        p.pop();
                    }
                    top = p.top();
                    idx = checkPivot_(top, comparator, equal, values_ref); // NOTE: may change values_ref
                    if (idx >= 0)
                    {
                        return static_cast<size_t>(idx);
                    }
                }
                    
                tries--;
            }
        }
        else // values_ref is sampled objects, skip sampling
        {
            // Do nothing
        }

        // (2) Sampling didn't work twice -> go back q-MAX for exact quantile calculation

        size_t left = 0;
        size_t right = values_ref.size() - 1;
        while (left <= right)
        {
            // Always select left -> O(n^2) in the worst case
            //size_t pivot_idx = left;

            // Median of three
            size_t mid = (left + right) / 2;
            size_t pivot_idx = medianOfThree_(left, mid, right, comparator, values_ref);

            // Two-way partition -> O(n^2) in the worst case
            /*size_t new_pivot_idx = twoWayPartitionByPivot_(left, right, pivot_idx, comparator, values_ref);
            if (new_pivot_idx == k) // Find k-th quantile
            {
                return;
            }
            else if (new_pivot_idx > k) // Go to the left partition
            {
                right = new_pivot_idx - 1;
            }
            else // Go to the right partition
            {
                left = new_pivot_idx + 1;
            }*/

            // Three-way partition
            std::pair<size_t, size_t> partition_idx_pair = threeWayPartitionByPivot_(left, right, pivot_idx, comparator, values_ref);
            if (k < partition_idx_pair.first)
            {
                right = partition_idx_pair.first - 1;
            }
            else if (k > partition_idx_pair.second)
            {
                left = partition_idx_pair.second + 1;
            }
            else
            {
                return k;
            }
        }

        DEBUG_ASSERT(false, "Cannot find k-th quantile in the values vector");
        return k;
    }

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    void SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::initFastMod_(const uint32_t d)
    {
        // Set or change divisor, calculate parameters
        uint32_t L, L2, sh1, sh2, m;
        switch (d) {
        case 0:
            m = sh1 = sh2 = 1 / d;                         // provoke error for d = 0
            break;
        case 1:
            m = 1; sh1 = sh2 = 0;                          // parameters for d = 1
            break;
        case 2:
            m = 1; sh1 = 1; sh2 = 0;                       // parameters for d = 2
            break;
        default:                                           // general case for d > 2
            L = ceil(log2(d));//bit_scan_reverse(d - 1) + 1;                  // ceil(log2(d))
            L2 = L < 32 ? 1 << L : 0;                      // 2^L, overflow to 0 if L = 32
            m = 1 + uint32_t((uint64_t(L2 - d) << 32) / d); // multiplier
            sh1 = 1;  sh2 = L - 1;                         // shift counts
        }
        m1 = _mm256_set1_epi32(m);
        d1 = _mm256_set1_epi32(d);
        shf1 = sh1;
        shf2 = sh2;

        return;
    }

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    void SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::get8samples_() {
        //int indx = 0;
        eight_samples.ymm = _mm256_set_epi64x(gen_arr(), gen_arr(), gen_arr(), gen_arr());
        __m256i t1 = _mm256_mul_epu32(eight_samples.ymm, m1);                           // 32x32->64 bit unsigned multiplication of even elements of a
        __m256i t2 = _mm256_srli_epi64(t1, 32);                         // high dword of even numbered results
        __m256i t3 = _mm256_srli_epi64(eight_samples.ymm, 32);                          // get odd elements of a into position for multiplication
        __m256i t4 = _mm256_mul_epu32(t3, m1);                          // 32x32->64 bit unsigned multiplication of odd elements
        __m256i t5 = _mm256_set_epi32(-1, 0, -1, 0, -1, 0, -1, 0);      // mask for odd elements
        __m256i t7 = _mm256_blendv_epi8(t2, t4, t5);                    // blend two results
        __m256i t8 = _mm256_sub_epi32(eight_samples.ymm, t7);                           // subtract
        __m256i t9 = _mm256_srli_epi32(t8, shf1);                       // shift right logical
        __m256i t10 = _mm256_add_epi32(t7, t9);                         // add
        __m256i t11 = _mm256_srli_epi32(t10, shf2);                     // shift right logical 
        __m256i t12 = _mm256_mullo_epi32(t11, d1);                      // multiply quotient with divisor
        eight_samples.ymm = _mm256_sub_epi32(eight_samples.ymm, t12);                   // subtract

        return;
    }

    // check if the conditions holds for the possible pivot "value"
    // return the pivot index in _A if it hold otherwise return -1
    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    int SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::checkPivot_(const ValueClass& value, const CompareClass& comparator, const EqualClass& equal, std::vector<ValueClass>& values_ref) {
        int left = 0, right = values_ref.size() - 1;
        int new_pivot_idx = left;

        // findValueIndex
        int pivot_idx = -1;
        for (size_t i = 0; i < values_ref.size(); i++)
        {
            if (equal(values_ref[i], value))
            {
                pivot_idx = i;
                break;
            }
        }
        
        if (pivot_idx == -1) {
            return -1;
        }
        
        new_pivot_idx = static_cast<int>(twoWayPartitionByPivot_(left, right, pivot_idx, comparator, values_ref));

        if (new_pivot_idx <= _correctness_threshold)
        {
            return new_pivot_idx;
        }
        return -1 * new_pivot_idx;
    }

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    size_t SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::medianOfThree_(const size_t left, const size_t mid, const size_t right, const CompareClass& comparator, const std::vector<ValueClass>& values)
    {
        if (comparator(values[left], values[mid]))
        {
            if (comparator(values[mid], values[right]))
            {
                return mid;
            }
            else if (comparator(values[left], values[right]))
            {
                return right;
            }
            else
            {
                return left;
            }
        } else {
            if (comparator(values[right], values[mid]))
            {
                return mid;
            }
            else if (comparator(values[left], values[right]))
            {
                return left;
            }
            else
            {
                return right;
            }
        }
    }
    
    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    size_t SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::twoWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref)
    {
        // Preserve pivot value
        ValueClass pivot_value = values_ref[pivot_idx];

        // Swap the empty slot to the rightmost position
        size_t new_pivot_idx = right;
        swap_(pivot_idx, right, values_ref);

        // Partition the values_ref[left:right] by pivot_value
        for (int i = static_cast<int>(right - 1); i >= static_cast<int>(left); --i)
        {
            if (comparator(values_ref[i], pivot_value))
            {
                swap_(i, --new_pivot_idx, values_ref);
            }
        }
        swap_(right, new_pivot_idx, values_ref);

        return new_pivot_idx;
    }

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    std::pair<size_t, size_t> SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::threeWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref)
    {
        // Move pivot to front
        swap_(left, pivot_idx, values_ref);
        const ValueClass pivot_value = values_ref[left];

        size_t lt = left;
        size_t gt = right;
        size_t i = left;

        while (i <= gt)
        {
            if (comparator(values_ref[i], pivot_value))
            {
                // NOTE: i must > left if arrive here -> 0 <= left < i <= gt -> gt >= 1 and hence gt-- must be valid
                swap_(i, gt--, values_ref);
            }
            else if (comparator(pivot_value, values_ref[i]))
            {
                swap_(i++, lt++, values_ref);
            }
            else
            {
                ++i;
            }
        }

        // Now values[lt..gt] == pivot_value
        return std::make_pair(lt, gt);
    }

    template <typename ValueClass, typename CompareClass, typename LessClass, typename EqualClass>
    void SquidUtils<ValueClass, CompareClass, LessClass, EqualClass>::swap_(const size_t idx1, const size_t idx2, std::vector<ValueClass>& values_ref)
    {
        if (idx1 == idx2)
        {
            return;
        }

        ValueClass tmp = values_ref[idx1];
        values_ref[idx1] = values_ref[idx2];
        values_ref[idx2] = tmp;

        return;
    }
} // namespace reef

#endif // SQUID_UTILS_H
