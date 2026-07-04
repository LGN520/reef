#!/usr/bin/env python3
# install_lib: install third-party libraries automatically

import os
import sys

from ..common import *

is_clear_tarball = False # whether to clear intermediate tarball files

# Variables to control whether to install the corresponding softwares
is_install_boost = True
is_install_pcap = True
is_install_tragen = True

# Check input CLI parameters
if len(sys.argv) != 2:
    LogUtil.die(Common.scriptname, "Usage: sudo python3 -m scripts.tools.install_lib :$LD_LIBRARY_PATH")

# (1) Install boost 1.81.0

if is_install_boost:
    boost_download_filepath = "{}/boost-1.81.0.tar.gz".format(Common.lib_dirpath)
    boost_download_url = "https://github.com/boostorg/boost/releases/download/boost-1.81.0/boost-1.81.0.tar.gz"
    SubprocessUtil.downloadTarball(Common.scriptname, boost_download_filepath, boost_download_url)

    boost_decompress_dirpath = "{}/boost-1.81.0".format(Common.lib_dirpath)
    boost_decompress_tool = "tar -xzvf"
    SubprocessUtil.decompressTarball(Common.scriptname, boost_download_filepath, boost_decompress_dirpath, boost_decompress_tool)

    boost_install_dirpath = "{}/install".format(boost_decompress_dirpath)
    # (OBSOLETE) Use the following command if your set prefix as /usr/local which needs to update Linux dynamic linker
    #boost_install_tool = "./bootstrap.sh --with-libraries=log,thread,system,filesystem,program_options,test,json,stacktrace,context --prefix=/usr/local && sudo ./b2 install && sudo ldconfig"
    boost_install_tool = "./bootstrap.sh --with-libraries=log,thread,system,filesystem,program_options,test,json,stacktrace,context --prefix=./install && sudo ./b2 install"
    SubprocessUtil.installDecompressedTarball(Common.scriptname, boost_decompress_dirpath, boost_install_dirpath, boost_install_tool, time_consuming = True)
    print("")

# (2) Install libpcap 1.9.1

if is_install_pcap:
    pcap_software_name = "libpcap"
    pcap_apt_targetname = "libpcap-dev"
    pcap_target_version = None

    SubprocessUtil.installByApt(Common.scriptname, pcap_software_name, pcap_apt_targetname, target_version = pcap_target_version)

# (3) Install tragen (commit ID: 70cd5bb)

if is_install_tragen:
    tragen_clone_dirpath = "{}/tragen".format(Common.lib_dirpath)
    tragen_software_name = "TRAGEN"
    tragen_repo_url = "https://github.com/UMass-LIDS/Tragen.git"
    SubprocessUtil.cloneRepo(Common.scriptname, tragen_clone_dirpath, tragen_software_name, tragen_repo_url)

    tragen_target_commit = "70cd5bb"
    SubprocessUtil.checkoutCommit(Common.scriptname, tragen_clone_dirpath, tragen_software_name, tragen_target_commit)

    # NOTE: TRAGEN is based on python, which does not need compilation and installation

    # Copy hacked code (fix Tragen's bugs) to generate Akamai CDN traces
    tragen_overwrite_cmd = "cp {}/scripts/tragen/*.py {}/".format(Common.proj_dirname, tragen_clone_dirpath)
    tragen_overwrite_subprocess = SubprocessUtil.runCmd(tragen_overwrite_cmd)
    if tragen_overwrite_subprocess.returncode != 0:
        tragen_overwrite_errstr = SubprocessUtil.getSubprocessErrstr(tragen_overwrite_subprocess)
        LogUtil.die(Common.scriptname, "failed to copy hacked code into tragen repo (errmsg: {})".format(tragen_overwrite_errstr))

# ($) Others: chown of libraries and update LD_LIBRARY_PATH

## ($.1) Chown of libraries

LogUtil.prompt(Common.scriptname, "chown of libraries...")
chown_cmd = "sudo chown -R {0}:{0} {1}".format(Common.username, Common.lib_dirpath)
chown_subprocess = SubprocessUtil.runCmd(chown_cmd)
if chown_subprocess.returncode != 0:
    chown_errstr = SubprocessUtil.getSubprocessErrstr(chown_subprocess)
    LogUtil.die(Common.scriptname, "failed to chown of libraries (errmsg: {})".format(chown_errstr))

## ($.2) Prepare LD_LIBRARY_PATH for interactive and non-interactive shells

