# SPDX-License-Identifier: Apache-2.0
*** Settings ***
Documentation     End-to-end tests of the firmware ELF on an emulated STM32F4 Discovery.
...               Timeouts are in emulated (virtual) seconds. CI runs the suite
...               twice: on the diag build (excluding tag `release`) and on the
...               release build with --variable ELF:... (excluding tag `diag`).
Library           ${CURDIR}/frames.py

*** Variables ***
${UART}           sysbus.usart2
# Default: the diag build (release plus the stall/fault test commands).
${ELF}            ${CURDIR}/../../build/fw-diag/sensor-node.elf
${SENSOR}         sht4x: I2C.Sht4xWithFaults @ i2c1 0x44
${TEL}            \\$TEL,ms=(\\d+),seq=\\d+,

*** Keywords ***
Create Machine Without Sensor
    Execute Command           include @${CURDIR}/Sht4xWithFaults.cs
    Execute Command           mach create "sensor-node"
    Execute Command           machine LoadPlatformDescription @${CURDIR}/board.repl
    Execute Command           sysbus LoadELF @${ELF}
    # A real STM32F4 aliases flash at 0x0 (BOOT0 low), so a system reset finds
    # the vector table there. Renode's platform has no alias, so on reset we
    # load the ELF again, which points the CPU at the vector table. RAM is kept.
    Execute Command           macro reset "sysbus LoadELF @${ELF}"
    # Untouched electrode: steady 2000 counts on ADC1 channel 1, repeated forever.
    Execute Command           sysbus.adc1 FeedSample 2000 1 -1
    Create Terminal Tester    ${UART}    timeout=5    defaultWaitForEcho=false

Create Machine
    Create Machine Without Sensor
    # Renode's SHT45 model behind a small test-only fault injector (Sht4xWithFaults.cs).
    Execute Command           machine LoadPlatformDescriptionFromString "${SENSOR}"
    Execute Command           sysbus.i2c1.sht4x Temperature 23.45
    Execute Command           sysbus.i2c1.sht4x Humidity 45.6

*** Test Cases ***
Should Print Banner On Boot
    Create Machine
    Start Emulation
    Wait For Line On Uart     sensor-node 0.2.0 (STM32F407, bare metal)

Should Report Sensor Reading With Correct Scaling
    Create Machine
    Start Emulation
    ${r}=    Wait For Line On Uart    ${TEL}t=23\\.45,rh=45\\.60,touch=0,raw=2000,base=2000\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${r.Line}
    Execute Command           sysbus.i2c1.sht4x Temperature -12.34
    Execute Command           sysbus.i2c1.sht4x Humidity 60
    ${r}=    Wait For Line On Uart    ${TEL}t=-12\\.34,rh=60\\.00,    treatAsRegex=true
    Frame Checksum Should Be Valid    ${r.Line}

Should Reject Corrupted Sensor CRC
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}t=23\\.45,    treatAsRegex=true
    Execute Command           sysbus.i2c1.sht4x CorruptFrames 1
    ${r}=    Wait For Line On Uart    \\$ERR,ms=\\d+,src=sht4x,code=crc\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${r.Line}
    # The next frame is good again, and the error was counted.
    Wait For Line On Uart     ${TEL}t=23\\.45,rh=45\\.60,    treatAsRegex=true
    Write Line To Uart        status
    Wait For Line On Uart     \\$OK,cmd=status,.*,crc_err=1,i2c_err=0,    treatAsRegex=true

Should Detect Touch Press And Release
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}    treatAsRegex=true
    # A finger lowers the count by 200 (threshold 100), debounced over 3 samples.
    Execute Command           sysbus.adc1 FeedSample 1800 1 -1
    ${r}=    Wait For Line On Uart    \\$EVT,ms=\\d+,touch=press,raw=1800,base=2000\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${r.Line}
    ${led}=    Execute Command    sysbus.gpioPortD.UserLED State
    Should Contain            ${led}    True
    Wait For Line On Uart     ${TEL}.*touch=1,raw=1800,base=2000\\*    treatAsRegex=true
    Execute Command           sysbus.adc1 FeedSample 2000 1 -1
    Wait For Line On Uart     \\$EVT,ms=\\d+,touch=release,raw=2000,base=2000\\*    treatAsRegex=true
    ${led}=    Execute Command    sysbus.gpioPortD.UserLED State
    Should Contain            ${led}    False

