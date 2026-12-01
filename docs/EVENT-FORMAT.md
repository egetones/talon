# Talon Event Stream Wire Format

`/dev/talon` exposes a stream of back-to-back binary records produced by `talon.ko`. Every record consists of a fixed 32-byte header followed by a type-specific payload. All multi-byte integers are little-endian (x86-64).

The C definitions live in `include/talon_event.h`. A reference Python decoder is implemented in [`tools/talon_read.py`](../tools/talon_read.py).

## Constants

| Name | Value | Description |
| --- | --- | --- |
| `TALON_EVENT_VERSION` | `1` | Current wire format version |
| `TALON_MAX_RECORD` | `4096` | Maximum total record size in bytes (and minimum `read()` buffer size) |

## Record Header Layout

Every record begins with `struct talon_event_hdr` (32 bytes, Python `struct` format `<HHIQQII`):

| Offset | Size | C Type | `struct` | Field | Description |
| --- | --- | --- | --- | --- | --- |
| `0` | `2` | `__u16` | `H` | `version` | Wire format version (`1` in the current protocol) |
| `2` | `2` | `__u16` | `H` | `type` | Event type identifier (`enum talon_event_type`) |
| `4` | `4` | `__u32` | `I` | `size` | Total record length (`32 + payload_len`), always a multiple of `8` and `>= 32` |
| `8` | `8` | `__u64` | `Q` | `seq` | Monotonic sequence number |
| `16` | `8` | `__u64` | `Q` | `ts_ns` | Timestamp in nanoseconds since boot |
| `24` | `4` | `__u32` | `I` | `pid` | Thread group ID (`tgid`) that triggered the event, or `0` if none |
| `28` | `4` | `__u32` | `I` | `flags` | Event flags (currently `0`) |
| `32` | `size - 32` | bytes | — | `payload` | Type-specific payload (`0` bytes when `size == 32`) |

## Event Types

| Value | C Enum | Name | Total `size` | Payload | Semantics |
| --- | --- | --- | --- | --- | --- |
| `1` | `TALON_EV_LOADED` | `LOADED` | `32` | None (0 bytes) | Emitted when `talon.ko` finishes initialization (`pid` is `0`) |
| `2` | `TALON_EV_UNLOAD_ATTEMPT` | `UNLOAD_ATTEMPT` | `32` | None (0 bytes) | Emitted by a kprobe on `__x64_sys_delete_module` when the module name passed is `"talon"` (`pid` is caller `tgid`) |
| `3` | `TALON_EV_DROPPED` | `DROPPED` | `40` | `__u64` (`<Q`, 8 bytes) | Emitted when events were lost because the ring buffer was full; payload is the number of dropped events (`pid` is `0`) |

## Compatibility Rule

The first 8 bytes of every record—`version` (offset `0`, 2 bytes), `type` (offset `2`, 2 bytes), and `size` (offset `4`, 4 bytes)—keep this exact layout in every future protocol version.

Readers must process records as follows:

1. Read the 32-byte header (looping on short reads until 32 bytes are received).
2. Validate that `size >= 32`, `size % 8 == 0`, and `size <= 4096` (`TALON_MAX_RECORD`). Any violation indicates a corrupt stream and must abort reading rather than attempting to resynchronize.
3. Read the remaining `size - 32` payload bytes.
4. If `version` is unknown (anything other than `1`), skip the record using its `size` field (having consumed its `size - 32` payload bytes) and continue reading at the next record boundary.
5. If `version` is `1` and `type` is unknown, preserve framing alignment using `size`.

## `read()` and Device Contract

* **Device node and permissions:** `/dev/talon` is a misc character device created with mode `0600` (root only). Opening `/dev/talon` requires `CAP_SYS_ADMIN`.
* **Single reader:** Only one open reader is allowed at a time. A second `open()` while `/dev/talon` is already open fails with `EBUSY`.
* **Minimum buffer size:** `read()` requires a destination buffer of at least `4096` bytes (`TALON_MAX_RECORD`). Calling `read()` with a smaller buffer fails with `EINVAL`.
* **Record-atomic reads:** `read()` is record-atomic and returns one or more whole records per call; a record is never split across multiple `read()` calls.
* **Blocking and `O_NONBLOCK`:** By default, `read()` blocks until at least one record is available. When `/dev/talon` is opened with `O_NONBLOCK`, `read()` fails with `EAGAIN` when no records are pending.
* **Polling:** `poll()` is supported on `/dev/talon` to wait for readable events.

## Drop Handling and Sequence Gaps

The in-kernel ring buffer holds `1024` slots. When all `1024` slots are occupied:

1. New events are dropped without blocking the producer, and the kernel increments a lost-event counter.
2. Dropped events still consume sequence numbers (`seq`), so consumers see a gap between the `seq` of the last record delivered before the drop and the `seq` of the first record delivered afterward.
3. The next `read()` delivers a `DROPPED` (`type = 3`) record first, carrying the 8-byte `u64` count of events lost since the previous `DROPPED` record, followed by the queued records. Its `seq` is the sequence number of the last lost event and its `ts_ns` is the time of delivery. It reports that loss happened, not where: it precedes records that were queued before the loss as well.

## Annotated Hex Examples

### Example 1: `LOADED` Record

Values: `version = 1`, `type = 1` (`LOADED`), `size = 32`, `seq = 1`, `ts_ns = 1000`, `pid = 0`, `flags = 0`, no payload.
```
Offset  Hex Bytes                Field     Decoded Value (Little-Endian)
------  -----------------------  --------  -----------------------------
0..1    01 00                    version   0x0001 = 1
2..3    01 00                    type      0x0001 = 1 (TALON_EV_LOADED)
4..7    20 00 00 00              size      0x00000020 = 32
8..15   01 00 00 00 00 00 00 00  seq       0x0000000000000001 = 1
16..23  e8 03 00 00 00 00 00 00  ts_ns     0x00000000000003e8 = 1000
24..27  00 00 00 00              pid       0x00000000 = 0
28..31  00 00 00 00              flags     0x00000000 = 0
```

Contiguous hex (32 bytes):
```
01000100200000000100000000000000e8030000000000000000000000000000
```

### Example 2: `DROPPED` Record

Values: `version = 1`, `type = 3` (`DROPPED`), `size = 40`, `seq = 3`, `ts_ns = 3000`, `pid = 0`, `flags = 0`, payload `u64 = 7`.
```
Offset  Hex Bytes                Field     Decoded Value (Little-Endian)
------  -----------------------  --------  -----------------------------
0..1    01 00                    version   0x0001 = 1
2..3    03 00                    type      0x0003 = 3 (TALON_EV_DROPPED)
4..7    28 00 00 00              size      0x00000028 = 40
8..15   03 00 00 00 00 00 00 00  seq       0x0000000000000003 = 3
16..23  b8 0b 00 00 00 00 00 00  ts_ns     0x0000000000000bb8 = 3000
24..27  00 00 00 00              pid       0x00000000 = 0
28..31  00 00 00 00              flags     0x00000000 = 0
32..39  07 00 00 00 00 00 00 00  payload   0x0000000000000007 = 7
```

Contiguous hex (40 bytes):
```
01000300280000000300000000000000b80b00000000000000000000000000000700000000000000
```

## Reference Reader

[`tools/talon_read.py`](../tools/talon_read.py) is the reference userspace reader. It opens `/dev/talon` unbuffered (`buffering=0`), unpacks headers with `struct.Struct("<HHIQQII")`, loops across short reads, warns to `stderr` and skips records with unknown versions using `size`, and prints one JSON object per line to `stdout`.
