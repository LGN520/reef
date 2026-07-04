#!/usr/bin/env python3
# exp_static_preprocess: preprocess for all static exps

from ..common import *
from .exp_util import *

import numpy as np

# Changed settings
trace_name_list = ["facebook", "tragenvideo", "ecommerce", "sipscan"]
recent_interval_list = np.array([60, 20643, 322430, 8640]) * Common.US_PERSECOND
lookup_period_list = np.array([60, 20643, 322430, 8640]) * Common.US_PERSECOND
lookup_period_count = 10
trace_file_type_list = ["csv", "csv", "spmf", "csv"]
trace_key_type_list = ["twotuple", "int", "int", "srcip"]
is_weighted_list = ["false", "false", "true", "false"]
flow_rate_list = [2370.72, 4.88066, 0.0198906, 20.8834] # items / s

# CLI settings
cli_settings = {
    "arrival_distribution": "uniform",
    "buffer_capacity_bytes": 100 * 1024, # 100 KiB
    "capacity_bytes": 1 * 1024 * 1024, # 1 MiB
    "dynamic_changepoints": "5 10",
    "dynamic_intervals": "{} {}".format(10 * Common.US_PERSECOND, 30 * Common.US_PERSECOND),
    "gamma": 1,
    "hash_name": "mmh3",
    "heap_perkey_bytes": 100, # 100 B
    "hhd_name": "reefsquidv4",
    "is_weighted": "false",
    "k": 10,
    "lookup_period": 10 * Common.US_PERSECOND,
    "lookup_period_count": lookup_period_count,
    "recent_interval": 20 * Common.US_PERSECOND,
    "reefsketch_arraycnt": 3,
    "removal_ratio": 10,
    "round_idx": 0,
    "sliding_window_count": 2,
    "trace_name": "facebook",
    "trace_file_type": "csv",
    "trace_key_type": "twotuple",
    #"tracking_factor": 0.5,
}

# Create log dirpath if necessary
SubprocessUtil.tryToCreateDirectory(Common.scriptname, Common.output_log_dirpath)

# NOTE: preprocess phase only needs 1 round, as preprocessing has no runtime variances
for i in range(len(trace_name_list)):
    cur_trace_name = trace_name_list[i]
    cur_recent_interval = recent_interval_list[i]
    cur_lookup_period = lookup_period_list[i]
    cur_trace_file_type = trace_file_type_list[i]
    cur_trace_key_type = trace_key_type_list[i]
    cur_is_weighted = is_weighted_list[i]

    # Get current CLI string
    cur_cli_settings = cli_settings.copy()
    cur_cli_settings["trace_name"] = cur_trace_name
    cur_cli_settings["recent_interval"] = cur_recent_interval
    cur_cli_settings["lookup_period"] = cur_lookup_period
    cur_cli_settings["trace_file_type"] = cur_trace_file_type
    cur_cli_settings["trace_key_type"] = cur_trace_key_type
    cur_cli_settings["is_weighted"] = cur_is_weighted
    cur_cli_settings["flow_rate"] = flow_rate_list[i]
    cur_cli_str = ExpUtil.getCliStr(**cur_cli_settings)

    # Get current log file
    cur_logfile_name = "exp_static_preprocess_{}.out".format(cur_trace_name)
    cur_logfile_path = os.path.join(Common.output_log_dirpath, cur_logfile_name)
    if os.path.exists(cur_logfile_path):
        LogUtil.prompt(Common.scriptname, "log file {} already exists -> skip current run".format(cur_logfile_path))
        continue

    # Execute current exp command
    cur_exp_cmd = "./recent_preprocess {0} >{1} 2>&1".format(cur_cli_str, cur_logfile_path)
    cur_exp_subprocess = SubprocessUtil.runCmd(cur_exp_cmd)
    if cur_exp_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to run recent_preprocess (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cur_exp_subprocess)))

# Preprocess more for facebook trace
fb_recent_interval_list = np.array([20, 10]) * Common.US_PERSECOND
fb_lookup_period_list = np.array([20, 10]) * Common.US_PERSECOND
fb_lookup_period_count_list = np.array([30, 60])
for i in range(len(fb_recent_interval_list)):
    cur_recent_interval = fb_recent_interval_list[i]
    cur_lookup_period = fb_lookup_period_list[i]
    cur_lookup_period_count = fb_lookup_period_count_list[i]

    # Get current CLI string
    cur_cli_settings = cli_settings.copy()
    cur_cli_settings["recent_interval"] = cur_recent_interval
    cur_cli_settings["lookup_period"] = cur_lookup_period
    cur_cli_settings["lookup_period_count"] = cur_lookup_period_count
    cur_cli_str = ExpUtil.getCliStr(**cur_cli_settings)

    # Get current log file
    cur_logfile_name = "exp_static_preprocess_facebook_interval{}.out".format(cur_recent_interval)
    cur_logfile_path = os.path.join(Common.output_log_dirpath, cur_logfile_name)
    if os.path.exists(cur_logfile_path):
        LogUtil.prompt(Common.scriptname, "log file {} already exists -> skip current run".format(cur_logfile_path))
        continue

    # Execute current exp command
    cur_exp_cmd = "./recent_preprocess {0} >{1} 2>&1".format(cur_cli_str, cur_logfile_path)
    cur_exp_subprocess = SubprocessUtil.runCmd(cur_exp_cmd)
    if cur_exp_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to run recent_preprocess (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cur_exp_subprocess)))