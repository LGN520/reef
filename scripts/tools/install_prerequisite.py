#!/usr/bin/env python3
# install_prerequisite: install pre-requisites automatically

import os
import sys

from ..common import *

is_clear_tarball = False # whether to clear intermediate tarball files

# Variables to control whether to install the corresponding softwares
is_upgrade_python3 = True
is_install_pylib = True
is_upgrade_gcc = True
is_link_cpp = True
is_upgrade_cmake = True

# Variables to control whether to change system settings
is_update_udpbuffer_size = True
is_update_swapspace_size = False # NOTE: ONLY set as True for local testbed, yet keep as False for real-network testbed due to limited disk space

# (1) Upgrade python3 if necessary

if is_upgrade_python3:
    python3_software_name = "python3"
    python3_target_version = "3.11.13" # NOTE: we just need python3 (e.g., python 3.6.9 for Ubuntu 18.04 and python 3.7.5 for Ubuntu 20.04)
    python3_checkversion_cmd = "python3 --version"
    need_upgrade_python3, python3_old_version = SubprocessUtil.checkVersion(Common.scriptname, python3_software_name, python3_target_version, python3_checkversion_cmd)

    if need_upgrade_python3:
        if python3_old_version != None: # Already with python3
            python3_preferred_binpath = PathUtil.getPreferredDirpathForTarget(Common.scriptname, python3_software_name) # e.g., /usr/local/bin

            python3_old_canonical_filepath = SubprocessUtil.getCanonicalFilepath(Common.scriptname, python3_software_name, python3_old_version)
            need_preserve_old_python3 = SubprocessUtil.checkAlternative(Common.scriptname, python3_software_name, python3_old_canonical_filepath)

            if need_preserve_old_python3:
                SubprocessUtil.preserveOldAlternative(Common.scriptname, python3_software_name, python3_preferred_binpath, python3_old_canonical_filepath)
            else:
                LogUtil.dump(Common.scriptname, "old python3 has been preserved")

            SubprocessUtil.upgradeByApt(Common.scriptname, python3_software_name, python3_software_name)

            # Double-check version after upgrade
            still_need_upgrade, python3_new_version = SubprocessUtil.checkVersion(Common.scriptname, python3_software_name, python3_target_version, python3_checkversion_cmd)
            if still_need_upgrade:
                LogUtil.die(Common.scriptname, "failed to upgrade python3 which is still {} < {}!".format(python3_new_version, python3_target_version))
            else:
                LogUtil.dump(Common.scriptname, "python3 has been upgraded to {} >= {} successfully!".format(python3_new_version, python3_target_version))

            python3_new_canonical_filepath = SubprocessUtil.getCanonicalFilepath(Common.scriptname, python3_software_name, python3_new_version)
            need_preserve_new_python3 = SubprocessUtil.checkAlternative(Common.scriptname, python3_software_name, python3_new_canonical_filepath)

            if need_preserve_new_python3:
                SubprocessUtil.preserveNewAlternative(Common.scriptname, python3_software_name, python3_preferred_binpath, python3_new_canonical_filepath)
            else:
                LogUtil.dump(Common.scriptname, "new python3 has been preserved")
        else: # No python3
            SubprocessUtil.installByApt(Common.scriptname, python3_software_name, python3_software_name)
            
            # Double-check version after upgrade
            still_need_upgrade, python3_new_version = SubprocessUtil.checkVersion(Common.scriptname, python3_software_name, python3_target_version, python3_checkversion_cmd)
            if still_need_upgrade:
                LogUtil.die(Common.scriptname, "failed to install python3 which is still {} < {}!".format(python3_new_version, python3_target_version))
            else:
                LogUtil.dump(Common.scriptname, "python3 has been installed to {} >= {} successfully!".format(python3_new_version, python3_target_version))
    print("")

# (2) Install pip3 and python libraries (some required by scripts/common.py)

