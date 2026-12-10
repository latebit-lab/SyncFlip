/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_control.c - Control commands and Status (see syncflip_control.h).
 */

#include "syncflip.h"
#include "syncflip_control.h"

int syncflip_command_parse(const uint8_t *in, size_t len, syncflip_command_t *cmd)
{
	if (len < 1)
	{
		return SYNCFLIP_ERR_BAD_LENGTH;
	}
	cmd->cmd = in[0];
	cmd->session_id = 0;
	switch (in[0])
	{
		case SYNCFLIP_CMD_CAM_START:
		case SYNCFLIP_CMD_CAM_STOP:
			if (len != 3)
			{
				return SYNCFLIP_ERR_BAD_LENGTH;
			}
			cmd->session_id = (uint16_t)(in[1] | (in[2] << 8));
			return 0;
		default:
			return SYNCFLIP_ERR_UNKNOWN_CMD;
	}
}

size_t syncflip_command_encode(const syncflip_command_t *cmd, uint8_t out[3])
{
	out[0] = cmd->cmd;
	out[1] = (uint8_t) cmd->session_id;
	out[2] = (uint8_t)(cmd->session_id >> 8);
	return 3;
}

void syncflip_status_encode(const syncflip_status_t *st, uint8_t out[SYNCFLIP_STATUS_SIZE])
{
	out[0] = SYNCFLIP_VERSION;
	out[1] = st->mode;
	out[2] = (uint8_t) st->boot_id;
	out[3] = (uint8_t)(st->boot_id >> 8);
	out[4] = (uint8_t) st->session_id;
	out[5] = (uint8_t)(st->session_id >> 8);
	out[6] = 0;
	out[7] = 0;
}

bool syncflip_status_decode(const uint8_t *in, size_t len, syncflip_status_t *st)
{
	if (len < SYNCFLIP_STATUS_SIZE || in[0] != SYNCFLIP_VERSION)
	{
		return false;
	}
	st->mode = in[1];
	st->boot_id = (uint16_t)(in[2] | (in[3] << 8));
	st->session_id = (uint16_t)(in[4] | (in[5] << 8));
	return true;
}

const char *syncflip_mode_name(int mode)
{
	switch (mode)
	{
		case SYNCFLIP_MODE_OFFLINE: return "offline";
		case SYNCFLIP_MODE_LINKED: return "linked";
		case SYNCFLIP_MODE_CAM: return "cam";
		default: return "?";
	}
}
