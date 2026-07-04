#!/usr/bin/env python3
# JsonUtil: parse profile.json to get json content

import json

from .logutil import *

class JsonUtil:
    setting_jsonobj_ = None
    with open('profile.json', 'r') as f:
        setting_jsonobj_ = json.load(f)

    @classmethod
    def getValueForKeystr(cls, scriptname, keystr):
        if cls.setting_jsonobj_ is None:
            LogUtil.die(scriptname, "profile.json not loaded")

        keystr.strip()
        if keystr not in cls.setting_jsonobj_.keys():
            LogUtil.die(scriptname, "Key not found in profile.json: " + keystr)
        else:
            return cls.setting_jsonobj_[keystr]
    
    @classmethod
    def getFullPathForKeystr(cls, scriptname, keystr, proj_dirname):
        tmp_path_fromjson = cls.getValueForKeystr(scriptname, keystr)
        tmp_path = ""
        if tmp_path_fromjson[0] == "/": # Absolute path
            tmp_path = tmp_path_fromjson
        else: # Relative path
            tmp_path = "{}/{}".format(proj_dirname, tmp_path_fromjson)
        return tmp_path