if is_install_pylib:
    # Install python3-pip for pip install
    pip3_software_name = "python3-pip"
    SubprocessUtil.installByApt(Common.scriptname, pip3_software_name, pip3_software_name)

    pylib_requirement_filepath = "scripts/requirements.txt"
    LogUtil.prompt(Common.scriptname, "install python libraries based on {}...".format(pylib_requirement_filepath))
    pylib_install_cmd = "python3 -m pip install -r {}".format(pylib_requirement_filepath)

    pylib_install_subprocess = SubprocessUtil.runCmd(pylib_install_cmd, is_capture_output=False)
    if pylib_install_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to install python libraries based on {}".format(pylib_requirement_filepath))
    print("")

# (3) Upgrade gcc/g++ if necessary

# For gcc/g++
compiler_preferred_binpaths = {}
for compiler_name in ["gcc", "g++"]:
    compiler_preferred_binpaths[compiler_name] = PathUtil.getPreferredDirpathForTarget(Common.scriptname, compiler_name) # e.g., /usr/local/bin
compiler_installpath = "/usr" # Installed by apt
compiler_install_binpath = "{}/bin".format(compiler_installpath) # /usr/bin

compiler_target_version = "9.4.0"
if is_upgrade_gcc:
    # Install software-properties-common for add-apt-repository
    common_properties_software_name = "software-properties-common"
    SubprocessUtil.installByApt(Common.scriptname, common_properties_software_name, common_properties_software_name)

    is_add_apt_repo_for_compiler = False
    for compiler_name in ["gcc", "g++"]:
        compiler_checkversion_cmd = "{} --version".format(compiler_name)
        need_upgrade_compiler, compiler_old_version = SubprocessUtil.checkVersion(Common.scriptname, compiler_name, compiler_target_version, compiler_checkversion_cmd)
        
        if need_upgrade_compiler:
            compiler_old_canonical_filepath = SubprocessUtil.getCanonicalFilepath(Common.scriptname, compiler_name, compiler_old_version)
            need_preserve_old_compiler = SubprocessUtil.checkAlternative(Common.scriptname, compiler_name, compiler_old_canonical_filepath)
            if need_preserve_old_compiler:
                SubprocessUtil.preserveOldAlternative(Common.scriptname, compiler_name, compiler_preferred_binpaths[compiler_name], compiler_old_canonical_filepath)
            else:
                LogUtil.dump(Common.scriptname, "old {} has been preserved".format(compiler_name))

            # Only need to add once for gcc/g++
            if not is_add_apt_repo_for_compiler:
                LogUtil.prompt(Common.scriptname, "add apt repo for {}...".format(compiler_name))
                compiler_addrepo_cmd = "sudo add-apt-repository ppa:ubuntu-toolchain-r/test && sudo apt update"
                compiler_addrepo_subprocess = SubprocessUtil.runCmd(compiler_addrepo_cmd, is_capture_output = False)
                if compiler_addrepo_subprocess.returncode != 0:
                    LogUtil.die(Common.scriptname, "failed to add apt repo for {} (errmsg: {})".format(compiler_name, SubprocessUtil.getSubprocessErrstr(compiler_addrepo_subprocess)))
                is_add_apt_repo_for_compiler = True

            compiler_apt_targetname = "{}-9".format(compiler_name)
            SubprocessUtil.installByApt(Common.scriptname, compiler_name, compiler_apt_targetname)

            compiler_install_filepath = "{}/{}".format(compiler_install_binpath, compiler_apt_targetname)
            SubprocessUtil.preserveNewAlternative(Common.scriptname, compiler_name, compiler_preferred_binpaths[compiler_name], compiler_install_filepath)
    print("")
    
# (4) Link g++ to c++ for cachelib to compile libfolly

if is_link_cpp:
    cpp_software_name = "c++"
    cpp_checkversion_cmd = "c++ --version"
    need_link_cpp, _ = SubprocessUtil.checkVersion(Common.scriptname, cpp_software_name, compiler_target_version, cpp_checkversion_cmd)

    if need_link_cpp:
        LogUtil.prompt(Common.scriptname, "link g++-9 to c++ binary...")
        link_cpp_cmd = "sudo mv $(which c++) $(which c++).bak; sudo ln -s {0}/g++ {0}/c++".foramt(compiler_preferred_binpaths["g++"])
        link_cpp_subprocess = SubprocessUtil.runCmd(link_cpp_cmd)
        if link_cpp_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to link g++-9 to c++ binary (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(link_cpp_subprocess)))
    print("")

