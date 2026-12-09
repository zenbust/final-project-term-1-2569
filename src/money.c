/*
 * money.c
 *
 * Purpose:  Implements money.h (objective B, proposal 3.3 and 3.4).
 * Created:  2026-12-08
 */

#include "money.h"
#include "prize_check.h"

#include <string.h>

double money_roi(double money_in, double money_back)
{
    if (money_in <= 0.0) return 0.0;
    return (money_back - money_in) / money_in * 100.0;
}

void money_totals(const ticket_t *tickets, int n_tickets,
                  const draw_t *draws, int n_draws, money_totals_t *out)
{
    memset(out, 0, sizeof(*out));
    out->records = n_tickets;

    for (int i = 0; i < n_tickets; i++) {
        const ticket_t *t = &tickets[i];
        out->tickets += t->quantity;
        out->spent   += t->price * t->quantity;

        double p = prize_check(t->number, t->draw_date, draws, n_draws);
        if (p == PRIZE_PENDING) {
            out->pending++;
            continue;
        }
        out->checked++;
        if (p > 0) {
            double row_win = p * t->quantity;
            out->winners++;
            out->won += row_win;
            if (row_win > out->biggest_win) out->biggest_win = row_win;
        }
    }
    out->net = out->won - out->spent;
    out->roi = money_roi(out->spent, out->won);
}

/* Index of month in out[0..*count-1]; adds it if it is new. -1 if full. */
static int month_slot(money_month_t *out, int *count, int max, const char *month)
{
    for (int i = 0; i < *count; i++) {
        if (strcmp(out[i].month, month) == 0) return i;
    }
    if (*count >= max) return -1;
    memset(&out[*count], 0, sizeof(out[*count]));
    strcpy(out[*count].month, month);
    return (*count)++;
}

int money_by_month(const ticket_t *tickets, int n_tickets,
                   const draw_t *draws, int n_draws,
                   money_month_t *out, int max_months)
{
    int count = 0;

    for (int i = 0; i < n_tickets; i++) {
        const ticket_t *t = &tickets[i];
        char month[8];
        memcpy(month, t->draw_date, 7);      /* "YYYY-MM" from "YYYY-MM-DD" */
        month[7] = '\0';

        int k = month_slot(out, &count, max_months, month);
        if (k < 0) continue;

        out[k].tickets += t->quantity;
        out[k].spent   += t->price * t->quantity;
        double p = prize_check(t->number, t->draw_date, draws, n_draws);
        if (p > 0) out[k].won += p * t->quantity;
    }

    /* insertion sort, oldest month first ("YYYY-MM" sorts as text) */
    for (int i = 1; i < count; i++) {
        money_month_t key = out[i];
        int j = i - 1;
        while (j >= 0 && strcmp(out[j].month, key.month) > 0) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }

    double running = 0.0;
    for (int i = 0; i < count; i++) {
        running += out[i].won - out[i].spent;
        out[i].running_net = running;
    }
    return count;
}
