# SPDX-License-Identifier: GPL-2.0-only
"""Unit tests for tools/talon_read.py."""

import contextlib
import io
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
from typing import Optional
import unittest
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parent.parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import talon_read  # noqa: E402

VECTOR_LOADED_HEX = (
    "01000100200000000100000000000000e8030000000000000000000000000000"
)
VECTOR_LOADED_JSON = (
    '{"version": 1, "type": 1, "type_name": "LOADED", "size": 32, '
    '"seq": 1, "ts_ns": 1000, "pid": 0, "flags": 0, "payload_hex": ""}'
)

VECTOR_UNLOAD_ATTEMPT_HEX = (
    "01000200200000000200000000000000d0070000000000009210000000000000"
)

VECTOR_DROPPED_HEX = (
    "01000300280000000300000000000000b80b0000000000000000000000000000"
    "0700000000000000"
)
VECTOR_DROPPED_JSON = (
    '{"version": 1, "type": 3, "type_name": "DROPPED", "size": 40, '
    '"seq": 3, "ts_ns": 3000, "pid": 0, "flags": 0, '
    '"payload_hex": "0700000000000000", "dropped": 7}'
)


def pack_record(
    version: int = 1,
    event_type: int = 1,
    size: Optional[int] = None,
    seq: int = 1,
    ts_ns: int = 1000,
    pid: int = 0,
    flags: int = 0,
    payload: bytes = b"",
) -> bytes:
    """Pack a single binary Talon event record."""
    if size is None:
        size = talon_read.HEADER.size + len(payload)
    header = talon_read.HEADER.pack(
        version, event_type, size, seq, ts_ns, pid, flags
    )
    return header + payload


class OneByteReader:
    """Binary stream wrapper returning at most one byte per read() call."""

    def __init__(self, data: bytes) -> None:
        self._buf = io.BytesIO(data)

    def read(self, size: int = -1) -> bytes:
        if size == 0:
            return b""
        return self._buf.read(1)


