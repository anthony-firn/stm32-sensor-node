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
  The 10 ms wait counts from the end of the command, not from the start of
  the loop pass. A bad CRC is never reported as a reading: it produces an
  error frame and bumps a counter. The framing is the same as the SHT3x
  family.
- **Touch (ADC1 channel 1, PA1).** Sampled every 10 ms. Like a
  charge-transfer count, the reading drops when a finger is present. A slow
  IIR baseline (1/64 per sample) follows drift while the key is idle and
  freezes while it is touched. It catches up faster (1/8) only after the
  reading has stayed above it for 8 samples, so a finger present at boot is
  recovered from without letting noise peaks ratchet it up. Press and release
  use hysteresis (100 / 60 counts) and must hold for 3 samples (debounce).
  A press held for 10 s (water film, object on the pad) times out and
  re-calibrates. Events light the green LED (PD12).
- **Console (USART2, 115200 8N1).** The RX interrupt pushes bytes into a
  lock-free single-producer/single-consumer ring buffer; the main loop
  assembles lines and parses commands.
- **Telemetry frames**, NMEA style: `$TYPE,key=value,...*CS` + CRLF, where CS
  is the XOR of the characters between `$` and `*`.

```
$TEL,ms=2000,seq=2,t=23.45,rh=45.60,touch=0,raw=2000,base=2000*48
$EVT,ms=2730,touch=press,raw=1800,base=2000*27
$ERR,ms=3011,src=sht4x,code=crc*77
$ERR,src=fault,pc=0x080003A4,lr=0x08000391,cfsr=0x00010000*70
$OK,cmd=rate,rate=250*59
```

| Command      | Reply                                                                 |
|--------------|-----------------------------------------------------------------------|
| `status`     | `$OK,cmd=status,rate=..,uptime=..,tel=..,touch=..,crc_err=..,i2c_err=..,adc_err=..,rx_dropped=..*CS` |
| `rate <ms>`  | `$OK,cmd=rate,rate=<ms>*CS`, ms in 20..60000; else `$ERR,...,code=bad-arg` |
| `help`       | `$OK,cmd=help,usage=...*CS`                                           |
| `stall <ms>` | Diag build only: blocks the main loop for 1..5000 ms while interrupts keep running, then `$OK,cmd=stall,stall=<ms>*CS`. Past about 2 s the watchdog resets the chip instead. |
| `fault`      | Diag build only: executes `udf`; the next boot prints `$ERR,src=fault,pc=..,lr=..,cfsr=..` |
| anything else| `$ERR,...,src=console,code=unknown*CS`                                |

Sensor errors are `$ERR,...,src=sht4x,code=` `crc`, `nack`, `bus` or
`timeout`. Every frame has a compile-time check that its widest possible
form fits the 160-byte buffer; if one ever did not, the host gets
`$ERR,src=frame,code=overflow` instead of silence.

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
src/drivers/   register-level code: board (pins, clock, SysTick, LED, watchdog,
               fault capture), gpio, uart, i2c, adc, startup, linker script
src/lib/       hardware-free building blocks: crc8, ringbuf (SPSC), serial_rx
src/app/       application: main loop, console (lines + commands), frame,
               report (every frame + size checks), touch, sht4x, sensor task
tests/host/    unit tests for everything in src/lib and src/app except main.c
tests/renode/  Robot Framework tests, Renode platform file, test-only model
third_party/   CMSIS 5.9.0 (Core(M) 5.6.0) and ST cmsis_device_f4 v2.6.12
               headers, Apache-2.0; see third_party/cmsis/README.md
