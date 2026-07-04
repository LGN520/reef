/*
 * Created on: 2025-07-11.
 *
 * This file defines the HH detector based on JoA'05 count-min sketch (CMS).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef CMS_DETECTOR_H
#define CMS_DETECTOR_H

#include <memory> // unique_ptr
#include <vector> // vector
#include <unordered_set> // unordered_set

#include "hhd/base_detector.h"
#include "hhd/cms/sketch_heap.h"

namespace reef
{
    template <typename KeyClass>
    class CmsDetector : public BaseDetector<KeyClass>
    {
    public:
        CmsDetector();
        CmsDetector(const size_t main_capacity_bytes, const size_t heap_capacity_bytes); // Used by ConQuest
        virtual ~CmsDetector() override;

        void clear(); // Used by ConQuest

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file

        // Used by PromSketch
        std::vector<std::vector<size_t>>& getCmsArrayRef();
        void updateSketchHeapFromKeys(const std::unordered_set<KeyClass, KeyHash>& key_set);
    private:
        const size_t main_capacity_bytes_;

        std::vector<std::vector<size_t>> cms_array_; // 2D array for CMS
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
    template <typename KeyClass>
    CmsDetector<KeyClass>::CmsDetector() : main_capacity_bytes_(CLI::getCapacityBytes() - CLI::getHeapCapacityBytes())
    {
        const size_t arraycnt = CMS_ARRAYCNT;
        const size_t width = main_capacity_bytes_ / arraycnt / sizeof(size_t);
        cms_array_.resize(arraycnt);
        for (size_t i = 0; i < arraycnt; i++)
        {
            cms_array_[i].resize(width, 0); // Initialize each row with zeros
        }

        sketch_heap_ptr_ = std::make_unique<reef::SketchHeap<KeyClass>>(CLI::getHeapCapacityBytes());
    }

    template <typename KeyClass>
    CmsDetector<KeyClass>::CmsDetector(const size_t main_capacity_bytes, const size_t heap_capacity_bytes) : main_capacity_bytes_(main_capacity_bytes)
    {
        const size_t arraycnt = CMS_ARRAYCNT;
        const size_t width = main_capacity_bytes_ / arraycnt / sizeof(size_t);
        cms_array_.resize(arraycnt);
        for (size_t i = 0; i < arraycnt; i++)
        {
            cms_array_[i].resize(width, 0); // Initialize each row with zeros
        }

        sketch_heap_ptr_ = std::make_unique<reef::SketchHeap<KeyClass>>(heap_capacity_bytes);
    }

    template <typename KeyClass>
    CmsDetector<KeyClass>::~CmsDetector()
    {
        // NOTE: sketch_heap_ptr_ will be automatically deleted when going out of scope
    }

    template <typename KeyClass>
    void CmsDetector<KeyClass>::clear()
    {
        for (size_t i = 0; i < cms_array_.size(); i++)
        {
            for (size_t j = 0; j < cms_array_[i].size(); j++)
            {
                cms_array_[i][j] = 0; // Reset each counter to zero
            }
        }

        sketch_heap_ptr_->clear(); // Clear the min heap

        return;
    }

    template <typename KeyClass>
    void CmsDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Update CMS sketch
        size_t freq = 0;
        for (size_t i = 0; i < cms_array_.size(); i++)
        {
            // Get hash value of the current row
            const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

            // Get bucket index in the current row
            const size_t bucket_index = hash_value_for_sketch % cms_array_[i].size();

            // Update frequency in the current row
            size_t& counter_ref = cms_array_[i][bucket_index];
            counter_ref += weight;

            // Also estimate the frequency with the smallest counter
            if (i == 0 || counter_ref < freq)
            {
                freq = counter_ref;
            }
        }

        // Update sketch heap with the key and freq
        sketch_heap_ptr_->updateOrInsert(*keyptr, freq);
        return;
    }

    template <typename KeyClass>
    void CmsDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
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
    size_t CmsDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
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
            // Lookup the key in the CMS array
            for (size_t i = 0; i < cms_array_.size(); i++)
            {
                // Get hash value of the current row
                const uint64_t hash_value_for_sketch = keyptr->hash(CLI::getRoundIdx() + i);

                // Get bucket index in the current row
                const size_t bucket_index = hash_value_for_sketch % cms_array_[i].size();

                // Update frequency with the smallest counter
                if (i == 0 || cms_array_[i][bucket_index] < freq)
                {
                    freq = cms_array_[i][bucket_index];
                }
            }
        }

        return freq;
    }

    template <typename KeyClass>
    size_t CmsDetector<KeyClass>::getMemoryUsage() const
    {
        // main_capacity_bytes_ is used for CMS array
        return main_capacity_bytes_ + sketch_heap_ptr_->getSize();
    }

    template <typename KeyClass>
    void CmsDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        Logger::dumpErrorMsg("CmsDetector::serialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    void CmsDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        Logger::dumpErrorMsg("CmsDetector::deserialize is not implemented yet");
        exit(1);
    }

    template <typename KeyClass>
    std::vector<std::vector<size_t>>& CmsDetector<KeyClass>::getCmsArrayRef()
    {
        return cms_array_;
    }

    template <typename KeyClass>
    void CmsDetector<KeyClass>::updateSketchHeapFromKeys(const std::unordered_set<KeyClass, KeyHash>& key_set)
    {
        DEBUG_ASSERT(sketch_heap_ptr_ != nullptr, "sketch_heap_ptr_ should not be null");

        // Enumerate key_set, invoke SketchHeap::updateOrInsert for each key
        for (const auto& key : key_set)
        {
            // Get freq (lookup time is unused, just use 0)
            size_t freq = getFreq(key, 0);

            // Update sketch heap
            sketch_heap_ptr_->updateOrInsert(key, freq);
        }
    }
} // namespace reef

#endif // CMS_DETECTOR_H
