/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * Host test of the SyncFlip core (no ESP-IDF):  make -C test
 */

#include <stdio.h>
#include <string.h>

#include "syncflip.h"
#include "syncflip_control.h"
#include "syncflip_line.h"
#include "syncflip_log.h"
#include "syncflip_tricks.h"

static int s_failed;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

/* Field by field: the struct has padding */
static int event_eq(const syncflip_event_t *a, const syncflip_event_t *b)
{
	return a->version == b->version && a->type == b->type && a->seq == b->seq && a->line_id == b->line_id
			&& a->index == b->index && a->count == b->count && a->time_ms == b->time_ms && a->trick_id == b->trick_id
			&& a->confidence == b->confidence && a->quality == b->quality && a->duration_ms == b->duration_ms
			&& a->flags == b->flags && a->combo == b->combo && a->motion.rot_dps == b->motion.rot_dps
			&& a->motion.pop_g10 == b->motion.pop_g10 && a->motion.land_g10 == b->motion.land_g10
			&& a->motion.air_ms == b->motion.air_ms;
}

/* The example frame from README.md */
static const uint8_t DOC_FRAME[SYNCFLIP_EVENT_SIZE] = {
	0x03, 0x02, 0x34, 0x12, 0x07, 0x00, 0x02, 0x05, 0x50, 0x8a, 0x52, 0x00, 0x02,
	0x00, 0x58, 0x02, 0x00, 0x00, 0x04, 0x01, 0xd0, 0x07, 0x34, 0x72, 0xae, 0x01,
};

static void test_event(void)
{
	syncflip_event_t ev = {
		.version = SYNCFLIP_VERSION, .type = SYNCFLIP_EVT_TRICK, .seq = 0x1234, .line_id = 7, .index = 2, .count = 5,
		.time_ms = 5409360, .trick_id = 2, .confidence = 88, .quality = SYNCFLIP_QUALITY_SKETCHY,
		.duration_ms = 0, .flags = SYNCFLIP_FLAG_ROT_MAX, .combo = 1,
		.motion = { .rot_dps = 2000, .pop_g10 = 52, .land_g10 = 114, .air_ms = 430 },
	};
	uint8_t buf[SYNCFLIP_EVENT_SIZE];
	syncflip_event_encode(&ev, buf);
	CHECK(memcmp(buf, DOC_FRAME, sizeof(buf)) == 0);

	syncflip_event_t back;
	CHECK(syncflip_event_decode(buf, sizeof(buf), &back));
	CHECK(event_eq(&back, &ev));
	CHECK(!syncflip_event_decode(buf, sizeof(buf) - 1, &back));
	buf[0] = 1;
	CHECK(!syncflip_event_decode(buf, sizeof(buf), &back));
}

static syncflip_tricks_t s_list;

static void test_tricks(void)
{
	const char *names[] = { "ollie", "kickflip", "50_50", "manual" };
	const bool sus[] = { false, false, true, true };
	const bool spin[] = { false, true, false, false };
	const char *err = NULL;
	CHECK(syncflip_tricks_set(&s_list, names, sus, spin, 4, &err));
	char json[SYNCFLIP_TRICKS_JSON_MAX + 1];
	int len = syncflip_tricks_json(&s_list, json, sizeof(json));
	CHECK(len > 0 && strcmp(json, "{\"v\":3,\"tricks\":[\"ollie\",\"kickflip\",\"50_50\",\"manual\"],\"sustained\":[2,3],\"spin\":[1]}") == 0);
	CHECK(syncflip_tricks_json(&s_list, json, 10) == -1);
	CHECK(syncflip_tricks_sustained(&s_list, 2) && !syncflip_tricks_sustained(&s_list, 0) && !syncflip_tricks_sustained(&s_list, 9));
	CHECK(syncflip_tricks_spin(&s_list, 1) && !syncflip_tricks_spin(&s_list, 0));

	// motion stats per kind: ollie / kickflip / 50-50 / failed kickflip
	CHECK(syncflip_tricks_motion(&s_list, 0, SYNCFLIP_QUALITY_CLEAN) == (SYNCFLIP_MOTION_POP | SYNCFLIP_MOTION_AIR | SYNCFLIP_MOTION_LAND));
	CHECK(syncflip_tricks_motion(&s_list, 1, SYNCFLIP_QUALITY_SKETCHY) == (SYNCFLIP_MOTION_ROT | SYNCFLIP_MOTION_POP | SYNCFLIP_MOTION_AIR | SYNCFLIP_MOTION_LAND));
	CHECK(syncflip_tricks_motion(&s_list, 2, SYNCFLIP_QUALITY_CLEAN) == 0);
	CHECK(syncflip_tricks_motion(&s_list, 1, SYNCFLIP_QUALITY_FAIL) == (SYNCFLIP_MOTION_ROT | SYNCFLIP_MOTION_POP | SYNCFLIP_MOTION_AIR));
	CHECK(syncflip_tricks_motion(&s_list, 9, SYNCFLIP_QUALITY_CLEAN) == 0);
	const bool both[] = { true };
	CHECK(!syncflip_tricks_set(&s_list, names, both, both, 1, &err) && strstr(err, "not both"));

	const char *bad[] = { "ollie", "ollie" };
	CHECK(!syncflip_tricks_set(&s_list, bad, NULL, NULL, 2, &err) && strcmp(err, "duplicate name") == 0);
	const char *upper[] = { "Ollie" };
	CHECK(!syncflip_tricks_set(&s_list, upper, NULL, NULL, 1, &err));
	CHECK(s_list.count == 4);	// unchanged after a failure

	static char longn[40][25];
	const char *many[40];
	for (int i = 0; i < 40; i++)
	{
		snprintf(longn[i], sizeof(longn[i]), "trick_with_long_name_%02d", i);
		many[i] = longn[i];
	}
	CHECK(!syncflip_tricks_set(&s_list, many, NULL, NULL, 40, &err) && strstr(err, "512") != NULL);
}

