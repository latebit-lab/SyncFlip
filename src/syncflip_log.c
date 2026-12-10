/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_log.c - Log notification framing (see syncflip_log.h).
 */

#include "syncflip_log.h"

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

int syncflip_log_records_per_mtu(uint16_t mtu)
{
	return mtu < SYNCFLIP_LOG_MIN_MTU ? 0 : (mtu - 3 - SYNCFLIP_LOG_HEADER_SIZE) / SYNCFLIP_LOG_RECORD_SIZE;
}

size_t syncflip_log_encode(const syncflip_log_header_t *hdr, const syncflip_log_record_t *rec, int n, uint8_t *out)
{
	out[0] = SYNCFLIP_VERSION;
	out[1] = hdr->flags;
	put16(out + 2, hdr->dump_id);
	put32(out + 4, hdr->total);
	uint8_t *p = out + SYNCFLIP_LOG_HEADER_SIZE;
	for (int i = 0; i < n; i++, p += SYNCFLIP_LOG_RECORD_SIZE)
	{
		put32(p, rec[i].record_no);
		put16(p + 4, rec[i].boot_id);
		syncflip_event_encode(&rec[i].event, p + 6);
	}
	return (size_t)(p - out);
}

int syncflip_log_record_count(size_t len)
{
	return len < SYNCFLIP_LOG_HEADER_SIZE ? 0 : (int)((len - SYNCFLIP_LOG_HEADER_SIZE) / SYNCFLIP_LOG_RECORD_SIZE);
}

bool syncflip_log_decode_header(const uint8_t *in, size_t len, syncflip_log_header_t *hdr)
{
	if (len < SYNCFLIP_LOG_HEADER_SIZE || in[0] != SYNCFLIP_VERSION)
	{
		return false;
	}
	hdr->flags = in[1];
	hdr->dump_id = get16(in + 2);
	hdr->total = get32(in + 4);
	return true;
}

bool syncflip_log_decode_record(const uint8_t *in, size_t len, int i, syncflip_log_record_t *rec)
{
	if (i < 0 || i >= syncflip_log_record_count(len))
	{
		return false;
	}
	const uint8_t *p = in + SYNCFLIP_LOG_HEADER_SIZE + (size_t) i * SYNCFLIP_LOG_RECORD_SIZE;
	rec->record_no = get32(p);
	rec->boot_id = get16(p + 4);
	return syncflip_event_decode(p + 6, SYNCFLIP_EVENT_SIZE, &rec->event);
}
