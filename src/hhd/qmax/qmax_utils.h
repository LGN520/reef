/*
 * Refer to https://github.com/jalilm/q-MAX/blob/master/src/Qmax.cpp.
 *
 * NOTE: the original implementation has poor performance, optimize yet not change logics.
 * (1) Use median of three instead of always left to select pivot.
 * (2) Use three-way partition (i.e., Dutch National Flag partitioning) instead of two-way parition to cope with duplicate values.
 */

#ifndef QMAX_UTILS_H
#define QMAX_UTILS_H

#include <cstddef> // size_t
#include <utility> // pair
#include <vector> // vector

namespace reef
{
    // NOTE: if comparator(a, pivot) returns true, place a at the right side of the pivot
    template <typename ValueClass, typename CompareClass>
    class QmaxUtils
    {
    public:
        static void partitionByKthQuantile(const size_t k, std::vector<ValueClass>& values_ref);
    private:
        // Pivot selection
        static size_t medianOfThree_(const size_t left, const size_t mid, const size_t right, const CompareClass& comparator, const std::vector<ValueClass>& values);

        // Partition values_ref[left:right] by values_ref[pivot_idx] as the pivot
        static size_t twoWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref);
        static std::pair<size_t, size_t> threeWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref);
        static void swap_(const size_t idx1, const size_t idx2, std::vector<ValueClass>& values_ref);
    };
} // namespace reef

#include "utils/logger.h"

namespace reef
{
    template <typename ValueClass, typename CompareClass>
    void QmaxUtils<ValueClass, CompareClass>::partitionByKthQuantile(const size_t k, std::vector<ValueClass>& values_ref)
    {
        DEBUG_ASSERT(values_ref.size() > 0, "Values vector is empty, cannot get k-th quantile");
        DEBUG_ASSERT(k >=0 && k < values_ref.size(), "k is out of range");

        CompareClass comparator;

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
                return;
            }
        }

        DEBUG_ASSERT(false, "Cannot find k-th quantile in the values vector");
        return;
    }

    template <typename ValueClass, typename CompareClass>
    size_t QmaxUtils<ValueClass, CompareClass>::medianOfThree_(const size_t left, const size_t mid, const size_t right, const CompareClass& comparator, const std::vector<ValueClass>& values)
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
    
    template <typename ValueClass, typename CompareClass>
    size_t QmaxUtils<ValueClass, CompareClass>::twoWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref)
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

    template <typename ValueClass, typename CompareClass>
    std::pair<size_t, size_t> QmaxUtils<ValueClass, CompareClass>::threeWayPartitionByPivot_(const size_t left, const size_t right, const size_t pivot_idx, const CompareClass& comparator, std::vector<ValueClass>& values_ref)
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

    template <typename ValueClass, typename CompareClass>
    void QmaxUtils<ValueClass, CompareClass>::swap_(const size_t idx1, const size_t idx2, std::vector<ValueClass>& values_ref)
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

#endif // QMAX_UTILS_H
