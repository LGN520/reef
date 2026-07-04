#!/usr/bin/env python3
# cleanup: kill all possible processes

from ..common import *

possible_processes = ["global_preprocess", "global_test", "recent_preprocess", "recent_test", "dynamic_recent_test", "exp_debug"]

for tmp_process in possible_processes:
    # Find PIDs for the process under current user
    tmp_pidstr_list = []
    check_component_cmd = "ps -aux | grep -F {} | grep -v grep | grep {}".format(tmp_process, Common.username)
    check_component_subprocess = SubprocessUtil.runCmd(check_component_cmd)
    if check_component_subprocess.returncode == 0 and SubprocessUtil.getSubprocessOutputstr(check_component_subprocess) != "": # PID exist
        tmp_pidstr_list = SubprocessUtil.getSubprocessOutputstr(check_component_subprocess).split()

    # Kill each PID
    if len(tmp_pidstr_list) > 0:
        for tmp_pidstr in tmp_pidstr_list:
            # Check if tmp_pidstr is numberic
            if not tmp_pidstr.isnumeric():
                LogUtil.die(Common.scriptname, "pidstr {} is not numeric for component {}; outputstr of command {} is {}".format(tmp_pidstr, tmp_component, check_component_cmd, SubprocessUtil.getSubprocessOutputstr(check_component_subprocess)))

            kill_component_cmd = "kill -9 {}".format(tmp_pidstr)
            kill_component_subprocess = SubprocessUtil.runCmd(kill_component_cmd)
            if kill_component_subprocess.returncode != 0:
                LogUtil.dieNoExit(Common.scriptname, "failed to kill {} (errmsg: {})".format(tmp_component, SubprocessUtil.getSubprocessErrstr(kill_component_subprocess)))
