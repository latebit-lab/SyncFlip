<div align="center">

# SyncFlip

**The BLE protocol between the IMPO skate tracker and its mobile app.**

Detected tricks with exact timestamps, combos and motion stats, a clock sync precise
enough to put a trick on the right video frame, and a bulk dump of everything ridden
without the phone. Small binary frames, one GATT service, no pairing.

[![Protocol v3](https://img.shields.io/badge/protocol-v3-d9955f.svg)](#versions)
[![Transport: BLE GATT](https://img.shields.io/badge/transport-BLE%20GATT-0082fc.svg)](#gatt)
[![Frame: 26 B LE](https://img.shields.io/badge/frame-26%20B%20little--endian-555.svg)](#event-frame)
[![C99, no dependencies](https://img.shields.io/badge/C99-no%20dependencies-3aa65c.svg)](#using-the-c-library)
[![ESP-IDF component](https://img.shields.io/badge/ESP--IDF-component-red.svg)](#using-the-c-library)
[![License: GPL v3](https://img.shields.io/badge/license-GPLv3-blue.svg)](LICENSE)

<img src="docs/how-it-works.svg" alt="A kickflip is popped at time_ms on the tracker, detected about a second later, sent over BLE, and placed by the app on the video frame of the pop, not where the notification arrived" width="100%">

</div>

---

> [!NOTE]
> **Protocol v3 · library 1.0.0.** The IMPO Tracker Simulator, an ESP32 stand-in for
> the tracker, implements the protocol exactly as the real device is meant to, so the
> app can be built before the hardware is ready. Any change to the wire format bumps the
> protocol `version`. The source of truth in code is
> [`include/syncflip.h`](include/syncflip.h); keep it and this page together.

## Table of contents

- [The idea](#the-idea)
- [Quick start for app developers](#quick-start-for-app-developers)
- [Modes](#modes)
- [GATT](#gatt)
- [Event frame](#event-frame)
- [Tricks, combos and lines](#tricks-combos-and-lines)
- [Motion stats](#motion-stats)
- [Time sync](#time-sync)
- [Combo Cam: tricks on the video](#combo-cam-tricks-on-the-video)
- [Control and Status](#control-and-status)
- [Log: the offline dump](#log-the-offline-dump)
- [Decoding examples](#decoding-examples)
- [Using the C library](#using-the-c-library)
- [Repository layout](#repository-layout)
- [Versions](#versions)
- [Contributing](#contributing)
- [License](#license)

## The idea

1. **The tracker knows when, the phone knows where.** The tracker stamps every trick with
   the moment it happened on its own clock (`time_ms`). The phone learns how that clock
   maps to its own by reading the **Clock** characteristic. Nothing else about time is
   needed.
2. **Arrival time is meaningless.** A trick is reported only after it is over and
   classified (≈ 1 s later), then waits for the next BLE connection event. The app places
   it by `time_ms`, never by when the notification arrived. That is what makes a label
   land on the frame of the pop.
3. **One frame format everywhere.** A live trick, a line marker and a record in the
   offline dump are the same 26-byte frame.

## Quick start for app developers

1. **Scan** filtering by the service UUID `1dc60001-c9c7-49e6-a28c-87e35bf2455e` (the
   name `IMPO-…` is only in the scan response). No pairing.
2. **Connect** and **request an MTU of 247** (`requestMtu(247)` on Android; iOS and
   Chrome negotiate it by themselves). Events need ≥ 29, the Log ≥ 43: with the default
   23 the tracker sends you no events at all.
3. **Read the Trick list** (JSON). `trick_id` in every frame is an index into it.
4. **Read Status** and enable its notifications: mode, `boot_id`.
5. **Sync the clock**: 5 reads of Clock, keep the one with the shortest round trip
   ([Time sync](#time-sync)).
6. **Enable notifications** on **Events** (live tricks) and **Log** (offline dumps).
7. For every TRICK: `phone_time = time_ms − offset`. Done.

The IMPO Tracker Simulator's Web Bluetooth test client (`tools/ble-client`) does all of
this in ~400 lines of JavaScript and serves as the reference decoder.

## Modes

```mermaid
stateDiagram-v2
    direction LR
    [*] --> OFFLINE
    OFFLINE --> LINKED: the app connects
    LINKED --> CAM: CAM_START (user taps Record)
    CAM --> LINKED: CAM_STOP / the recording app disconnects
    LINKED --> OFFLINE: link lost
    CAM --> OFFLINE: link lost
    note right of OFFLINE
        tricks are logged,
        the app gets them later as a Log dump
    end note
    note right of CAM
        fast link, precise sync,
        tricks go on the video
    end note
```

| | **OFFLINE** | **LINKED** | **CAM** |
|---|---|---|---|
| Situation | riding without the phone | phone connected, in the pocket | the user pressed **Record** (Combo Cam) |
| Entered when | no BLE connection | the app connects, or after `CAM_STOP` | the app writes `CAM_START(session)` |
| Connection interval | – | 75–100 ms (battery) | 15–30 ms (fast) |
| Clock sync by the app | – | coarse: 5 reads at connect | precise: 20 reads at Record and at Stop, every ~30 s between |
| Tricks reach the app | later, as a **dump on Log** | **live on Events** | **live on Events** (same frames, faster link) |
| The app uses them for | session history | session history | the video: label and sound on the right frame |
| Status `mode` | – | `1` | `2`, with `session_id` |

The tracker detects tricks the same way in every mode, and every trick carries its exact
`time_ms`. The modes differ only in link speed, sync precision, and whether tricks come
live or later.

<details>
<summary>What the connection interval means</summary>

After connecting, both BLE radios sleep and wake up together at fixed moments, the
*connection events*. The time between them is the connection interval. A notification
waits for the next connection event, and a read takes about two of them (request, then
response). A longer interval saves battery; a shorter one lowers latency and makes the
clock sync more precise. The tracker asks for an interval, and the phone decides.

On Android also call `requestConnectionPriority(CONNECTION_PRIORITY_HIGH)` when
recording starts and `..._BALANCED` when it stops. A Linux laptop refuses intervals
above 50 ms by default and stays at 30 ms in LINKED
(`echo 80 | sudo tee /sys/kernel/debug/bluetooth/hci0/conn_max_interval` raises the
limit). Phones follow the tracker's request.

</details>

## GATT

All UUIDs are `1dc6XXXX-c9c7-49e6-a28c-87e35bf2455e`. All multi-byte values are
little-endian.

| Characteristic | `XXXX` | Properties | Value |
|---|---|---|---|
| **SyncFlip service** | `0001` | | advertised, filter the scan by it |
| Events | `0002` | notify, read | one [26-byte event](#event-frame) per notification; read = the last one (debugging) |
| Trick list | `0003` | read | JSON, max 512 B (a long read, done automatically by phones) |
| Clock | `0004` | read | uint64: tracker clock in **µs**, sampled when the read is served |
| Control | `0005` | write with response | [`CAM_START` / `CAM_STOP`](#control-and-status) |
| Log | `0006` | notify | [offline dump](#log-the-offline-dump): header + 32-byte records |
| Status | `0007` | read, notify | 8 bytes: mode, `boot_id`, CAM session |

Standard services next to it: **Battery** `0x180F` (Battery Level `0x2A19`, read +
notify, 0–100 %) and **Device Information** `0x180A` (Manufacturer `latebit.lab`, Model
`IMPO Tracker`, Firmware Revision). Up to 2 simultaneous connections.

**Trick list**:

```json
{"v":3, "tricks":["ollie","nollie","kickflip",...,"manual","50_50"], "sustained":[11,12,13], "spin":[2,3,4]}
```

`trick_id` = index in `tricks`. `sustained` = tricks that last (grinds, slides, manuals).
`spin` = tricks where the board rotates (flips, shove-its, 180s). If the list changes on
the tracker, it disconnects every client: read it again after reconnecting.

## Event frame

<img src="docs/event-frame.svg" alt="The 26 bytes of an event frame, grouped into header, line, time, trick, flags and combo, and motion stats, with an example kickflip" width="100%">

| Offset | Type | Field | Meaning |
|---:|---|---|---|
| 0 | u8 | `version` | `3` |
| 1 | u8 | `type` | `1` LINE_START, `2` TRICK, `3` LINE_END |
| 2 | u16 | `seq` | +1 per notification since boot (wraps). A gap = a lost event |
| 4 | u16 | `line_id` | +1 per line since boot |
| 6 | u8 | `index` | TRICK: position in the line, 0..count−1 |
| 7 | u8 | `count` | tricks in the line |
| 8 | u32 | `time_ms` | **when it happened, on the tracker clock** (ms since boot): line start / pop of an instant trick / lock-in of a sustained one / line end |
| 12 | u16 | `trick_id` | TRICK: index in the Trick list, else `0xFFFF` |
| 14 | u8 | `confidence` | TRICK: classifier confidence 0–100 % |
| 15 | u8 | `quality` | TRICK: `1` clean, `2` sketchy, `3` fail |
| 16 | u16 | `duration_ms` | TRICK: lock-in → exit for sustained tricks, `0` for instant ones. LINE_END: line duration (max 65535) |
| 18 | u8 | `flags` | bit1 `ABORTED` (LINE_END: the line was cut short); TRICK: bit2 `ROT_MAX`, bit3 `POP_MAX`, bit4 `LAND_MAX` ([sensor limit](#motion-stats)); bit0 reserved |
| 19 | u8 | `combo` | TRICK: combo number within the line (same number = one combo). LINE_START / END: number of combos |
| 20 | u16 | `rot_dps` | TRICK: peak board rotation, °/s |
| 22 | u8 | `pop_g10` | TRICK: pop, 0.1 g (52 = 5.2 g) |
| 23 | u8 | `land_g10` | TRICK: landing, 0.1 g |
| 24 | u16 | `air_ms` | TRICK: pop → landing, ms |

Fields that do not apply are `0`. The example in the picture,
`03 02 34 12 07 00 02 05 50 8a 52 00 02 00 58 02 00 00 04 01 d0 07 34 72 ae 01`, is a
sketchy kickflip, 3rd of 5 tricks in line 7, at `time_ms` 5 409 360, in combo 1, rotating
at ≥ 2000 °/s, popped at 5.2 g, landed at 11.4 g, 430 ms in the air.

## Tricks, combos and lines

**Instant** tricks (flips, ollie, shove-its, 180s) have one moment: `time_ms` = the pop,
`duration_ms` = 0. **Sustained** tricks (grinds, slides, manuals; `sustained` in the
Trick list) have `time_ms` = lock-in and `duration_ms` = lock-in → exit.

A **combo** is a run of tricks without rolling on four wheels in between:
*50-50 → kickflip out*, *kickflip in → boardslide*, *heelflip → nose manual → nollie
out*. Each trick of a combo is its own TRICK with its own time, and they share the
`combo` number. Two instant tricks are never linked directly (after a kickflip the rider
lands on four wheels): a combo always goes through a grind, slide or manual. The role
(in / out) follows from the order, so the app can say "Kickflip out".

A **line** is `LINE_START → TRICK × count → LINE_END`, all with the same `line_id`. A single
trick is a line of one.

<img src="docs/line.svg" alt="A line on a timeline: ollie at 0 s, 50-50 from 1.5 to 3 s with a kickflip out at 3 s, manual from 4.5 to 6.5 s; each notification goes out 0.8 s after its trick ends" width="100%">

Lines on Events are always live. Handle these cases:

- **Late and out-of-order tricks.** A trick is sent after it is detected, so a long grind
  can arrive after a later flip. Order by `index` (or `time_ms`), never by arrival.
- **`LINE_END` with `ABORTED`**: fewer tricks than `count` arrived.
- **Joining mid-line**: a TRICK without its LINE_START.
- **A gap in `seq`**: an event was lost (notifications have no acknowledgement).

Tricks from the past (ridden without the phone, or while the link was down) never come
on Events: they come in a [Log dump](#log-the-offline-dump).

## Motion stats

Every TRICK carries what the IMU measured, for statistics ("fastest kickflip",
"softest landing", air time per session) and for the video overlay.

| Stat | Field | How the tracker gets it |
|---|---|---|
| Peak rotation | `rot_dps` °/s | highest gyro magnitude between pop and landing. The trick decides the axis (a kickflip rolls, a shove-it yaws), so one number is enough |
| Pop | `pop_g10` 0.1 g | acceleration peak of the tail hitting the ground |
| Landing | `land_g10` 0.1 g | acceleration peak at touchdown: soft or hard landing |
| Air time | `air_ms` ms | pop spike → landing spike. In between, the wheel vibration is gone |

Which stats a trick carries:

| Trick | rotation | pop | air | landing |
|---|:-:|:-:|:-:|:-:|
| instant with `spin`: kickflip, 360 flip, shove-it, fs 180… | ✓ | ✓ | ✓ | ✓ |
| instant without `spin`: ollie, nollie | – | ✓ | ✓ | ✓ |
| any instant trick with quality `fail` | as above | ✓ | ✓ | – |
| sustained: grinds, slides, manuals | – | – | – | – |

In *50-50 → kickflip out* the stats are on the kickflip. **Sensor limit:** IMUs typically
measure up to ±2000 °/s and ±16 g. Past that the tracker sends the limit and sets
`ROT_MAX` / `POP_MAX` / `LAND_MAX`. Show it as "≥ 2000 °/s" and do not rank it as exact.

## Time sync

<img src="docs/clock-sync.svg" alt="One Clock read: the phone sends a read at t1, the tracker samples its clock T, the reply arrives at t4; offset = T minus the midpoint of t1 and t4, error at most half the round trip" width="100%">

```text
best = none
repeat N times                                   # 5 in LINKED, 20 in CAM
    t1 = phone_clock_ms()                        # monotonic
    T  = read(Clock) / 1000                      # uint64 µs → ms
    t4 = phone_clock_ms()
    if best is none or t4 - t1 < best.rtt:
        best = (rtt = t4 - t1, offset = T - (t1 + t4) / 2)

phone_time(time_ms) = time_ms - best.offset      # error ≤ best.rtt / 2
```

- **Which phone clock.** Use the monotonic clock the camera timestamps frames with. On
  Android that is `SystemClock.elapsedRealtimeNanos()` (check
  `SENSOR_INFO_TIMESTAMP_SOURCE`). On iOS it is `CMClockGetHostTimeClock()` /
  `CACurrentMediaTime()`. Never use wall-clock time for video: it can jump.
- **Accuracy.** RTT ≈ 2 connection intervals. At 15 ms the error is ≤ 15 ms, within
  one frame at 30 fps. In LINKED (~150 ms RTT) it is ≤ ~75 ms, plenty for a history.
- **Drift.** The two crystals differ by about 20 ppm (≈ 70 ms per hour). Re-sync now and
  then in LINKED, and interpolate between sync points in CAM.
- **Reboots.** The tracker clock starts from zero at every boot, and Status `boot_id`
  changes. Sync again after every reconnect and whenever `boot_id` changes.

## Combo Cam: tricks on the video

```mermaid
sequenceDiagram
    participant U as Rider
    participant A as App
    participant T as Tracker
    U->>A: taps Record
    A->>T: CAM_START(session)
    T-->>A: Status: mode = CAM (interval 15–30 ms)
    A->>A: start the camera
    A->>T: 20 × read Clock → sync point A
    loop while recording
        T-->>A: TRICK (time_ms, motion stats)
        A->>A: place it at time_ms − offset
        A->>T: every ~30 s: another sync point
    end
    U->>A: taps Stop
    A->>T: 20 × read Clock → sync point B
    A->>A: stop the camera, keep listening ~2.5 s
    T-->>A: TRICK (a late one, still inside the video)
    A->>T: CAM_STOP(session)
    T-->>A: Status: mode = LINKED
```

```text
offset(t) = A.offset + (B.offset − A.offset) · (t − A.t) / (B.t − A.t)    # removes drift
video_at  = (time_ms − offset) − first_frame_time                          # pop / lock-in
video_end = video_at + duration_ms                                         # sustained only
```

Show an instant trick at `video_at`, and a grind or manual over its whole duration. A
combo can grow as one label ("50-50 + Kickflip out") using the shared `combo` number. A
trick that arrives after Stop but whose `time_ms` falls inside the video still belongs
to it.

> [!TIP]
> **Check it on video with the simulator.** Its LED (GPIO 2) flashes at every pop and
> stays on through every grind, on the same clock as `time_ms`. Film the board: the label
> must appear on the frame where the LED lights up.

## Control and Status

**Control**: write with response, a command byte + arguments.

| Code | Command | Arguments | Effect |
|---|---|---|---|
| `0x02` | `CAM_START` | u16 `session_id` | fast interval, mode CAM, Status notified |
| `0x03` | `CAM_STOP` | u16 `session_id` | back to LINKED. Must match the session that started |

Errors come back as ATT errors: `0x80` unknown command, `0x81` bad length, `0x82`
`CAM_STOP` for another session.

**Status**: read, notified on change, 8 bytes.

| Offset | Type | Field | Meaning |
|---:|---|---|---|
| 0 | u8 | `version` | `3` |
| 1 | u8 | `mode` | `1` LINKED, `2` CAM |
| 2 | u16 | `boot_id` | +1 per tracker boot. `time_ms` only compares within one `boot_id` |
| 4 | u16 | `session_id` | CAM: the recording session, else 0 |
| 6 | u16 | – | reserved |

## Log: the offline dump

<img src="docs/log-dump.svg" alt="A Log notification: 8-byte header (version, flags, dump_id, total) and up to 7 records of 32 bytes, each record_no, boot_id and a 26-byte event" width="100%">

What the tracker recorded with nobody listening arrives in bulk on Log: the same events
as on Events (`seq` = 0), wrapped with a record number and the boot they come from.

| Header | Type | Meaning |
|---|---|---|
| `version` | u8 | `3` |
| `flags` | u8 | bit0 `FIRST`, bit1 `LAST` (complete), bit2 `ABORTED` (with LAST: stopped early) |
| `dump_id` | u16 | +1 per dump since boot |
| `total` | u32 | records in the whole dump, for a progress bar |

| Record | Type | Meaning |
|---|---|---|
| `record_no` | u32 | +1 per record, never reused. De-duplicate by it |
| `boot_id` | u16 | the boot the record was made in |
| event | 26 B | the [event frame](#event-frame), with its motion stats |

`n = (length − 8) / 32` records per notification. Records come line by line, in time
order. A stopped dump ends with a header-only `LAST | ABORTED`. A two-hour session
(≈ 90 lines, ≈ 400 records, ≈ 13 KB) arrives in about a second.

**Time of offline tricks.** Records of the current `boot_id` map to the phone with the
same offset as live tricks, and from there to wall-clock time (drift ≈ ±150 ms over two
hours, fine for history). Records of an older boot need time anchors, which are designed
but not implemented yet ([DESIGN.md](DESIGN.md#5-offline-mode-and-the-trick-log)).
Today the simulator pushes the dump when you press **Offline dump**. The app will ask for
it with `LOG_READ` / `LOG_ACK` ([DESIGN.md](DESIGN.md#6-gatt-additions-proposal)).

## Decoding examples

<details open>
<summary><b>Kotlin</b> (Android)</summary>

```kotlin
data class Motion(val rotDps: Int, val popG: Float, val landG: Float, val airMs: Int)
data class Event(
    val type: Int, val seq: Int, val lineId: Int, val index: Int, val count: Int,
    val timeMs: Long, val trickId: Int, val confidence: Int, val quality: Int,
    val durationMs: Int, val flags: Int, val combo: Int, val motion: Motion,
)

fun decodeEvent(b: ByteArray): Event? {
    if (b.size < 26 || b[0].toInt() != 3) return null
    val bb = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN)
    fun u8(i: Int) = b[i].toInt() and 0xFF
    fun u16(i: Int) = bb.getShort(i).toInt() and 0xFFFF
    return Event(
        type = u8(1), seq = u16(2), lineId = u16(4), index = u8(6), count = u8(7),
        timeMs = bb.getInt(8).toLong() and 0xFFFFFFFFL, trickId = u16(12),
        confidence = u8(14), quality = u8(15), durationMs = u16(16), flags = u8(18), combo = u8(19),
        motion = Motion(u16(20), u8(22) / 10f, u8(23) / 10f, u16(24)),
    )
}
```

</details>

<details>
<summary><b>Swift</b> (iOS)</summary>

```swift
struct Event { let type, seq, lineId, index, count: Int; let timeMs: UInt32
               let trickId, confidence, quality, durationMs, flags, combo: Int
               let rotDps: Int; let popG, landG: Double; let airMs: Int }

func decodeEvent(_ d: Data) -> Event? {
    guard d.count >= 26, d[d.startIndex] == 3 else { return nil }
    let b = [UInt8](d)
    func u16(_ i: Int) -> Int { Int(b[i]) | Int(b[i + 1]) << 8 }
    let t = UInt32(b[8]) | UInt32(b[9]) << 8 | UInt32(b[10]) << 16 | UInt32(b[11]) << 24
    return Event(type: Int(b[1]), seq: u16(2), lineId: u16(4), index: Int(b[6]), count: Int(b[7]),
                 timeMs: t, trickId: u16(12), confidence: Int(b[14]), quality: Int(b[15]),
                 durationMs: u16(16), flags: Int(b[18]), combo: Int(b[19]),
                 rotDps: u16(20), popG: Double(b[22]) / 10, landG: Double(b[23]) / 10, airMs: u16(24))
}
```

</details>

<details>
<summary><b>JavaScript</b> (Web Bluetooth)</summary>

See `decodeEvent()`, `syncClock()`, `onEvent()` and `onLog()` in the IMPO Tracker
Simulator's test client, `tools/ble-client/index.html`.

</details>

## Using the C library

The tracker side of the protocol as plain C99 with no dependencies: frame encode / decode,
Trick list JSON, line and combo rules, motion-field rules, Log framing, Control /
Status. It does not touch BLE: plug it into any GATT stack.

<details open>
<summary><b>ESP-IDF</b>: as a component</summary>

```bash
git submodule add <this repository> components/syncflip
```

The repository registers itself as an ESP-IDF component. Add `REQUIRES syncflip` to your
component.

</details>

<details>
<summary><b>Any CMake project</b></summary>

```cmake
add_subdirectory(syncflip)
target_link_libraries(my_firmware PRIVATE syncflip)
```

</details>

```c
#include "syncflip.h"
#include "syncflip_tricks.h"

// A trick was detected: build the frame and notify it on the Events characteristic
syncflip_event_t ev = {
    .version = SYNCFLIP_VERSION, .type = SYNCFLIP_EVT_TRICK, .seq = seq++,
    .line_id = 7, .index = 2, .count = 5, .time_ms = pop_ms, .trick_id = 2,
    .confidence = 88, .quality = SYNCFLIP_QUALITY_SKETCHY, .combo = 1,
    .motion = { .rot_dps = 1840, .pop_g10 = 52, .land_g10 = 61, .air_ms = 430 },
};
uint8_t frame[SYNCFLIP_EVENT_SIZE];
syncflip_event_encode(&ev, frame);
my_gatt_notify(events_handle, frame, sizeof frame);

// Which motion stats does this trick carry? (sustained / spin / quality rules)
unsigned fields = syncflip_tricks_motion(&trick_list, ev.trick_id, ev.quality);
```

| Header | What it gives you |
|---|---|
| [`syncflip.h`](include/syncflip.h) | UUIDs, the event frame, encode / decode, motion-field rules |
| [`syncflip_tricks.h`](include/syncflip_tricks.h) | the Trick list: names, sustained, spin, JSON |
| [`syncflip_line.h`](include/syncflip_line.h) | line validation, combo numbering, line end |
| [`syncflip_log.h`](include/syncflip_log.h) | Log dump framing |
| [`syncflip_control.h`](include/syncflip_control.h) | Control commands, Status, modes |

```bash
make -C test        # host tests (gcc / clang, C99, -Werror)
```

## Repository layout

```
├── include/          Public headers: the protocol in C
├── src/              Implementation (plain C99)
├── test/             Host tests: make -C test
├── docs/             Diagrams used on this page
├── DESIGN.md         Modes, trick log and time sync: the design, incl. planned parts
├── CHANGELOG.md      Library versions
├── CMakeLists.txt    ESP-IDF component or plain CMake library
└── idf_component.yml ESP Component Registry manifest
```

## Versions

| Version | Changes |
|---|---|
| **v3** | motion stats in TRICK (rotation, pop, landing, air time), `spin` in the Trick list, 26-byte frame (MTU ≥ 29), 32-byte Log records, BATCH flag retired (past tricks only via Log) |
| v2 | time on the tracker clock, quality, instant vs. sustained tricks, combos, Clock, Control / Status, Log |
| v1 | first draft: time relative to the line start |

The library has its own semver ([CHANGELOG.md](CHANGELOG.md)): **1.0.0 implements
protocol v3**. The design behind the modes, the trick log and the parts not implemented
yet: **[DESIGN.md](DESIGN.md)**.

## Contributing

Issues and pull requests are welcome: protocol ideas, decoders in other languages,
fixes.

1. Fork the repository and create a branch from `main`.
2. A wire-format change updates `include/syncflip.h`, this README and the tests
   together, and bumps `SYNCFLIP_VERSION`.
3. Make sure `make -C test` passes. Follow `.clang-format`.
4. Open a pull request describing what changed and why.

## License

Copyright (C) 2026 Wiktor Bień (LateBit).

SyncFlip is licensed under the [GNU General Public License v3.0](LICENSE).
Software that links SyncFlip and is distributed (for example, firmware shipped on a device) must also be released under GPLv3, with its source code.
