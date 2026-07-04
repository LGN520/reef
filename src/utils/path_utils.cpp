#include "utils/path_utils.h"

#include <regex> // regex, smatch, regex_search
#include <sstream> // ostringstream

#include <boost/filesystem.hpp>

#include "global/cli.h"
#include "global/profile.h"
#include "utils/logger.h"

namespace reef
{
    // Check paths

    bool PathUtils::isFileExist(const std::string& filepath)
    {
        return isPathExist_(filepath, true, true);
    }

    bool PathUtils::isDirExist(const std::string& dirpath)
    {
        return isPathExist_(dirpath, false, true);
    }

    void PathUtils::checkFileExist(const std::string& filepath)
    {
        isPathExist_(filepath, true, false);
        return;
    }

    void PathUtils::checkDirExist(const std::string& dirpath)
    {
        isPathExist_(dirpath, false, false);
        return;
    }

    // Walk paths

    void PathUtils::listAllFiles(const std::string& dirpath, std::vector<std::string>& filepaths)
    {
        // Check if the directory exists
        checkDirExist(dirpath);

        filepaths.clear();

        // Iterate through the directory and sub-directories to collect file paths
        // NOTE: recursive_directory_iterator will traverse all sub-directories recursively, while directory_iterator will only traverse the current directory
        boost::filesystem::path boost_dirpath(dirpath);
        const boost::filesystem::recursive_directory_iterator end_iter; // Default recursive_directory_iterator is a sentinel
        for (boost::filesystem::recursive_directory_iterator cur_iter(boost_dirpath); cur_iter != end_iter; cur_iter++)
        {
            if (boost::filesystem::is_regular_file(cur_iter->status())) // Check if it is a regular file
            {
                filepaths.push_back(cur_iter->path().string());
            }
        }

        return;
    }

    // Match paths

    bool PathUtils::isFileTypeMatch(const std::string& filepath, const std::string& file_type)
    {
        // Check if the file exists
        checkFileExist(filepath);

        // Get the type of the given file
        const size_t type_len = file_type.length();
        if (filepath.length() < type_len)
        {
            return false; // Filepath is shorter than the file type
        }
        const std::string cur_type = filepath.substr(filepath.length() - type_len, type_len);

        // Check if the filepath ends with the specified file type
        if (cur_type == file_type)
        {
            return true;
        }

        return false;
    }

    // Extract path number
    
    bool PathUtils::hasTraceFilenum(const std::string& filepath)
    {
        // Use regex to match digits before any extension, e.g., .pcap, .csv, and .spmf
        std::regex num_regex(R"((\d+)\.[a-zA-Z0-9]+$)");
        std::smatch match;

        // Match by regular expression
        // NOTE: match[0] is entire matched substring, e.g., 1.pcap for univ1_pt1.pcap; while match[1] is the first matched group, e.g., 1 for univ1_pt1.pcap
        bool is_match = std::regex_search(filepath, match, num_regex) && match.size() > 1;
        return is_match;
    }

