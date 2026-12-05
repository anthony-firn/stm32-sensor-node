/* SPDX-License-Identifier: Apache-2.0 */
#include "frame.h"

/* Room kept for the "*CS\r\n" trailer. */
#define TRAILER_LEN 5u

size_t fmt_u32(char *out, uint32_t value)
{
    char tmp[10];
    size_t n = 0u;

    do {
        tmp[n] = (char)('0' + (value % 10u));
        n++;
        value /= 10u;
    } while (value != 0u);
    for (size_t i = 0u; i < n; i++) {
        out[i] = tmp[n - 1u - i];
    }
    out[n] = '\0';
    return n;
}

static void put_char(frame_t *f, char c, bool summed)
{
    if (!f->ok || f->len >= FRAME_MAX_LEN - TRAILER_LEN) {
        f->ok = false;
        return;
    }
    f->buf[f->len] = c;
    f->len++;
    if (summed) {
        f->sum ^= (uint8_t)c;
    }
}

static void put_str(frame_t *f, const char *s)
{
    while (*s != '\0') {
        put_char(f, *s, true);
        s++;
    }
}

static void put_key(frame_t *f, const char *key)
{
    put_char(f, ',', true);
    put_str(f, key);
    put_char(f, '=', true);
}

void frame_begin(frame_t *f, const char *type)
{
    f->len = 0u;
    f->sum = 0u;
    f->ok = true;
    put_char(f, '$', false);
    put_str(f, type);
}

void frame_add_u32(frame_t *f, const char *key, uint32_t value)
{
    char digits[11];

    (void)fmt_u32(digits, value);
    put_key(f, key);
    put_str(f, digits);
}

void frame_add_centi(frame_t *f, const char *key, int32_t centi)
{
    char digits[11];
    /* Negate in unsigned arithmetic so INT32_MIN is well defined. */
    const uint32_t mag = (centi < 0) ? (0u - (uint32_t)centi) : (uint32_t)centi;

    put_key(f, key);
    if (centi < 0) {
        put_char(f, '-', true);
    }
    (void)fmt_u32(digits, mag / 100u);
    put_str(f, digits);
    put_char(f, '.', true);
    put_char(f, (char)('0' + (mag / 10u) % 10u), true);
    put_char(f, (char)('0' + mag % 10u), true);
}

void frame_add_str(frame_t *f, const char *key, const char *value)
{
    put_key(f, key);
    put_str(f, value);
}

static const char hex[] = "0123456789ABCDEF";

void frame_add_hex(frame_t *f, const char *key, uint32_t value)
{
    put_key(f, key);
    put_str(f, "0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        put_char(f, hex[(value >> (unsigned)shift) & 0x0Fu], true);
    }
}

size_t frame_end(frame_t *f)
{

    if (!f->ok) {
        return 0u;
    }
    /* TRAILER_LEN bytes were reserved by put_char, so these always fit. */
    f->buf[f->len] = '*';
    f->buf[f->len + 1u] = hex[f->sum >> 4];
    f->buf[f->len + 2u] = hex[f->sum & 0x0Fu];
    f->buf[f->len + 3u] = '\r';
    f->buf[f->len + 4u] = '\n';
    f->len += TRAILER_LEN;
    return f->len;
}
