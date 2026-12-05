/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Sensor node main loop: no RTOS, no dynamic memory. Each task is polled and
 * returns quickly; the CPU sleeps in WFI until the next interrupt (SysTick
 * every 1 ms, or a received UART byte).
 */
#include <stdbool.h>
#include <stdint.h>

#include "adc.h"
#include "board.h"
#include "console.h"
#include "frame.h"
#include "i2c.h"
#include "sht4x.h"
#include "touch.h"
#include "uart.h"

#define FW_VERSION "0.1.0"
#define UART_BAUD 115200u
#define TOUCH_PERIOD_MS 10u
#define DEFAULT_RATE_MS 1000u

static const touch_cfg_t k_touch_cfg = {
    .threshold_on = 100u,
    .threshold_off = 60u,
    .debounce = 3u, /* 3 samples x 10 ms */
};

typedef struct {
    uint32_t rate_ms;
    uint32_t last_tel_ms;
    uint32_t measure_start_ms;
    bool measuring;
    uint32_t seq;
    uint32_t crc_errors;
    uint32_t i2c_errors;
    uint32_t adc_errors;
    uint16_t raw;
} app_t;

static app_t app;
static touch_t touch;
static line_asm_t line;

static void send(frame_t *f)
{
    const size_t len = frame_end(f);

    if (len > 0u) {
        uart_write(f->buf, len);
    }
}

static void send_error(const char *src, const char *code)
{
    frame_t f;

    frame_begin(&f, "ERR");
    frame_add_u32(&f, "ms", board_millis());
    frame_add_str(&f, "src", src);
    frame_add_str(&f, "code", code);
    send(&f);
}

static void run_command(const char *text, uint32_t now)
{
    const cmd_t cmd = cmd_parse(text);
    frame_t f;

    frame_begin(&f, "OK");
    switch (cmd.id) {
    case CMD_STATUS:
        frame_add_str(&f, "cmd", "status");
        frame_add_u32(&f, "rate", app.rate_ms);
        frame_add_u32(&f, "uptime", now);
        frame_add_u32(&f, "tel", app.seq);
        frame_add_u32(&f, "touch", touch.touched ? 1u : 0u);
        frame_add_u32(&f, "crc_err", app.crc_errors);
        frame_add_u32(&f, "i2c_err", app.i2c_errors);
        frame_add_u32(&f, "adc_err", app.adc_errors);
        frame_add_u32(&f, "rx_dropped", uart_rx_dropped());
        break;
    case CMD_RATE:
        app.rate_ms = cmd.arg;
        app.last_tel_ms = now; /* next frame one full period from now */
        frame_add_str(&f, "cmd", "rate");
        frame_add_u32(&f, "rate", app.rate_ms);
        break;
    case CMD_HELP:
        frame_add_str(&f, "cmd", "help");
        frame_add_str(&f, "usage", "status|rate <20-60000>|stall <1-1000>|help");
        break;
    case CMD_STALL:
        /* Diagnostic: hold the main loop while the RX interrupt keeps filling the ring. */
        while (board_millis() - now < cmd.arg) {
        }
        frame_add_str(&f, "cmd", "stall");
        frame_add_u32(&f, "stall", cmd.arg);
        break;
    case CMD_ERR_ARG:
        send_error("console", "bad-arg");
        return;
    default:
        send_error("console", "unknown");
        return;
    }
    send(&f);
}

static void console_poll(uint32_t now)
{
    uint8_t byte;

    while (uart_read(&byte)) {
        switch (line_feed(&line, byte)) {
        case LINE_READY:
            run_command(line.buf, now);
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

static void touch_poll(uint32_t now)
{
    uint16_t raw;

    if (!adc_read(&raw)) {
        app.adc_errors++;
        return;
    }
    app.raw = raw;

    const touch_evt_t evt = touch_update(&touch, raw);
    if (evt != TOUCH_EVT_NONE) {
        frame_t f;
        board_led(evt == TOUCH_EVT_PRESS);
        frame_begin(&f, "EVT");
        frame_add_u32(&f, "ms", now);
        frame_add_str(&f, "touch", evt == TOUCH_EVT_PRESS ? "press" : "release");
        frame_add_u32(&f, "raw", raw);
        frame_add_u32(&f, "base", touch_baseline(&touch));
        send(&f);
    }
}

/* Two phases so the 10 ms conversion never blocks the loop. */
static void sensor_poll(uint32_t now)
{
    if (!app.measuring) {
        if (now - app.last_tel_ms < app.rate_ms) {
            return;
        }
        app.last_tel_ms = now;
        const uint8_t cmd = SHT4X_CMD_MEASURE_HIGH;
        if (i2c_write(SHT4X_I2C_ADDR, &cmd, 1u) != I2C_OK) {
            app.i2c_errors++;
            send_error("sht4x", "i2c");
            return;
        }
        app.measuring = true;
        app.measure_start_ms = now;
        return;
    }
    if (now - app.measure_start_ms < SHT4X_MEASURE_MS) {
        return;
    }
    app.measuring = false;

    uint8_t raw[SHT4X_FRAME_LEN];
    sht4x_sample_t sample;
    if (i2c_read(SHT4X_I2C_ADDR, raw, sizeof raw) != I2C_OK) {
        app.i2c_errors++;
        send_error("sht4x", "i2c");
        return;
    }
    if (sht4x_decode(raw, &sample) != SHT4X_OK) {
        app.crc_errors++;
        send_error("sht4x", "crc");
        return;
    }

    frame_t f;
    app.seq++;
    frame_begin(&f, "TEL");
    frame_add_u32(&f, "ms", app.measure_start_ms); /* when the sample was taken */
    frame_add_u32(&f, "seq", app.seq);
    frame_add_centi(&f, "t", sample.temp_centi_c);
    frame_add_centi(&f, "rh", sample.rh_centi_pct);
    frame_add_u32(&f, "touch", touch.touched ? 1u : 0u);
    frame_add_u32(&f, "raw", app.raw);
    frame_add_u32(&f, "base", touch_baseline(&touch));
    send(&f);
}

int main(void)
{
    board_init();
    uart_init(UART_BAUD);
    i2c_init();
    adc_init();
    touch_init(&touch, &k_touch_cfg);
    line_init(&line);

    app.rate_ms = DEFAULT_RATE_MS;
    app.last_tel_ms = board_millis();
    uint32_t last_touch_ms = app.last_tel_ms;

    uart_puts("\r\nsensor-node " FW_VERSION " (STM32F407, bare metal)\r\n");

    for (;;) {
        const uint32_t now = board_millis();

        console_poll(now);
        if (now - last_touch_ms >= TOUCH_PERIOD_MS) {
            last_touch_ms += TOUCH_PERIOD_MS;
            touch_poll(now);
        }
        sensor_poll(now);
        board_wait_for_interrupt();
    }
}
