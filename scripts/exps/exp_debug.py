#!/usr/bin/env python3
# exp_debug: test for debugging

from ..common import *
from .exp_util import *

recent_interval = 20 * Common.US_PERSECOND
dynamic_intervals = [10 * Common.US_PERSECOND, 30 * Common.US_PERSECOND]
test_cli_settings = {
    "arrival_distribution": "poisson",
    "buffer_capacity_bytes": 100 * 1024, # 100 KiB
    "capacity_bytes": 1 * 1024 * 1024, # 1 MiB
    "dynamic_intervals": "{} {}".format(dynamic_intervals[0], dynamic_intervals[1]),
    "gamma": 1,
    "hash_name": "mmh3",
    "heap_perkey_bytes": 100, # 100 B
    "hhd_name": "reefsquidv4",
    "is_weighted": "false",
    "k": 10,
    "lookup_period": 10 * Common.US_PERSECOND,
    "lookup_period_count": 20,
    "recent_interval": recent_interval,
    "reefsketch_arraycnt": 3,
    "removal_ratio": 10,
    "round_idx": 0,
    "sliding_window_count": 2,
    "trace_name": "witty",
    "trace_file_type": "pcap",
    "trace_key_type": "twotuple",
    #"tracking_factor": 0.5,
}
test_cli_str = ExpUtil.getCliStr(**test_cli_settings)

# (1) Test global HH detection

# # Preprocess if necessary
# global_preprocess_logfile = "exp_debug_global_preprocess.out"
# global_preprocess_cmd = "./global_preprocess {0} >{1} 2>&1".format(test_cli_str, global_preprocess_logfile)
# global_preprocess_subprocess = SubprocessUtil.runCmd(global_preprocess_cmd)
# if global_preprocess_subprocess.returncode != 0:
#    LogUtil.die(Common.scriptname, "failed to run global_preprocess (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(global_preprocess_subprocess)))

# # Test
# global_test_logfile = "exp_debug_global_test.out"
# global_test_cmd = "./global_test {0} >{1} 2>&1".format(test_cli_str, global_test_logfile)
# global_test_subprocess = SubprocessUtil.runCmd(global_test_cmd)
# if global_test_subprocess.returncode != 0:
#    LogUtil.die(Common.scriptname, "failed to run global_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(global_test_subprocess)))

# (2) Test recent HH detection

# # Preprocess if necessary
# recent_preprocess_logfile = "exp_debug_recent_preprocess.out"
# recent_preprocess_cmd = "./recent_preprocess {0} >{1} 2>&1".format(test_cli_str, recent_preprocess_logfile)
# recent_preprocess_subprocess = SubprocessUtil.runCmd(recent_preprocess_cmd)
# if recent_preprocess_subprocess.returncode != 0:
#     LogUtil.die(Common.scriptname, "failed to run recent_preprocess (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(recent_preprocess_subprocess)))

# # Test
# recent_test_logfile = "exp_debug_recent_test.out"
# recent_test_cmd = "./recent_test {0} >{1} 2>&1".format(test_cli_str, recent_test_logfile)
# recent_test_subprocess = SubprocessUtil.runCmd(recent_test_cmd)
# if recent_test_subprocess.returncode != 0:
#     LogUtil.die(Common.scriptname, "failed to run recent_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(recent_test_subprocess)))

# (3) Test performance

# # Test
# perf_test_logfile = "exp_debug_perf_test.out"
# perf_test_cmd = "./perf_test {0} >{1} 2>&1".format(test_cli_str, perf_test_logfile)
# perf_test_subprocess = SubprocessUtil.runCmd(perf_test_cmd)
# if perf_test_subprocess.returncode != 0:
#     LogUtil.die(Common.scriptname, "failed to run perf_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(perf_test_subprocess)))

# (4) Test dynamic recent intervals

# # Preprocess if necessary (for both recent_interval and dynamic_intervals)
# interval_list = [recent_interval]
# for interval in dynamic_intervals:
#     interval_list.append(interval)
# dynamic_recent_preprocess_logfile = "exp_debug_dynamic_recent_preprocess.out"
# for i in range(len(interval_list)):
#     # Prepare CLI settings for dynamic recent_preprocess
#     tmp_test_cli_settings = test_cli_settings.copy()
#     tmp_test_cli_settings["recent_interval"] = interval_list[i]
#     tmp_test_cli_str = ExpUtil.getCliStr(**tmp_test_cli_settings)

#     if i == 0: # Write the log file
#         dynamic_recent_preprocess_cmd = "./recent_preprocess {0} >{1} 2>&1".format(tmp_test_cli_str, dynamic_recent_preprocess_logfile)
#     else: # Append the log file
#         dynamic_recent_preprocess_cmd = "./recent_preprocess {0} >>{1} 2>&1".format(tmp_test_cli_str, dynamic_recent_preprocess_logfile)
    
#     # Run the command
#     dynamic_recent_preprocess_subprocess = SubprocessUtil.runCmd(dynamic_recent_preprocess_cmd)
#     if dynamic_recent_preprocess_subprocess.returncode != 0:
#         LogUtil.die(Common.scriptname, "failed to run dynamic recent_preprocess (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(dynamic_recent_preprocess_subprocess)))

# # Test
# dynamic_recent_test_logfile = "exp_debug_dynamic_recent_test.out"
# dynamic_recent_test_cmd = "./dynamic_recent_test {0} >{1} 2>&1".format(test_cli_str, dynamic_recent_test_logfile)
# dynamic_recent_test_subprocess = SubprocessUtil.runCmd(dynamic_recent_test_cmd)
# if dynamic_recent_test_subprocess.returncode != 0:
#     LogUtil.die(Common.scriptname, "failed to run dynamic_recent_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(dynamic_recent_test_subprocess)))

# (5) Test performance of dynamic recent intervals

## Test
#dynamic_perf_test_logfile = "exp_debug_dynamic_perf_test.out"
#dynamic_perf_test_cmd = "./dynamic_perf_test {0} >{1} 2>&1".format(test_cli_str, dynamic_perf_test_logfile)
#dynamic_perf_test_subprocess = SubprocessUtil.runCmd(dynamic_perf_test_cmd)
#if dynamic_perf_test_subprocess.returncode != 0:
#    LogUtil.die(Common.scriptname, "failed to run dynamic_perf_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(dynamic_perf_test_subprocess)))

# (6) Test trace analysis

# Test
trace_analysis_logfile = "exp_debug_trace_analysis.out"
trace_analysis_cmd = "./trace_analysis {0} >{1} 2>&1".format(test_cli_str, trace_analysis_logfile)
trace_analysis_subprocess = SubprocessUtil.runCmd(trace_analysis_cmd)
if trace_analysis_subprocess.returncode != 0:
    LogUtil.die(Common.scriptname, "failed to run trace_analysis (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(trace_analysis_subprocess)))
