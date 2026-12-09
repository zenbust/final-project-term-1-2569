/*
 * prize_check.h
 *
 * Purpose:  Checks a ticket number against the draw results and says how
 *           much it won (proposal 3.2, objective C).
 * Created:  2026-11-24
 *
 * Depends on: types.h
 * Used by:    main.c (My Tickets, Draw Results pages), money.c
 */

#ifndef PRIZE_CHECK_H
#define PRIZE_CHECK_H

#include "types.h"

/* Returned when no draw with the ticket's date is loaded (not checked yet). */
#define PRIZE_PENDING (-1.0)

/* Prize for the two numbers next to the 1st prize (1st prize +1 and -1). */
#define PRIZE_NEAR1_AMOUNT 100000.0

/* Most prizes one ticket can win in one draw (e.g. 1st + front 3 + back 3 + back 2). */
#define PRIZE_MAX_HITS 8

/* One prize won by a ticket. */
typedef struct {
    const char *name;     /* "Back 2", "Next to 1st", ... */
    double      amount;   /* baht for ONE ticket */
} prize_hit_t;

/*
 * prize_amount
 *
 * Baht paid for one ticket that wins this prize (GLO amounts, constant
 * through 2025-2026).
 */
double prize_amount(prize_type_t type);

/* Short English name of a prize type, e.g. "Front 3". */
const char *prize_name(prize_type_t type);

/*
 * prize_check
 *
 * Total baht won by ONE ticket with this 6-digit number on draw_date.
 * A ticket can win several prizes (e.g. back 3 and back 2); they add up.
 * Matching: first/second..fifth = all 6 digits, near 1st = 1st prize +/- 1,
 * front3 = first 3, back3 = last 3, back2 = last 2.
 *
 * Returns the total (0 if nothing won), or PRIZE_PENDING if draw_date
 * is not among the loaded draws.
 */
double prize_check(const char *number, const char *draw_date,
                   const draw_t *draws, int n_draws);

/*
 * prize_check_detail
 *
 * Same check as prize_check, but lists every prize won in hits[].
 * Returns how many prizes were won (0 = no prize), or -1 if draw_date
 * is not among the loaded draws.
 */
int prize_check_detail(const char *number, const char *draw_date,
                       const draw_t *draws, int n_draws,
                       prize_hit_t *hits, int max_hits);

#endif
