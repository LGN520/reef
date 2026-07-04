/*
 * Created on: 2025-07-17.
 *
 * This file defines the HH detector based on ICNP'21 dSketch.
 * 
 * NOTE: as dSketch is a keyless sketch, we follow CMS and HeavyKeeper to associate it with a min heap for top-k queries.
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef DSKETCH_DETECTOR_H
#define DSKETCH_DETECTOR_H

#include <memory> // unique_ptr
#include <vector> // vector

#include "hhd/base_detector.h"
#include "hhd/cms/sketch_heap.h"

namespace reef
{
    template <typename KeyClass>
    class DsketchDetector : public BaseDetector<KeyClass>
    {
    public:
        DsketchDetector();
        virtual ~DsketchDetector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        struct Slot
        {
        public:
            Slot();
            ~Slot();

            size_t freq;
            size_t timestamp_usec;
        };

        const size_t main_capacity_bytes_;

        std::vector<std::vector<Slot>> dsketch_array_; // 2D array for dSketch
        std::unique_ptr<reef::SketchHeap<KeyClass>> sketch_heap_ptr_;
    };
} // namespace reef

#include <sstream> // ostringstream
#include <string> // string

#include "global/cli.h"
#include "global/defines.h"
#include "utils/logger.h"

namespace reef
{
    // struct Slot

    template <typename KeyClass>
    DsketchDetector<KeyClass>::Slot::Slot() : freq(0), timestamp_usec(0)
    {
    }

    template <typename KeyClass>
    DsketchDetector<KeyClass>::Slot::~Slot()
    {
        // No dynamic memory allocation, so nothing to delete
    }

    // class DsketchDetector

    template <typename KeyClass>
    DsketchDetector<KeyClass>::DsketchDetector() : main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getHeapCapacityBytes())
    {
        const size_t arraycnt = DSKETCH_ARRAYCNT;
        const size_t width = main_capacity_bytes_ / arraycnt / sizeof(Slot);
        dsketch_array_.resize(arraycnt);
        for (size_t i = 0; i < arraycnt; i++)
        {
            dsketch_array_[i].resize(width, Slot()); // Initialize each row with empty slots
        }

        sketch_heap_ptr_ = std::make_unique<reef::SketchHeap<KeyClass>>(CLI::getHeapCapacityBytes());
    }

    template <typename KeyClass>
    DsketchDetector<KeyClass>::~DsketchDetector()
    {
        // NOTE: sketch_heap_ptr_ will be automatically deleted when going out of scope
    }

    template <typename KeyClass>
    void DsketchDetector<KeyClass>::update(const ItemVariant& item_variant)
    {
        // Get specific item from item_variant
        const Item<KeyClass> *item_ptr = std::get_if<Item<KeyClass>>(&item_variant);
        if (item_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the item of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Get key variant and weight from item_ptr
        SingleKeyVariant key_variant;
        item_ptr->getKey(key_variant);
        size_t weight = item_ptr->getWeight();
        size_t current_time_usec = item_ptr->getTimestampUsec();

        // Get specific key from key_variant
        const KeyClass *keyptr = std::get_if<KeyClass>(&key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from item_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Update min weight in base detector
        this->updateMinWeight_(weight);

        // Update dSketch
        size_t freq = 0;
        for (size_t i = 0; i < dsketch_array_.size(); i++)
        {
            // Get hash value of the current row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

            // Get bucket index in the current row
            const size_t bucket_index = hash_value_for_sketch % dsketch_array_[i].size();

            // Get current slot
            Slot& slot_ref = dsketch_array_[i][bucket_index];

            // Calculate delta time
            size_t delta_time_usec = 0;
            if (current_time_usec >= slot_ref.timestamp_usec)
            {
                delta_time_usec = current_time_usec - slot_ref.timestamp_usec;
            }

            // Decaying if necessary
            if (delta_time_usec > 0)
            {
                if (delta_time_usec >= CLI::getRecentInterval()) // Time decaying
                {
                    // Garbage collection
                    slot_ref.freq = 0;
                }
                else // Approximate exponential decaying (SIGCOMM'20 poster)
                {
                    // AED
                    const size_t spanidx = delta_time_usec / DSKETCH_AED_UNITSPAN;
                    slot_ref.freq = (slot_ref.freq >> spanidx);
                }
            }

            // Update freq counter
            slot_ref.freq += weight;

            // Update timestamp counter
            slot_ref.timestamp_usec = current_time_usec;

            if (i == 0 || slot_ref.freq < freq)
            {
                freq = slot_ref.freq; // Update freq with the smallest counter
            }
        }

        // Update sketch heap with the key and freq
        sketch_heap_ptr_->updateOrInsert(*keyptr, freq);
        return;
    }

    template <typename KeyClass>
    void DsketchDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: SpS does not explicitly consider lookup timestamp for top-k queries
        UNUSED(lookup_time);

        std::vector<KeyClass>* topk_objects_ptr = std::get_if<std::vector<KeyClass>>(&multi_key_variant_ref);
        if (topk_objects_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key vector of KeyClass " << typeid(KeyClass).name() << " from multi_key_variant_ref";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        std::vector<KeyClass>& topk_objects_ref = *topk_objects_ptr;
        topk_objects_ref.clear();

        KeySet<KeyClass>* key_set_ptr = std::get_if<KeySet<KeyClass>>(&key_set_variant_ref);
        if (key_set_ptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key set of KeyClass " << typeid(KeyClass).name() << " from key_set_variant_ref";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        KeySet<KeyClass>& key_set_ref = *key_set_ptr;
        key_set_ref.clear();

        // Push top-k objects into the vector and key set
        std::vector<KeyClass> tmp_topk_objects;
        sketch_heap_ptr_->getTopK(k, tmp_topk_objects); // Consider keys if with equal freqs
        for (size_t i = 0; i < tmp_topk_objects.size(); i++)
        {
            if (is_perf_test || (sketch_heap_ptr_->getFreq(tmp_topk_objects[i]) > this->min_weight_))
            {
                topk_objects_ref.push_back(tmp_topk_objects[i]);
            }
        }
        for (size_t i = 0; i < topk_objects_ref.size(); i++)
        {
            key_set_ref.insert(topk_objects_ref[i]);
        }

        DEBUG_ASSERT(topk_objects_ref.size() <= k, "Top-k objects size exceeds k");
        
        return;
    }

    template <typename KeyClass>
    size_t DsketchDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        // NOTE: SpS does not explicitly consider lookup timestamp for point queries
        UNUSED(lookup_time);

        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }
        
        // Check if key exists in the sketch heap
        size_t freq = sketch_heap_ptr_->getFreq(*keyptr);
        if (freq == 0) // Key not exist in the sketch heap
        {
            // Lookup the key in the dSketch
            for (size_t i = 0; i < dsketch_array_.size(); i++)
            {
                // Get hash value of the current row
                const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

                // Get bucket index in the current row
                const size_t bucket_index = hash_value_for_sketch % dsketch_array_[i].size();

                // Update frequency with the smallest counter
                if (i == 0 || dsketch_array_[i][bucket_index].freq < freq)
                {
                    freq = dsketch_array_[i][bucket_index].freq;
                }
            }
        }

        return freq;
    }

    template <typename KeyClass>
    size_t DsketchDetector<KeyClass>::getMemoryUsage() const
    {
        // main_capacity_bytes_ is used for dSketch array
        return main_capacity_bytes_ + sketch_heap_ptr_->getSize();
    }

    template <typename KeyClass>
    void DsketchDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("DsketchDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void DsketchDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("DsketchDetector::deserialize is not implemented yet");
        exit(1);
    }
} // namespace reef

#endif // DSKETCH_DETECTOR_H