class TestTalonRead(unittest.TestCase):
    """Tests for iter_events and CLI behavior in talon_read."""

    def test_vectors_match_expected_dicts_and_json(self) -> None:
        loaded_events = list(
            talon_read.iter_events(io.BytesIO(bytes.fromhex(VECTOR_LOADED_HEX)))
        )
        self.assertEqual(
            loaded_events,
            [
                {
                    "version": 1,
                    "type": 1,
                    "type_name": "LOADED",
                    "size": 32,
                    "seq": 1,
                    "ts_ns": 1000,
                    "pid": 0,
                    "flags": 0,
                    "payload_hex": "",
                }
            ],
        )
        self.assertEqual(json.dumps(loaded_events[0]), VECTOR_LOADED_JSON)

        unload_events = list(
            talon_read.iter_events(
                io.BytesIO(bytes.fromhex(VECTOR_UNLOAD_ATTEMPT_HEX))
            )
        )
        self.assertEqual(
            unload_events,
            [
                {
                    "version": 1,
                    "type": 2,
                    "type_name": "UNLOAD_ATTEMPT",
                    "size": 32,
                    "seq": 2,
                    "ts_ns": 2000,
                    "pid": 4242,
                    "flags": 0,
                    "payload_hex": "",
                }
            ],
        )

        dropped_events = list(
            talon_read.iter_events(io.BytesIO(bytes.fromhex(VECTOR_DROPPED_HEX)))
        )
        self.assertEqual(
            dropped_events,
            [
                {
                    "version": 1,
                    "type": 3,
                    "type_name": "DROPPED",
                    "size": 40,
                    "seq": 3,
                    "ts_ns": 3000,
                    "pid": 0,
                    "flags": 0,
                    "payload_hex": "0700000000000000",
                    "dropped": 7,
                }
            ],
        )
        self.assertEqual(json.dumps(dropped_events[0]), VECTOR_DROPPED_JSON)

    def test_back_to_back_records_yielded_in_order(self) -> None:
        stream = io.BytesIO(
            bytes.fromhex(VECTOR_LOADED_HEX)
            + bytes.fromhex(VECTOR_UNLOAD_ATTEMPT_HEX)
            + bytes.fromhex(VECTOR_DROPPED_HEX)
        )
        events = list(talon_read.iter_events(stream))
        self.assertEqual([e["seq"] for e in events], [1, 2, 3])
        self.assertEqual(
            [e["type_name"] for e in events],
            ["LOADED", "UNLOAD_ATTEMPT", "DROPPED"],
        )

    def test_unknown_type_yields_unknown_name(self) -> None:
        raw = pack_record(
            version=1,
            event_type=99,
            seq=10,
            ts_ns=5000,
            pid=123,
            flags=4,
            payload=b"\xde\xad\xbe\xef\x00\x00\x00\x00",
        )
        events = list(talon_read.iter_events(io.BytesIO(raw)))
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0]["type"], 99)
        self.assertEqual(events[0]["type_name"], "UNKNOWN")
        self.assertEqual(events[0]["payload_hex"], "deadbeef00000000")

    def test_dropped_with_unexpected_payload_length_omits_dropped_field(self) -> None:
        raw = pack_record(
            version=1,
            event_type=3,
            seq=11,
            ts_ns=6000,
            pid=0,
            flags=0,
            payload=b"",
        )
        events = list(talon_read.iter_events(io.BytesIO(raw)))
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0]["type_name"], "DROPPED")
        self.assertNotIn("dropped", events[0])

    def test_unknown_version_skipped_with_warning(self) -> None:
        unknown_v2 = pack_record(
            version=2,
            event_type=1,
            seq=1,
            ts_ns=100,
            payload=struct.pack("<Q", 42),
        )
        valid_v1 = bytes.fromhex(VECTOR_LOADED_HEX)
        stderr_buf = io.StringIO()

        with contextlib.redirect_stderr(stderr_buf):
            events = list(talon_read.iter_events(io.BytesIO(unknown_v2 + valid_v1)))

        self.assertEqual(len(events), 1)
        self.assertEqual(events[0]["version"], 1)
        self.assertEqual(events[0]["type_name"], "LOADED")
        warning = stderr_buf.getvalue()
        self.assertIn("2", warning)
        self.assertEqual(len(warning.strip().splitlines()), 1)

    def test_truncated_header_raises(self) -> None:
        raw = bytes.fromhex(VECTOR_LOADED_HEX)[:15]
        with self.assertRaises(talon_read.TruncatedRecord):
            list(talon_read.iter_events(io.BytesIO(raw)))

    def test_truncated_payload_raises(self) -> None:
        raw = bytes.fromhex(VECTOR_DROPPED_HEX)[:35]
        with self.assertRaises(talon_read.TruncatedRecord):
            list(talon_read.iter_events(io.BytesIO(raw)))

    def test_invalid_sizes_raise(self) -> None:
        for bad_size in (16, 36, 8192):
            with self.subTest(size=bad_size):
                raw = pack_record(size=bad_size)
                with self.assertRaises(talon_read.InvalidRecord):
                    list(talon_read.iter_events(io.BytesIO(raw)))

    def test_short_reads_one_byte_at_a_time(self) -> None:
        combined = bytes.fromhex(VECTOR_LOADED_HEX) + bytes.fromhex(
            VECTOR_DROPPED_HEX
        )
        reader = OneByteReader(combined)
        events = list(talon_read.iter_events(reader))  # type: ignore[arg-type]
        self.assertEqual(len(events), 2)
        self.assertEqual(json.dumps(events[0]), VECTOR_LOADED_JSON)
        self.assertEqual(json.dumps(events[1]), VECTOR_DROPPED_JSON)

    def test_empty_stream_yields_nothing(self) -> None:
        events = list(talon_read.iter_events(io.BytesIO(b"")))
        self.assertEqual(events, [])

    def test_main_exit_codes(self) -> None:
        with tempfile.TemporaryDirectory() as tmpdir:
            valid_path = os.path.join(tmpdir, "events.bin")
            with open(valid_path, "wb") as f:
                f.write(bytes.fromhex(VECTOR_LOADED_HEX))

            stdout_buf = io.StringIO()
            stderr_buf = io.StringIO()
            with contextlib.redirect_stdout(stdout_buf), contextlib.redirect_stderr(
                stderr_buf
            ):
                rc = talon_read.main(["--device", valid_path])
            self.assertEqual(rc, 0)
            self.assertEqual(stdout_buf.getvalue().strip(), VECTOR_LOADED_JSON)
            self.assertEqual(stderr_buf.getvalue(), "")

            trunc_path = os.path.join(tmpdir, "trunc.bin")
            with open(trunc_path, "wb") as f:
                f.write(bytes.fromhex(VECTOR_LOADED_HEX)[:10])
            stderr_buf = io.StringIO()
            with contextlib.redirect_stderr(stderr_buf):
                rc = talon_read.main(["--device", trunc_path])
            self.assertEqual(rc, 1)
            self.assertTrue(stderr_buf.getvalue())

            invalid_path = os.path.join(tmpdir, "invalid.bin")
            with open(invalid_path, "wb") as f:
                f.write(pack_record(size=16))
            stderr_buf = io.StringIO()
            with contextlib.redirect_stderr(stderr_buf):
                rc = talon_read.main(["--device", invalid_path])
            self.assertEqual(rc, 2)
            self.assertTrue(stderr_buf.getvalue())

            missing_path = os.path.join(tmpdir, "does_not_exist")
            stderr_buf = io.StringIO()
            with contextlib.redirect_stderr(stderr_buf):
                rc = talon_read.main(["--device", missing_path])
            self.assertEqual(rc, 3)
            self.assertTrue(stderr_buf.getvalue())

            stderr_buf = io.StringIO()
            with mock.patch.object(
                talon_read, "iter_events", side_effect=KeyboardInterrupt
            ), contextlib.redirect_stderr(stderr_buf):
                rc = talon_read.main(["--device", valid_path])
            self.assertEqual(rc, 0)
            self.assertEqual(stderr_buf.getvalue(), "")


class RecordAtomicDevice:
    """Mimics a record-atomic character device: refuses small read buffers."""

    def __init__(self, records: list) -> None:
        self._records = list(records)

    def read(self, size: int = -1) -> bytes:
        if size < talon_read.MAX_RECORD_SIZE:
            raise OSError(22, "read buffer smaller than the largest record")
        if not self._records:
            return b""
        return self._records.pop(0)


class TestRecordAtomicDevice(unittest.TestCase):
    """The reader must work with a device that serves whole records only."""

    def test_reads_use_a_large_buffer(self) -> None:
        device = RecordAtomicDevice(
            [
                bytes.fromhex(VECTOR_LOADED_HEX),
                bytes.fromhex(VECTOR_DROPPED_HEX),
            ]
        )
        events = list(talon_read.iter_events(device))  # type: ignore[arg-type]
        self.assertEqual([e["seq"] for e in events], [1, 3])


if __name__ == "__main__":
    unittest.main()
