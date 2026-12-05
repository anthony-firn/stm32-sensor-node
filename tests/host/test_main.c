/* SPDX-License-Identifier: Apache-2.0 */
#include "check.h"

int main(void)
{
    static const struct {
        const char *name;
        void (*fn)(void);
    } suites[] = {
        { "crc8", test_crc8 },         { "ringbuf", test_ringbuf }, { "serial_rx", test_serial_rx },
        { "console", test_console },   { "frame", test_frame },     { "touch", test_touch },
        { "sht4x", test_sht4x },       { "sensor", test_sensor },
        { "report", test_report },     { "fault_record", test_fault_record },
    };

    for (size_t i = 0; i < sizeof suites / sizeof suites[0]; i++) {
        suites[i].fn();
        printf("ok   %s\n", suites[i].name);
    }
    printf("all %zu suites passed\n", sizeof suites / sizeof suites[0]);
    return 0;
}
