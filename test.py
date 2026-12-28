#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 or CC0-1.0
from mupq import mupq
from interface import parse_arguments, get_settings

import sys

if __name__ == "__main__":
    args, rest = parse_arguments()
    settings = get_settings(args)
    with settings.open_platform() as platform:
        test = mupq.SimpleTest(settings, platform)
        if test.test_all(rest):
            sys.exit(1)
