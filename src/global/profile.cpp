#include "global/profile.h"

#include <assert.h> // assert
#include <fstream> // ifstream
#include <sstream> // ostringstream

#include "utils/logger.h"
#include "utils/path_utils.h"

namespace reef
{
    // Key strings in the profile JSON file
    const std::string Profile::LIBRARY_DIRPATH_KEYSTR("library_dirpath");
    const std::string Profile::OUTPUT_DIRPATH_KEYSTR("output_dirpath");
    const std::string Profile::TRACE_DIRPATH_KEYSTR("trace_dirpath");

    std::string Profile::library_dirpath_("lib");
    std::string Profile::output_dirpath_("output");
    std::string Profile::trace_dirpath_("data");

    bool Profile::is_valid_ = false; // Whether the profile is valid
    std::string Profile::profile_filepath_("profile.json");
    boost::json::object Profile::json_object_;

    // Entry point to load the profile JSON file
    void Profile::loadJson(const std::string& profile_filepath)
    {
        if (!is_valid_)
        {
            // Check file existence
            PathUtils::checkFileExist(profile_filepath);

            profile_filepath_ = profile_filepath;
            std::ostringstream oss;
            oss << "Loading profile from " << profile_filepath_;
            Logger::dumpInfoMsg(oss.str());

            // Load JSON file to update json_object_
            parseJsonFile_(profile_filepath_);

            // Overwrite default values of profiles if any
            boost::json::key_value_pair* kv_ptr = NULL;
            kv_ptr = find_(LIBRARY_DIRPATH_KEYSTR);
            if (kv_ptr != NULL)
            {
                library_dirpath_ = std::string(kv_ptr->value().get_string().c_str());
            }
            kv_ptr = find_(OUTPUT_DIRPATH_KEYSTR);
            if (kv_ptr != NULL)
            {
                output_dirpath_ = std::string(kv_ptr->value().get_string().c_str());
            }
            kv_ptr = find_(TRACE_DIRPATH_KEYSTR);
            if (kv_ptr != NULL)
            {
                trace_dirpath_ = std::string(kv_ptr->value().get_string().c_str());
            }

            is_valid_ = true;
        } // if (!is_valid_)

        return;
    }

    // Getters for the profile settings

    std::string Profile::getLibraryDirpath()
    {
        checkIsValid_();
        return library_dirpath_;
    }

    std::string Profile::getOutputDirpath()
    {
        checkIsValid_();
        return output_dirpath_;
    }

    std::string Profile::getTraceDirpath()
    {
        checkIsValid_();
        return trace_dirpath_;
    }

    // Helper functions

    void Profile::parseJsonFile_(const std::string& profile_filepath)
    {
        // Open a binary file and not eat whitespaces
        std::ifstream ifs(profile_filepath, std::ios::binary);
        ifs.unsetf(std::ios::skipws);

        // Get file size
        ifs.seekg(0, std::ios::end); // Set the current position to the end of the file
        std::ifstream::pos_type filesize = ifs.tellg(); // Get the current position (i.e., the file size)
        ifs.seekg(0, std::ios::beg); // Set the current position to the beginning of the file

        // Read all bytes of the json file
        std::vector<char> bytes;
        //ifs.read(bytes, filesize); // read only supports char array instead of vector
        bytes.reserve(int(filesize));
        bytes.insert(bytes.begin(), std::istream_iterator<char>(ifs), std::istream_iterator<char>());

        // Parse the bytes
        boost::json::stream_parser boost_json_parser;
        boost::json::error_code boost_json_errcode;
        boost_json_parser.write(bytes.data(), filesize, boost_json_errcode);
        bool is_error = bool(boost_json_errcode);
        if (is_error)
        {
            Logger::dumpErrorMsg(boost_json_errcode.message());
            exit(1);
        }

        // Finish byte parsing
        boost_json_parser.finish(boost_json_errcode);
        is_error = bool(boost_json_errcode);
        if (is_error)
        {
            Logger::dumpErrorMsg(boost_json_errcode.message());
            exit(1);
        }

        // Get the json object
        boost::json::value boost_json_value = boost_json_parser.release();
        assert(boost_json_value.kind() == boost::json::kind::object);
        json_object_ = boost_json_value.get_object();
        return;
    }

    boost::json::key_value_pair* Profile::find_(const std::string& key)
    {
        boost::json::key_value_pair* kv_ptr = json_object_.find(key);
        if (kv_ptr == NULL)
        {
            std::ostringstream oss;
            oss << "No json entry for " << key << " -> use default setting";
            Logger::dumpWarnMsg(oss.str());
        }
        return kv_ptr;
    }

    void Profile::checkIsValid_()
    {
        DEBUG_ASSERT(is_valid_, "Invalid profile (json file has not been loaded)!");
        return;
    }
} // namespace reef