    size_t PathUtils::extractTraceFilenum(const std::string& filepath)
    {
        // Use regex to match digits before any extension, e.g., .pcap, .csv, and .spmf
        std::regex num_regex(R"((\d+)\.[a-zA-Z0-9]+$)");
        std::smatch match;

        // Match by regular expression
        // NOTE: match[0] is entire matched substring, e.g., 1.pcap for univ1_pt1.pcap; while match[1] is the first matched group, e.g., 1 for univ1_pt1.pcap
        if (std::regex_search(filepath, match, num_regex) && match.size() > 1)
        {
            return std::stoull(match[1].str());
        }
        else
        {
            std::ostringstream oss;
            oss << "failed to extract trace file number from trace file " << filepath;
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // NOTE: never arrive here
        return 0;
    }

    // Create paths

    void PathUtils::getDirectoryPath(const std::string& filepath, std::string& dirpath_ref)
    {
        // Get directory path from the given filepath
        boost::filesystem::path boost_filepath(filepath);
        boost::filesystem::path boost_dirpath = boost_filepath.parent_path();

        // Convert to string and return
        dirpath_ref = boost_dirpath.string();
        return;
    }

    void PathUtils::createDirectoryIfNot(const std::string& dirpath)
    {
        // Check if the directory already exists
        boost::filesystem::path boost_dirpath(dirpath);
        if (boost::filesystem::exists(boost_dirpath))
        {
            if (!boost::filesystem::is_directory(boost_dirpath))
            {
                std::ostringstream oss;
                oss << "Path " << boost_dirpath.string() << " exists but not a directory!";
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }
            return; // Directory already exists, no need to create
        }

        // Create the directory
        boost::system::error_code boost_errcode;
        boost::filesystem::create_directories(boost_dirpath, boost_errcode);
        if (bool(boost_errcode)) // boost_errcode.m_val != 0
        {
            std::ostringstream oss;
            oss << "Failed to create directory " << boost_dirpath.string() << " (error code: " << boost_errcode.value() << "; error msg: " << boost_errcode.message() << ") !";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        return;
    }

    // Assemble paths for groundtruth

    void PathUtils::getGlobalGroundtruthFilepath(std::string& filepath_ref)
    {
        std::ostringstream oss;
        oss << Profile::getOutputDirpath() << "/";
        // oss << "round" << CLI::getRoundIdx() << "/";
        oss << "global_groundtruth/";
        oss << CLI::getTraceName() << "_" << CLI::getTraceKeyType() << "/";
        oss << "global.gt";
        filepath_ref = oss.str();
        return;
    }

    void PathUtils::getRecentGroundtruthDirpath(std::string& dirpath_ref)
    {
        getRecentGroundtruthDirpath(dirpath_ref, CLI::getRecentInterval(), CLI::getLookupPeriod(), CLI::getLookupPeriodCount());
        return;
    }

    void PathUtils::getRecentGroundtruthDirpath(std::string& dirpath_ref, const size_t recent_interval, const size_t lookup_period, const size_t lookup_period_count)
    {
        std::ostringstream oss;
        oss << Profile::getOutputDirpath() << "/";
        // oss << "round" << CLI::getRoundIdx() << "/";
        oss << "recent_groundtruth/";
        oss << CLI::getTraceName() << "_" << CLI::getTraceKeyType() << "_interval" << std::to_string(recent_interval) << "_period" << std::to_string(lookup_period) << "_pcnt" << std::to_string(lookup_period_count);
        dirpath_ref = oss.str();
        return;
    }

    void PathUtils::getRecentGroundtruthFilepaths(std::vector<std::string>& filepath_vec_ref)
    {
        getRecentGroundtruthFilepaths(filepath_vec_ref, CLI::getRecentInterval(), CLI::getLookupPeriod(), CLI::getLookupPeriodCount());
        return;
    }

    void PathUtils::getRecentGroundtruthFilepaths(std::vector<std::string>& filepath_vec_ref, const size_t recent_interval, const size_t lookup_period, const size_t lookup_period_count)
    {
        std::string dirpath;
        getRecentGroundtruthDirpath(dirpath, recent_interval, lookup_period, lookup_period_count);

        filepath_vec_ref.clear();
        filepath_vec_ref.reserve(lookup_period_count);

        for (size_t period_idx = 0; period_idx < lookup_period_count; period_idx++)
        {
            std::ostringstream oss;
            oss << dirpath << "/";
            oss << "recent.pidx" << period_idx << ".gt";
            filepath_vec_ref.push_back(oss.str());
        }
        
        return;
    }

    // Assemble paths for trace analysis

    void PathUtils::getTraceAnalysisDirpath(std::string& dirpath_ref)
    {
        std::ostringstream oss;
        oss << Profile::getOutputDirpath() << "/";
        oss << "trace_analysis/";
        oss << CLI::getTraceName() << "_" << CLI::getTraceKeyType() << "_interval" << std::to_string(CLI::getRecentInterval()) << "_period" << std::to_string(CLI::getLookupPeriod()) << "_pcnt" << std::to_string(CLI::getLookupPeriodCount());
        dirpath_ref = oss.str();
        return;
    }

    void PathUtils::getTraceAnalysisRfreqDistFilepath(std::string& filepath_ref)
    {
        std::string dirpath = "";
        getTraceAnalysisDirpath(dirpath);

        std::ostringstream oss;
        oss << dirpath << "/";
        oss << "/rfreq_dist.txt";
        filepath_ref = oss.str();
        
        return;
    }

    void PathUtils::getTraceAnalysisIatDistFilepath(std::string& filepath_ref)
    {
        std::string dirpath = "";
        getTraceAnalysisDirpath(dirpath);

        std::ostringstream oss;
        oss << dirpath << "/";
        oss << "/iat_dist.txt";
        filepath_ref = oss.str();

        return;
    }

    void PathUtils::getTraceAnalysisOhhDistFilepath(std::string& filepath_ref)
    {
        std::string dirpath = "";
        getTraceAnalysisDirpath(dirpath);

        std::ostringstream oss;
        oss << dirpath << "/";
        oss << "/ohh_dist.txt";
        filepath_ref = oss.str();

        return;
    }

    bool PathUtils::isPathExist_(const std::string& path, const bool& is_file, const bool& is_silent)
    {
        // Get boost::file_status
        boost::filesystem::path boost_path(path);
        boost::system::error_code boost_errcode;
        boost::filesystem::file_status boost_pathstatus = boost::filesystem::status(boost_path, boost_errcode);

        // An error occurs
        bool is_error = bool(boost_errcode); // boost_errcode.m_val != 0
        if (is_error && boost_errcode.value() != ENOENT)
        {
            std::ostringstream oss;
            oss << "Failed to check status of file " << path << " (error code: " << boost_errcode.value() << "; error msg: " << boost_errcode.message() << ") !";
            Logger::dumpErrorMsg(oss.str());
            exit(1);
        }

        // File not exist
        if (!boost::filesystem::exists(boost_pathstatus))
        {
            if (!is_silent)
            {
                std::ostringstream oss;
                oss << path << " does not exist!";
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }
            return false;
        }

        // Judge file or directory
        if (is_file) // Should be a regular file
        {
            if (boost::filesystem::is_directory(boost_pathstatus))
            {
                std::ostringstream oss;
                oss << path << " is a directory!";
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }
        }
        else // Should be a directory
        {
            if (boost::filesystem::is_regular_file(boost_pathstatus))
            {
                std::ostringstream oss;
                oss << path << " is a regular file!";
                Logger::dumpErrorMsg(oss.str());
                exit(1);
            }
        }

        return true;
    }
};
