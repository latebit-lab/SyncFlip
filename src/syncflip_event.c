/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_event.c - Events frame, explicit little-endian (independent of the
 * CPU's byte order and of struct packing).
 */

#include "syncflip.h"

static void put16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t) v;
	p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
	put16(p, (uint16_t) v);
	put16(p + 2, (uint16_t)(v >> 16));
}

static uint16_t get16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get32(const uint8_t *p)
{
	return get16(p) | ((uint32_t) get16(p + 2) << 16);
}

void syncflip_event_encode(const syncflip_event_t *ev, uint8_t out[SYNCFLIP_EVENT_SIZE])
{
	out[0] = ev->version;
	out[1] = ev->type;
	put16(out + 2, ev->seq);
	put16(out + 4, ev->line_id);
	out[6] = ev->index;
	out[7] = ev->count;
	put32(out + 8, ev->time_ms);
	put16(out + 12, ev->trick_id);
	out[14] = ev->confidence;
	out[15] = ev->quality;
	put16(out + 16, ev->duration_ms);
	out[18] = ev->flags;
	out[19] = ev->combo;
	put16(out + 20, ev->motion.rot_dps);
	out[22] = ev->motion.pop_g10;
	out[23] = ev->motion.land_g10;
	put16(out + 24, ev->motion.air_ms);
}

bool syncflip_event_decode(const uint8_t *in, size_t len, syncflip_event_t *ev)
{
	if (len != SYNCFLIP_EVENT_SIZE || in[0] != SYNCFLIP_VERSION)
	{
		return false;
	}
	*ev = (syncflip_event_t) {
		.version = in[0],
		.type = in[1],
		.seq = get16(in + 2),
		.line_id = get16(in + 4),
		.index = in[6],
		.count = in[7],
		.time_ms = get32(in + 8),
		.trick_id = get16(in + 12),
		.confidence = in[14],
		.quality = in[15],
		.duration_ms = get16(in + 16),
		.flags = in[18],
		.combo = in[19],
		.motion = { .rot_dps = get16(in + 20), .pop_g10 = in[22], .land_g10 = in[23], .air_ms = get16(in + 24) },
	};
	return true;
}

unsigned syncflip_motion_fields(bool sustained, bool spin, uint8_t quality)
{
	if (sustained)
	{
		return 0;
	}
	unsigned m = SYNCFLIP_MOTION_POP | SYNCFLIP_MOTION_AIR;
	if (quality != SYNCFLIP_QUALITY_FAIL)
	{
		m |= SYNCFLIP_MOTION_LAND;	// a failed trick has no landing
	}
	if (spin)
	{
		m |= SYNCFLIP_MOTION_ROT;
	}
	return m;
}
