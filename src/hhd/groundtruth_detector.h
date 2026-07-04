/*
 * Created on: 2025-06-05.
 *
 * This file defines the HH detector for groundtruth (without capacity limitation).
 *
 * Copyright (C) Siyuan Sheng.
 * All rights reserved.
 */

#ifndef GROUNDTRUTH_DETECTOR_H
#define GROUNDTRUTH_DETECTOR_H

#include <functional> // greater
#include <map> // multimap

#include "hhd/base_detector.h"
#include "utils/unordered_map.h"

namespace reef
{
    template <typename KeyClass>
    class GroundtruthDetector : public BaseDetector<KeyClass>
    {
    public:
        GroundtruthDetector();
        virtual ~GroundtruthDetector() override;

        virtual void update(const ItemVariant& item_variant) override; // Update for each input item

        virtual void getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const override; // Get top-k objects
        virtual size_t getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const override; // Get (weighted) frequency of a key (a single instance for global; multiple instances for recent)

        virtual size_t getMemoryUsage() const override; // Get memory usage (in units of bytes)

        virtual void serialize(const std::string& filepath) const override; // Serialize the detector to a file
        virtual void deserialize(const std::string& filepath) override; // Deserialize the detector from a file
    private:
        typedef std::multimap<size_t, KeyClass, std::greater<size_t>> SortedMap; // Use a multimap <global/recent (weighted) frequency, key> as a max heap (descending order based on linked tree)
        typedef reef::UnorderedMap<KeyClass, typename SortedMap::iterator, KeyHash> LookupTable; // Lookup table for keys on heap

        // Maintain groundtruth
        LookupTable lookup_table_;
        SortedMap sorted_map_; // unused (NOT count into memory usage)

        size_t size_; // Memory usage (in units of bytes)
    };
} // namespace reef

#include <algorithm> // sort
#include <fstream> // ofstream, ifstream
#include <sstream> // ostringstream
#include <string> // string
#include <utility> // pair and make_pair

#include "global/cli.h"
#include "utils/logger.h"
#include "utils/macro.h"
#include "utils/compare_utils.h"
#include "utils/path_utils.h"

namespace reef
{
    template <typename KeyClass>
    GroundtruthDetector<KeyClass>::GroundtruthDetector()
    {
        lookup_table_.clear();
        sorted_map_.clear();

        size_ = 0;
    }

    template <typename KeyClass>
    GroundtruthDetector<KeyClass>::~GroundtruthDetector() {}

    template <typename KeyClass>
    void GroundtruthDetector<KeyClass>::update(const ItemVariant& item_variant)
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

        // Get key variant and weight from the item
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

        // Update the lookup table and sorted map
        typename LookupTable::Iterator lookup_table_iter = lookup_table_.find(*keyptr);
        if (lookup_table_iter != lookup_table_.end())
        {
            // Key already exists, update its weight (NOT change size_)
            typename SortedMap::iterator sorted_map_iter = lookup_table_iter->second;
            size_t old_weight = sorted_map_iter->first;
            sorted_map_.erase(sorted_map_iter);
            lookup_table_iter->second = sorted_map_.insert(std::make_pair(old_weight + weight, *keyptr));
        }
        else
        {
            // Key does not exist, insert a new entry
            typename SortedMap::iterator sorted_map_iter = sorted_map_.insert(std::make_pair(weight, *keyptr));
            lookup_table_.insert(std::make_pair(*keyptr, sorted_map_iter));

            // Update size_ (NOT count sorted_map_)
            // size_ += (sizeof(size_t) + keyptr->getSize());
            // size_ += (keyptr->getSize() + sizeof(typename SortedMap::iterator));
            size_ += (sizeof(size_t) + keyptr->getSize());
        }