# (5) Upgrade CMake if necessary (required by cachelib for CMake 3.12 or higher)

if is_upgrade_cmake:
    cmake_software_name = "cmake"
    cmake_target_version = "3.20.5" # NOTE: we just need cmake >= 3.12 (e.g., cmake 3.20.5 for Ubuntu 18.04 and cmake 3.28.2 for Ubuntu 20.04)
    cmake_checkversion_cmd = "cmake --version"
    need_upgrade_cmake, cmake_old_version = SubprocessUtil.checkVersion(Common.scriptname, cmake_software_name, cmake_target_version, cmake_checkversion_cmd)

    if need_upgrade_cmake:
        cmake_preferred_binpath = None

        if cmake_old_version != None: # Already with cmake
            if cmake_preferred_binpath is None:
                cmake_preferred_binpath = PathUtil.getPreferredDirpathForTarget(Common.scriptname, cmake_software_name) # e.g., /usr/local/bin

            # Preserve old cmake if necessary
            cmake_old_canonical_filepath = SubprocessUtil.getCanonicalFilepath(Common.scriptname, cmake_software_name, cmake_old_version)
            need_preserve_old_cmake = SubprocessUtil.checkAlternative(Common.scriptname, cmake_software_name, cmake_old_canonical_filepath)
            if need_preserve_old_cmake:
                SubprocessUtil.preserveOldAlternative(Common.scriptname, cmake_software_name, cmake_preferred_binpath, cmake_old_canonical_filepath)
            else:
                LogUtil.dump(Common.scriptname, "old {} has been preserved".format(cmake_software_name))

        LogUtil.prompt(Common.scriptname, "check apt repo for CMake...")
        is_add_apt_repo_for_cmake = True
        cmake_repo_website = "https://apt.kitware.com/ubuntu"
        cmake_check_apt_repo_cmd = "sudo grep ^ /etc/apt/sources.list /etc/apt/sources.list.d/* | grep {}".format(cmake_repo_website)
        cmake_check_apt_repo_subprocess = SubprocessUtil.runCmd(cmake_check_apt_repo_cmd)
        if cmake_check_apt_repo_subprocess.returncode != 0:
            cmake_check_apt_repo_errstr = SubprocessUtil.getSubprocessErrstr(cmake_check_apt_repo_subprocess)
            # OBSOLETE: if no files under /etc/apt/sources.list.d/, an error of "/etc/apt/sources.list.d/*: No such file or directory" will be raised
            # if cmake_check_apt_repo_errstr != "":
            #     LogUtil.die(Common.scriptname, "failed to check apt repo for CMake (errmsg: {})".format(cmake_check_apt_repo_errstr))
            # else:
            #     is_add_apt_repo_for_cmake = True
            is_add_apt_repo_for_cmake = True
        else:
            cmake_check_apt_repo_outputstr = SubprocessUtil.getSubprocessOutputstr(cmake_check_apt_repo_subprocess)
            if cmake_repo_website in cmake_check_apt_repo_outputstr:
                is_add_apt_repo_for_cmake = False
            else:
                is_add_apt_repo_for_cmake = True

        if is_add_apt_repo_for_cmake:
            LogUtil.prompt(Common.scriptname, "Add apt repo for CMake...")
            cmake_add_apt_repo_cmd = "wget -O - https://apt.kitware.com/keys/kitware-archive-latest.asc 2>/dev/null | sudo apt-key add - && sudo apt-add-repository -y 'deb https://apt.kitware.com/ubuntu/ {} main' && sudo apt-get update && sudo apt-get install kitware-archive-keyring && sudo apt-key --keyring /etc/apt/trusted.gpg del C1F34CDD40CD72DA".format(Common.kernel_codename)
            cmake_add_apt_repo_subprocess = SubprocessUtil.runCmd(cmake_add_apt_repo_cmd, is_capture_output=False)
            if cmake_add_apt_repo_subprocess.returncode != 0:
                LogUtil.die(Common.scriptname, "failed to add apt repo for CMake (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(cmake_add_apt_repo_subprocess)))
        
        cmake_apt_targetname = "cmake"
        SubprocessUtil.installByApt(Common.scriptname, cmake_software_name, cmake_apt_targetname)

        # NOTE: as cmake apt target name is the same as cmake software name, we have to get new canonical filepath for cmake to preserve new alternative
        tmp_need_upgrade_cmake, cmake_new_version = SubprocessUtil.checkVersion(Common.scriptname, cmake_software_name, cmake_target_version, cmake_checkversion_cmd)
        if tmp_need_upgrade_cmake:
            LogUtil.die(Common.scriptname, "cmake {} has NOT been upgraded to >= {} successfully!".format(cmake_new_version, cmake_target_version))
        else:
            if cmake_new_version is None:
                LogUtil.die(Common.scriptname, "cmake has NOT been installed successfully!")
            else:
                if cmake_preferred_binpath is None:
                    cmake_preferred_binpath = PathUtil.getPreferredDirpathForTarget(Common.scriptname, cmake_software_name) # e.g., /usr/local/bin
                
                cmake_new_canonical_filepath = SubprocessUtil.getCanonicalFilepath(Common.scriptname, cmake_software_name, cmake_new_version) # /usr/bin/cmake-3.25.2
                SubprocessUtil.preserveNewAlternative(Common.scriptname, cmake_software_name, cmake_preferred_binpath, cmake_new_canonical_filepath)
    print("")

# (6) Change system settings

## (6.1) Set UDP buffer size

if is_update_udpbuffer_size:
    LogUtil.prompt(Common.scriptname, "check net.core.rmem_max...")
    target_rmem_max = 16777216
    need_set_rmem_max = False
    check_rmem_max_cmd = "sysctl -a 2>/dev/null | grep net.core.rmem_max"
    check_rmem_max_subprocess = SubprocessUtil.runCmd(check_rmem_max_cmd)
    if check_rmem_max_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to check net.core.rmem_max (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(check_rmem_max_subprocess)))
    else:
        check_rmem_max_outputstr = SubprocessUtil.getSubprocessOutputstr(check_rmem_max_subprocess)
        cur_rmem_max = int(check_rmem_max_outputstr.split("=")[-1])
        if cur_rmem_max < target_rmem_max:
            LogUtil.dump(Common.scriptname, "current net.core.rmem_max {} < target {}, which needs reset".format(cur_rmem_max, target_rmem_max))
            need_set_rmem_max = True
        else:
            LogUtil.dump(Common.scriptname, "current net.core.rmem_max {} already >= target {}, which does not need reset".format(cur_rmem_max, target_rmem_max))

    if need_set_rmem_max:
        LogUtil.prompt(Common.scriptname, "set net.core.rmem_max as {}...".format(target_rmem_max))
        set_rmem_max_cmd = "sudo sysctl -w net.core.rmem_max={}".format(target_rmem_max)
        set_rmem_max_subprocess = SubprocessUtil.runCmd(set_rmem_max_cmd)
        if set_rmem_max_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to set net.core.rmem_max (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(set_rmem_max_subprocess)))

