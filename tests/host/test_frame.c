/* SPDX-License-Identifier: Apache-2.0 */
#include <stdint.h>
#include <string.h>

#include "check.h"
#include "frame.h"

/* Independent checksum: XOR between '$' and '*'. */
static unsigned nmea_sum(const char *s)
{
    unsigned sum = 0;

    for (s++; *s != '*'; s++) {
        sum ^= (unsigned char)*s;
    }
    return sum;
}

void test_frame(void)
{
    frame_t f;
    char buf[12];

    CHECK(fmt_u32(buf, 0) == 1 && strcmp(buf, "0") == 0);
    CHECK(fmt_u32(buf, UINT32_MAX) == 10 && strcmp(buf, "4294967295") == 0);

    frame_begin(&f, "TEL");
    frame_add_u32(&f, "ms", 1234);
    frame_add_centi(&f, "t", 2345);
    frame_add_centi(&f, "lo", -50);
    frame_add_centi(&f, "z", 0);
    frame_add_centi(&f, "min", INT32_MIN);
    frame_add_str(&f, "touch", "press");
    const size_t len = frame_end(&f);
    CHECK(len == f.len && len > 0);
    f.buf[len] = '\0';
    const char *body = "$TEL,ms=1234,t=23.45,lo=-0.50,z=0.00,min=-21474836.48,touch=press*";
    CHECK(strncmp(f.buf, body, strlen(body)) == 0);
    unsigned cs = 0;
    CHECK(sscanf(f.buf + strlen(body), "%2X", &cs) == 1);
    CHECK(cs == nmea_sum(f.buf));
    CHECK(strcmp(f.buf + len - 2, "\r\n") == 0);

    /* Known NMEA-style vector: XOR of "OK" = 0x4F ^ 0x4B = 0x04. */
    frame_begin(&f, "OK");
    CHECK(frame_end(&f) == 8 && memcmp(f.buf, "$OK*04\r\n", 8) == 0);

    /* Overflow is reported, never written past the buffer. */
    frame_begin(&f, "TEL");
    for (int i = 0; i < 40; i++) {
        frame_add_u32(&f, "k", 123456);
    }
    CHECK(frame_end(&f) == 0);
    CHECK(f.len <= FRAME_MAX_LEN);
}
