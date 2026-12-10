/*
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Wiktor Bień (LateBit)
 *
 * syncflip_line.h
 *
 * SyncFlip line rules: what a valid line of tricks is, and the combo
 * numbers its TRICK events carry.
 */

#ifndef SYNCFLIP_LINE_H_
#define SYNCFLIP_LINE_H_

#include <stdbool.h>
#include <stdint.h>

#include "syncflip_tricks.h"

#define SYNCFLIP_LINE_MAX_TRICKS	255		// index / count are uint8

/** One trick of a line, times relative to the line start. */
typedef struct
{
	uint16_t trick_id;		// index in the trick list
	uint32_t t_ms;			// pop (instant) / lock-in (sustained), ms since line start, non-decreasing
	uint16_t duration_ms;	// sustained: lock-in -> exit (> 0); instant: 0
	uint8_t confidence;		// 0-100
	uint8_t quality;		// syncflip_quality_t: CLEAN / SKETCHY / FAIL
	bool link;				// continues the combo of the previous trick (no return to rolling on four wheels)
} syncflip_line_trick_t;

/**
 * Protocol rules: known trick ids, confidence 0-100, a quality, times
 * non-decreasing, a duration for sustained tricks and none for instant ones,
 * the first trick not linked, and a link only between tricks where at least
 * one of the two is sustained (kickflip -> heelflip is not a combo,
 * heelflip -> nose manual is). Device limits (max length, durations) are the
 * caller's.
 * @return false with a reason in @p err (if not NULL)
 */
bool syncflip_line_check(const syncflip_line_trick_t *tricks, int n, const syncflip_tricks_t *list, const char **err);

/**
 * Combo number of each trick into @p combo (n entries): +1 for each trick
 * that is not linked, starting at 0.
 * @return the number of combos (a single trick is its own combo)
 */
int syncflip_line_combos(const syncflip_line_trick_t *tricks, int n, uint8_t *combo);

/** Line duration: the latest trick end (t_ms + duration_ms). */
uint32_t syncflip_line_end_ms(const syncflip_line_trick_t *tricks, int n);

#endif /* SYNCFLIP_LINE_H_ */
