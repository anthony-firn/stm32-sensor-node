/* SPDX-License-Identifier: Apache-2.0 */
#include "report.h"

/* Worst-case frame lengths. KV is ",key=value": sizeof(key) counts the NUL,
 * which stands in for the ','. FRAME adds '$', the type and "*CS\r\n". */
#define KV(key, value_len) (sizeof(key) + 1u + (value_len))
#define FRAME(type, body) (sizeof(type) + (body) + 5u)
#define U32_LEN 10u   /* 4294967295 */
#define CENTI_LEN 12u /* -21474836.48 */
#define U16_LEN 5u
#define HEX_LEN 10u   /* 0x12345678 */
#define CODE_LEN 8u   /* longest src/code string, e.g. "overflow" */

_Static_assert(FRAME("OK", KV("cmd", 6u) + KV("rate", U32_LEN) + KV("uptime", U32_LEN) +
                               KV("tel", U32_LEN) + KV("touch", 1u) + KV("crc_err", U32_LEN) +
                               KV("i2c_err", U32_LEN) + KV("adc_err", U32_LEN) +
                               KV("rx_dropped", U32_LEN)) <= FRAME_MAX_LEN,
               "status frame can overflow");
_Static_assert(FRAME("TEL", KV("ms", U32_LEN) + KV("seq", U32_LEN) + KV("t", CENTI_LEN) +
                                KV("rh", CENTI_LEN) + KV("touch", 1u) + KV("raw", U16_LEN) +
                                KV("base", U16_LEN)) <= FRAME_MAX_LEN,
               "telemetry frame can overflow");
_Static_assert(FRAME("EVT", KV("ms", U32_LEN) + KV("touch", CODE_LEN) + KV("raw", U16_LEN) +
                                KV("base", U16_LEN)) <= FRAME_MAX_LEN,
               "touch frame can overflow");
_Static_assert(FRAME("OK", KV("cmd", CODE_LEN) + KV("rate", U32_LEN)) <= FRAME_MAX_LEN,
               "ok frame can overflow");
_Static_assert(FRAME("ERR", KV("ms", U32_LEN) + KV("src", CODE_LEN) + KV("code", CODE_LEN)) <= FRAME_MAX_LEN,
               "error frame can overflow");
_Static_assert(FRAME("ERR", KV("src", 5u) + KV("pc", HEX_LEN) + KV("lr", HEX_LEN) +
                                KV("cfsr", HEX_LEN)) <= FRAME_MAX_LEN,
               "fault frame can overflow");

void report_status(frame_t *f, const status_t *s)
{
    frame_begin(f, "OK");
    frame_add_str(f, "cmd", "status");
    frame_add_u32(f, "rate", s->rate_ms);
    frame_add_u32(f, "uptime", s->uptime_ms);
    frame_add_u32(f, "tel", s->tel);
    frame_add_u32(f, "touch", s->touched ? 1u : 0u);
    frame_add_u32(f, "crc_err", s->crc_err);
    frame_add_u32(f, "i2c_err", s->i2c_err);
    frame_add_u32(f, "adc_err", s->adc_err);
    frame_add_u32(f, "rx_dropped", s->rx_dropped);
}

void report_telemetry(frame_t *f, const telemetry_t *t)
{
    frame_begin(f, "TEL");
    frame_add_u32(f, "ms", t->ms);
    frame_add_u32(f, "seq", t->seq);
    frame_add_centi(f, "t", t->sample.temp_centi_c);
    frame_add_centi(f, "rh", t->sample.rh_centi_pct);
    frame_add_u32(f, "touch", t->touched ? 1u : 0u);
    frame_add_u32(f, "raw", t->raw);
    frame_add_u32(f, "base", t->base);
}

void report_touch(frame_t *f, uint32_t ms, const char *what, uint16_t raw, uint16_t base)
{
    frame_begin(f, "EVT");
    frame_add_u32(f, "ms", ms);
    frame_add_str(f, "touch", what);
    frame_add_u32(f, "raw", raw);
    frame_add_u32(f, "base", base);
}

void report_ok(frame_t *f, const char *cmd, const char *key, uint32_t value)
{
    frame_begin(f, "OK");
    frame_add_str(f, "cmd", cmd);
    frame_add_u32(f, key, value);
}

void report_error(frame_t *f, uint32_t ms, const char *src, const char *code)
{
    frame_begin(f, "ERR");
    frame_add_u32(f, "ms", ms);
    frame_add_str(f, "src", src);
    frame_add_str(f, "code", code);
}

void report_fault(frame_t *f, uint32_t pc, uint32_t lr, uint32_t cfsr)
{
    frame_begin(f, "ERR");
    frame_add_str(f, "src", "fault");
    frame_add_hex(f, "pc", pc);
    frame_add_hex(f, "lr", lr);
    frame_add_hex(f, "cfsr", cfsr);
}

size_t report_finish(frame_t *f)
{
    size_t len = frame_end(f);

    if (len == 0u) {
        frame_begin(f, "ERR");
        frame_add_str(f, "src", "frame");
        frame_add_str(f, "code", "overflow");
        len = frame_end(f);
    }
    return len;
}
