#!/usr/bin/env python3
# cloc: count lines of C++ code and scripts

import os
import sys
import subprocess

from ..common import *

exclude_exts = "d,o,pyc"

exclude_dirs = "\"(src/mk" # Module makefiles
baseline_dirs = ["sps", "qmax", "squid", "cms", "heavykeeper"] # NOTE: src/hhd/reef is for Reef instead of baseline
for tmp_baseline_dir in baseline_dirs:
    exclude_dirs += "|src/hhd/{}".format(tmp_baseline_dir) # Hacked parts of baselines
exclude_dirs += "|src/obsolete" # Obsolete source code
exclude_dirs += ")\""

exclude_files = "\"(src/Makefile" # Root makefile
baseline_cpp_files = ["sps_detector", "heavykeeper_detector"] # NOTE: baseline wrappers (other baseline detectors are not simple wrappers)
for tmp_baseline_cpp_file in baseline_cpp_files:
    exclude_files += "|src/hdd/{0}.*".format(tmp_baseline_cpp_file)
reef_cpp_files = ["reefsquidv1_detector", "reefsquidv2_detector", "reefsquidv3_detector", "reefrecentov1_detector", "reefrecentov2_detector", "reefrecentov3_detector", "reefsketchv4_detector"] # NOTE: redundant code for ReefSquid and ReefRecento detectors; ReefSketch is not considered for now
for tmp_reef_cpp_file in reef_cpp_files:
    exclude_files += "|src/hhd/{}.*".format(tmp_reef_cpp_file) # Redundant code for Reef detectors
exclude_files += "|scripts/requirements.txt" # Intermediate files used by scripts
exclude_files += ")\""

# --fullpath add the current working directory (pwd) ahead of --not-match-d and --not-match-f
exclude_command = "--exclude-ext={} --fullpath --not-match-d={} --not-match-f={}".format(exclude_exts, exclude_dirs, exclude_files)

# NOTE: all interfacing code has been excluded during the following code counting

def countLOC(c_dirs, hintstr):
    dir_str = ""
    for tmp_dir in c_dirs:
        dir_str += tmp_dir + " "

    LogUtil.prompt(Common.scriptname, "Count LOC for {}...".format(hintstr))
    tmp_cloc_cmd = "cloc {} {}".format(exclude_command, dir_str)

    tmp_cloc_subprocess = SubprocessUtil.runCmd(tmp_cloc_cmd, keep_silent = True)
    if tmp_cloc_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to count LOC for {} (errmsg: {})".format(hintstr, SubprocessUtil.getSubprocessErrstr(tmp_cloc_subprocess)))
    else:
        tmp_outputstr = SubprocessUtil.getSubprocessOutputstr(tmp_cloc_subprocess)
        print(tmp_outputstr)
    print("")

# (1) Count LOC for all C/C++ source code

c_dirs = ["src"]
countLOC(c_dirs, "all")

# (2) Count LOC for Reef C/C++ source code

core_dirs = ["src/hhd/reef", "src/hhd/reefsquidv4_detector.*"]
countLOC(core_dirs, "reef's core")

# (3) Count LOC for python scripts

py_dirs = ["scripts"]
countLOC(py_dirs, "scripts")
