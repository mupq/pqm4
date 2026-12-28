# Setup/Installation
The testing and benchmarking framework of **pqm4** targets several development
boards, all featuring an ARM Cortex-M4 chip:

* `nucleo-l4r5zi` (default board for measurements): The [NUCLEO-L4R5ZI board](https://www.st.com/en/evaluation-tools/nucleo-l4r5zi.html)
  featuring 2MB of Flash and 640KB of RAM. This board does not require a
  separate USB serial interface converter.
* `stm32f4discovery`: The [STM32F4 Discovery board](https://www.st.com/en/evaluation-tools/stm32f4discovery.html)
  featuring 1MB of Flash, and 192KB of RAM. The output is read either through a
  USB-TTL converter on USART2 (with a 2-pin dupont / jumper cable), or over the
  on-board ST-LINK with `--itm`, which needs the mini-USB cable only.
* `nucleo-l476rg`: The [NUCLEO-L476RG board](https://www.st.com/en/evaluation-tools/nucleo-l476rg.html)
  featuring 1MB of Flash and 128KB of RAM. This board does not require a
  separate USB serial interface converter.
* `cw308t-stm32f3`: The ChipWhisperer [CW308-STM32F3 target board](https://rtfm.newae.com/Targets/UFO%20Targets/CW308T-STM32F/)
  (in the F3 configuration) featuring 256KB of Flash and 40KB of RAM.
* `cw308t-stm32f415`: The ChipWhisperer CW308 target board with an STM32F415RGT6,
  featuring 1MB of Flash and 192KB of RAM (128KB main RAM and 64KB CCM).
* `mps2-an386`: The ARM MPS2(+) FPGA prototyping board when used with the
  ARM-Cortex M4 bitstream (see [ARM AN386](https://developer.arm.com/documentation/dai0386/c))
  featuring two 4MB RAM blocks, one used in lieu of Flash one as RAM. This board
  can also be simulated with the QEMU 5.2 simulator (the cycle counts are,
  however, meaningless in this case).

## Installing the ARM toolchain
The **pqm4** build system assumes that you have the [arm-none-eabi toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
toolchain installed. All benchmarks are performed using this toolchain.
The CI builds with Arm GNU Toolchain 15.3.Rel1.
On most Linux systems, the correct toolchain gets installed when you install the `arm-none-eabi-gcc` (or `gcc-arm-none-eabi`) package.  
On some Linux distributions, you will also have to explicitly install `libnewlib-arm-none-eabi` .

## Installing stlink
To flash binaries onto most development boards, **pqm4** is using [stlink](https://github.com/texane/stlink). 
Depending on your operating system, stlink may be available in your package manager -- if not, please
refer to the stlink Github page for instructions on how to [compile it from source](https://github.com/texane/stlink/blob/master/doc/compiling.md) 
(in that case, be careful to use libusb-1.0.0-dev, not libusb-0.1).

## Installing OpenOCD
For the `nucleo-l4r5zi` board, and for `--itm` on the `stm32f4discovery`, [OpenOCD](http://openocd.org) (tested with version 0.12) is used for flashing binaries.
Depending on your operating system, OpenOCD may be available in your package manager -- if not, please
refer to the OpenOCD README for instructions on how to [compile it from source](http://openocd.org/doc-release/README).

## Python3
The benchmarking scripts used in **pqm4** require Python >= 3.8.

## Installing pyserial
The host-side Python code for most platforms requires the [pyserial](https://github.com/pyserial/pyserial) module.
Your package repository might offer `python3-serial` (Debian, Ubuntu) or `python-pyserial` (Arch) or `python3-pyserial` (Fedora, openSUSE) or `pyserial` (Slack, CentOS, Gentoo) or `py3-pyserial` (Alpine) directly.
Alternatively, this can be easily installed from PyPA by calling `pip3 install -r requirements.txt`.
If you do not have `pip3` installed yet, you can typically find it as `python3-pip` (Debian, Ubuntu) or `python-pip` (Arch) using your package manager.

## Installing ChipWhisperer
The host-side Python code for the `cw308t-stm32f3` and `cw308t-stm32f415` boards requires the [chipwhisperer](https://chipwhisperer.readthedocs.io/en/latest/installing.html#install-repo-pypi) module.
If you don't target these boards, you can skip the installation.

## Installing QEMU >=5.2
The `mps2-an386` platform is simulated with the [QEMU](https://www.qemu.org/)
ARM system emulator. You'll need at least the version 5.2.
If you don't target this platform, you can skip the installation.

## Connecting the STM32F4 Discovery board to the host
Connect the board to your host machine using the mini-USB port. 
This provides it with power, and allows you to flash binaries onto the board. 
It should show up in `lsusb` as `STMicroelectronics ST-LINK/V2`.

If you are using a UART-USB connector that has a PL2303 chip on board (which appears to be the most common), 
the driver should be loaded in your kernel by default. If it is not, it is typically called `pl2303`. 
On macOS, you will still need to [install it](http://www.prolific.com.tw/US/ShowProduct.aspx?p_id=229&pcid=41) (and reboot). 
When you plug in the device, it should show up as `Prolific Technology, Inc. PL2303 Serial Port` when you type `lsusb`.

Using dupont / jumper cables, connect the `TX`/`TXD` pin of the USB connector to the `PA3` pin on the board, and connect `RX`/`RXD` to `PA2`. 
Depending on your setup, you may also want to connect the `GND` pins.

Without a USB-TTL converter, pass `--itm` to the scripts, e.g.,
`python3 test.py -p stm32f4discovery --itm ml-kem-768`. The firmware is then built
with `SERIAL_ITM=1` and sends its output over ITM stimulus port 0 (SWO, 2 MHz),
which [OpenOCD](http://openocd.org) captures through the ST-LINK.

## Downloading pqm4 and libopencm3
Finally, obtain the **pqm4** library and the submodules:
```
git clone --recursive https://github.com/mupq/pqm4.git
```

Now you may pick your platform and compile the code (adapt the `PLATFORM`
variable to your chosen platform and the number of threads in `-j4` to your PC accordingly):
```
make -j4 PLATFORM=stm32f4discovery
```

On the `stm32f4discovery`, `STACK_IN_CCM=1` places the stack in the 64 KiB CCM
instead of the main RAM, e.g., `make -j4 PLATFORM=stm32f4discovery STACK_IN_CCM=1`.
Implementations whose stack exceeds the CCM will fault.

On the libopencm3 platforms, `BAUD` sets the UART baud rate (default 38400), e.g.,
`make -j4 PLATFORM=nucleo-l4r5zi BAUD=115200`. Like `PLATFORM`, the value is kept until
`make clean`. The host scripts read at the rate in
the environment variable `MUPQ_BAUD`, which must match. The scripts build through `make`,
which takes `BAUD` from the environment as well:
```
export BAUD=115200
export MUPQ_BAUD=115200
python3 test.py -p nucleo-l4r5zi -u /dev/ttyACM0 ml-kem-768
```