Should Change Telemetry Rate On Command
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}    treatAsRegex=true
    Write Line To Uart        rate 250
    Wait For Line On Uart     $OK,cmd=rate,rate=250*
    # Skip a frame that may have been started under the old rate, then time two.
    Wait For Line On Uart     ${TEL}    treatAsRegex=true
    ${a}=    Wait For Line On Uart    ${TEL}    treatAsRegex=true
    ${b}=    Wait For Line On Uart    ${TEL}    treatAsRegex=true
    ${period}=    Evaluate    int(${b.Groups[0]}) - int(${a.Groups[0]})
    Should Be Equal As Integers    ${period}    250
    # Also against Renode's virtual clock (ms), so a wrong SysTick reload fails too.
    ${virtual}=    Evaluate    ${b.Timestamp} - ${a.Timestamp}
    Should Be True    abs(${virtual} - 250) <= 2    virtual period ${virtual} ms
    Write Line To Uart        rate 5
    Wait For Line On Uart     \\$ERR,ms=\\d+,src=console,code=bad-arg\\*    treatAsRegex=true
    Write Line To Uart        status
    Wait For Line On Uart     $OK,cmd=status,rate=250,

Should Survive Receive Overflow Burst
    [Tags]    diag
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}    treatAsRegex=true    pauseEmulation=true
    # Queued while paused, then delivered at 115200 baud: a command that blocks
    # the main loop for 200 ms, then a 201-byte burst (about 17 ms on the wire).
    # The RX interrupt keeps running: 64 bytes fit in the ring, 137 (including
    # the burst's CR) are dropped.
    ${burst}=    Evaluate     "x" * 200
    Write Line To Uart        stall 200
    Write Line To Uart        ${burst}
    Wait For Line On Uart     $OK,cmd=stall,stall=200*
    Write Line To Uart        status
    ${e}=    Wait For Line On Uart    \\$ERR,ms=\\d+,src=console,code=overflow\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${e.Line}
    ${s}=    Wait For Line On Uart    \\$OK,cmd=status,.*,rx_dropped=(\\d+)\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${s.Line}
    Should Be Equal As Integers    ${s.Groups[0]}    137
    # Still fully working: a command changes state, telemetry stays valid.
    Write Line To Uart        rate 100
    Wait For Line On Uart     $OK,cmd=rate,rate=100*
    ${r}=    Wait For Line On Uart    ${TEL}t=23\\.45,rh=45\\.60,    treatAsRegex=true
    Frame Checksum Should Be Valid    ${r.Line}

Should Report Missing Sensor And Keep Running
    Create Machine Without Sensor
    Start Emulation
    # No device at 0x44: the address is NACKed, the driver recovers the bus,
    # and the error is reported every period instead of hanging the loop.
    ${e}=    Wait For Line On Uart    \\$ERR,ms=\\d+,src=sht4x,code=nack\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${e.Line}
    Wait For Line On Uart     \\$ERR,ms=\\d+,src=sht4x,code=nack\\*    treatAsRegex=true
    Write Line To Uart        status
    Wait For Line On Uart     \\$OK,cmd=status,.*,crc_err=0,i2c_err=2,    treatAsRegex=true

Should Report HardFault After Reset
    [Tags]    diag
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}    treatAsRegex=true
    # The diag 'fault' command executes UDF. The handler stores the stacked
    # PC/LR and CFSR in .noinit RAM and resets; the next boot reports them.
    Write Line To Uart        fault
    Wait For Line On Uart     sensor-node 0.2.0 (STM32F407, bare metal)
    ${f}=    Wait For Line On Uart    \\$ERR,src=fault,pc=0x080[0-9A-F]{5},lr=0x[0-9A-F]{8},cfsr=0x[0-9A-F]{8}\\*    treatAsRegex=true
    Frame Checksum Should Be Valid    ${f.Line}
    # Reported once, and the node is back to normal.
    Wait For Line On Uart     ${TEL}t=23\\.45,    treatAsRegex=true

Should Reset Through The Watchdog When The Loop Stalls
    [Tags]    diag
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}    treatAsRegex=true
    # The main loop feeds the ~2 s independent watchdog once per pass. Blocking
    # it for 3 s must reset the chip. Renode's RCC model reads the reset-cause
    # flag (IWDGRSTF) as 0, so only the reboot can be checked, not the cause.
    Write Line To Uart        stall 3000
    Wait For Line On Uart     sensor-node 0.2.0 (STM32F407, bare metal)    timeout=4
    Wait For Line On Uart     ${TEL}t=23\\.45,    treatAsRegex=true

Should Not Offer Diagnostic Commands In Release Build
    [Tags]    release
    Create Machine
    Start Emulation
    Wait For Line On Uart     ${TEL}    treatAsRegex=true
    Write Line To Uart        stall 200
    Wait For Line On Uart     \\$ERR,ms=\\d+,src=console,code=unknown\\*    treatAsRegex=true
    Write Line To Uart        fault
    Wait For Line On Uart     \\$ERR,ms=\\d+,src=console,code=unknown\\*    treatAsRegex=true
