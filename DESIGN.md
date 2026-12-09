<div align="center">

# SyncFlip · Design

**How the tracker and the app agree on *when* each trick happened, in every situation.**

Riding without the phone, riding with the phone in the pocket, and filming with
**Combo Cam** (the app films the rider and overlays trick names and sounds on the video,
arcade style).

</div>

---

> [!NOTE]
> The wire format lives in **[README.md](README.md)**. This page is the design behind it,
> including parts that are **not implemented yet**: the persistent trick log, `SET_TIME`,
> `LOG_READ` / `LOG_ACK`. See [what the IMPO Tracker Simulator does today](#7-what-the-simulator-does-today).

## 1. Modes

| Mode | BLE link | Clock sync | Tricks | Purpose |
|---|---|---|---|---|
| **OFFLINE** | none, advertising slowly | – | detected and written to the flash log | riding without the phone |
| **LINKED** | connected, slow interval (power saving) | coarse, at connect | written to the log **and** notified live; log backfilled | phone in the pocket, session history |
| **CAM** | connected, fast interval (15–30 ms) | precise, at start + end (+ every 30 s) | as LINKED, notified as soon as detected | Combo Cam recording |

```mermaid
flowchart LR
    OFF([OFFLINE<br/>advertising, logging]) -- "the app connects" --> LNK([LINKED<br/>slow link, coarse sync])
    LNK -- "CAM_START" --> CAM([CAM<br/>fast link, precise sync])
    CAM -- "CAM_STOP" --> LNK
    LNK -- "link lost" --> OFF
    CAM -- "link lost" --> OFF
```

*In every mode the tracker keeps detecting tricks and writing them to the log.*

The tracker **always** detects tricks and **always** writes them to the flash
log, in all three modes. Live notifications are only the fast path. This is
what makes the modes safe: losing the link (phone in a backpack, out of
range, app killed) never loses a trick, and the app fills the gap from the
log after reconnecting.

## 2. Clocks

### 2.1 Tracker clock

- `time_ms`: milliseconds since the tracker booted (monotonic, uint32, wraps
  after 49 days). Every event and log record uses it.
- `boot_id`: uint16, +1 on every boot, kept in flash. **A `time_ms` value
  only makes sense together with its `boot_id`**: after a reboot the clock
  starts from zero again.
- If the hardware can keep a clock running while "off" (deep sleep with an
  RTC / 32 kHz crystal instead of a full power-off), the boot does not
  change and offline timestamps keep their meaning across sleep. This is a
  hardware decision for the real tracker; it decides how good OFFLINE
  timestamps can be (section 5).

### 2.2 Phone clocks

The app uses two clocks and must never mix them up:

- **monotonic clock** for video sync – the clock the camera frames are
  timestamped with (Android: `SystemClock.elapsedRealtimeNanos()`, check the
  camera's `SENSOR_INFO_TIMESTAMP_SOURCE`; iOS: host time,
  `CMClockGetHostTimeClock()` / `CACurrentMediaTime()`);
- **wall clock** (UTC) for history ("Tuesday 17:42") – may jump (NTP,
  time zone), fine for display, never for video.

### 2.3 Sync measurement

One measurement = the Cristian / minimum-RTT method on the Clock
characteristic (details in [README.md](README.md#time-sync)):

```
repeat N times:  t1 = mono();  c = read(Clock);  t4 = mono()
keep the read with the smallest rtt = t4 - t1
offset = c.time - (t1 + t4) / 2            # tracker = phone_mono + offset
error  <= rtt / 2
```

Proposed change to Clock: return `boot_id` next to the time
(`uint64 µs + uint16 boot_id`, 10 bytes), so the app notices a tracker reboot
between two measurements.

A **sync point** is `(boot_id, offset, rtt, phone wall clock at that moment)`.
The app keeps the sync points it measured; everything below is computed from
them.

## 3. LINKED mode

On every connection:

1. Read Status (mode, `boot_id`, log state) and Trick list.
2. **Coarse sync**: 5 reads, one sync point. Also write the phone's wall
   clock (`SET_TIME`, below) – this gives the tracker an absolute time anchor
   for its log (section 5).
3. Subscribe to Events (live) and Log.
4. **Backfill**: `LOG_READ(from = last record_no the app has + 1)`; the
   tracker streams the missing records; the app stores them and confirms with
   `LOG_ACK(up_to)`.

Connection interval: relaxed (75–100 ms) to save battery – latency of a
few hundred ms is irrelevant when nobody is filming. Accuracy of event times
mapped to the phone: ≤ rtt/2 of the coarse sync (≈ 50–100 ms) plus drift –
plenty for a history list.

## 4. CAM mode (Combo Cam)

What the user does: press **Record** in the app. What happens:

1. App: `CAM_START(session_id)` on Control.
2. Tracker: switches to the fast connection interval (15–30 ms), answers
   with Status `mode = CAM`. Detection itself does not change – the tracker
   was detecting all along.
3. App starts the camera, then makes a **precise sync**: 20 reads (≈ 1 s
   at 30 ms RTT), sync point **A**.
4. Riding. Tricks arrive live (≈ 1 s after the pop, see detection delay);
   the app places each one by its `time_ms`, never by arrival time. Every
   ~30 s the app takes another sync point in the background.
5. User presses **Stop**: the app takes sync point **B**, then stops the
   camera, then sends `CAM_STOP`. It keeps the Events subscription open for a
   couple of seconds: a trick done just before Stop is still being detected.
6. Tracker returns to LINKED (slow interval).

**Mapping to the video.** Between sync points the offset is interpolated
linearly (corrects crystal drift, ±20 ppm ≈ ±1.2 ms per minute):

```
offset(t) = A.offset + (B.offset - A.offset) * (t - A.t) / (B.t - A.t)
phone_mono(time_ms) = time_ms - offset(...)
video_position      = phone_mono(time_ms) - first_frame_timestamp
```

With several sync points, use the two around the trick (or a least-squares
line through all of them – it also averages out the per-measurement error).

**Accuracy budget**

| Source | Size |
|---|---|
| sync measurement | ≤ rtt/2 ≈ ≤ 15 ms at a 15 ms interval (worst case, usually much less) |
| drift between sync points | < 1 ms with interpolation |
| tracker's own timestamp of the trick (IMU sample of the pop / lock-in) | IMU sample period, e.g. 5 ms at 200 Hz |
| camera frame timestamps | ±½ frame (16 ms at 30 fps, 8 ms at 60 fps) |

Total: about one frame at 30 fps. Good enough for a label and a sound on the
pop; the simulator's LED test (GPIO 2) shows the real value on video.

**Link lost during CAM.** The tracker keeps logging; the app keeps filming.
After reconnecting, if `boot_id` did not change the clock is continuous: the
app takes a new sync point and backfills the missing tricks from the log –
they land in the video exactly like live ones. If the tracker rebooted, the
tricks after the reboot cannot be placed precisely (new clock, no sync point
before them); the app marks them as approximate.

## 5. OFFLINE mode and the trick log

### 5.1 Log on the tracker

A ring buffer in flash. One record per event (LINE_START, TRICK, LINE_END):

| Field | Type | |
|---|---|---|
| `record_no` | uint32 | +1 per record, never reset (survives reboots) |
| `boot_id` | uint16 | boot the record was made in |
| event | 26 B | the same frame as the live Events notification (with its motion stats) |

32 bytes per record; 64 KB of flash ≈ 2 000 records (~400 lines).
When full, the oldest **acknowledged** records are overwritten first.

### 5.2 Absolute time of offline tricks

The tracker has no idea what time it is unless a phone told it. Every
`SET_TIME(unix_ms)` from the app creates an **anchor**
`(boot_id, time_ms, unix_ms)`, which the tracker writes to the log too.

For a record from boot `b`:

- an anchor exists for boot `b` (the phone connected at any time during that
  boot – before **or after** the ride):
  `unix = anchor.unix_ms + (record.time_ms - anchor.time_ms)`;
  accuracy ≈ coarse sync error + drift (20 ppm ≈ 70 ms per hour) – fine for
  history;
- no anchor for boot `b` (rode offline, tracker powered off before the next
  connection): only times **relative within that boot** are known (line
  order, gaps between tricks); the app shows the session as "time unknown"
  or estimates it from neighbouring sessions. An RTC on the real tracker
  removes this case.

The app does the conversion (it gets the anchors with the log), so the
tracker only stores raw values.

### 5.3 Offline tricks are never in a video

Combo Cam only uses tricks with a precise sync around them (CAM mode).
OFFLINE / LINKED tricks go to the history only.

## 6. GATT additions (proposal)

| Characteristic | UUID | Properties | Content |
|---|---|---|---|
| Control | `1dc60005-…` | write (with response) | command byte + arguments, below |
| Log | `1dc60006-…` | notify | 8-byte header + 1..n log records (32 B each) per notification, format in [README.md](README.md#log-the-offline-dump); needs MTU ≥ 43, phones negotiate 185+ |
| Status | `1dc60007-…` | read, notify | mode, `boot_id`, CAM session (implemented, [README.md](README.md#control-and-status)); later: `record_no` range in flash, unacknowledged count, flash use % |

Control commands:

| Code | Command | Arguments | Effect |
|---|---|---|---|
| 0x01 | `SET_TIME` | uint64 unix_ms | anchor for the current boot |
| 0x02 | `CAM_START` | uint16 session_id | fast interval, mode CAM |
| 0x03 | `CAM_STOP` | uint16 session_id | back to LINKED |
| 0x04 | `LOG_READ` | uint32 from_record_no | stream records from there to the newest |
| 0x05 | `LOG_ACK` | uint32 up_to_record_no | the app stored them; may be overwritten |

```mermaid
sequenceDiagram
    participant A as App
    participant T as Tracker
    A->>T: connect, read Status (record_no range)
    A->>T: SET_TIME(unix_ms) → time anchor for this boot
    A->>T: LOG_READ(from = last record_no + 1)
    T-->>A: Log: FIRST … records …
    T-->>A: Log: … LAST
    A->>A: store, de-duplicate by record_no
    A->>T: LOG_ACK(up_to = newest record_no)
    Note over T: acknowledged records may now be overwritten
```

Delivery: live Events notifications are best effort (BLE notifications have
no acknowledgement); the log is at-least-once. The app de-duplicates by
`(boot_id, line_id, index)` for live events and by `record_no` for the log.

## 7. What the simulator does today

| Feature | Simulator |
|---|---|
| Live Events, `time_ms`, Clock | yes |
| LINKED / CAM: Control `CAM_START` / `CAM_STOP`, Status, interval per mode (75–100 / 15–30 ms) | yes |
| Detection delay, LED for video checks | yes |
| Log characteristic, dump format, `record_no`, `boot_id` | yes |
| OFFLINE simulation: random history of the last 1–170 min sent as a dump | yes – pushed from the web app, no request needed |
| Trick log kept in flash (survives a reboot) | no – generated when sent |
| Control `SET_TIME`, `LOG_READ`, `LOG_ACK`; log fields in Status | no |

The next simulator steps: `LOG_READ` / `LOG_ACK` (the app asks for the dump
instead of getting it pushed) and `SET_TIME`.
