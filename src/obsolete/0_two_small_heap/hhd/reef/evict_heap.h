/*
 * Created on: 2025-06-20.
 *
 * This file defines a heap-based structure for eviction control of Reef detectors.
 * 
 * NOTE: as the given ltime must increase monotonically for each update, we can use a linked list to maintain the recency order implicitly instead of a multimap to maintain the ltimes explicitly.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef EVICT_HEAP_H
#define EVICT_HEAP_H

#include <functional> // greater
#include <list> // list
#include <map> // multimap
#include <unordered_map> // unordered_map
#include <utility> // pair
#include <unordered_set> // unordered_set
#include <vector> // vector

#include "key/base_key.h"

namespace reef
{
    template <typename KeyClass>
    class EvictHeap
    {
    public:
        EvictHeap();
        ~EvictHeap();

        void update(const KeyClass& key, const size_t rfreq); // Update the eviction heap if necessary
        void findMainVictims(const size_t required_saved_size, std::unordered_set<KeyClass, KeyHash>& victim_set_ref) const;
        void remove(const std::vector<KeyClass>& victims); // Remove main victims from the eviction heap

        size_t getMemoryUsage() const;
    private:
        typedef std::multimap<size_t, KeyClass, std::greater<size_t>> SmallRfreqMap; // Use a multimap <recent (weighted) frequency, key> as a max heap to maintain the smallest rfreqs (descending order based on linked tree)
        typedef std::list<KeyClass> SmallLtimeList; // Use a linked list as a max heap to maintain the smallest ltimes (the largest ltime, i.e., the most recent access time, is at the front of the list)
        typedef std::unordered_map<KeyClass, typename SmallRfreqMap::iterator, KeyHash> RfreqLookupTable; // Lookup table for SmallRfreqMap
        typedef std::unordered_map<KeyClass, typename SmallLtimeList::iterator, KeyHash> LtimeLookupTable; // Lookup table for SmallLtimeList

        SmallRfreqMap small_rfreq_map_;
        RfreqLookupTable rfreq_lookup_table_;
        SmallLtimeList small_ltime_list_;
        LtimeLookupTable ltime_lookup_table_;

        size_t rfreq_size_; // Memory usage of the small rfreq heap (in units of bytes)
        size_t ltime_size_; // Memory usage of the small ltime heap (in units of bytes)

        void updateRfreqMap_(const KeyClass& key, const size_t rfreq); // Update the small rfreq map if necessary
        void insertRfreqMap_(const KeyClass& key, const size_t rfreq); // Insert a new key into the small rfreq map
        size_t findRfreqVictims_(const size_t rfreq_increased_size, std::vector<KeyClass>& rfreq_victims_ref) const; // Find victims with the largest rfreqs in the small rfreq map
        void evictRfreqVictims_(const std::vector<KeyClass>& rfreq_victims); // Evict rfreq victims from the small rfreq map

        void updateLtimeList_(const KeyClass& key); // Update the small ltime list if necessary
        void insertLtimeList_(const KeyClass& key); // Insert a new key into the small ltime list

        static size_t estimateSavedSize_(const KeyClass& key);
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/constant.h"
#include "hhd/reefv1_detector.h"
#include "hhd/reefv2_detector.h"
#include "hhd/reefv3_detector.h"
#include "utils/logger.h"

namespace reef
{
    template <typename KeyClass>
    EvictHeap<KeyClass>::EvictHeap()
    {
        DEBUG_ASSERT(CLI::getRfreqCapacityBytes() > 0, "Rfreq capacity must be greater than zero");
        DEBUG_ASSERT(CLI::getLtimeCapacityBytes() > 0, "Ltime capacity must be greater than zero");

        small_rfreq_map_.clear();
        rfreq_lookup_table_.clear();
        small_ltime_list_.clear();
        ltime_lookup_table_.clear();

        rfreq_size_ = 0;
        ltime_size_ = 0;
    }

    template <typename KeyClass>
    EvictHeap<KeyClass>::~EvictHeap()
    {
        small_rfreq_map_.clear();
        rfreq_lookup_table_.clear();
        small_ltime_list_.clear();
        ltime_lookup_table_.clear();
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::update(const KeyClass& key, const size_t rfreq)
    {
        updateRfreqMap_(key, rfreq);
        updateLtimeList_(key);
        return;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::findMainVictims(const size_t required_saved_size, std::unordered_set<KeyClass, KeyHash>& victim_set_ref) const
    {
        DEBUG_ASSERT(!small_rfreq_map_.empty() || !small_ltime_list_.empty(), "Both small rfreq map and small ltime list are empty, cannot find victims to evict");

        victim_set_ref.clear();

        // Find victims (from smallest to largest (outdated) recent frequency) in small rfreq map
        size_t current_saved_size = 0;
        for (typename SmallRfreqMap::const_reverse_iterator victim_map_iter = small_rfreq_map_.crbegin(); victim_map_iter != small_rfreq_map_.crend() && current_saved_size < required_saved_size; ++victim_map_iter)
        {
            // Add to victims
            const KeyClass& victim_key = victim_map_iter->second;
            bool is_insert = victim_set_ref.insert(victim_key).second;

            // Update current saved size if not inserted before
            if (is_insert)
            {
                current_saved_size += estimateSavedSize_(victim_key);
            }
        }

        // Find victims (from smallest to largest ltime) in small ltime list
        current_saved_size = 0;
        for (typename SmallLtimeList::const_reverse_iterator victim_list_iter = small_ltime_list_.crbegin(); victim_list_iter != small_ltime_list_.crend() && current_saved_size < required_saved_size; ++victim_list_iter)
        {
            // Add to victims
            const KeyClass& victim_key = *victim_list_iter;
            bool is_insert = victim_set_ref.insert(victim_key).second;

            // Update current saved size if not inserted before
            if (is_insert)
            {
                current_saved_size += estimateSavedSize_(victim_key);
            }
        }

        DEBUG_ASSERT(victim_set_ref.size() > 0, "No victims are found");

        return;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::remove(const std::vector<KeyClass>& victims)
    {
        for (size_t victim_idx = 0; victim_idx < victims.size(); ++victim_idx)
        {
            const KeyClass& key = victims[victim_idx];

            // Remove from rfreq map

            typename RfreqLookupTable::iterator rfreq_table_iter = rfreq_lookup_table_.find(key);
            std::ostringstream oss;
            oss << "Cannot find the key " << key.getKeystr() << " in rfreq lookup table";
            DEBUG_ASSERT(rfreq_table_iter != rfreq_lookup_table_.end(), oss.str());
            typename SmallRfreqMap::iterator rfreq_map_iter = rfreq_table_iter->second;
            oss.clear();
            oss.str("");
            oss << "Invalid small rfreq map iterator for key " << key.getKeystr() << " in rfreq lookup table";
            DEBUG_ASSERT(rfreq_map_iter != small_rfreq_map_.end(), oss.str());
            
            // Remove from rfreq lookup table
            rfreq_lookup_table_.erase(rfreq_table_iter);
            oss.clear();
            oss.str("");
            oss << "Rfreq size " << rfreq_size_ << " is not sufficient to remove the key " << key.getKeystr() << " from rfreq lookup table";
            DEBUG_ASSERT(rfreq_size_ >= (key.getSize() + sizeof(typename SmallRfreqMap::iterator)), oss.str());
            rfreq_size_ -= (key.getSize() + sizeof(typename SmallRfreqMap::iterator));

            // Remove from small rfreq map
            small_rfreq_map_.erase(rfreq_map_iter);
            oss.clear();
            oss.str("");
            oss << "Rfreq size " << rfreq_size_ << " is not sufficient to remove the key " << key.getKeystr() << " from small rfreq map";
            DEBUG_ASSERT(rfreq_size_ >= (sizeof(size_t) + key.getSize()), oss.str());
            rfreq_size_ -= (sizeof(size_t) + key.getSize());

            // Remove from ltime list

            typename LtimeLookupTable::iterator ltime_table_iter = ltime_lookup_table_.find(key);
            oss.clear();
            oss.str("");
            oss << "Cannot find the key " << key.getKeystr() << " in ltime lookup table";
            DEBUG_ASSERT(ltime_table_iter != ltime_lookup_table_.end(), oss.str());
            typename SmallLtimeList::iterator ltime_list_iter = ltime_table_iter->second;
            oss.clear();
            oss.str("");
            oss << "Invalid small ltime list iterator for key " << key.getKeystr() << " in ltime lookup table";
            DEBUG_ASSERT(ltime_list_iter != small_ltime_list_.end(), oss.str());

            // Remove from ltime lookup table
            ltime_lookup_table_.erase(ltime_table_iter);
            oss.clear();
            oss.str("");
            oss << "Ltime size " << ltime_size_ << " is not sufficient to remove the key " << key.getKeystr() << " from ltime lookup table";
            DEBUG_ASSERT(ltime_size_ >= (key.getSize() + sizeof(typename SmallLtimeList::iterator)), oss.str());
            ltime_size_ -= (key.getSize() + sizeof(typename SmallLtimeList::iterator));

            // Remove from small ltime list
            small_ltime_list_.erase(ltime_list_iter);
            oss.clear();
            oss.str("");
            oss << "Ltime size " << ltime_size_ << " is not sufficient to remove the key " << key.getKeystr() << " from small ltime list";
            DEBUG_ASSERT(ltime_size_ >= key.getSize(), oss.str());
            ltime_size_ -= key.getSize();
        }

        return;
    }

    template <typename KeyClass>
    size_t EvictHeap<KeyClass>::getMemoryUsage() const
    {
        return rfreq_size_ + ltime_size_;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::updateRfreqMap_(const KeyClass& key, const size_t rfreq)
    {
        typename RfreqLookupTable::iterator rfreq_table_iter = rfreq_lookup_table_.find(key);
        if (rfreq_table_iter == rfreq_lookup_table_.end()) // Key is not found
        {
            const size_t rfreq_increased_size = ((sizeof(size_t) + key.getSize()) + (key.getSize() + sizeof(typename SmallRfreqMap::iterator)));

            if (rfreq_size_ + rfreq_increased_size <= CLI::getRfreqCapacityBytes()) // With sufficient space
            {
                insertRfreqMap_(key, rfreq);
            }
            else // No sufficient space
            {
                // Find victims with the largest rfreqs in small rfreq map
                std::vector<KeyClass> rfreq_victims;
                size_t rfreq_victims_min_rfreq = findRfreqVictims_(rfreq_increased_size, rfreq_victims); // Min rfreq of victims

                // Check if the new rfreq is larger than the min rfreq of victims
                if (rfreq < rfreq_victims_min_rfreq)
                {
                    // Evict the rfreq victims
                    evictRfreqVictims_(rfreq_victims);
                    std::ostringstream oss;
                    oss << "Rfreq size " << rfreq_size_ << " is still insufficient for the increased size " << rfreq_increased_size << " under the rfreq capacity bytes " << CLI::getRfreqCapacityBytes() << " after eviction";
                    DEBUG_ASSERT(rfreq_size_ + rfreq_increased_size <= CLI::getRfreqCapacityBytes(), oss.str());

                    // Insert the new key into the small rfreq map
                    insertRfreqMap_(key, rfreq);
                }
                else
                {
                    // Do nothing
                }
            }
        }
        else // Key has been maintained
        {
            typename SmallRfreqMap::iterator rfreq_map_iter = rfreq_table_iter->second;
            std::ostringstream oss;
            oss << "Invalid small rfreq map iterator for key " << key.getKeystr() << " in rfreq lookup table";
            DEBUG_ASSERT(rfreq_map_iter != small_rfreq_map_.end(), oss.str());

            if (rfreq_map_iter->first != rfreq) // Recent frequency has changed
            {
                // Update the rfreq of the key in the small rfreq map (NOTE: NOT change rfreq_size_)
                small_rfreq_map_.erase(rfreq_map_iter);
                typename SmallRfreqMap::iterator new_map_iter = small_rfreq_map_.insert(std::make_pair(rfreq, key));
                oss.clear();
                oss.str("");
                oss << "Failed to update recent frequency of key " << key.getKeystr() << " in small rfreq map";
                DEBUG_ASSERT(new_map_iter != small_rfreq_map_.end(), oss.str());

                // Update rfreq lookup table (NOTE: NOT change rfreq_size_)
                rfreq_table_iter->second = new_map_iter;
            }
        }

        return;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::insertRfreqMap_(const KeyClass& key, const size_t rfreq)
    {
        // Insert the new key into the small rfreq map
        typename SmallRfreqMap::iterator new_map_iter = small_rfreq_map_.insert(std::make_pair(rfreq, key));
        std::ostringstream oss;
        oss << "Failed to insert key " << key.getKeystr() << " into small rfreq map";
        DEBUG_ASSERT(new_map_iter != small_rfreq_map_.end(), oss.str());
        rfreq_size_ += (sizeof(size_t) + key.getSize());

        // Insert into lookup table
        rfreq_lookup_table_.insert(std::make_pair(key, new_map_iter));
        rfreq_size_ += (key.getSize() + sizeof(typename SmallRfreqMap::iterator));

        return;
    }

    template <typename KeyClass>
    size_t EvictHeap<KeyClass>::findRfreqVictims_(const size_t rfreq_increased_size, std::vector<KeyClass>& rfreq_victims_ref) const
    {
        DEBUG_ASSERT(!small_rfreq_map_.empty(), "Small rfreq map is empty, cannot find a victim to evict");

        rfreq_victims_ref.clear();

        // Calculate the size required to save
        const size_t rfreq_capacity_bytes = CLI::getRfreqCapacityBytes();
        std::ostringstream oss;
        oss << "rfreq_size_ " << rfreq_size_ << " + rfreq_increased_size " << rfreq_increased_size << " should be larger than rfreq_capacity_bytes " << rfreq_capacity_bytes;
        DEBUG_ASSERT(rfreq_size_ + rfreq_increased_size > rfreq_capacity_bytes, oss.str());
        size_t required_saved_size = rfreq_size_ + rfreq_increased_size - rfreq_capacity_bytes;

        // Find victims (from largest to smallest (outdated) recent frequency)
        size_t current_saved_size = 0;
        size_t rfreq_victims_min_rfreq = 0;
        for (typename SmallRfreqMap::const_iterator victim_map_iter = small_rfreq_map_.cbegin(); victim_map_iter != small_rfreq_map_.cend() && current_saved_size < required_saved_size; ++victim_map_iter)
        {
            // Add to victims
            const KeyClass& victim_key = victim_map_iter->second;
            rfreq_victims_ref.push_back(victim_key);

            // Update min rfreq of rfreq victims
            const size_t victim_rfreq = victim_map_iter->first;
            if (rfreq_victims_ref.size() == 1 || victim_rfreq < rfreq_victims_min_rfreq)
            {
                rfreq_victims_min_rfreq = victim_rfreq;
            }

            // Update current saved size
            current_saved_size += ((sizeof(size_t) + victim_key.getSize()) + (victim_key.getSize() + sizeof(typename SmallRfreqMap::iterator)));
        }

        DEBUG_ASSERT(rfreq_victims_ref.size() > 0, "No victims are found");

        return rfreq_victims_min_rfreq;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::evictRfreqVictims_(const std::vector<KeyClass>& rfreq_victims)
    {
        for (size_t victim_idx = 0; victim_idx < rfreq_victims.size(); victim_idx++)
        {
            const KeyClass& key = rfreq_victims[victim_idx];

            typename RfreqLookupTable::iterator table_iter = rfreq_lookup_table_.find(key);
            std::ostringstream oss;
            oss << "Cannot find the key " << key.getKeystr() << " in rfreq lookup table";
            DEBUG_ASSERT(table_iter != rfreq_lookup_table_.end(), oss.str());
            typename SmallRfreqMap::iterator map_iter = table_iter->second;
            oss.clear();
            oss.str("");
            oss << "Invalid small rfreq map iterator for key " << key.getKeystr() << " in rfreq lookup table";
            DEBUG_ASSERT(map_iter != small_rfreq_map_.end(), oss.str());

            // Remove the key from the lookup table
            rfreq_lookup_table_.erase(table_iter);
            oss.clear();
            oss.str("");
            oss << "Rfreq size " << rfreq_size_ << " is not sufficient to remove the key " << key.getKeystr() << " from rfreq lookup table";
            DEBUG_ASSERT(rfreq_size_ >= (key.getSize() + sizeof(typename SmallRfreqMap::iterator)), oss.str());
            rfreq_size_ -= (key.getSize() + sizeof(typename SmallRfreqMap::iterator));

            // Remove the key from the small rfreq map
            small_rfreq_map_.erase(map_iter);
            oss.clear();
            oss.str("");
            oss << "Rfreq size " << rfreq_size_ << " is not sufficient to remove the key " << key.getKeystr() << " from small rfreq map";
            DEBUG_ASSERT(rfreq_size_ >= (sizeof(size_t) + key.getSize()), oss.str());
            rfreq_size_ -= (sizeof(size_t) + key.getSize());
        }

        return;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::updateLtimeList_(const KeyClass& key)
    {
        typename LtimeLookupTable::iterator ltime_table_iter = ltime_lookup_table_.find(key);
        if (ltime_table_iter == ltime_lookup_table_.end()) // Key is not found
        {
            const size_t ltime_increased_size = key.getSize() + (key.getSize() + sizeof(typename SmallLtimeList::iterator));

            if (ltime_size_ + ltime_increased_size <= CLI::getLtimeCapacityBytes()) // With sufficient space
            {
                insertLtimeList_(key); // Insert into the small ltime list
            }
            else // No sufficient space
            {
                // NOTE: ltime of the current key must be larger than all ltims maintained in the small ltime list, while we aim to maintain the smallest ltimes in EvictHeap -> so NO need to admit the key in the small ltime list

                // Do nothing
            }
        }
        else // Key has been maintained
        {
            typename SmallLtimeList::iterator ltime_list_iter = ltime_table_iter->second;
            std::ostringstream oss;
            oss << "Invalid small ltime list iterator for key " << key.getKeystr() << " in ltime lookup table";
            DEBUG_ASSERT(ltime_list_iter != small_ltime_list_.end(), oss.str());

            // Check if the key is already at the front of the small ltime list (i.e., the largest ltime = the most recent access time)
            if (ltime_list_iter != small_ltime_list_.begin())
            {
                // Place the key to the front of the small ltime list (NOTE: NOT change ltime_size_)
                small_ltime_list_.erase(ltime_list_iter);
                small_ltime_list_.push_front(key);

                // Update lookup table (NOTE: NOT change ltime_size_)
                ltime_table_iter->second = small_ltime_list_.begin();
            }
        }

        return;
    }

    template <typename KeyClass>
    void EvictHeap<KeyClass>::insertLtimeList_(const KeyClass& key)
    {
        // Insert the new key into the front of the small ltime list (i.e., the largest ltime = the most recent access time)
        small_ltime_list_.push_front(key);
        typename SmallLtimeList::iterator new_list_iter = small_ltime_list_.begin();
        ltime_size_ += key.getSize();

        // Insert into lookup table
        ltime_lookup_table_.insert(std::make_pair(key, new_list_iter));
        ltime_size_ += (key.getSize() + sizeof(typename SmallLtimeList::iterator));

        return;
    }

    template <typename KeyClass>
    size_t EvictHeap<KeyClass>::estimateSavedSize_(const KeyClass& key)
    {
        size_t saved_size = 0;

        const std::string hhd_name = CLI::getHhdName();
        if (hhd_name == REEFV1_HHD_NAME)
        {
            saved_size = Reefv1Detector::estimateObjSize(key);
        }
        else if (hhd_name == REEFV2_HHD_NAME)
        {
            saved_size = Reefv2Detector::estimateObjSize(key);
        }
        else if (hhd_name == REEFV3_HHD_NAME)
        {
            saved_size = Reefv3Detector::estimateObjSize(key);
        }
        else
        {
            std::ostringstream oss;
            oss << "Unknown heavy hitter detector name: " << hhd_name;
            DEBUG_ASSERT(false, oss.str());
        }

        return saved_size;
    }
} // namespace reef

#endif // EVICT_HEAP_H
