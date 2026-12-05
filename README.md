# stm32-sensor-node

[![ci](https://github.com/anthony-firn/stm32-sensor-node/actions/workflows/ci.yml/badge.svg)](https://github.com/anthony-firn/stm32-sensor-node/actions/workflows/ci.yml)

Bare-metal C11 firmware for an STM32F407 (STM32F4 Discovery board). It reads
an I2C temperature/humidity sensor, runs a capacitive-touch style detector on
an ADC channel, and streams checksummed telemetry over a UART that also takes
commands. Everything is tested without hardware: host unit tests with
sanitizers, a `-Werror` cross-build, and end-to-end tests of the real ELF in
the [Renode](https://renode.io) emulator, all in GitHub Actions.

No RTOS, no HAL, no dynamic memory: CMSIS headers and direct register access.

## What it does

- **Sensor (I2C1).** Every `rate` ms it sends the SHT4x "measure, high
  repeatability" command (0xFD), waits 10 ms without blocking the loop, then
  reads 6 bytes: temperature word, CRC-8, humidity word, CRC-8. It checks
  both CRCs (Sensirion polynomial 0x31, init 0xFF), converts with integer
  math to hundredths of a degree and of a percent, and reports a frame.
  A bad CRC is never reported as a reading: it produces an error frame and
  bumps a counter. The framing is the same as the SHT3x family.
- **Touch (ADC1 channel 1, PA1).** Sampled every 10 ms. Like a
  charge-transfer count, the reading drops when a finger is present. A slow
  IIR baseline follows drift while the key is idle and freezes while it is
  touched; press and release use hysteresis (100 / 60 counts) and must hold
  for 3 samples (debounce). Events light the green LED (PD12).
- **Console (USART2, 115200 8N1).** The RX interrupt pushes bytes into a
  lock-free single-producer/single-consumer ring buffer; the main loop
  assembles lines and parses commands.
- **Telemetry frames**, NMEA style: `$TYPE,key=value,...*CS` + CRLF, where CS
  is the XOR of the characters between `$` and `*`.

```
$TEL,ms=2000,seq=2,t=23.45,rh=45.60,touch=0,raw=2000,base=2000*48
$EVT,ms=2730,touch=press,raw=1800,base=2000*27
$ERR,ms=3011,src=sht4x,code=crc*77
$OK,cmd=rate,rate=250*59
```

| Command      | Reply                                                                 |
|--------------|-----------------------------------------------------------------------|
| `status`     | `$OK,cmd=status,rate=..,uptime=..,tel=..,touch=..,crc_err=..,i2c_err=..,adc_err=..,rx_dropped=..*CS` |
| `rate <ms>`  | `$OK,cmd=rate,rate=<ms>*CS`, ms in 20..60000; else `$ERR,...,code=bad-arg` |
| `stall <ms>` | Diagnostic: blocks the main loop for 1..1000 ms while interrupts keep running, then `$OK,cmd=stall,stall=<ms>*CS` |
| `help`       | `$OK,cmd=help,usage=...*CS`                                           |
| anything else| `$ERR,...,src=console,code=unknown*CS`                                |

## Block diagram

```
                       STM32F407 @ 16 MHz HSI
 ┌───────────────────────────────────────────────────────────────────────┐
 │  USART2 RX IRQ ─► serial_rx: SPSC ring (64 B) + in-band gap markers  │
 │                          │                                            │
 │                          ▼              main loop, WFI when idle      │
 │                   line assembler ─► command parser ─► rate / status   │
 │                                                                       │
 │  SysTick 1 kHz ─► millis ─► 10 ms touch tick, `rate` ms sensor tick   │
 │                                                                       │
 │  ADC1 IN1 (PA1) ─► touch: baseline, hysteresis, debounce ─► $EVT, LED │
 │  I2C1 (PB6/PB9) ─► SHT4x @0x44: 0xFD, 10 ms, 6 B, CRC-8 ─► $TEL/$ERR  │
 │                                                                       │
 │  frame builder ($TYPE,k=v,...*CS) ─► USART2 TX (polled)               │
 └───────────────────────────────────────────────────────────────────────┘
```

## Layout

```
src/drivers/   register-level code: board (clock, SysTick, LED), gpio, uart,
               i2c, adc, startup (vector table, reset), linker script
src/lib/       hardware-free building blocks: crc8, ringbuf (SPSC), serial_rx
src/app/       application: main loop, console (lines + commands), frame,
               touch, sht4x (CRC check + conversion)
tests/host/    unit tests for everything in src/lib and src/app except main.c
tests/renode/  Robot Framework tests, Renode platform file, test-only model
third_party/   CMSIS-Core 5.9.0 and ST cmsis_device_f4 v2.6.12 headers (Apache-2.0)
```

About 1,400 lines of C in `src/`, comments included. Everything in `src/lib`
and `src/app` (except `main.c`) builds and runs on a PC; only `src/drivers`
touches registers.

## Running the tests

Host unit tests need only gcc and make:

```sh
make test        # gcc -fsanitize=address,undefined, -Wall -Wextra -Werror -Wconversion
make test-tsan   # same tests under ThreadSanitizer (includes a 2-thread ring buffer test)
```

Firmware (needs `arm-none-eabi-gcc`; CI uses 13.2.rel1 from Ubuntu 24.04):

```sh
make firmware    # build/fw/sensor-node.elf, -Wall -Wextra -Werror -Wconversion
make size        # flash and RAM use
```

v0.1 with arm-none-eabi-gcc 13.2.1 at `-Os`: 4,860 bytes of flash and
208 bytes of static RAM (`.data` + `.bss`). The stack is the rest of the
128 KiB SRAM; the linker script fails the build if less than 4 KiB is left.

Renode tests (needs [Renode](https://github.com/renode/renode/releases)
1.17.1 and `pip install -r <renode>/tests/requirements.txt`):

```sh
make firmware
renode-test tests/renode/sensor_node.robot
```

Static analysis (cppcheck 2.13 and clang-tidy 18 in CI):

```sh
make cppcheck    # all firmware sources, with the CMSIS headers
make tidy        # clang-tidy on the hardware-free modules, warnings are errors
```

Both fail the build on any finding. The first CI runs found two, both fixed
in code rather than suppressed: cppcheck `comparePointers` in the reset
handler (now sizes `.data`/`.bss` from addresses) and clang-tidy
`readability-avoid-nested-conditional-operator` in the parser. The only
suppressions are the vendored CMSIS/ST headers (`.cppcheck-suppressions`)
and five noisy clang-tidy checks listed with reasons in `.clang-tidy`. The
"N warnings generated" lines in the clang-tidy log count warnings in system
headers, which are filtered out.

### What the Renode tests check

| Test | How |
|------|-----|
| Boot banner | Wait for `sensor-node 0.1.0 ...` on USART2. |
| Sensor scaling | Set the model to 23.45 °C / 45.6 %RH, expect `t=23.45,rh=45.60`; change to -12.34 °C / 60 %RH at run time, expect `t=-12.34,rh=60.00`. Frame checksums are verified. |
| Corrupted CRC rejected | Flip a bit in the next frame's temperature CRC; expect `$ERR,...,code=crc`, then a good frame, then `crc_err=1` in `status`. |
| Touch press and release | Drop the ADC input from 2000 to 1800 counts; expect a press event, the LED on, `touch=1` in telemetry; restore it and expect a release and the LED off. |
| Rate command | `rate 250`, then two consecutive frames must be exactly 250 ms apart (firmware timestamps); `rate 5` is rejected. |
| RX overflow burst | `stall 200` blocks the main loop; a 201-byte burst then arrives at 115200 baud while the RX interrupt keeps filling the 64-byte ring. Expect exactly 137 bytes dropped, the damaged line rejected with `code=overflow`, the next command answered correctly, and valid telemetry afterwards. |

The sensor is Renode's own `SHT45` model, so the firmware's CRC and scaling
are checked against an independent implementation. The only project-written
model code is `tests/renode/Sht4xWithFaults.cs`, a 70-line wrapper that adds
CRC fault injection.

## Design notes

- **Ring buffer** (`src/lib/ringbuf.c`). Free-running 32-bit head/tail
  indices, power-of-two capacity, every slot usable. The ISR only writes
  `head`, the main loop only writes `tail`; C11 release/acquire atomics order
  the slot write before the index update. On Cortex-M4 these compile to plain
  loads and stores plus `dmb`. Tested single-threaded (including index
  wrap-around at 2^32) and with two real threads under TSan.
- **Overflow handling** (`src/lib/serial_rx.c`). When the ring is full, bytes
  are dropped and counted. When room returns, the ISR first inserts one marker
  byte at the exact position of the gap; a second marker value says the gap
  swallowed a line end. The line assembler then rejects exactly the damaged
  line and resynchronises, so a partial command such as `rate 5000` losing a
  `0` is never executed as `rate 500`.
- **I2C** (`src/drivers/i2c.c`). Polled master for the F4's I2C v1
  peripheral, following the reference manual sequences (ADDR clear by
  SR1+SR2 read, NACK and STOP before the last byte). Every wait has a 5 ms
  timeout and a NACK check, so a missing sensor gives an error frame, not a
  hang.
- **Main loop.** Each task polls and returns; the sensor read is a two-step
  state machine so the 10 ms conversion never blocks touch sampling or the
  console. The CPU sleeps in `WFI` between interrupts.

## What is emulated and what is not

Emulated by Renode: the Cortex-M4 core, NVIC and SysTick, the STM32F4 GPIO,
USART, I2C (v1) and ADC register interfaces, and an SHT45 sensor model that
answers on the I2C bus with real CRCs.

Not emulated, so not proven by these tests:

- **No real analog front end.** The ADC returns the exact integers the test
  injects. There is no noise, settling, sample-and-hold or reference error.
- **No touch sensor physics.** No electrode, finger capacitance, charge
  transfer or moisture. The touch tests prove the detection logic, not
  sensitivity on a real board. (A real design would more likely use the TSC
  peripheral of an STM32L/F0/G0 part or a charge-transfer scheme on timer
  capture.)
- **Timing is not cycle-accurate.** Renode executes instructions in blocks
  and advances virtual time; instruction timing, bus timing, clock
  stretching and interrupt latency are not modelled. The UART model spaces
  received characters by the baud rate set in BRR, at character (not bit)
  level. The 250 ms rate check uses the firmware's own SysTick timestamps,
  which Renode keeps consistent with virtual time.
- **Peripheral models are partial.** The I2C model does not model ACK/NACK
  per byte or clock stretching; the UART model never raises overrun (ORE),
  so the overflow test exercises the software ring buffer, not the hardware
  overrun path. The ADC model ignores sample time and resolution settings.
- **Clocks.** The firmware stays on the 16 MHz HSI; no PLL setup is tested.

Running this on a physical STM32F4 Discovery should work (same pins and
peripherals) but has not been done for v0.1.

## License

Apache-2.0 (see `LICENSE`). Chosen because the vendored CMSIS-Core and ST
device headers are Apache-2.0, so the whole tree has one license, and because
it includes an explicit patent grant, which matters more for firmware than
for most software. MIT would also have been fine.

Third-party files keep their own license files in `third_party/cmsis/`.
Renode itself is MIT-licensed and is downloaded in CI, not vendored.

---

Built with AI coding agents; I set the requirements and reviewed the results.
