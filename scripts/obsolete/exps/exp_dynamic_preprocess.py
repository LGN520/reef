#!/usr/bin/env python3
# exp_dynamic_preprocess: preprocess for dynamic exp.

from ..common import *
from .exp_util import *

import numpy as np

# Changed settings
trace_name = "facebook"
recent_interval = 20 * Common.US_PERSECOND
lookup_period = 20 * Common.US_PERSECOND
lookup_period_count = 30
trace_file_type = "csv"
trace_key_type = "twotuple"
is_weighted = "false"
capacity_bytes = 256 * 1024
buffer_capacity_bytes = int(capacity_bytes / 10)
dynamic_changepoints = "10 20"
dynamic_intervals = "{} {}".format(10 * Common.US_PERSECOND, 30 * Common.US_PERSECOND)

# Recent intervals used in dynamic exp
interval_list = [20 * Common.US_PERSECOND, 10 * Common.US_PERSECOND, 30 * Common.US_PERSECOND]
lookup_period_count_list = [30, 60, 20]

# CLI settings
cli_settings = {
    "arrival_distribution": "uniform",
    "buffer_capacity_bytes": buffer_capacity_bytes,
    "capacity_bytes": capacity_bytes,
    "dynamic_changepoints": dynamic_changepoints,
    "dynamic_intervals": dynamic_intervals,
    "gamma": 1,
    "hash_name": "mmh3",
    "heap_perkey_bytes": 100, # 100 B
    "hhd_name": "reefsquidv4",
    "is_weighted": is_weighted,
    "k": 10,
    "lookup_period": lookup_period,
    "lookup_period_count": lookup_period_count,
    "recent_interval": recent_interval,
    "reefsketch_arraycnt": 3,
    "removal_ratio": 10,
    "round_idx": 0,
    "sliding_window_count": 2,
    "trace_name": trace_name,
    "trace_file_type": trace_file_type,
    "trace_key_type": trace_key_type,
    #"tracking_factor": 0.5,
}

# Create log dirpath if necessary
SubprocessUtil.tryToCreateDirectory(Common.scriptname, Common.output_log_dirpath)

# NOTE: preprocess phase only needs 1 round, as preprocessing has no runtime variances
for i in range(len(interval_list)):
    cur_interval = interval_list[i]
    cur_lookup_period_count = lookup_period_count_list[i]

    # Get current CLI string
    cur_cli_settings = cli_settings.copy()
    cur_cli_settings["recent_interval"] = cur_interval
    cur_cli_settings["lookup_period"] = cur_interval
    cur_cli_settings["lookup_period_count"] = cur_lookup_period_count
    cur_cli_str = ExpUtil.getCliStr(**cur_cli_settings)

    # Get current log file
    cur_logfile_name = "exp_dynamic_preprocess_interval{}.out".format(cur_interval)
    cur_logfile_path = os.path.join(Common.output_log_dirpath, cur_logfile_name)
    if os.path.exists(cur_logfile_path):
        LogUtil.prompt(Common.scriptname, "log file {} already exists -> skip current run".format(cur_logfile_path))
        continue

    # Execute current exp command
    cur_exp_cmd = "./recent_preprocess {0} >{1} 2>&1".format(cur_cli_str, cur_logfile_path)
    cur_exp_subprocess = SubprocessUtil.runCmd(cur_exp_cmd)
    if cur_exp_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to run recent_preprocess (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cur_exp_subprocess)))
