#!/usr/bin/env python3
# exp_k_accuracy: get accuracy on different k choices

from ..common import *
from .exp_util import *

import numpy as np

# Changed settings
trace_name = "facebook"
recent_interval = 60 * Common.US_PERSECOND
lookup_period = 60 * Common.US_PERSECOND
lookup_period_count = 10
trace_file_type = "csv"
trace_key_type = "twotuple"
is_weighted = "false"
capacity_bytes = 256 * 1024
buffer_capacity_bytes = int(capacity_bytes / 10)
k_list = [20, 30]

# baseline_sketch_list = ["precision", "recento"]
arraycnt_list = [2, 4, 6]

# baseline_counter_list = ["squid"]
gamma_list = [0.5, 1, 2]

# CLI settings
cli_settings = {
    "arrival_distribution": "uniform",
    "buffer_capacity_bytes": buffer_capacity_bytes,
    "capacity_bytes": capacity_bytes,
    "dynamic_changepoints": "5 10",
    "dynamic_intervals": "{} {}".format(10 * Common.US_PERSECOND, 30 * Common.US_PERSECOND),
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

# PRECISION
for cur_round_idx in range(Common.exp_round_number):
    # Create current log dirpath if necessary
    cur_log_dirpath = os.path.join(Common.output_log_dirpath, "round{}".format(cur_round_idx))
    SubprocessUtil.tryToCreateDirectory(Common.scriptname, cur_log_dirpath)

    for i in range(len(arraycnt_list)):
        cur_arraycnt = arraycnt_list[i]
        cur_hhd_name = "precision"

        # Get current CLI string
        cur_cli_settings = cli_settings.copy()
        cur_cli_settings["precision_arraycnt"] = cur_arraycnt
        cur_cli_settings["hhd_name"] = cur_hhd_name
        cur_cli_settings["round_idx"] = cur_round_idx
        cur_cli_str = ExpUtil.getCliStr(**cur_cli_settings)

        # Get current log file
        cur_logfile_name = "exp_baseline_accuracy_h{}_{}.out".format(cur_arraycnt, cur_hhd_name)
        cur_logfile_path = os.path.join(cur_log_dirpath, cur_logfile_name)
        if os.path.exists(cur_logfile_path):
            LogUtil.prompt(Common.scriptname, "log file {} already exists -> skip current run".format(cur_logfile_path))
            continue

        # Execute current exp command
        cur_exp_cmd = "./recent_test {0} >{1} 2>&1".format(cur_cli_str, cur_logfile_path)
        cur_exp_subprocess = SubprocessUtil.runCmd(cur_exp_cmd)
        if cur_exp_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to run recent_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cur_exp_subprocess)))

# RecenTo
for cur_round_idx in range(Common.exp_round_number):
    # Create current log dirpath if necessary
    cur_log_dirpath = os.path.join(Common.output_log_dirpath, "round{}".format(cur_round_idx))
    SubprocessUtil.tryToCreateDirectory(Common.scriptname, cur_log_dirpath)

    for i in range(len(arraycnt_list)):
        cur_arraycnt = arraycnt_list[i]
        cur_hhd_name = "recento"

        # Get current CLI string
        cur_cli_settings = cli_settings.copy()
        cur_cli_settings["recento_arraycnt"] = cur_arraycnt
        cur_cli_settings["hhd_name"] = cur_hhd_name
        cur_cli_settings["round_idx"] = cur_round_idx
        cur_cli_str = ExpUtil.getCliStr(**cur_cli_settings)

        # Get current log file
        cur_logfile_name = "exp_baseline_accuracy_h{}_{}.out".format(cur_arraycnt, cur_hhd_name)
        cur_logfile_path = os.path.join(cur_log_dirpath, cur_logfile_name)
        if os.path.exists(cur_logfile_path):
            LogUtil.prompt(Common.scriptname, "log file {} already exists -> skip current run".format(cur_logfile_path))
            continue

        # Execute current exp command
        cur_exp_cmd = "./recent_test {0} >{1} 2>&1".format(cur_cli_str, cur_logfile_path)
        cur_exp_subprocess = SubprocessUtil.runCmd(cur_exp_cmd)
        if cur_exp_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to run recent_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cur_exp_subprocess)))

# SQUID
for cur_round_idx in range(Common.exp_round_number):
    # Create current log dirpath if necessary
    cur_log_dirpath = os.path.join(Common.output_log_dirpath, "round{}".format(cur_round_idx))
    SubprocessUtil.tryToCreateDirectory(Common.scriptname, cur_log_dirpath)

    for i in range(len(gamma_list)):
        cur_gamma = gamma_list[i]
        cur_hhd_name = "squid"

        # Get current CLI string
        cur_cli_settings = cli_settings.copy()
        cur_cli_settings["gamma"] = cur_gamma
        cur_cli_settings["hhd_name"] = cur_hhd_name
        cur_cli_settings["round_idx"] = cur_round_idx
        cur_cli_str = ExpUtil.getCliStr(**cur_cli_settings)

        # Get current log file
        cur_logfile_name = "exp_baseline_accuracy_gamma{}_{}.out".format(cur_gamma, cur_hhd_name)
        cur_logfile_path = os.path.join(cur_log_dirpath, cur_logfile_name)
        if os.path.exists(cur_logfile_path):
            LogUtil.prompt(Common.scriptname, "log file {} already exists -> skip current run".format(cur_logfile_path))
            continue

        # Execute current exp command
        cur_exp_cmd = "./recent_test {0} >{1} 2>&1".format(cur_cli_str, cur_logfile_path)
        cur_exp_subprocess = SubprocessUtil.runCmd(cur_exp_cmd)
        if cur_exp_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to run recent_test (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cur_exp_subprocess)))