## (6.2) Set swap memory size (to avoid triggering memory usage bugs of some baselines, e.g., SegCache and GL-Cache, which may incur memory leakage in their own source code)

# Related commands include: cat /proc/swaps, df -h, and lsblk to check swap files; fdisk /dev/sda, pvcreate /dev/sda3, vgextend vgname /dev/sda3, vgs, lvscan, lvextend -L +1T /dev/vgname/lvname, and resize2fs /dev/mapper/vgname-lvname to allocate sufficient space for /swapfile.

if is_update_swapspace_size:
    swapfile_path = "/swapfile"
    swapfile_size_gb = 200 # 200 GiB

    # Check file existence
    is_swapfile_exist = False
    check_swapfile_cmd = "sudo ls {}".format(swapfile_path)
    check_swapfile_subprocess = SubprocessUtil.runCmd(check_swapfile_cmd, is_capture_output=False)
    if check_swapfile_subprocess.returncode != 0:
        is_swapfile_exist = False
        LogUtil.dump(Common.scriptname, "Swap file {} does not exist...".format(swapfile_path))
    else:
        is_swapfile_exist = True

    # Check file size
    is_swapfile_large_enough = False
    if is_swapfile_exist:
        check_swapfile_size_cmd = "sudo du {} | awk '{{print $1}}'".format(swapfile_path)
        check_swapfile_size_subprocess = SubprocessUtil.runCmd(check_swapfile_size_cmd)
        if check_swapfile_size_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to check swap file size (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(check_swapfile_size_subprocess)))
        else:
            tmp_swapfile_size_gb = int(SubprocessUtil.getSubprocessOutputstr(check_swapfile_size_subprocess)) / 1024 / 1024
            if tmp_swapfile_size_gb >= swapfile_size_gb:
                is_swapfile_large_enough = True
            else:
                LogUtil.dump(Common.scriptname, "Swap file {} exists yet not large enough ({} GiB < {} GiB)...".format(swapfile_path, tmp_swapfile_size_gb, swapfile_size_gb))

    # Create swap file if necessary
    LogUtil.prompt(Common.scriptname, "Set swap size {} as {}G for baselines with memory issues (e.g., GL-Cache and SegCache)...".format(swapfile_path, swapfile_size_gb))
    set_swap_size_cmd = ""
    if not is_swapfile_exist or not is_swapfile_large_enough:
        set_swap_size_cmd = "sudo swapoff -a && sudo fallocate -l {0}G {1} && sudo mkswap {1} && sudo swapon {1}".format(swapfile_size_gb, swapfile_path)
    else:
        set_swap_size_cmd = "sudo swapoff -a && sudo swapon {}".format(swapfile_path)
    set_swap_size_subprocess = SubprocessUtil.runCmd(set_swap_size_cmd, is_capture_output=False)
    if set_swap_size_subprocess.returncode != 0:
        LogUtil.die(Common.scriptname, "failed to set swap size as {}G (errmsg: {})".format(SubprocessUtil.getSubprocessErrstr(swapfile_size_gb, set_swap_size_subprocess)))

    # NOTE: if you don't have sufficient space for /swapfile, you can also allocate a new logical volume for swap.
    # Suppose that you need to reduce existing logical volume first to allocate a new one for swap -> here is my example:
    # (1) Reduce existing logical volume
    # sudo lsof /home/projects/sysheng/covered-private # Check if any file in the mount point of existing logical volume is open -> kill corresponding processes if any
    # sudo umount -v /home/projects/sysheng/covered-private # Unmount the existing logical volume
    # sudo e2fsck -ff /home/mapper/ubuntu--vg-ubuntu--lg # Verify FS in the existing logibal volume
    # sudo resize2fs /dev/mapper/ubuntu--vg-ubuntu--lg 2200G # Shrink FS from 2.7T to 2.2T in the existing logical volume
    # sudo lvreduce -L 2200G /dev/mapper/ubuntu--vg-ubuntu--lg # Shrink the existing logical volume from 2.7T to 2.2T
    # sudo resize2fs /dev/mapper/ubuntu--vg-ubuntu--lg # Resize FS to use all space of the existing logical volume
    # sudo e2fsck -ff /home/mapper/ubuntu--vg-ubuntu--lg # Verify FS in the existing logibal volume again
    # (2) Create new logical volume for swap
    # sudo swapoff -a # Turn off swap
    # sudo lvs/lvscan/lvdisplay/vgs/vgscan/vgdisplay # Check existing logical volumes and volume groups
    # sudo lvcreate -L 200G -n swap-lv ubuntu-vg # Create a new logical volume for swap
    # sudo mkswap /dev/mapper/ubuntu--vg-swap--lv # Make swap space in the new logical volume (use mkfs.xfs instead of mkswap to install FS if you create a new volume for normal usage)
    # sudo swapon /dev/mapper/ubuntu--vg-swap--lv # Turn on swap