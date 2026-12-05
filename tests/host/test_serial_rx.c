/* SPDX-License-Identifier: Apache-2.0 */
#include <string.h>

#include "check.h"
#include "console.h"
#include "serial_rx.h"

static serial_rx_t rx;
static uint8_t storage[8];

static void feed(const char *s)
{
    while (*s != '\0') {
        serial_rx_isr_receive(&rx, (uint8_t)*s, 0u);
        s++;
    }
}

/* Drains the ring into out as a string; markers shown as '#' (gap) and '|' (gap with EOL). */
static void drain(char *out)
{
    uint8_t b;
    size_t n = 0;

    while (serial_rx_read(&rx, &b)) {
        out[n++] = (b == RX_MARK_GAP) ? '#' : (b == RX_MARK_GAP_EOL) ? '|' : (char)b;
    }
    out[n] = '\0';
}

/* serial_rx -> line assembler, as the firmware wires them. */
static line_asm_t la;

static void lines(char *out)
{
    uint8_t b;

    out[0] = '\0';
    while (serial_rx_read(&rx, &b)) {
        const line_result_t r = line_feed(&la, b);
        if (r == LINE_READY) {
            strcat(out, la.buf);
            strcat(out, ";");
        } else if (r != LINE_NONE) {
            strcat(out, "ERR;");
        }
    }
}

static void test_hw_errors_end_to_end(void)
{
    char out[64];

    /* F4 overrun: the '\r' in DR is older than the lost 's', so the intact
     * line is accepted and only the damaged one is rejected. */
    static uint8_t big[64];
    CHECK(serial_rx_init(&rx, big, sizeof big));
    line_init(&la);
    feed("rate 100");
    serial_rx_isr_receive(&rx, '\r', SERIAL_RX_ERR_OVERRUN);
    lines(out);
    feed("tatus\r");
    lines(out + strlen(out));
    CHECK(strcmp(out, "rate 100;ERR;") == 0);
    CHECK(serial_rx_dropped(&rx) == 1);

    /* A framing/noise/parity error never lets a damaged line through. */
    feed("rate ");
    serial_rx_isr_receive(&rx, '1', SERIAL_RX_ERR_BYTE);
    lines(out);
    feed("00\rstatus\r");
    lines(out + strlen(out));
    CHECK(strcmp(out, "ERR;status;") == 0);
}

void test_serial_rx(void)
{
    char out[32];

    CHECK(serial_rx_init(&rx, storage, sizeof storage));
    feed("abc");
    drain(out);
    CHECK(strcmp(out, "abc") == 0);
    CHECK(serial_rx_dropped(&rx) == 0);

    /* Overflow inside a line: 8 stored, 3 dropped, marker before the next byte. */
    feed("0123456789A");
    CHECK(serial_rx_dropped(&rx) == 3);
    drain(out);
    CHECK(strcmp(out, "01234567") == 0);
    feed("B\r");
    drain(out);
    CHECK(strcmp(out, "#B\r") == 0);

    /* The lost bytes include the line end: the marker says so. */
    feed("01234567xy\r");
    CHECK(serial_rx_dropped(&rx) == 6);
    drain(out);
    CHECK(strcmp(out, "01234567") == 0);
    feed("s\r");
    drain(out);
    CHECK(strcmp(out, "|s\r") == 0);

    /* With one free slot the marker cannot go in with its byte, so the gap grows. */
    feed("0123456");
    serial_rx_isr_receive(&rx, '7', SERIAL_RX_ERR_BYTE); /* framing error: dropped */
    feed("x"); /* one slot left, but marker + byte need two */
    CHECK(serial_rx_dropped(&rx) == 8);
    drain(out);
    CHECK(strcmp(out, "0123456") == 0);
    feed("8");
    drain(out);
    CHECK(strcmp(out, "#8") == 0);

    /* Incoming bytes equal to a marker are substituted, never taken as markers. */
    serial_rx_isr_receive(&rx, RX_MARK_GAP, 0u);
    serial_rx_isr_receive(&rx, RX_MARK_GAP_EOL, 0u);
    drain(out);
    CHECK(out[0] == (char)RX_SUBSTITUTE && out[1] == (char)RX_SUBSTITUTE && out[2] == '\0');

    test_hw_errors_end_to_end();
}
