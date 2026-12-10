/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_log.h
 *
 * Trick log transfer: events the tracker recorded while no phone was
 * listening, sent as a dump on the Log characteristic (notify).
 *
 * One notification = 8-byte header + 1..n records of 32 bytes:
 *
 *   header   0 uint8  version (SYNCFLIP_VERSION)
 *            1 uint8  flags: SYNCFLIP_LOG_FIRST / _LAST / _ABORTED
 *            2 uint16 dump_id   +1 per dump since boot
 *            4 uint32 total     records in the whole dump
 *   record   0 uint32 record_no +1 per record, never reused
 *            4 uint16 boot_id   tracker boot the record was made in
 *            6 26 B   event     the Events frame (syncflip_event_encode), seq = 0
 *
 * All little-endian. n = (notification length - 8) / 32; the client needs an
 * ATT MTU of at least 43 (8 + 32 + 3), phones negotiate 185 or more.
 */

#ifndef SYNCFLIP_LOG_H_
#define SYNCFLIP_LOG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "syncflip.h"

#define SYNCFLIP_LOG_HEADER_SIZE	8
#define SYNCFLIP_LOG_RECORD_SIZE	(6 + SYNCFLIP_EVENT_SIZE)
#define SYNCFLIP_LOG_MIN_MTU		(3 + SYNCFLIP_LOG_HEADER_SIZE + SYNCFLIP_LOG_RECORD_SIZE)

#define SYNCFLIP_LOG_FIRST			(1u << 0)	// first notification of the dump
#define SYNCFLIP_LOG_LAST			(1u << 1)	// last one: the dump is complete
#define SYNCFLIP_LOG_ABORTED		(1u << 2)	// with LAST: the dump was stopped before `total`

typedef struct
{
	uint8_t flags;
	uint16_t dump_id;
	uint32_t total;
} syncflip_log_header_t;

typedef struct
{
	uint32_t record_no;
	uint16_t boot_id;
	syncflip_event_t event;
} syncflip_log_record_t;

/** Records that fit one notification at @p mtu (0 if the MTU is too small). */
int syncflip_log_records_per_mtu(uint16_t mtu);

/** Header + @p n records into @p out. @return bytes written (out must hold 8 + 32 n). */
size_t syncflip_log_encode(const syncflip_log_header_t *hdr, const syncflip_log_record_t *rec, int n, uint8_t *out);

/** Header of a notification. @return false if too short or a different version. */
bool syncflip_log_decode_header(const uint8_t *in, size_t len, syncflip_log_header_t *hdr);

/** Record @p i of a notification. @return false if out of range or the event does not decode. */
bool syncflip_log_decode_record(const uint8_t *in, size_t len, int i, syncflip_log_record_t *rec);

/** Number of records in a notification of @p len bytes. */
int syncflip_log_record_count(size_t len);

#endif /* SYNCFLIP_LOG_H_ */