target_ld_libs = ["boost", "x86_64-linux-gnu"]
target_ld_lib_dirpaths = ["{}/boost-1.81.0/install/lib".format(Common.lib_dirpath), "/usr/lib/x86_64-linux-gnu"]

# Formulate grepstr to check LD_LIBRARY_PATH in {~/.bashrc or ~/.bash_profile} and ~/.bashrc_non_interactive
check_bash_source_grepstr = "grep \"LD_LIBRARY_PATH\""
for i in range(len(target_ld_libs)):
    check_bash_source_grepstr = "{} | grep \"{}\"".format(check_bash_source_grepstr, target_ld_libs[i])

# Formulate grepstr for LD_LIBRARY_PATH to be appended into {~/.bashrc or ~/.bash_profile} and ~/.bashrc_non_interactive if necessary
update_bash_source_grepstr = ""
for i in range(len(target_ld_lib_dirpaths)):
    if i == 0:
        update_bash_source_grepstr = "{}".format(target_ld_lib_dirpaths[i])
    elif i == len(target_ld_lib_dirpaths) - 1:
        # NOTE: MUST use double braces to avoid python string format processing
        update_bash_source_grepstr = "{}:{}:${{LD_LIBRARY_PATH}}".format(update_bash_source_grepstr, target_ld_lib_dirpaths[i])
    else:
        update_bash_source_grepstr = "{}:{}".format(update_bash_source_grepstr, target_ld_lib_dirpaths[i])

### ($.3) Update LD_LIBRARY_PATH for non-interactive shells

noninteractive_bash_source_filepath = "/home/{}/.bashrc_non_interactive".format(Common.username)

# Check whether target libraries are contained in LD_LIBRARY_PATH at non-interactive bash source file
LogUtil.prompt(Common.scriptname, "check if need to update LD_LIBRARY_PATH for non-interactive shells...")
need_update_noninteractive_bash_source_file = False;
check_noninteractive_bash_source_file_cmd = "cat {} | {}".format(noninteractive_bash_source_filepath, check_bash_source_grepstr)
check_noninteractive_bash_source_file_subprocess = SubprocessUtil.runCmd(check_noninteractive_bash_source_file_cmd)
if check_noninteractive_bash_source_file_subprocess.returncode == 0:
    check_noninteractive_bash_source_file_outputstr = SubprocessUtil.getSubprocessOutputstr(check_noninteractive_bash_source_file_subprocess)
    if check_noninteractive_bash_source_file_outputstr == "":
        need_update_noninteractive_bash_source_file = True
    else:
        LogUtil.dump(Common.scriptname, "non-interactive bash source file {} already contains all target libraries".format(noninteractive_bash_source_filepath))
else: # NOTE: if returncode is not 0, it also means that the target libraries are not contained in LD_LIBRARY_PATH at non-interactive bash source file
    need_update_noninteractive_bash_source_file = True

if need_update_noninteractive_bash_source_file:
    LogUtil.prompt(Common.scriptname, "create non-interactive bash source file {}...".format(noninteractive_bash_source_filepath))

    # Remove old non-interactive bash source file if any
    remove_old_noninteractive_bash_source_file_cmd = "rm {}".format(noninteractive_bash_source_filepath)
    remove_old_noninteractive_bash_source_file_subprocess = SubprocessUtil.runCmd(remove_old_noninteractive_bash_source_file_cmd)

    # Create new non-interactive bash source file with correct LD_LIBRARY_PATH
    # NOTE: use single quotes (or \$) instead of double quotes here, otherwise ${LD_LIBRARY_PATH} in update_bash_source_grepstr will not be processed literally
    create_noninteractive_bash_source_file_cmd = "echo 'export LD_LIBRARY_PATH={}' >> {}".format(update_bash_source_grepstr, noninteractive_bash_source_filepath)
    create_noninteractive_bash_source_file_subprocess = SubprocessUtil.runCmd(create_noninteractive_bash_source_file_cmd)
    if create_noninteractive_bash_source_file_subprocess.returncode != 0:
        create_noninteractive_bash_source_file_errstr = SubprocessUtil.getSubprocessErrstr(create_noninteractive_bash_source_file_subprocess)
        LogUtil.die(Common.scriptname, "failed to create non-interactive bash source file {} (errmsg: {})".format(noninteractive_bash_source_filepath, create_noninteractive_bash_source_file_errstr))

### ($.4) Update LD_LIBRARY_PATH for interactive shells

