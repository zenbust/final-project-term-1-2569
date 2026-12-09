/*
 * prize_check.c
 *
 * Purpose:  Ticket-vs-draw prize checking. See prize_check.h.
 * Created:  2026-11-24
 * Updated:  2026-12-08  added "next to 1st prize" and prize_check_detail
 */

#include <stdlib.h>
#include <string.h>
#include "prize_check.h"

double prize_amount(prize_type_t type)
{
    switch (type) {
        case PRIZE_FIRST:  return 6000000.0;
        case PRIZE_SECOND: return  200000.0;
        case PRIZE_THIRD:  return   80000.0;
        case PRIZE_FOURTH: return   40000.0;
        case PRIZE_FIFTH:  return   20000.0;
        case PRIZE_FRONT3: return    4000.0;
        case PRIZE_BACK3:  return    4000.0;
        case PRIZE_BACK2:  return    2000.0;
        default:           return       0.0;
    }
}

const char *prize_name(prize_type_t type)
{
    switch (type) {
        case PRIZE_FIRST:  return "1st prize";
        case PRIZE_SECOND: return "2nd prize";
        case PRIZE_THIRD:  return "3rd prize";
        case PRIZE_FOURTH: return "4th prize";
        case PRIZE_FIFTH:  return "5th prize";
        case PRIZE_FRONT3: return "Front 3";
        case PRIZE_BACK3:  return "Back 3";
        case PRIZE_BACK2:  return "Back 2";
        default:           return "Prize";
    }
}

/* 1 if s is exactly 6 digits. */
static int six_digits(const char *s)
{
    if (strlen(s) != 6) return 0;
    for (int i = 0; i < 6; i++) {
        if (s[i] < '0' || s[i] > '9') return 0;
    }
    return 1;
}

/* 1 if the ticket wins this winning number. */
static int wins(const char *number, const winner_t *w)
{
    size_t len = strlen(number);
    if (len != 6) return 0;

    switch (w->type) {
        case PRIZE_FRONT3: return strncmp(number, w->number, 3) == 0;
        case PRIZE_BACK3:  return strcmp(number + 3, w->number) == 0;
        case PRIZE_BACK2:  return strcmp(number + 4, w->number) == 0;
        default:           return strcmp(number, w->number) == 0;
    }
}

/* 1 if the ticket is one more or one less than the 1st prize number.
 * 000000 and 999999 are neighbours (the count wraps around). */
static int next_to_first(const char *number, const winner_t *w)
{
    if (w->type != PRIZE_FIRST || !six_digits(number) || !six_digits(w->number)) {
        return 0;
    }
    long mine  = atol(number);
    long first = atol(w->number);
    return mine == (first + 1) % 1000000 || mine == (first + 999999) % 1000000;
}

static const draw_t *find_draw(const char *draw_date, const draw_t *draws, int n_draws)
{
    for (int d = 0; d < n_draws; d++) {
        if (strcmp(draws[d].draw_date, draw_date) == 0) return &draws[d];
    }
    return NULL;
}

int prize_check_detail(const char *number, const char *draw_date,
                       const draw_t *draws, int n_draws,
                       prize_hit_t *hits, int max_hits)
{
    const draw_t *d = find_draw(draw_date, draws, n_draws);
    if (d == NULL) return -1;

    int n = 0;
    for (int w = 0; w < d->count && n < max_hits; w++) {
        const winner_t *win = &d->winners[w];
        if (wins(number, win)) {
            hits[n].name   = prize_name(win->type);
            hits[n].amount = prize_amount(win->type);
            n++;
        } else if (next_to_first(number, win)) {
            hits[n].name   = "Next to 1st";
            hits[n].amount = PRIZE_NEAR1_AMOUNT;
            n++;
        }
    }
    return n;
}

double prize_check(const char *number, const char *draw_date,
                   const draw_t *draws, int n_draws)
{
    prize_hit_t hits[PRIZE_MAX_HITS];
    int n = prize_check_detail(number, draw_date, draws, n_draws, hits, PRIZE_MAX_HITS);
    if (n < 0) return PRIZE_PENDING;

    double total = 0.0;
    for (int i = 0; i < n; i++) {
        total += hits[i].amount;
    }
    return total;
}
