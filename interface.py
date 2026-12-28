# SPDX-License-Identifier: Apache-2.0 or CC0-1.0
import argparse

from mupq import mupq

DEFAULT_UART = "/dev/ttyUSB0"


def parse_arguments():
    parser = argparse.ArgumentParser(description="PQM4 Specific Settings")
    parser.add_argument(
        "-p",
        "--platform",
        help="The PQM4 platform",
        choices=["stm32f4discovery", "nucleo-l476rg", "nucleo-l4r5zi", "cw308t-stm32f3", "cw308t-stm32f415", "mps2-an386"],
        default="stm32f4discovery",
    )
    parser.add_argument(
        "-o",
        "--opt",
        help="Optimization flags",
        choices=["speed", "size", "debug"],
        default="speed",
    )
    parser.add_argument(
        "-l", "--lto", help="Enable LTO flags", default=False, action="store_true"
    )
    parser.add_argument(
        "--no-aio", help="Disable all-in-one compilation", default=False, action="store_true"
    )
    parser.add_argument("-u", "--uart", default=DEFAULT_UART, help="Path to UART output")
    parser.add_argument(
        "--itm", help="Read the output over ITM/SWO with OpenOCD (stm32f4discovery)", default=False, action="store_true"
    )
    parser.add_argument("-i", "--iterations", type=int, default=1, help="Number of iterations for benchmarks")
    return parser.parse_known_args()


def get_settings(args):
    """Get build settings without opening a connection to the board."""
    bin_type = 'hex' if args.platform in ('nucleo-l4r5zi', 'cw308t-stm32f3', 'cw308t-stm32f415') else 'bin'
    return M4Settings(
        args.platform, args.opt, args.lto, not args.no_aio, args.iterations,
        bin_type, uart=args.uart, itm=args.itm,
    )


class M4Settings(mupq.PlatformSettings):
    #: Specify folders to include
    scheme_folders = [  # mupq.PlatformSettings.scheme_folders + [
        ("pqm4", "crypto_kem", ""),
        ("pqm4", "crypto_sign", ""),
        ("mupq", "mupq/crypto_kem", ""),
        ("mupq", "mupq/crypto_sign", ""),
        ("pqclean", "mupq/pqclean/crypto_kem", "PQCLEAN"),
        ("pqclean", "mupq/pqclean/crypto_sign", "PQCLEAN"),
    ]

    platform_memory = {
        'stm32f4discovery': 128*1024,
        'nucleo-l476rg': 128*1024,
        'cw308t-stm32f3': 40*1024,
        'cw308t-stm32f415': 192*1024,
        'mps2-an386': 4096*1024,
        'nucleo-l4r5zi': 640*1024
    }

    def __init__(self, platform, opt="speed", lto=False, aio=False, iterations=1,
                 binary_type='bin', *, uart=DEFAULT_UART, itm=False):
        """Initialize with a specific platform"""
        import skiplist
        if itm and platform != 'stm32f4discovery':
            raise NotImplementedError("--itm is supported on the stm32f4discovery only")
        if platform not in self.platform_memory:
            raise NotImplementedError("Unsupported Platform")
        self.platform = platform
        self.uart = uart
        self.itm = itm
        self.skip_list = []
        for impl in skiplist.skip_list:
            if impl['estmemory'] > self.platform_memory[platform]:
                impl = impl.copy()
                del impl['estmemory']
                self.skip_list.append(impl)
        self.skip_list.append({'implementation': 'vec'})
        self.binary_type = binary_type
        optflags = {"speed": [], "size": ["OPT_SIZE=1"], "debug": ["DEBUG=1"]}
        if opt not in optflags:
            raise ValueError(f"Optimization flag should be in {list(optflags.keys())}")
        super(M4Settings, self).__init__()
        self.makeflags = [f"PLATFORM={platform}"]
        self.makeflags += [f"MUPQ_ITERATIONS={iterations}"]
        self.makeflags += optflags[opt]
        self.iterations = iterations
        if lto:
            self.makeflags += ["LTO=1"]
        else:
            self.makeflags += ["LTO="]
        if aio:
            self.makeflags += ["AIO=1"]
        else:
            self.makeflags += ["AIO="]
        # Clear the retained make variable when switching back to UART.
        self.makeflags += [f"SERIAL_ITM={'1' if self.itm else ''}"]

    def open_platform(self):
        """Create the board or emulator interface only when running binaries."""
        from mupq import platforms

        if self.itm:
            return platforms.OpenOCDITM("board/stm32f4discovery.cfg", "stm32f4x.tpiu")
        if self.platform in ('stm32f4discovery', 'nucleo-l476rg'):
            return platforms.StLink(self.uart)
        if self.platform == 'nucleo-l4r5zi':
            return platforms.OpenOCD("st_nucleo_l4r5.cfg", self.uart)
        if self.platform in ('cw308t-stm32f3', 'cw308t-stm32f415'):
            return platforms.ChipWhisperer()
        if self.platform == 'mps2-an386':
            return platforms.Qemu('qemu-system-arm', self.platform)
        raise NotImplementedError("Unsupported Platform")
