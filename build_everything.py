#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 or CC0-1.0
"""
Builds all of the binaries without flashing them.
"""
from interface import parse_arguments, get_settings
from mupq import mupq


if __name__ == "__main__":
    args, rest = parse_arguments()
    mupq.BuildAll(get_settings(args)).test_all(rest)
