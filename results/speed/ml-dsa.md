# Speed Evaluation: ml-dsa

- Commit: `b6ec2a12f00d2aff83b77d21b37f8777499c1a91` (mupq `0c40d571eac6876bef256b564ce760def433e805`), rows of all implementations but `m4fstack`
- Date: Fri Oct 23 00:21:00 EDT 2026
- Commit of the `m4fstack` rows: `cfb7d62c8aa45915ed03b06537b41ac5000f939c` (mupq `9b966d8c9f7a1e6b7c45daf8eb9c88619c73a07e`)
- Date of the `m4fstack` rows: Mon Dec  7 15:52:07 2026
- Platform: `nucleo-l4r5zi`
- Toolchain: arm-none-eabi-gcc (Arm GNU Toolchain 15.3.Rel1 (Build arm-15.149)) 15.3.1 20260627
- Build: `--opt speed` (`-O3 -g3`), each implementation compiled as one translation unit (`AIO=1`), no LTO
- Clock: 20 MHz (`CLOCK_BENCHMARK`)
- Iterations: 100

## Signature Schemes

| scheme | implementation | key generation [cycles] | sign [cycles] | verify [cycles] |
| ------ | -------------- | ----------------------- | ------------- | --------------- |
| ml-dsa-44 (100 executions) | clean | AVG: 1,794,242 <br /> MIN: 1,758,149 <br /> MAX: 1,834,091 | AVG: 7,492,483 <br /> MIN: 3,064,633 <br /> MAX: 29,188,755 | AVG: 1,951,884 <br /> MIN: 1,951,562 <br /> MAX: 1,952,292 |
| ml-dsa-44 (100 executions) | m4f | AVG: 1,420,177 <br /> MIN: 1,386,191 <br /> MAX: 1,451,394 | AVG: 3,813,254 <br /> MIN: 1,807,527 <br /> MAX: 14,313,819 | AVG: 1,420,317 <br /> MIN: 1,419,638 <br /> MAX: 1,420,929 |
| ml-dsa-44 (100 executions) | m4fstack | AVG: 1,797,417 <br /> MIN: 1,676,164 <br /> MAX: 1,892,992 | AVG: 9,076,429 <br /> MIN: 2,564,742 <br /> MAX: 37,996,882 | AVG: 2,914,021 <br /> MIN: 2,874,744 <br /> MAX: 2,946,451 |
| ml-dsa-65 (100 executions) | clean | AVG: 3,092,467 <br /> MIN: 3,091,562 <br /> MAX: 3,093,824 | AVG: 11,748,860 <br /> MIN: 4,732,542 <br /> MAX: 53,533,056 | AVG: 3,211,332 <br /> MIN: 3,211,011 <br /> MAX: 3,211,664 |
| ml-dsa-65 (100 executions) | m4f | AVG: 2,520,953 <br /> MIN: 2,519,724 <br /> MAX: 2,522,137 | AVG: 6,312,633 <br /> MIN: 2,918,415 <br /> MAX: 19,383,083 | AVG: 2,415,782 <br /> MIN: 2,414,950 <br /> MAX: 2,416,458 |
| ml-dsa-65 (100 executions) | m4fstack | AVG: 3,428,835 <br /> MIN: 3,424,108 <br /> MAX: 3,436,055 | AVG: 15,459,474 <br /> MIN: 4,039,392 <br /> MAX: 74,750,803 | AVG: 5,114,438 <br /> MIN: 5,075,283 <br /> MAX: 5,151,450 |
| ml-dsa-87 (100 executions) | clean | AVG: 5,148,455 <br /> MIN: 5,106,155 <br /> MAX: 5,204,052 | AVG: 13,361,516 <br /> MIN: 7,441,423 <br /> MAX: 45,223,059 | AVG: 5,364,286 <br /> MIN: 5,363,848 <br /> MAX: 5,364,664 |
| ml-dsa-87 (100 executions) | m4f | AVG: 4,268,327 <br /> MIN: 4,213,199 <br /> MAX: 4,321,980 | AVG: 7,973,867 <br /> MIN: 4,882,964 <br /> MAX: 20,762,879 | AVG: 4,193,890 <br /> MIN: 4,192,858 <br /> MAX: 4,195,005 |
| ml-dsa-87 (100 executions) | m4fstack | AVG: 5,785,600 <br /> MIN: 5,522,581 <br /> MAX: 6,010,632 | AVG: 19,260,307 <br /> MIN: 6,462,064 <br /> MAX: 81,906,877 | AVG: 8,744,077 <br /> MIN: 8,714,184 <br /> MAX: 8,788,619 |

## Reproducing

```sh
git clone --recursive https://github.com/mupq/pqm4.git && cd pqm4
git checkout b6ec2a12f00d2aff83b77d21b37f8777499c1a91
git submodule update --init --recursive
python3 -m venv .venv && . .venv/bin/activate && pip install -r requirements.txt
# selects the probe of the board measured here, for setups with several boards attached
export MUPQ_OPENOCD_SERIAL=066BFF575550897767144107
# the serial port of that board on the measuring host
UART=/dev/tty.usbmodem1103
rm -rf obj elf bin bin-host benchmarks
# writes the raw results to benchmarks/speed/
python3 benchmarks.py -p nucleo-l4r5zi -u "$UART" -i 100 --nostack --nohashing --nosize ml-dsa-44 ml-dsa-65 ml-dsa-87
# reads benchmarks/, writes benchmarks/converted.md
python3 convert_benchmarks.py md > benchmarks/converted.md
# reads benchmarks/converted.md, writes results/runs/ml-dsa/speed/converted.md
python3 results/record.py speed benchmarks/converted.md results/runs/ml-dsa/speed/converted.md ml-dsa-44 ml-dsa-65 ml-dsa-87
# reads results/runs/, writes summary.md and the family pages under results/
python3 results/build.py results/runs results
```

## Reproducing the `m4fstack` rows

```sh
git clone --recursive https://github.com/mupq/pqm4.git && cd pqm4
git checkout cfb7d62c8aa45915ed03b06537b41ac5000f939c
git submodule update --init --recursive
python3 -m venv .venv && . .venv/bin/activate && pip install -r requirements.txt
# this run measured the m4fstack implementation only, with a runner that skips the others
# benchmarks.py has no option for one implementation, so the step below measures all of them
# selects the probe of the board measured here, for setups with several boards attached
export MUPQ_OPENOCD_SERIAL=066EFF363732594D43255352
# the serial port of that board on the measuring host
UART=/dev/tty.usbmodem1103
rm -rf obj elf bin bin-host benchmarks
# writes the raw results to benchmarks/speed/
python3 benchmarks.py -p nucleo-l4r5zi -u "$UART" -i 100 --nostack --nohashing --nosize ml-dsa-44 ml-dsa-65 ml-dsa-87
# reads benchmarks/, writes benchmarks/converted.md, whose m4fstack rows reproduce those of this record
python3 convert_benchmarks.py md > benchmarks/converted.md
```
