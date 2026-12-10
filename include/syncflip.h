/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip.h
 *
 * SyncFlip - the IMPO Tracker BLE protocol, version 3 - the contract between
 * the tracker (the real device or the simulator) and the mobile app.
 * Described for app developers in README.md; keep both in sync.
 *
 * This library is the transport-independent core (plain C, no ESP-IDF):
 * frame encoding, the trick list (syncflip_tricks.h) and line rules
 * (syncflip_line.h). The GATT service itself (e.g. on NimBLE) is up to
 * the firmware that uses this library.
 *
 * GATT (all multi-byte values little-endian):
 *
 *   SyncFlip service           1dc60001-c9c7-49e6-a28c-87e35bf2455e
 *     Events      (notify)     1dc60002-...  26-byte syncflip_event_t per notification
 *                                            (needs an ATT MTU of at least 29)
 *     Trick list  (read)       1dc60003-...  UTF-8 JSON {"v":3,"tricks":["ollie",...],"sustained":[11,12],"spin":[2,3]}
 *                                            trick_id = index in "tricks"; "sustained" = ids of
 *                                            tricks that last (grinds, slides, manuals); "spin" =
 *                                            ids of tricks where the board rotates (flips, shove-its, 180s)
 *     Clock       (read)       1dc60004-...  uint64 tracker clock, microseconds
 *                                            since boot, taken when the read is served
 *     Control     (write)      1dc60005-...  CAM_START / CAM_STOP (syncflip_control.h)
 *     Log         (notify)     1dc60006-...  trick log dump: header + 32-byte records
 *                                            (syncflip_log.h)
 *     Status      (read, notify) 1dc60007-... mode, boot_id, session (syncflip_control.h)
 *   Battery service            0x180F
 *     Battery Level (read, notify) 0x2A19   uint8 0-100 %
 *   Device Information         0x180A
 *     Manufacturer Name 0x2A29, Model Number 0x2A24, Firmware Revision 0x2A26
 *
 * Timing: every event carries time_ms = the moment it happened on the
 * tracker clock (the same clock as Clock, in ms). A trick is detected only
 * after it is over, so its notification arrives later (detection delay +
 * BLE latency); the app must place it with time_ms, never with the arrival
 * time. The app maps tracker time to its own clock by reading Clock
 * (see README.md, "Time sync").
 *
 * Instant tricks (flips, ollie, shove-its) have one moment: time_ms = pop,
 * duration_ms = 0. Sustained tricks (grinds, slides, manuals): time_ms =
 * lock-in, duration_ms = until exit. A combo (e.g. 50-50 -> kickflip out) is
 * consecutive tricks with the same combo number, each with its own time.
 *
 * One line = LINE_START, TRICK x count, LINE_END, all with the same line_id.
 *
 * Motion stats (TRICK only, 0 = not measured / does not apply to the trick):
 * peak board rotation rate, pop and landing acceleration, air time. Which
 * ones a trick carries: syncflip_motion_fields().
 */

#ifndef SYNCFLIP_H_
#define SYNCFLIP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYNCFLIP_VERSION		3			// protocol version: the version byte of every frame
#define SYNCFLIP_LIB_VERSION	"1.0.0"	// this library (semver), see CHANGELOG.md

/* 128-bit UUIDs, NimBLE byte order (least significant byte first) of
 * 1dc6XXXX-c9c7-49e6-a28c-87e35bf2455e, XXXX = 16-bit short id below. */
#define SYNCFLIP_UUID128(short_id) \
	0x5e, 0x45, 0xf2, 0x5b, 0xe3, 0x87, 0x8c, 0xa2, \
	0xe6, 0x49, 0xc7, 0xc9, (uint8_t)((short_id) & 0xff), (uint8_t)((short_id) >> 8), 0xc6, 0x1d

#define SYNCFLIP_UUID_SERVICE			0x0001
#define SYNCFLIP_UUID_EVENTS			0x0002
#define SYNCFLIP_UUID_TRICK_LIST		0x0003
#define SYNCFLIP_UUID_CLOCK				0x0004
#define SYNCFLIP_UUID_CONTROL			0x0005
#define SYNCFLIP_UUID_LOG				0x0006
#define SYNCFLIP_UUID_STATUS			0x0007

/** Event types (syncflip_event_t.type) */
typedef enum
{
	SYNCFLIP_EVT_LINE_START = 1,	// time_ms = line start; count = tricks in the line
	SYNCFLIP_EVT_TRICK = 2,			// one trick: time_ms = pop / lock-in, duration_ms = 0 / until exit
	SYNCFLIP_EVT_LINE_END = 3,		// time_ms = line end; duration_ms = line duration; flags may carry ABORTED
} syncflip_event_type_t;

