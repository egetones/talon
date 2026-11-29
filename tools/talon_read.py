# SPDX-License-Identifier: GPL-2.0-only
"""Reader and CLI decoder for the /dev/talon binary event stream."""

import argparse
from collections.abc import Iterator, Sequence
import json
import struct
import sys
from typing import Any, BinaryIO, Optional

EXPECTED_VERSION = 1
HEADER = struct.Struct("<HHIQQII")
DROPPED_PAYLOAD = struct.Struct("<Q")

TYPE_NAMES: dict[int, str] = {
    1: "LOADED",
    2: "UNLOAD_ATTEMPT",
    3: "DROPPED",
}

MAX_RECORD_SIZE = 4096
READ_CHUNK = 65536  # must stay >= MAX_RECORD_SIZE
DEFAULT_DEVICE = "/dev/talon"


class TruncatedRecord(Exception):
    """Raised when end of file occurs inside a record header or payload."""


class InvalidRecord(Exception):
    """Raised when a record header has an invalid size field."""


def iter_events(stream: BinaryIO) -> Iterator[dict[str, Any]]:
    """Yield decoded event dictionaries from a binary Talon event stream.

    The stream is read in large chunks, never in record-sized pieces. A
    record-atomic character device (like /dev/talon is meant to be) rejects
    read buffers that are smaller than its largest record, and a plain file
    or pipe may return fewer bytes than requested; buffering handles both.
    """
    buf = bytearray()
    while True:
        while len(buf) < HEADER.size:
            chunk = stream.read(READ_CHUNK)
            if not chunk:
                if buf:
                    raise TruncatedRecord(
                        f"unexpected EOF inside a header ({len(buf)} of "
                        f"{HEADER.size} bytes)"
                    )
                return
            buf += chunk

        version, event_type, size, seq, ts_ns, pid, flags = HEADER.unpack_from(buf)

        if size < HEADER.size or size % 8 != 0 or size > MAX_RECORD_SIZE:
            raise InvalidRecord(f"invalid record size: {size}")

        while len(buf) < size:
            chunk = stream.read(READ_CHUNK)
            if not chunk:
                raise TruncatedRecord(
                    f"unexpected EOF inside a payload ({len(buf)} of {size} bytes)"
                )
            buf += chunk

        payload = bytes(buf[HEADER.size:size])
        del buf[:size]

        if version != EXPECTED_VERSION:
            print(
                f"warning: skipping record with unknown version {version}",
                file=sys.stderr,
            )
            continue

        record: dict[str, Any] = {
            "version": version,
            "type": event_type,
            "type_name": TYPE_NAMES.get(event_type, "UNKNOWN"),
            "size": size,
            "seq": seq,
            "ts_ns": ts_ns,
            "pid": pid,
            "flags": flags,
            "payload_hex": payload.hex(),
        }

        if event_type == 3 and len(payload) == DROPPED_PAYLOAD.size:
            (dropped,) = DROPPED_PAYLOAD.unpack(payload)
            record["dropped"] = dropped

        yield record


def main(argv: Optional[Sequence[str]] = None) -> int:
    """CLI entry point for streaming Talon events as newline-delimited JSON."""
    parser = argparse.ArgumentParser(
        description="Read and decode binary events from the Talon event stream."
    )
    parser.add_argument(
        "--device",
        default=DEFAULT_DEVICE,
        help=f"Path to the Talon character device (default: {DEFAULT_DEVICE})",
    )
    args = parser.parse_args(argv)

    try:
        try:
            stream = open(args.device, "rb", buffering=0)
        except OSError as exc:
            print(f"error: cannot open {args.device}: {exc}", file=sys.stderr)
            return 3

        with stream:
            for event in iter_events(stream):
                print(json.dumps(event), flush=True)
    except KeyboardInterrupt:
        return 0
    except TruncatedRecord as exc:
        print(f"error: truncated record: {exc}", file=sys.stderr)
        return 1
    except InvalidRecord as exc:
        print(f"error: invalid record: {exc}", file=sys.stderr)
        return 2

    return 0


if __name__ == "__main__":
    sys.exit(main())