static void test_line(void)
{
	// ollie | 50-50 > kickflip out | manual   (ids from test_tricks)
	syncflip_line_trick_t line[] = {
		{ .trick_id = 0, .t_ms = 0, .confidence = 95, .quality = SYNCFLIP_QUALITY_CLEAN },
		{ .trick_id = 2, .t_ms = 1500, .duration_ms = 1500, .confidence = 90, .quality = SYNCFLIP_QUALITY_CLEAN },
		{ .trick_id = 1, .t_ms = 3000, .confidence = 80, .quality = SYNCFLIP_QUALITY_SKETCHY, .link = true },
		{ .trick_id = 3, .t_ms = 4500, .duration_ms = 2000, .confidence = 70, .quality = SYNCFLIP_QUALITY_FAIL },
	};
	const char *err = NULL;
	CHECK(syncflip_line_check(line, 4, &s_list, &err));
	uint8_t combo[4];
	CHECK(syncflip_line_combos(line, 4, combo) == 3);
	CHECK(combo[0] == 0 && combo[1] == 1 && combo[2] == 1 && combo[3] == 2);
	CHECK(syncflip_line_end_ms(line, 4) == 6500);

	syncflip_line_trick_t b = line[0];
	b.duration_ms = 500;
	CHECK(!syncflip_line_check(&b, 1, &s_list, &err) && strstr(err, "no duration"));
	b = line[1];
	b.duration_ms = 0;
	CHECK(!syncflip_line_check(&b, 1, &s_list, &err) && strstr(err, "need a duration"));
	b = line[0];
	b.link = true;
	CHECK(!syncflip_line_check(&b, 1, &s_list, &err) && strstr(err, "first trick"));
	b = line[0];
	b.trick_id = 4;
	CHECK(!syncflip_line_check(&b, 1, &s_list, &err) && strstr(err, "unknown"));
	b = line[0];
	b.quality = SYNCFLIP_QUALITY_NONE;
	CHECK(!syncflip_line_check(&b, 1, &s_list, &err) && strstr(err, "quality"));
	// kickflip > heelflip-like: two instant tricks linked -> rejected
	syncflip_line_trick_t flips[] = { line[0], line[2] };
	CHECK(!syncflip_line_check(flips, 2, &s_list, &err) && strstr(err, "two instant tricks"));
	// kickflip > manual (flip into a manual) -> fine
	syncflip_line_trick_t into[] = { line[2], line[3] };
	into[0].link = false;
	into[1].link = true;
	CHECK(syncflip_line_check(into, 2, &s_list, &err));
	syncflip_line_trick_t back[] = { line[1], line[0] };
	CHECK(!syncflip_line_check(back, 2, &s_list, &err) && strstr(err, "non-decreasing"));
}

