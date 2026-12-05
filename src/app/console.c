/* SPDX-License-Identifier: Apache-2.0 */
#include "console.h"

#include "serial_rx.h"

void line_init(line_asm_t *la)
{
    la->len = 0u;
    la->damaged = false;
    la->too_long = false;
    la->bad_char = false;
    la->buf[0] = '\0';
}

static line_result_t line_finish(line_asm_t *la)
{
    line_result_t result = LINE_READY;

    if (la->damaged) {
        result = LINE_ERR_OVERFLOW;
    } else if (la->too_long) {
        result = LINE_ERR_TOO_LONG;
    } else if (la->bad_char) {
        result = LINE_ERR_BAD_CHAR;
    } else if (la->len == 0u) {
        result = LINE_NONE; /* empty line, e.g. the LF of a CRLF */
    } else {
        la->buf[la->len] = '\0';
    }
    /* Keep buf intact for the caller; the next byte starts a new line. */
    la->len = 0u;
    la->damaged = false;
    la->too_long = false;
    la->bad_char = false;
    return result;
}

line_result_t line_feed(line_asm_t *la, uint8_t byte)
{
    if (byte == RX_MARK_GAP) {
        la->damaged = true;
        return LINE_NONE;
    }
    if (byte == RX_MARK_GAP_EOL) {
        la->damaged = true;
        return line_finish(la);
    }
    if (byte == (uint8_t)'\r' || byte == (uint8_t)'\n') {
        return line_finish(la);
    }
    if (byte < 0x20u || byte > 0x7Eu) {
        la->bad_char = true;
    } else if (la->len < LINE_MAX_LEN) {
        la->buf[la->len] = (char)byte;
        la->len++;
    } else {
        la->too_long = true;
    }
    return LINE_NONE;
}

/* Returns a pointer past the token that starts at *s and its length. */
static const char *next_token(const char *s, const char **start, size_t *len)
{
    while (*s == ' ') {
        s++;
    }
    *start = s;
    while (*s != '\0' && *s != ' ') {
        s++;
    }
    *len = (size_t)(s - *start);
    return s;
}

static bool token_is(const char *tok, size_t len, const char *word)
{
    size_t i = 0u;

    while (i < len && word[i] != '\0' && tok[i] == word[i]) {
        i++;
    }
    return i == len && word[i] == '\0';
}

/* Strict unsigned decimal; rejects empty input, signs, and values > max. */
static bool parse_u32(const char *tok, size_t len, uint32_t max, uint32_t *out)
{
    uint32_t value = 0u;

    if (len == 0u) {
        return false;
    }
    for (size_t i = 0u; i < len; i++) {
        if (tok[i] < '0' || tok[i] > '9') {
            return false;
        }
        const uint32_t digit = (uint32_t)(tok[i] - '0');
        if (value > (max - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
    }
    *out = value;
    return true;
}

cmd_t cmd_parse(const char *line)
{
    cmd_t cmd = { CMD_ERR_UNKNOWN, 0u };
    const char *name;
    const char *arg;
    const char *extra;
    size_t name_len;
    size_t arg_len;
    size_t extra_len;

    const char *rest = next_token(line, &name, &name_len);
    rest = next_token(rest, &arg, &arg_len);
    (void)next_token(rest, &extra, &extra_len);

    if (token_is(name, name_len, "status")) {
        cmd.id = (arg_len == 0u) ? CMD_STATUS : CMD_ERR_ARG;
    } else if (token_is(name, name_len, "help")) {
        cmd.id = (arg_len == 0u) ? CMD_HELP : CMD_ERR_ARG;
    } else if (token_is(name, name_len, "rate") || token_is(name, name_len, "stall")) {
        const bool is_rate = (name[0] == 'r');
        const uint32_t min = is_rate ? RATE_MIN_MS : 1u;
        const uint32_t max = is_rate ? RATE_MAX_MS : STALL_MAX_MS;
        uint32_t ms = 0u;
        if (extra_len == 0u && parse_u32(arg, arg_len, max, &ms) && ms >= min) {
            cmd.id = is_rate ? CMD_RATE : CMD_STALL;
            cmd.arg = ms;
        } else {
            cmd.id = CMD_ERR_ARG;
        }
    } else {
        /* unknown command */
    }
    return cmd;
}