LogUtil.prompt(Common.scriptname, "check if need to update LD_LIBRARY_PATH for interactive shells...")
need_update_ld_library_path = False
# NOTE: LD_LIBRARY_PATH will NOT be passed into python interpreter, so we cannot get current_ld_library_path by os.environ.get("LD_LIBRARY_PATH") or SubprocessUtil.runCmd("echo $LD_LIBRARY_PATH")
current_ld_library_path = sys.argv[1]
for tmp_lib in target_ld_libs:
    if tmp_lib not in current_ld_library_path:
        LogUtil.warn(Common.scriptname, "LD_LIBRARY_PATH {} does not contain {}".format(current_ld_library_path, tmp_lib))
        need_update_ld_library_path = True
        break

if need_update_ld_library_path:
    LogUtil.prompt(Common.scriptname, "find bash source filepath...")
    bashrc_source_filepath = os.path.join("/home/{}".format(Common.username), ".bashrc")
    bashprofile_source_filepath = os.path.join("/home/{}".format(Common.username), ".bash_profile")
    bash_source_filepath = ""
    if os.path.exists(bashrc_source_filepath):
        bash_source_filepath = bashrc_source_filepath
    elif os.path.exists(bashprofile_source_filepath):
        bash_source_filepath = bashprofile_source_filepath
    else:
        LogUtil.die(Common.scriptname, "failed to find .bashrc or .bash_profile")

    LogUtil.prompt(Common.scriptname, "check if need to update bash source file {}...".format(bash_source_filepath))
    need_update_bash_source_file = False
    # Check whether target libraries are contained in LD_LIBRARY_PATH at bash source file
    check_bash_source_file_cmd = "cat {} | {}".format(bash_source_filepath, check_bash_source_grepstr)
    check_bash_source_file_subprocess = SubprocessUtil.runCmd(check_bash_source_file_cmd)
    if check_bash_source_file_subprocess.returncode == 0:
        check_bash_source_file_outputstr = SubprocessUtil.getSubprocessOutputstr(check_bash_source_file_subprocess)
        if check_bash_source_file_outputstr == "":
            need_update_bash_source_file = True
        else:
            LogUtil.dump(Common.scriptname, "bash source file {} already contains all target libraries".format(bash_source_filepath))
    else: # NOTE: if returncode is not 0, it also means that the target libraries are not contained in LD_LIBRARY_PATH at bash source file
        need_update_bash_source_file = True
        #LogUtil.die(Common.scriptname, "failed to check bash source file {} (errmsg: {})".format(bash_source_filepath, SubprocessUtil.getSubprocessErrstr(check_bash_source_file_subprocess)))
    
    if need_update_bash_source_file:
        LogUtil.prompt(Common.scriptname, "update bash source file {}...".format(bash_source_filepath))
        # NOTE: use single quotes (or \$) instead of double quotes here, otherwise ${LD_LIBRARY_PATH} in update_bash_source_grepstr will not be processed literally
        update_bash_source_file_cmd = "echo 'export LD_LIBRARY_PATH={}' >> {}".format(update_bash_source_grepstr, bash_source_filepath)
        update_bash_source_file_subprocess = SubprocessUtil.runCmd(update_bash_source_file_cmd)
        if update_bash_source_file_subprocess.returncode != 0:
            update_bash_source_file_errstr = SubprocessUtil.getSubprocessErrstr(update_bash_source_file_subprocess)
            LogUtil.die(Common.scriptname, "failed to update bash source file {} (errmsg: {})".format(bash_source_filepath, update_bash_source_file_errstr))

    # NOTE: as python will fork a non-interative bash to execute update_ld_library_path_cmd, it cannot find the built-in source command and also cannot change the environment variable of the interative bash launching the python script
    #LogUtil.prompt(Common.scriptname, "source {} to update LD_LIBRARY_PATH...".format(bash_source_filepath))
    #update_ld_library_path_cmd = "source {}".format(bash_source_filepath)
    #update_ld_library_path_subprocess = SubprocessUtil.runCmd(update_ld_library_path_cmd)
    #if update_ld_library_path_subprocess.returncode != 0:
    #    update_ld_library_path_errstr = SubprocessUtil.getSubprocessErrstr(update_ld_library_path_subprocess)
    #    LogUtil.die(Common.scriptname, "failed to source {} to update LD_LIBRARY_PATH (errmsg: {})".format(bash_source_filepath, update_ld_library_path_errstr))

    LogUtil.emphasize(Common.scriptname, "Please update LD_LIBRARY_PATH by this command: source {}".format(bash_source_filepath))
else:
    LogUtil.dump(Common.scriptname, "LD_LIBRARY_PATH alreay contains all target libraries")
