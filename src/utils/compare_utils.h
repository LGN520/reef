/*
 * Created on: 2025-07-06.
 *
 * This file defines helper class for compare utilities.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef COMPARE_UTILS_H
#define COMPARE_UTILS_H

#include <utility> // pair
#include <vector> // vector

namespace reef
{
    template <typename KeyClass, typename IntClass>
    class KeyIntLess
    {
    public:
        bool operator()(const std::pair<KeyClass, IntClass>& a, const std::pair<KeyClass, IntClass>& b) const
        {
            if (a.second < b.second) // Compare based on the second element (IntClass)
            {
                return true;
            }
            else if (a.second == b.second && a.first < b.first) // Compare based on the first element (KeyClass)
            {
                return true;
            }
            return false;
        }
    };

    template <typename KeyClass, typename IntClass>
    class KeyIntGreater
    {
    public:
        bool operator()(const std::pair<KeyClass, IntClass>& a, const std::pair<KeyClass, IntClass>& b) const
        {
            if (a.second > b.second) // Compare based on the second element (IntClass)
            {
                return true;
            }
            else if (a.second == b.second && b.first < a.first) // Compare based on the first element (KeyClass)
            {
                return true;
            }
            return false;
        }
    };

    template <typename KeyClass, typename IntClass>
    class KeyIntEqual
    {
    public:
        bool operator()(const std::pair<KeyClass, IntClass>& a, const std::pair<KeyClass, IntClass>& b) const
        {
            return a.second == b.second; // Compare based on the second element (IntClass)
        }
    };

    template <typename IntClass>
    class PartialKeyEqual
    {
    public:
        bool operator()(const std::vector<IntClass>& a, const std::vector<IntClass>& b) const
        {
            if (a.size() != b.size())
            {
                return false; // Different sizes, cannot be equal
            }
            for (size_t i = 0; i < a.size(); i++)
            {
                if (a[i] != b[i])
                {
                    return false; // Found a mismatch
                }
            }
            return true; // All elements are equal
        }
    };
} // namespace reef

#endif // COMPARE_UTILS_H
