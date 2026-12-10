/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_line.c - line validation and combo numbering.
 */

#include "syncflip.h"
#include "syncflip_line.h"

bool syncflip_line_check(const syncflip_line_trick_t *tricks, int n, const syncflip_tricks_t *list, const char **err)
{
	const char *dummy;
	if (err == NULL)
	{
		err = &dummy;
	}
	if (n < 1 || n > SYNCFLIP_LINE_MAX_TRICKS)
	{
		*err = "1-255 tricks per line";
		return false;
	}
	for (int i = 0; i < n; i++)
	{
		const syncflip_line_trick_t *t = &tricks[i];
		if (t->trick_id >= list->count)
		{
			*err = "unknown trick id";
			return false;
		}
		if (t->confidence > 100)
		{
			*err = "confidence must be 0-100";
			return false;
		}
		if (t->quality < SYNCFLIP_QUALITY_CLEAN || t->quality > SYNCFLIP_QUALITY_FAIL)
		{
			*err = "quality must be clean, sketchy or fail";
			return false;
		}
		if (i > 0 && t->t_ms < tricks[i - 1].t_ms)
		{
			*err = "timestamps must be non-decreasing";
			return false;
		}
		bool sustained = syncflip_tricks_sustained(list, t->trick_id);
		if (sustained && t->duration_ms == 0)
		{
			*err = "grinds, slides and manuals need a duration";
			return false;
		}
		if (!sustained && t->duration_ms != 0)
		{
			*err = "instant tricks (flips, ollie...) have no duration";
			return false;
		}
		if (i == 0 && t->link)
		{
			*err = "the first trick cannot continue a combo";
			return false;
		}
		// A combo goes on through a grind, slide or manual: after a flip the
		// rider is back on four wheels, so two instant tricks cannot be linked.
		if (i > 0 && t->link && !sustained && !syncflip_tricks_sustained(list, tricks[i - 1].trick_id))
		{
			*err = "two instant tricks cannot form a combo: link them through a grind, slide or manual";
			return false;
		}
	}
	return true;
}

int syncflip_line_combos(const syncflip_line_trick_t *tricks, int n, uint8_t *combo)
{
	int combos = 0;
	for (int i = 0; i < n; i++)
	{
		if (i == 0 || !tricks[i].link)
		{
			combos++;
		}
		combo[i] = (uint8_t)(combos - 1);
	}
	return combos;
}

uint32_t syncflip_line_end_ms(const syncflip_line_trick_t *tricks, int n)
{
	uint32_t end = 0;
	for (int i = 0; i < n; i++)
	{
		uint32_t e = tricks[i].t_ms + tricks[i].duration_ms;
		end = e > end ? e : end;
	}
	return end;
}
