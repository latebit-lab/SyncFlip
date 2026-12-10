/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_tricks.c - trick list validation and JSON.
 */

#include <stdio.h>
#include <string.h>

#include "syncflip.h"
#include "syncflip_tricks.h"

bool syncflip_trick_name_valid(const char *s)
{
	size_t n = strlen(s);
	if (n == 0 || n > SYNCFLIP_TRICK_NAME_MAX)
	{
		return false;
	}
	for (size_t i = 0; i < n; i++)
	{
		char c = s[i];
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
		{
			return false;
		}
	}
	return true;
}

/** Appends to out at *len; false once out is full. */
static bool add(char *out, size_t out_len, int *len, const char *fmt, const char *s, int i)
{
	if (*len < 0 || (size_t) *len >= out_len)
	{
		return false;
	}
	int n = s ? snprintf(out + *len, out_len - *len, fmt, s) : snprintf(out + *len, out_len - *len, fmt, i);
	*len = n < 0 ? -1 : *len + n;
	return *len >= 0 && (size_t) *len < out_len;
}

int syncflip_tricks_json(const syncflip_tricks_t *list, char *out, size_t out_len)
{
	// names are validated: no escaping needed
	int len = 0;
	bool ok = add(out, out_len, &len, "{\"v\":%d,\"tricks\":[", NULL, SYNCFLIP_VERSION);
	for (int i = 0; ok && i < list->count; i++)
	{
		ok = add(out, out_len, &len, i ? ",\"%s\"" : "\"%s\"", list->names[i], 0);
	}
	ok = ok && add(out, out_len, &len, "%s", "],\"sustained\":[", 0);
	bool first = true;
	for (int i = 0; ok && i < list->count; i++)
	{
		if (list->sustained[i])
		{
			ok = add(out, out_len, &len, first ? "%d" : ",%d", NULL, i);
			first = false;
		}
	}
	ok = ok && add(out, out_len, &len, "%s", "],\"spin\":[", 0);
	first = true;
	for (int i = 0; ok && i < list->count; i++)
	{
		if (list->spin[i])
		{
			ok = add(out, out_len, &len, first ? "%d" : ",%d", NULL, i);
			first = false;
		}
	}
	ok = ok && add(out, out_len, &len, "%s", "]}", 0);
	return ok ? len : -1;
}

bool syncflip_tricks_set(syncflip_tricks_t *list, const char *const *names, const bool *sustained,
		const bool *spin, int n, const char **err)
{
	const char *dummy;
	if (err == NULL)
	{
		err = &dummy;
	}
	if (n < 1 || n > SYNCFLIP_TRICKS_MAX)
	{
		*err = "1-40 tricks";
		return false;
	}
	static syncflip_tricks_t tmp;	// ~1 KB, kept off the stack; callers serialize writes
	tmp.count = n;
	for (int i = 0; i < n; i++)
	{
		if (!syncflip_trick_name_valid(names[i]))
		{
			*err = "names: 1-24 chars of a-z 0-9 _ -";
			return false;
		}
		for (int j = 0; j < i; j++)
		{
			if (strcmp(tmp.names[j], names[i]) == 0)
			{
				*err = "duplicate name";
				return false;
			}
		}
		snprintf(tmp.names[i], sizeof(tmp.names[i]), "%s", names[i]);
		tmp.sustained[i] = sustained != NULL && sustained[i];
		tmp.spin[i] = spin != NULL && spin[i];
		if (tmp.sustained[i] && tmp.spin[i])
		{
			*err = "a trick is sustained or spins, not both";
			return false;
		}
	}
	char json[SYNCFLIP_TRICKS_JSON_MAX + 1];
	if (syncflip_tricks_json(&tmp, json, sizeof(json)) < 0)
	{
		*err = "list too long for BLE (512 bytes of JSON)";
		return false;
	}
	*list = tmp;
	return true;
}

bool syncflip_tricks_sustained(const syncflip_tricks_t *list, int id)
{
	return id >= 0 && id < list->count && list->sustained[id];
}

bool syncflip_tricks_spin(const syncflip_tricks_t *list, int id)
{
	return id >= 0 && id < list->count && list->spin[id];
}

unsigned syncflip_tricks_motion(const syncflip_tricks_t *list, int id, uint8_t quality)
{
	if (id < 0 || id >= list->count)
	{
		return 0;
	}
	return syncflip_motion_fields(list->sustained[id], list->spin[id], quality);
}
