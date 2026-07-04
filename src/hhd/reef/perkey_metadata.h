/*
 * Created on: 2025-06-15.
 *
 * This file defines per-key metadata tracked for Reef detectors.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef PERKEY_METADATA_H
#define PERKEY_METADATA_H

#include <cstddef> // size_t

namespace reef
{
    class PerkeyMetadata
    {
    public:
        PerkeyMetadata();
        PerkeyMetadata(const size_t global_itemcnt, const size_t avg_interarrival_time, const size_t last_time, const double avg_weight);
        PerkeyMetadata(const PerkeyMetadata& other);
        ~PerkeyMetadata();

        bool isEmpty() const; // Check if the metadata is empty

        void update(const size_t weight, const size_t current_time);
        void update(const PerkeyMetadata& other);
        size_t getRecentFrequency(const size_t lookup_time) const;
        size_t getLastTime() const;
        size_t getWeightSum() const;

        static size_t getSize(); // Get size of the metadata (in units of bytes)

        const PerkeyMetadata& operator=(const PerkeyMetadata& other);
    private:
        size_t global_itemcnt_; // Global item count of the key, which a dual form of global (weighted) frequency (NOTE: just to avoid prevision issue of double-type division operations)
        size_t avg_interarrival_time_; // Average inter-arrival time of the key
        size_t last_time_; // Last access time of the key
        double avg_weight_; // Average weight for each item of the key (NOTE: ONLY used for weighted HH detection)
    };
} // namespace reef

namespace reef
{
    inline bool PerkeyMetadata::isEmpty() const
    {
        return global_itemcnt_ == 0;
    }

} // namespace reef

#endif // PERKEY_METADATA_H