static void test_log(void)
{
	CHECK(syncflip_log_records_per_mtu(23) == 0);
	CHECK(syncflip_log_records_per_mtu(42) == 0);
	CHECK(syncflip_log_records_per_mtu(43) == 1);
	CHECK(syncflip_log_records_per_mtu(247) == 7);
	CHECK(syncflip_log_records_per_mtu(517) == 15);

	syncflip_log_header_t hdr = { .flags = SYNCFLIP_LOG_FIRST, .dump_id = 3, .total = 500 };
	syncflip_log_record_t rec[2] = {
		{ .record_no = 41, .boot_id = 7, .event = { .version = SYNCFLIP_VERSION, .type = SYNCFLIP_EVT_LINE_START,
				.line_id = 9, .count = 2, .time_ms = 1000, .trick_id = SYNCFLIP_TRICK_ID_NONE } },
		{ .record_no = 42, .boot_id = 7, .event = { .version = SYNCFLIP_VERSION, .type = SYNCFLIP_EVT_TRICK,
				.line_id = 9, .count = 2, .time_ms = 1000, .trick_id = 2, .confidence = 90,
				.quality = SYNCFLIP_QUALITY_CLEAN } },
	};
	uint8_t buf[SYNCFLIP_LOG_HEADER_SIZE + 2 * SYNCFLIP_LOG_RECORD_SIZE];
	CHECK(syncflip_log_encode(&hdr, rec, 2, buf) == sizeof(buf));
	CHECK(buf[0] == SYNCFLIP_VERSION && buf[1] == 1 && buf[2] == 3 && buf[4] == 0xf4 && buf[5] == 0x01);	// total 500 = 0x1f4
	CHECK(buf[8] == 41 && buf[12] == 7 && buf[14] == SYNCFLIP_VERSION);	// record_no, boot_id, event version

	syncflip_log_header_t h2;
	syncflip_log_record_t r2;
	CHECK(syncflip_log_decode_header(buf, sizeof(buf), &h2) && h2.total == 500 && h2.dump_id == 3);
	CHECK(syncflip_log_record_count(sizeof(buf)) == 2);
	CHECK(syncflip_log_decode_record(buf, sizeof(buf), 1, &r2) && r2.record_no == 42 && r2.event.trick_id == 2);
	CHECK(event_eq(&r2.event, &rec[1].event));
	CHECK(!syncflip_log_decode_record(buf, sizeof(buf), 2, &r2));
}

static void test_control(void)
{
	syncflip_command_t cmd;
	const uint8_t start[] = { 0x02, 0x34, 0x12 };
	CHECK(syncflip_command_parse(start, 3, &cmd) == 0 && cmd.cmd == SYNCFLIP_CMD_CAM_START && cmd.session_id == 0x1234);
	CHECK(syncflip_command_parse(start, 2, &cmd) == SYNCFLIP_ERR_BAD_LENGTH);
	CHECK(syncflip_command_parse(start, 0, &cmd) == SYNCFLIP_ERR_BAD_LENGTH);
	const uint8_t unknown[] = { 0x7f };
	CHECK(syncflip_command_parse(unknown, 1, &cmd) == SYNCFLIP_ERR_UNKNOWN_CMD);
	uint8_t out[3];
	syncflip_command_t stop = { .cmd = SYNCFLIP_CMD_CAM_STOP, .session_id = 7 };
	CHECK(syncflip_command_encode(&stop, out) == 3 && out[0] == 3 && out[1] == 7 && out[2] == 0);

	syncflip_status_t st = { .mode = SYNCFLIP_MODE_CAM, .boot_id = 0x0102, .session_id = 9 }, back;
	uint8_t buf[SYNCFLIP_STATUS_SIZE];
	syncflip_status_encode(&st, buf);
	const uint8_t expect[] = { SYNCFLIP_VERSION, 2, 0x02, 0x01, 9, 0, 0, 0 };
	CHECK(memcmp(buf, expect, sizeof(buf)) == 0);
	CHECK(syncflip_status_decode(buf, sizeof(buf), &back) && back.mode == 2 && back.boot_id == 0x0102 && back.session_id == 9);
	CHECK(strcmp(syncflip_mode_name(SYNCFLIP_MODE_LINKED), "linked") == 0);
}

int main(void)
{
	test_control();
	test_log();
	test_event();
	test_tricks();
	test_line();
	printf(s_failed ? "%d check(s) failed\n" : "all SyncFlip core tests passed\n", s_failed);
	return s_failed != 0;
}
