/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_tricks.h
 *
 * The SyncFlip trick list: trick_id (index) -> name, instant or sustained,
 * spin (the board rotates) or not, and its JSON served on the Trick list
 * characteristic:
 *   {"v":3,"tricks":["ollie",...],"sustained":[ids],"spin":[ids]}
 * Plain data, no locking: the owner (the tracker firmware) guards it.
 */

#ifndef SYNCFLIP_TRICKS_H_
#define SYNCFLIP_TRICKS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYNCFLIP_TRICKS_MAX			40		// tricks
#define SYNCFLIP_TRICK_NAME_MAX		24		// chars, without NUL
#define SYNCFLIP_TRICKS_JSON_MAX	512		// BLE attribute value limit

typedef struct
{
	int count;
	char names[SYNCFLIP_TRICKS_MAX][SYNCFLIP_TRICK_NAME_MAX + 1];
	bool sustained[SYNCFLIP_TRICKS_MAX];	// lasts: grind, slide, manual
	bool spin[SYNCFLIP_TRICKS_MAX];			// instant, the board rotates: flip, shove-it, 180
} syncflip_tricks_t;

/** Name rule: 1-24 chars of a-z 0-9 _ - */
bool syncflip_trick_name_valid(const char *name);

/**
 * Fills @p list from @p names. Names valid and unique, 1-SYNCFLIP_TRICKS_MAX
 * of them, and the JSON must fit SYNCFLIP_TRICKS_JSON_MAX bytes.
 * @param sustained per trick, may be NULL (all instant)
 * @param spin per trick, may be NULL (none); a sustained trick cannot spin
 * @return false with a reason in @p err (if not NULL); @p list is then unchanged
 */
bool syncflip_tricks_set(syncflip_tricks_t *list, const char *const *names, const bool *sustained,
		const bool *spin, int n, const char **err);

/** true if @p id is in the list and sustained. */
bool syncflip_tricks_sustained(const syncflip_tricks_t *list, int id);

/** true if @p id is in the list and spins. */
bool syncflip_tricks_spin(const syncflip_tricks_t *list, int id);

/** syncflip_motion_fields() for trick @p id (0 if not in the list). */
unsigned syncflip_tricks_motion(const syncflip_tricks_t *list, int id, uint8_t quality);

/** JSON into @p out (NUL-terminated). @return length, or -1 if @p out is too small. */
int syncflip_tricks_json(const syncflip_tricks_t *list, char *out, size_t out_len);

#endif /* SYNCFLIP_TRICKS_H_ */
