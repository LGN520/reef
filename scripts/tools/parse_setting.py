#!/usr/bin/env python3
# parse_setting: parse profile.json to get value corresponding to keystr (used by Makefile)

import os

from ..common import *

if len(sys.argv) != 2:
    LogUtil.die(Common.scriptname, "Usage: python3 -m scripts.tools.parse_setting keystr")

keystr = sys.argv[1]
value = JsonUtil.getValueForKeystr(Common.scriptname, keystr)
print("JSON value: {}".format(value)) # NOTE: used by Makefile to dig value out -> MUST be the same as Makefile