```

All pin and alternate-function choices are macros in `src/drivers/board.h`.
About 1,900 lines of C in `src/`, comments included. Everything in `src/lib`
and `src/app` (except `main.c`) builds and runs on a PC; the sensor task is
tested there against a fake clock and fake I2C. Only `src/drivers` touches
registers.

## Running the tests

Host unit tests need only gcc and make:

```sh
make test        # gcc -fsanitize=address,undefined, -Wall -Wextra -Werror -Wconversion
make test-tsan   # same tests under ThreadSanitizer (includes a 2-thread ring buffer test)
```

Firmware (needs `arm-none-eabi-gcc`; CI uses 13.2.rel1 from Ubuntu 24.04):

```sh
make firmware    # release and diag ELFs, -Wall -Wextra -Werror -Wconversion
make size        # flash and RAM use of both
```

`build/fw/` is the release build. `build/fw-diag/` adds the `stall` and
`fault` test commands (`-DDIAG_COMMANDS`). CI runs the Renode suite on both:
every test on the diag build except the release-only one, and every test
that needs no diag command (6 of 10, plus a check that `stall` and `fault`
are unknown there) on the release build.

With arm-none-eabi-gcc 13.2.1 at `-Os`:

| Build   | Flash   | Static RAM (`.bss` + `.noinit`) |
|---------|---------|---------------------------------|
| release | 6,060 B | 228 B                           |
| diag    | 6,184 B | 228 B                           |

The stack is the rest of the 128 KiB SRAM; the linker script fails
the build if less than 4 KiB is left (a link-time budget, not a runtime
guard).

Renode tests (needs [Renode](https://github.com/renode/renode/releases)
1.17.1 and `pip install -r <renode>/tests/requirements.txt`):

```sh
make firmware
renode-test tests/renode/sensor_node.robot --exclude release   # diag build
renode-test tests/renode/sensor_node.robot --exclude diag \
  --variable ELF:$PWD/build/fw/sensor-node.elf                  # release build
