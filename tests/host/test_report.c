/* SPDX-License-Identifier: Apache-2.0 */
#include <stdint.h>
#include <string.h>

#include "check.h"
#include "report.h"

/* Every frame must survive its widest possible values and keep a valid checksum. */
static void check_frame(frame_t *f, const char *prefix)
{
    const size_t len = report_finish(f);
    unsigned sum = 0, cs = 0;

    CHECK(len > 0 && len <= FRAME_MAX_LEN);
    CHECK(strncmp(f->buf, prefix, strlen(prefix)) == 0);
    size_t i = 1;
    for (; f->buf[i] != '*'; i++) {
        sum ^= (unsigned char)f->buf[i];
    }
    CHECK(sscanf(&f->buf[i + 1], "%2X", &cs) == 1 && cs == sum);
}

void test_report(void)
{
    frame_t f;

    const status_t worst = { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX,
                             UINT32_MAX, UINT32_MAX, UINT32_MAX, true };
    report_status(&f, &worst);
    check_frame(&f, "$OK,cmd=status,rate=4294967295,");
    CHECK(strstr(f.buf, ",rx_dropped=4294967295*") != NULL);

    const telemetry_t tel = { UINT32_MAX, UINT32_MAX, { INT32_MIN, INT32_MIN }, true, UINT16_MAX, UINT16_MAX };
    report_telemetry(&f, &tel);
    check_frame(&f, "$TEL,ms=4294967295,seq=4294967295,t=-21474836.48,rh=-21474836.48,");

    report_touch(&f, UINT32_MAX, "timeout", UINT16_MAX, UINT16_MAX);
    check_frame(&f, "$EVT,");
    report_ok(&f, "status", "rate", UINT32_MAX);
    check_frame(&f, "$OK,cmd=status,rate=4294967295*");
    report_error(&f, UINT32_MAX, "console", "overflow");
    check_frame(&f, "$ERR,ms=4294967295,src=console,code=overflow*");
    report_fault(&f, 0x0800ABCDu, 0xFFFFFFF9u, 0x00000400u);
    check_frame(&f, "$ERR,src=fault,pc=0x0800ABCD,lr=0xFFFFFFF9,cfsr=0x00000400*");

    /* A frame that does not fit is replaced, never dropped silently. */
    frame_begin(&f, "OK");
    for (int i = 0; i < 40; i++) {
        frame_add_u32(&f, "k", UINT32_MAX);
    }
    check_frame(&f, "$ERR,src=frame,code=overflow*");
}
