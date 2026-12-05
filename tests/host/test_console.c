/* SPDX-License-Identifier: Apache-2.0 */
#include <string.h>

#include "check.h"
#include "console.h"
#include "serial_rx.h"

static line_result_t feed(line_asm_t *la, const char *s)
{
    line_result_t r = LINE_NONE;

    while (*s != '\0') {
        r = line_feed(la, (uint8_t)*s);
        s++;
    }
    return r;
}

static void test_lines(void)
{
    line_asm_t la;

    line_init(&la);
    CHECK(feed(&la, "status\r") == LINE_READY && strcmp(la.buf, "status") == 0);
    CHECK(feed(&la, "\n") == LINE_NONE);   /* LF of CRLF */
    CHECK(feed(&la, "rate 5\n") == LINE_READY && strcmp(la.buf, "rate 5") == 0);

    char longline[LINE_MAX_LEN + 3];
    memset(longline, 'x', LINE_MAX_LEN + 1);
    longline[LINE_MAX_LEN + 1] = '\r';
    longline[LINE_MAX_LEN + 2] = '\0';
    CHECK(feed(&la, longline) == LINE_ERR_TOO_LONG);
    longline[LINE_MAX_LEN] = '\r';          /* exactly LINE_MAX_LEN chars fits */
    longline[LINE_MAX_LEN + 1] = '\0';
    CHECK(feed(&la, longline) == LINE_READY && strlen(la.buf) == LINE_MAX_LEN);

    CHECK(feed(&la, "st\tatus\r") == LINE_ERR_BAD_CHAR);
    CHECK(feed(&la, "status\r") == LINE_READY); /* recovers on the next line */

    /* Gap marker: line is rejected at its end. */
    CHECK(line_feed(&la, 'r') == LINE_NONE);
    CHECK(line_feed(&la, RX_MARK_GAP) == LINE_NONE);
    CHECK(feed(&la, "ate 50\r") == LINE_ERR_OVERFLOW);
    /* Gap with a lost line end: rejected at once, next line is clean. */
    CHECK(feed(&la, "xxxx") == LINE_NONE);
    CHECK(line_feed(&la, RX_MARK_GAP_EOL) == LINE_ERR_OVERFLOW);
    CHECK(feed(&la, "status\r") == LINE_READY && strcmp(la.buf, "status") == 0);
}

static void test_commands(void)
{
    cmd_t c = cmd_parse("status");
    CHECK(c.id == CMD_STATUS);
    CHECK(cmd_parse("help").id == CMD_HELP);
    CHECK(cmd_parse("  status  ").id == CMD_STATUS);
    CHECK(cmd_parse("status now").id == CMD_ERR_ARG);
    CHECK(cmd_parse("").id == CMD_ERR_UNKNOWN);
    CHECK(cmd_parse("STATUS").id == CMD_ERR_UNKNOWN);
    CHECK(cmd_parse("stat").id == CMD_ERR_UNKNOWN);
    CHECK(cmd_parse("statusx").id == CMD_ERR_UNKNOWN);

    c = cmd_parse("rate 100");
    CHECK(c.id == CMD_RATE && c.arg == 100);
    c = cmd_parse("rate   20");
    CHECK(c.id == CMD_RATE && c.arg == RATE_MIN_MS);
    c = cmd_parse("rate 60000");
    CHECK(c.id == CMD_RATE && c.arg == RATE_MAX_MS);
    CHECK(cmd_parse("rate 19").id == CMD_ERR_ARG);
    CHECK(cmd_parse("rate 60001").id == CMD_ERR_ARG);
    CHECK(cmd_parse("rate 4294967296").id == CMD_ERR_ARG); /* would wrap uint32 */
    CHECK(cmd_parse("rate 99999999999999999999").id == CMD_ERR_ARG);
    CHECK(cmd_parse("rate").id == CMD_ERR_ARG);
    CHECK(cmd_parse("rate -100").id == CMD_ERR_ARG);
    CHECK(cmd_parse("rate 1e3").id == CMD_ERR_ARG);
    CHECK(cmd_parse("rate 100 200").id == CMD_ERR_ARG);
    c = cmd_parse("rate 00100");
    CHECK(c.id == CMD_RATE && c.arg == 100);

    c = cmd_parse("stall 200");
    CHECK(c.id == CMD_STALL && c.arg == 200);
    CHECK(cmd_parse("stall 0").id == CMD_ERR_ARG);
    CHECK(cmd_parse("stall 5000").id == CMD_STALL);
    CHECK(cmd_parse("stall 5001").id == CMD_ERR_ARG);
    CHECK(cmd_parse("stall").id == CMD_ERR_ARG);
    CHECK(cmd_parse("fault").id == CMD_FAULT);
    CHECK(cmd_parse("fault 1").id == CMD_ERR_ARG);
}

void test_console(void)
{
    test_lines();
    test_commands();
}