        return;
    }

    template <typename KeyClass>
    void GroundtruthDetector<KeyClass>::getTopK(size_t k, MultiKeyVariant& multi_key_variant_ref, KeySetVariant& key_set_variant_ref, const size_t lookup_time, const bool is_perf_test) const
    {
        // NOTE: groundtruth detector maintains an individual instance for each recent interval, so all items tracked by this instance must belong to the corresponding recent interval (NO need to use lookup timestamp for lookup)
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

        // Sort all tracked objects (descending order by rfreq; consider keys if with equal rfreqs)
        std::vector<std::pair<KeyClass, size_t>> key_rfreq_vec;
        key_rfreq_vec.reserve(sorted_map_.size());
        for (typename SortedMap::const_iterator sorted_map_const_iter = sorted_map_.cbegin(); sorted_map_const_iter != sorted_map_.cend(); sorted_map_const_iter++)
        {
            key_rfreq_vec.push_back(std::make_pair(sorted_map_const_iter->second, sorted_map_const_iter->first));
        }
        std::sort(key_rfreq_vec.begin(), key_rfreq_vec.end(), KeyIntGreater<KeyClass, size_t>());
            
        // Push top-k objects into the vector and key set
        size_t count = 0;
        for (size_t i = 0; i < key_rfreq_vec.size() && count < k; i++, count++)
        {
            if (is_perf_test || (key_rfreq_vec[i].second > this->min_weight_))
            {
#ifdef ENABLE_DEBUG
                // Debug information
                size_t tmp_latest_rfreq = key_rfreq_vec[i].second;
                std::ostringstream oss;
                oss << key_rfreq_vec[i].first.getKeystr() << " latest rfreq is " << tmp_latest_rfreq << " in GroundtruthDetector::getTopk()";
                Logger::dumpNormalMsg(oss.str());
#endif

                topk_objects_ref.push_back(key_rfreq_vec[i].first);
                key_set_ref.insert(key_rfreq_vec[i].first);
            }
        }

        return;
    }
    
    template <typename KeyClass>
    size_t GroundtruthDetector<KeyClass>::getFreq(const SingleKeyVariant& single_key_variant, const size_t lookup_time) const
    {
        // NOTE: groundtruth detector maintains an individual instance for each recent interval, so all items tracked by this instance must belong to the corresponding recent interval (NO need to use lookup timestamp for lookup)
        UNUSED(lookup_time);

        const KeyClass *keyptr = std::get_if<KeyClass>(&single_key_variant);
        if (keyptr == nullptr)
        {
            std::ostringstream oss;
            oss << "Failed to get the key of KeyClass " << typeid(KeyClass).name() << " from single_key_variant";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        typename LookupTable::ConstIterator lookup_table_const_iter = lookup_table_.find(*keyptr);
        if (lookup_table_const_iter != lookup_table_.cend())
        {
            // Key exists, return its frequency
            typename SortedMap::const_iterator sorted_map_const_iter = lookup_table_const_iter->second;
            DEBUG_ASSERT(sorted_map_const_iter != sorted_map_.cend(), "sorted_map_const_iter should not be end");

#ifdef ENABLE_DEBUG
            std::ostringstream oss;
            oss << "sorted_map_const_iter->second " << sorted_map_const_iter->second.getKeystr() << " != *keyptr " << keyptr->getKeystr();
            DEBUG_ASSERT(sorted_map_const_iter->second == *keyptr, oss.str());
            
            oss.clear();
            oss.str("");
            oss << keyptr->getKeystr() << " latest rfreq is " << sorted_map_const_iter->first << " in GroundtruthDetector::getFreq()";
            Logger::dumpNormalMsg(oss.str());
#endif

            return sorted_map_const_iter->first;
        }
        else
        {
            // NOTE: key should exist, as we always estimate the frequencies of top-k objects in groundtruth for evaluation
            std::ostringstream oss;
            oss << "Key " << keyptr->getKeystr() << " does not exist in the groundtruth detector for KeyClass " << typeid(KeyClass).name();
            Logger::dumpWarnMsg(oss.str());

            // Key does not exist, return 0
            return 0;
        }
    }

    template <typename KeyClass>
    size_t GroundtruthDetector<KeyClass>::getMemoryUsage() const
    {
        return size_;
    }

    template <typename KeyClass>
    void GroundtruthDetector<KeyClass>::serialize(const std::string& filepath) const
    {
        // Make sure that file does not exist
        bool is_file_exist = PathUtils::isFileExist(filepath);
        if (is_file_exist)
        {
            std::ostringstream oss;
            oss << "File " << filepath << " already exists, please remove it first";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Create the directory if not exist
        std::string dirpath;
        PathUtils::getDirectoryPath(filepath, dirpath);
        PathUtils::createDirectoryIfNot(dirpath);

        // Open the file in binary mode
        std::ofstream ofs(filepath, std::ios::binary);
        if (!ofs.is_open())
        {
            std::ostringstream oss;
            oss << "Failed to open file " << filepath << " for serialization";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Serialize min freq
        DEBUG_ASSERT(this->min_weight_ > 0, "Min weight should be positive");
        ofs.write(reinterpret_cast<const char*>(&this->min_weight_), sizeof(size_t));

        // Serialize the sorted map
        size_t object_count = sorted_map_.size();
        ofs.write(reinterpret_cast<const char*>(&object_count), sizeof(size_t));
        for (typename SortedMap::const_iterator const_iter = sorted_map_.cbegin(); const_iter != sorted_map_.cend(); const_iter++)
        {
            // Write the (weighted) frequency and key
            size_t frequency = const_iter->first;
            const KeyClass& key = const_iter->second;

            ofs.write(reinterpret_cast<const char*>(&frequency), sizeof(size_t));
            key.serialize(ofs);
        }
        DEBUG_ASSERT(ofs.good(), "Output file stream should be good after serialization");

        // NOTE: NO need to serialize the lookup table, as it is derived from the sorted map
        
        ofs.close();

        std::ostringstream oss;
        oss << "Serialize " << object_count << " groundtruth objects to file " << filepath << " for KeyClass " << typeid(KeyClass).name();
        DEBUG_INFO(oss.str());

        return;
    }

    template <typename KeyClass>
    void GroundtruthDetector<KeyClass>::deserialize(const std::string& filepath)
    {
        // Make sure that file exists
        PathUtils::checkFileExist(filepath);

        // Open the file in binary mode
        std::ifstream ifs(filepath, std::ios::binary);
        if (!ifs.is_open())
        {
            std::ostringstream oss;
            oss << "Failed to open file " << filepath << " for deserialization";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // Deserialize min freq
        ifs.read(reinterpret_cast<char*>(&this->min_weight_), sizeof(size_t));
        DEBUG_ASSERT(ifs.gcount() == sizeof(size_t), "Failed to read min_weight from input file stream");
        DEBUG_ASSERT(this->min_weight_ > 0, "Min weight should be positive");

        // Deserialize the sorted map
        size_t object_count = 0;
        ifs.read(reinterpret_cast<char*>(&object_count), sizeof(size_t));
        DEBUG_ASSERT(ifs.gcount() == sizeof(size_t), "Failed to read object_count from input file stream");
        for (size_t i = 0; i < object_count; i++)
        {
            // Read the (weighted) frequency and key
            size_t frequency = 0;
            ifs.read(reinterpret_cast<char*>(&frequency), sizeof(size_t));
            DEBUG_ASSERT(ifs.gcount() == sizeof(size_t), "Failed to read frequency from input file stream");

            KeyClass key;
            key.deserialize(ifs);

            // Insert the key into the sorted map and lookup table
            typename SortedMap::iterator sorted_map_iter = sorted_map_.insert(std::make_pair(frequency, key));
            lookup_table_.insert(std::make_pair(key, sorted_map_iter));

            // Update size_ (NOT count sorted_map_)
            // size_ += (sizeof(size_t) + key.getSize());
            // size_ += (key.getSize() + sizeof(typename SortedMap::iterator));
            size_ += (sizeof(size_t) + key.getSize());
        }

        // NOTE: NOT check eof() here, as ifs will only set eof flag for one more read after reading all content
        //DEBUG_ASSERT(ifs.eof(), "Input file stream should be at the end after deserialization");

        ifs.close();

        std::ostringstream oss;
        oss << "Deserialize " << object_count << " groundtruth objects from file " << filepath << " for KeyClass " << typeid(KeyClass).name();
        DEBUG_INFO(oss.str());

        return;
    }
} // namespace reef

#endif // GROUNDTRUTH_DETECTOR_H
