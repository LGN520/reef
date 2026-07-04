#!/usr/bin/env python3
# download_traces: download traces for evaluation

from ..common import *

# (1) Witty trace

witty_dirpath = "{}/witty".format(Common.trace_dirpath)
witty_url_prefix = "https://publicdata.caida.org/datasets/security/witty/data/witty/"
witty_tarball_filenames = ["witty.1079755300.pcap.gz", "witty.1079758900.pcap.gz"]

# Download tarball files
for tmp_tarball_filename in witty_tarball_filenames:
    tmp_tarball_url = "{}{}".format(witty_url_prefix, tmp_tarball_filename)
    tmp_tarball_filepath = "{}/{}".format(witty_dirpath, tmp_tarball_filename)
    SubprocessUtil.downloadTarball(Common.scriptname, tmp_tarball_filepath, tmp_tarball_url)

    # Check if need to decompress the tarball file
    tmp_pcap_filename = tmp_tarball_filename.replace(".gz", "")
    tmp_pcap_filepath = os.path.join(witty_dirpath, tmp_pcap_filename)
    need_decompress = not os.path.exists(tmp_pcap_filepath)

    # Decompress the tarball file if necessary
    if need_decompress:
        decompress_cmd = "cd {} && gunzip -c {} > {}".format(witty_dirpath, tmp_tarball_filename, tmp_pcap_filename)
        decompress_subprocess = SubprocessUtil.runCmd(decompress_cmd)
        if decompress_subprocess.returncode != 0:
            LogUtil.die(Common.scriptname, "failed to decompress {} (errmsg: {})".format(tmp_tarball_filename, SubprocessUtil.getSubprocessErrstr(decompress_subprocess)))
    else:
        LogUtil.dump(Common.scriptname, "{} exists ({} has been decompressed)".format(tmp_pcap_filepath, tmp_tarball_filepath))