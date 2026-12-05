/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Sensor node main loop: no RTOS, no dynamic memory. Each task does a bounded
 * amount of work and returns; the CPU sleeps in WFI until the next interrupt
 * (SysTick every 1 ms, or a received UART byte). The watchdog is fed once
 * per pass, so a task that hangs resets the chip.
 */
#include <stdbool.h>
#include <stdint.h>

#include "adc.h"
#include "board.h"
#include "console.h"
#include "frame.h"
#include "i2c.h"
#include "report.h"
#include "sensor.h"
#include "touch.h"
#include "uart.h"

#define FW_VERSION "0.2.0"
#define UART_BAUD 115200u
#define TOUCH_PERIOD_MS 10u
#define DEFAULT_RATE_MS 1000u
#define CONSOLE_BYTES_PER_PASS 32u /* > 11.5 bytes per 1 ms tick at 115200 baud */

#ifdef DIAG_COMMANDS
#define USAGE "status|rate <20-60000>|stall <1-1000>|fault|help"
#else
#define USAGE "status|rate <20-60000>|help"
#endif

static const touch_cfg_t k_touch_cfg = {
    .threshold_on = 100u,
    .threshold_off = 60u,
    .debounce = 3u,  /* 3 samples x 10 ms */
    .max_on = 1000u, /* 10 s */
};

static struct {
    uint32_t seq;
    uint32_t crc_errors;
    uint32_t i2c_errors;
    uint32_t adc_errors;
    uint16_t raw;
} app;

static sensor_t sensor;
static touch_t touch;
static line_asm_t line;

static void send(frame_t *f)
{
    uart_write(f->buf, report_finish(f));
}

static void send_error(const char *src, const char *code)
{
    frame_t f;

    report_error(&f, board_millis(), src, code);
    send(&f);
}

static const char *i2c_code(i2c_status_t st)
{
    switch (st) {
    case I2C_ERR_NACK:
        return "nack";
    case I2C_ERR_BUS:
        return "bus";
    case I2C_ERR_TIMEOUT:
        return "timeout";
    default:
        return "arg";
    }
}

static void run_command(const char *text)
{
    const cmd_t cmd = cmd_parse(text);
    frame_t f;

    switch (cmd.id) {
    case CMD_STATUS: {
        const status_t s = {
            .rate_ms = sensor.rate_ms,
            .uptime_ms = board_millis(),
            .tel = app.seq,
            .crc_err = app.crc_errors,
            .i2c_err = app.i2c_errors,
            .adc_err = app.adc_errors,
            .rx_dropped = uart_rx_dropped(),
            .touched = touch.touched,
        };
        report_status(&f, &s);
        break;
    }
    case CMD_RATE:
        sensor_set_rate(&sensor, cmd.arg);
        report_ok(&f, "rate", "rate", cmd.arg);
        break;
    case CMD_HELP:
        frame_begin(&f, "OK");
        frame_add_str(&f, "cmd", "help");
        frame_add_str(&f, "usage", USAGE);
        break;
#ifdef DIAG_COMMANDS
    case CMD_STALL: {
        /* Hold the main loop while the RX interrupt keeps filling the ring. */
        const uint32_t start = board_millis();
        while (board_millis() - start < cmd.arg) {
        }
        report_ok(&f, "stall", "stall", cmd.arg);
        break;
    }
    case CMD_FAULT:
        __builtin_trap(); /* UDF: UsageFault, escalated to HardFault */
#endif
    case CMD_ERR_ARG:
        send_error("console", "bad-arg");
        return;
    default:
        send_error("console", "unknown");
        return;
    }
    send(&f);
}

static void console_poll(void)
{
    uint8_t byte;

    /* Bounded, so a flood of input cannot starve the other tasks. */
    for (unsigned n = 0u; n < CONSOLE_BYTES_PER_PASS && uart_read(&byte); n++) {
        switch (line_feed(&line, byte)) {
        case LINE_READY:
            run_command(line.buf);
            break;
        case LINE_ERR_OVERFLOW:
            send_error("console", "overflow");
            break;
        case LINE_ERR_TOO_LONG:
            send_error("console", "too-long");
            break;
        case LINE_ERR_BAD_CHAR:
            send_error("console", "bad-char");
            break;
        default:
            break;
        }
    }
}

static void touch_poll(void)
{
    static const char *const k_names[] = { "", "press", "release", "timeout" };
    uint16_t raw;

    if (!adc_read(&raw)) {
        app.adc_errors++;
        return;
    }
    app.raw = raw;

    const touch_evt_t evt = touch_update(&touch, raw);
    if (evt != TOUCH_EVT_NONE) {
        frame_t f;
        board_led(touch.touched);
        report_touch(&f, board_millis(), k_names[evt], raw, touch_baseline(&touch));
        send(&f);
    }
}

static void sensor_task(void)
{
    sht4x_sample_t sample;
    frame_t f;

    switch (sensor_poll(&sensor, &sample)) {
    case SENSOR_SAMPLE: {
        app.seq++;
        const telemetry_t t = {
            .ms = sensor.period_start_ms,
            .seq = app.seq,
            .sample = sample,
            .touched = touch.touched,
            .raw = app.raw,
            .base = touch_baseline(&touch),
        };
        report_telemetry(&f, &t);
        send(&f);
        break;
    }
    case SENSOR_ERR_I2C:
        app.i2c_errors++;
        send_error("sht4x", i2c_code(sensor.last_i2c));
        break;
    case SENSOR_ERR_CRC:
        app.crc_errors++;
        send_error("sht4x", "crc");
        break;
    default:
        break;
    }
}

static void report_reset_cause(void)
{
    uint32_t pc;
    uint32_t lr;
    uint32_t cfsr;

    if (board_take_fault(&pc, &lr, &cfsr)) {
        frame_t f;
        report_fault(&f, pc, lr, cfsr);
        send(&f);
    }
    if (board_reset_was_watchdog()) {
        send_error("reset", "watchdog");
    }
}

int main(void)
{
    board_init();
    uart_init(UART_BAUD);
    i2c_init();
    adc_init();
    touch_init(&touch, &k_touch_cfg);
    line_init(&line);
    sensor_init(&sensor, DEFAULT_RATE_MS);

    uart_puts("\r\nsensor-node " FW_VERSION " (STM32F407, bare metal)\r\n");
    report_reset_cause();
    board_watchdog_start();

    uint32_t last_touch_ms = board_millis();
    for (;;) {
        board_watchdog_feed();
        console_poll();

        const uint32_t now = board_millis();
        if (now - last_touch_ms >= TOUCH_PERIOD_MS) {
            /* After a long block, skip the missed ticks instead of replaying
             * them back to back (which would shorten the debounce). */
            last_touch_ms = (now - last_touch_ms >= 2u * TOUCH_PERIOD_MS) ? now : last_touch_ms + TOUCH_PERIOD_MS;
            touch_poll();
        }
        sensor_task();
        board_wait_for_interrupt();
    }
}
