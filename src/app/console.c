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

typedef struct {
    const char *name;
    cmd_id_t id;
    uint32_t min;
    uint32_t max; /* 0: the command takes no argument */
} cmd_spec_t;

static const cmd_spec_t k_commands[] = {
    { "status", CMD_STATUS, 0u, 0u },
    { "help", CMD_HELP, 0u, 0u },
    { "rate", CMD_RATE, RATE_MIN_MS, RATE_MAX_MS },
#ifdef DIAG_COMMANDS
    { "stall", CMD_STALL, 1u, STALL_MAX_MS },
    { "fault", CMD_FAULT, 0u, 0u },
#endif
};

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

    for (size_t i = 0u; i < sizeof k_commands / sizeof k_commands[0]; i++) {
        const cmd_spec_t *spec = &k_commands[i];
        if (!token_is(name, name_len, spec->name)) {
            continue;
        }
        uint32_t value = 0u;
        if (spec->max == 0u) {
            cmd.id = (arg_len == 0u) ? spec->id : CMD_ERR_ARG;
        } else if (extra_len == 0u && parse_u32(arg, arg_len, spec->max, &value) && value >= spec->min) {
            cmd.id = spec->id;
            cmd.arg = value;
        } else {
            cmd.id = CMD_ERR_ARG;
        }
        break;
    }
    return cmd;
}