```

Static analysis (cppcheck 2.13 and clang-tidy 18 in CI):

```sh
make cppcheck    # all firmware sources, with the CMSIS headers
make tidy        # clang-tidy on the hardware-free modules, warnings are errors
```

Both fail the build on any finding and analyse the diag variant (a superset
of release). Findings so far were fixed in code rather than suppressed, for
example cppcheck `comparePointers` in the reset handler (now sizes
`.data`/`.bss` from addresses) and clang-tidy
`readability-avoid-nested-conditional-operator`. The only
suppressions are the vendored CMSIS/ST headers (`.cppcheck-suppressions`)
and five noisy clang-tidy checks listed with reasons in `.clang-tidy`. The
"N warnings generated" lines in the clang-tidy log count warnings in system
headers, which are filtered out.

### What the Renode tests check

| Test | How |
|------|-----|
| Boot banner | Wait for `sensor-node 0.2.0 ...` on USART2. |
| Sensor scaling | Set the model to 23.45 °C / 45.6 %RH, expect `t=23.45,rh=45.60`; change to -12.34 °C / 60 %RH at run time, expect `t=-12.34,rh=60.00`. Frame checksums are verified. |
| Corrupted CRC rejected | Flip a bit in the next frame's temperature CRC; expect `$ERR,...,code=crc`, then a good frame, then `crc_err=1` in `status`. |
| Touch press and release | Drop the ADC input from 2000 to 1800 counts; expect a press event, the LED on, `touch=1` in telemetry; restore it and expect a release and the LED off. |
| Rate command | `rate 250`, then two consecutive frames must be exactly 250 ms apart by firmware timestamps and 250 ± 2 ms apart in Renode virtual time; `rate 5` is rejected. |
| RX overflow burst (diag) | `stall 200` blocks the main loop; a 201-byte burst then arrives at 115200 baud while the RX interrupt keeps filling the 64-byte ring. Expect exactly 137 bytes dropped, the damaged line rejected with `code=overflow`, the next command answered correctly, and valid telemetry afterwards. |
| Missing sensor | Boot with nothing at 0x44: expect `$ERR,...,src=sht4x,code=nack` every period, `i2c_err=2` after two, and the node still answering. |
| HardFault capture (diag) | `fault` executes `udf`; expect a reboot and `$ERR,src=fault,pc=0x080...,lr=..,cfsr=..`, then normal telemetry. (Renode has no flash alias at 0x0, so the test reloads the ELF on reset; RAM is kept.) |
| Watchdog reset (diag) | `stall 3000` blocks the loop past the ~2 s watchdog; expect a reboot and normal telemetry. Only the reboot is checked: Renode's RCC model reads the reset-cause flag (IWDGRSTF) as 0, so the `$ERR,src=reset,code=watchdog` line cannot appear in Renode. |
| No diag commands (release) | On the release ELF, `stall` and `fault` are answered with `code=unknown`. |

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
  A `_Static_assert` checks the atomics are lock-free.
- **Overflow and receive errors** (`src/lib/serial_rx.c`). When the ring is
  full, bytes are dropped and counted. When room returns, the ISR first
  inserts one marker byte at the exact position of the gap; a second marker
  value says the gap swallowed a line end. The line assembler then rejects
  exactly the damaged line and resynchronises, so a partial command such as
  `rate 5000` losing a `0` is never executed as `rate 500`. A hardware
  overrun (ORE) is a gap after the byte in DR, because the F4 keeps the
  older byte and loses the newer ones. A byte with a framing, noise or
  parity error is treated as lost, never as data. Host tests pin both.
- **I2C** (`src/drivers/i2c.c`). Polled master for the F4's I2C v1
  peripheral. Reads use the reference manual's N > 2 sequence: the last
  three bytes are taken on BTF, when SCL is held low, so clearing ACK and
  setting STOP cannot race the bus even if an interrupt delays the code.
  Every wait has a 5 ms timeout and checks AF, BERR and ARLO. After any
  error the driver disables the peripheral (PE = 0, as ST's errata
  workaround does), clocks SCL by GPIO until the target releases SDA (at
  most 9 pulses), makes a STOP, and resets the peripheral with SWRST, so a
  target stuck mid-byte does not leave the bus BUSY forever.
- **Main loop.** Each task does bounded work and returns: the console
  handles at most 32 bytes per pass, the sensor read is a two-step state
  machine, and the touch tick skips missed ticks after a long block instead
  of replaying them. Each task reads the clock itself. The CPU sleeps in
  `WFI` between interrupts; SysTick bounds the wake-up race to 1 ms.
- **Watchdog and faults.** The independent watchdog (about 2 s, 1.4 to 3.8 s
  across LSI tolerance) is fed once per main-loop pass, is frozen while a
  debugger halts the core, and a watchdog reset is reported at boot.
  HardFault (and unused system exceptions) save the stacked PC, LR and CFSR
  in a `.noinit` record at the bottom of RAM, where a stack overflow reaches
  last, and reset. The handler reads the stacked frame only if SP points
  inside RAM. The record counts only if a marker and a check word over all
  fields match (host-tested), so power-on garbage or a half-written record
  is ignored; the next boot reports a valid one once.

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
  level.
- **The sensor never NACKs during conversion.** Renode's SHT45 answers at
  once, so the 10 ms conversion wait is checked by a host test with a fake
  clock, not by Renode.
- **No UART framing, noise or parity errors, and no overrun (ORE).** Those
  paths are covered by host tests of `serial_rx` only; the Renode overflow
  test exercises the software ring buffer.
- **No I2C bus lockup.** The model never holds SDA low or sets BERR/ARLO.
  Recovery runs in Renode only after a NACK (missing sensor), and even then
  the 9-clock loop never runs, because SDA always reads high there: only the
  STOP and the peripheral reset are exercised. The model also does not model
  per-byte ACK/NACK or clock stretching.
- **Fault and watchdog behaviour is only partly exercised.** HardFault
  capture across reset and a watchdog reboot are tested. The watchdog reset
  cause is not (Renode's RCC reads IWDGRSTF as 0), nor are stack overflow,
  a fault inside the fault handler, or the debug freeze. The ADC model
  ignores sample time and resolution settings.
- **Clocks.** The firmware stays on the 16 MHz HSI; no PLL setup is tested.

Running this on a physical STM32F4 Discovery should work (same pins and
peripherals) but has not been done yet.

## License

Copyright 2026 Anthony Firn. Apache-2.0 (see `LICENSE`). Chosen because the vendored CMSIS-Core and ST
device headers are Apache-2.0, so the whole tree has one license, and because
it includes an explicit patent grant, which matters more for firmware than
for most software. MIT would also have been fine.

Third-party files keep their own license files in `third_party/cmsis/`.
Renode itself is MIT-licensed and is downloaded in CI, not vendored.

---

Built with AI coding agents; I set the requirements and reviewed the results.
