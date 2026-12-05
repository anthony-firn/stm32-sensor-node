# SPDX-License-Identifier: Apache-2.0
"""Robot Framework helpers for the firmware's $TYPE,...*CS frames."""
import re

_FRAME = re.compile(r"\$([^*]*)\*([0-9A-F]{2})")


def frame_checksum_should_be_valid(line):
    """Fails unless `line` holds a frame whose XOR checksum matches its body."""
    match = _FRAME.search(line)
    if not match:
        raise AssertionError(f"no frame in line: {line!r}")
    body, checksum = match.groups()
    computed = 0
    for char in body:
        computed ^= ord(char)
    if computed != int(checksum, 16):
        raise AssertionError(f"checksum {checksum} != {computed:02X} in {line!r}")
