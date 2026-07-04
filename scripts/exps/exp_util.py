#!/usr/bin/env python3
# exp_util: utilities for experiments

class ExpUtil:

    @classmethod
    def getCliStr(cls, **kwargs):
        cli_str = ""
        for k, v in kwargs.items():
            if cli_str == "":
                cli_str = "--{} {}".format(k, v)
            else:
                cli_str += " --{} {}".format(k, v)
        return cli_str
