#!/usr/bin/env python3
# Common: common global variables

import os
import sys

from .utils import *

class Common:

    # Common variables

    ## (1) General settings

    scriptname = sys.argv[0]
    scriptpath = os.path.abspath(scriptname)

    username = os.getenv("SUDO_USER") # Get original username if sudo is used
    if username is None: # SUDO_USER is None if sudo is not used
        username = os.getenv("USER") # Get username if sudo is not used (NOTE: USER will be root if sudo is used)

    kernel_codename = ""
    tmp_get_kernel_codename_cmd = "lsb_release -c"
    tmp_get_kernel_codename_subprocess = SubprocessUtil.runCmd(tmp_get_kernel_codename_cmd)
    if tmp_get_kernel_codename_subprocess.returncode != 0:
        LogUtil.die(scriptname, "failed to get kernel codename (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(tmp_get_kernel_codename_subprocess)))
    else:
        kernel_codename = SubprocessUtil.getSubprocessOutputstr(tmp_get_kernel_codename_subprocess).splitlines()[0].split()[-1]
    
    ## (2) Path settings
    
    proj_dirname = scriptpath[0:scriptpath.find("/scripts")] # [0, index of "/scripts")

    # NOTE: update library_path in profile.json for new library installation path if necessary
    lib_dirpath = JsonUtil.getFullPathForKeystr(scriptname, "library_dirpath", proj_dirname)
    # NOTE: all roles (e.g., client/edge/cloud/evaluator) need libraries -> create library dirpath here
    SubprocessUtil.tryToCreateDirectory(scriptname, lib_dirpath)

    # NOTE: update trace_dirpath in profile.json for new trace directory path if necessary
    # NOTE: NOT all roles need trace dirpath (ONLY clients and cloud need) -> NOT create trace dirpath here
    trace_dirpath = JsonUtil.getFullPathForKeystr(scriptname, "trace_dirpath", proj_dirname)

    # NOTE: update output_dirpath in profile.json for intermediate files (e.g., evaluator statistics and evaluation logs) if necessary
    # NOTE: NOT all roles need output dirpath (ONLY clients, cloud, and evaluator needs) -> NOT create output dirpath here
    output_dirpath = JsonUtil.getFullPathForKeystr(scriptname, "output_dirpath", proj_dirname)
    output_log_dirpath = "{}/log".format(output_dirpath)

    ## (3) Constant defines

    US_PERSECOND = 1000000

    ## (4) Experiment settings

    exp_round_number = 5 # Run each experiment for exp_round_number times