/** How the trick was landed (syncflip_event_t.quality) */
typedef enum
{
	SYNCFLIP_QUALITY_NONE = 0,		// not a TRICK event
	SYNCFLIP_QUALITY_CLEAN = 1,
	SYNCFLIP_QUALITY_SKETCHY = 2,
	SYNCFLIP_QUALITY_FAIL = 3,
} syncflip_quality_t;

/** syncflip_event_t.flags */
// bit 0: reserved, 0 (was BATCH: past lines now come only as a Log dump)
#define SYNCFLIP_FLAG_ABORTED			(1u << 1)	// LINE_END: line stopped before the last trick
#define SYNCFLIP_FLAG_ROT_MAX			(1u << 2)	// TRICK: rot_dps hit the gyro range: the real value is >= it
#define SYNCFLIP_FLAG_POP_MAX			(1u << 3)	// TRICK: pop_g10 hit the accelerometer range
#define SYNCFLIP_FLAG_LAND_MAX			(1u << 4)	// TRICK: land_g10 hit the accelerometer range

/** Motion stats a trick carries (syncflip_motion_fields()) */
#define SYNCFLIP_MOTION_ROT				(1u << 0)	// rot_dps
#define SYNCFLIP_MOTION_POP				(1u << 1)	// pop_g10
#define SYNCFLIP_MOTION_AIR				(1u << 2)	// air_ms
#define SYNCFLIP_MOTION_LAND			(1u << 3)	// land_g10

#define SYNCFLIP_TRICK_ID_NONE			0xFFFF

#define SYNCFLIP_EVENT_SIZE		26	// bytes on the wire
#define SYNCFLIP_EVENT_MIN_MTU	(3 + SYNCFLIP_EVENT_SIZE)	// above the default 23: the app must negotiate it

/** Motion stats of a trick, from the IMU; 0 = not measured / does not apply. */
typedef struct
{
	uint16_t rot_dps;		// peak board rotation rate, deg/s (any axis): flips, shove-its, 180s
	uint8_t pop_g10;		// peak acceleration at the pop, 0.1 g
	uint8_t land_g10;		// peak acceleration at the landing, 0.1 g
	uint16_t air_ms;		// pop -> landing
} syncflip_motion_t;

/** One notification on the Events characteristic. In memory only: use
 * syncflip_event_encode() / _decode() for the wire format (little-endian,
 * the byte offsets below). */
typedef struct
{
	uint8_t version;		// 0: SYNCFLIP_VERSION
	uint8_t type;			// 1: syncflip_event_type_t
	uint16_t seq;			// 2: +1 per notification since boot (wraps) - detects lost events
	uint16_t line_id;		// 4: +1 per line since boot
	uint8_t index;			// 6: TRICK: 0..count-1, else 0
	uint8_t count;			// 7: tricks in the line
	uint32_t time_ms;		// 8: tracker clock (ms since boot): TRICK pop (instant) / lock-in (sustained)
	uint16_t trick_id;		// 12: TRICK: index in the trick list, else SYNCFLIP_TRICK_ID_NONE
	uint8_t confidence;		// 14: TRICK: classifier confidence 0-100 %, else 0
	uint8_t quality;		// 15: syncflip_quality_t
	uint16_t duration_ms;	// 16: TRICK: sustained: lock-in -> exit, instant: 0; LINE_END: line duration (capped 65535); else 0
	uint8_t flags;			// 18: SYNCFLIP_FLAG_*
	uint8_t combo;			// 19: TRICK: combo number in the line (0..); tricks with the same number form one combo:
							//     no return to rolling on four wheels in between. LINE_START/END: number of combos
	syncflip_motion_t motion;	// 20: rot_dps (u16), 22: pop_g10, 23: land_g10, 24: air_ms (u16); TRICK only, else 0
} syncflip_event_t;

/** @p ev -> 26 bytes, little-endian. */
void syncflip_event_encode(const syncflip_event_t *ev, uint8_t out[SYNCFLIP_EVENT_SIZE]);

/** 26 bytes -> @p ev. @return false if @p len is wrong or the version is not SYNCFLIP_VERSION. */
bool syncflip_event_decode(const uint8_t *in, size_t len, syncflip_event_t *ev);

/**
 * Which motion stats (SYNCFLIP_MOTION_*) a trick carries:
 *   sustained (grind, slide, manual)  none
 *   instant                           POP | AIR, + LAND unless the trick failed,
 *                                     + ROT if the board spins (flips, shove-its, 180s)
 */
unsigned syncflip_motion_fields(bool sustained, bool spin, uint8_t quality);

#endif /* SYNCFLIP_H_ */
