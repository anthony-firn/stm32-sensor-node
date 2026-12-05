/* SPDX-License-Identifier: Apache-2.0 */
#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- Line assembly: bytes in, complete or rejected lines out ---- */

#define LINE_MAX_LEN 48u

typedef enum {
    LINE_NONE,         /* need more bytes */
    LINE_READY,        /* la->buf holds a NUL-terminated line */
    LINE_ERR_OVERFLOW, /* receive overflow lost bytes of this line */
    LINE_ERR_TOO_LONG,
    LINE_ERR_BAD_CHAR,
} line_result_t;

typedef struct {
    char buf[LINE_MAX_LEN + 1u];
    size_t len;
    bool damaged;
    bool too_long;
    bool bad_char;
} line_asm_t;

void line_init(line_asm_t *la);
/* Feed one byte from serial_rx (data or RX_MARK_* marker). */
line_result_t line_feed(line_asm_t *la, uint8_t byte);

/* ---- Command parsing ---- */

#define RATE_MIN_MS 20u
#define RATE_MAX_MS 60000u
#define STALL_MAX_MS 5000u /* above the ~2 s watchdog, so stall can show a reset */

typedef enum {
    CMD_STATUS,
    CMD_RATE,
    CMD_HELP,
    CMD_STALL, /* DIAG_COMMANDS builds only */
    CMD_FAULT, /* DIAG_COMMANDS builds only */
    CMD_ERR_UNKNOWN,
    CMD_ERR_ARG,
} cmd_id_t;

typedef struct {
    cmd_id_t id;
    uint32_t arg;
} cmd_t;

/* Grammar: "status" | "help" | "rate <ms>", plus in DIAG_COMMANDS builds
 * "stall <ms>" and "fault".
 *   rate:  telemetry period, ms in [RATE_MIN_MS, RATE_MAX_MS]
 *   stall: blocks the main loop for 1..STALL_MAX_MS ms (interrupts keep
 *          running), to show receive overflow handling or, past ~2 s,
 *          a watchdog reset
 *   fault: triggers a HardFault, to show fault capture across reset
 * Tokens are separated by one or more spaces; commands are lower case. */
cmd_t cmd_parse(const char *line);

#endif
