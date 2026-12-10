/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_control.h
 *
 * Tracker modes and the two characteristics that switch and show them:
 *
 *   Control (write with response)  1dc60005-...  command byte + arguments
 *     0x02 CAM_START  uint16 session_id   the app starts recording (Combo Cam)
 *     0x03 CAM_STOP   uint16 session_id   ... and stops
 *     Errors (ATT): 0x80 unknown command, 0x81 bad length, 0x82 other session
 *
 *   Status (read, notify)          1dc60007-...  8 bytes, notified on change
 *     0 uint8  version
 *     1 uint8  mode        syncflip_mode_t
 *     2 uint16 boot_id     +1 per tracker boot: time_ms only compares within one
 *     4 uint16 session_id  CAM: the recording session, else 0
 *     6 uint16 reserved    0
 *
 * OFFLINE is never seen over BLE (no connection); LINKED: connected, slow
 * connection interval; CAM: an app is recording, fast interval.
 */

#ifndef SYNCFLIP_CONTROL_H_
#define SYNCFLIP_CONTROL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYNCFLIP_STATUS_SIZE		8

typedef enum
{
	SYNCFLIP_MODE_OFFLINE = 0,
	SYNCFLIP_MODE_LINKED = 1,
	SYNCFLIP_MODE_CAM = 2,
} syncflip_mode_t;

typedef enum
{
	SYNCFLIP_CMD_CAM_START = 0x02,
	SYNCFLIP_CMD_CAM_STOP = 0x03,
} syncflip_cmd_t;

/** ATT application error codes returned on Control writes. */
#define SYNCFLIP_ERR_UNKNOWN_CMD	0x80
#define SYNCFLIP_ERR_BAD_LENGTH		0x81
#define SYNCFLIP_ERR_SESSION		0x82

typedef struct
{
	uint8_t cmd;			// syncflip_cmd_t
	uint16_t session_id;	// CAM_START / CAM_STOP
} syncflip_command_t;

typedef struct
{
	uint8_t mode;			// syncflip_mode_t
	uint16_t boot_id;
	uint16_t session_id;
} syncflip_status_t;

/** Parses a Control write. @return 0, or a SYNCFLIP_ERR_* code */
int syncflip_command_parse(const uint8_t *in, size_t len, syncflip_command_t *cmd);

/** Builds a Control write. @return its length */
size_t syncflip_command_encode(const syncflip_command_t *cmd, uint8_t out[3]);

void syncflip_status_encode(const syncflip_status_t *st, uint8_t out[SYNCFLIP_STATUS_SIZE]);

/** @return false if too short or a different version */
bool syncflip_status_decode(const uint8_t *in, size_t len, syncflip_status_t *st);

const char *syncflip_mode_name(int mode);

#endif /* SYNCFLIP_CONTROL_H_ */
