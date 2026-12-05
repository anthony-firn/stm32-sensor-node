# SPDX-License-Identifier: Apache-2.0
*** Settings ***
Documentation     End-to-end tests of the firmware ELF on an emulated STM32F4 Discovery.
...               Timeouts are in emulated (virtual) seconds.
Library           ${CURDIR}/frames.py

*** Variables ***
${UART}           sysbus.usart2
${ELF}            ${CURDIR}/../../build/fw/sensor-node.elf
${TEL}            \\$TEL,ms=(\\d+),seq=\\d+,

*** Keywords ***
Create Machine
    Execute Command           include @${CURDIR}/Sht4xWithFaults.cs
    Execute Command           mach create "sensor-node"
    Execute Command           machine LoadPlatformDescription @${CURDIR}/board.repl
    Execute Command           sysbus LoadELF @${ELF}
    Execute Command           sysbus.i2c1.sht4x Temperature 23.45
    Execute Command           sysbus.i2c1.sht4x Humidity 45.6
    # Untouched electrode: steady 2000 counts on ADC1 channel 1, repeated forever.
    Execute Command           sysbus.adc1 FeedSample 2000 1 -1
    Create Terminal Tester    ${UART}    timeout=5    defaultWaitForEcho=false

*** Test Cases ***
Should Print Banner On Boot
    Create Machine
    Start Emulation
    Wait For Line On Uart     sensor-node 0.1.0 (STM32F407, bare metal)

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
    Write Line To Uart        rate 5
    Wait For Line On Uart     \\$ERR,ms=\\d+,src=console,code=bad-arg\\*    treatAsRegex=true
    Write Line To Uart        status
    Wait For Line On Uart     $OK,cmd=status,rate=250,

Should Survive Receive Overflow Burst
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
