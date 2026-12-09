/*
 * money.h
 *
 * Purpose:  Spending and winnings over all tickets (proposal 3.3 and 3.4,
 *           objective B): totals, net result, ROI, and month by month.
 * Created:  2026-12-08
 *
 * Depends on: types.h, prize_check.h
 * Used by:    main.c (My Tickets summary, Money page), benchmark page
 */

#ifndef MONEY_H
#define MONEY_H

#include "types.h"

#define MONEY_MAX_MONTHS 120

typedef struct {
    int    records;      /* ticket rows                        */
    int    tickets;      /* sum of quantities                  */
    int    checked;      /* rows whose draw is loaded          */
    int    pending;      /* rows still waiting for results     */
    int    winners;      /* rows that won something            */
    double spent;        /* price x quantity, all rows         */
    double won;          /* prizes x quantity, checked rows    */
    double net;          /* won - spent                        */
    double roi;          /* net / spent x 100 (0 if no spend)  */
    double biggest_win;  /* largest win of one row             */
} money_totals_t;

typedef struct {
    char   month[8];     /* "YYYY-MM" */
    int    tickets;
    double spent;
    double won;
    double running_net;  /* net from the first month up to this one */
} money_month_t;

/* ROI in percent: (money_back - money_in) / money_in x 100. 0 if money_in is 0. */
double money_roi(double money_in, double money_back);

/* Fills out with totals over all tickets. */
void money_totals(const ticket_t *tickets, int n_tickets,
                  const draw_t *draws, int n_draws, money_totals_t *out);

/* Groups tickets by draw month, oldest first. Returns number of months. */
int money_by_month(const ticket_t *tickets, int n_tickets,
                   const draw_t *draws, int n_draws,
                   money_month_t *out, int max_months);

#endif
