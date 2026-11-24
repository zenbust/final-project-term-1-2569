/*
 * ticket_store.c
 *
 * Purpose:  Implements ticket_store.h.
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Notes:    Values are validated before they reach this file, so no
 *           commas or quotes can end up inside a CSV field.
 */

#include "ticket_store.h"

#include <stdio.h>

int ticket_load(const char *path, ticket_t *tickets, int max)
{
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        return 0;
    }

    char line[160];
    int  n = 0;
    int  first = 1;

    while (n < max && fgets(line, sizeof(line), fp) != NULL) {
        if (first) {
            first = 0;
            continue;
        }
        ticket_t t;
        if (sscanf(line, "%d,%6[^,],%10[^,],%lf,%d,%lf",
                   &t.id, t.number, t.draw_date,
                   &t.price, &t.quantity, &t.prize_won) == 6) {
            tickets[n++] = t;
        }
    }
    fclose(fp);
    return n;
}

int ticket_append(const char *path, const ticket_t *t)
{
    int is_new = 0;
    FILE *probe = fopen(path, "r");
    if (probe == NULL) {
        is_new = 1;
    } else {
        fclose(probe);
    }

    FILE *fp = fopen(path, "a");
    if (fp == NULL) {
        return -1;
    }
    if (is_new) {
        fprintf(fp, "id,number,draw_date,price,quantity,prize_won\n");
    }
    fprintf(fp, "%d,%s,%s,%.2f,%d,%.2f\n",
            t->id, t->number, t->draw_date, t->price, t->quantity, t->prize_won);
    fclose(fp);
    return 0;
}
