/*
 * storage.c
 *
 * Purpose:  Implements storage.h (CSV reading).
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Depends on: storage.h, <stdio.h>, <string.h>
 */

#include "storage.h"
#include "types.h"

#include <stdio.h>
#include <string.h>

static int prize_from_name(const char *name, prize_type_t *out)
{
    static const char *names[PRIZE_COUNT] = {
        "first", "second", "third", "fourth", "fifth",
        "front3", "back3", "back2"
    };
    for (int i = 0; i < PRIZE_COUNT; i++) {
        if (strcmp(name, names[i]) == 0) {
            *out = (prize_type_t)i;   /* enum order matches names[] */
            return 1;
        }
    }
    return 0;
}

int storage_load_draws(const char *path, draw_t *draws, int max_draws)
{
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        return -1;
    }

    char line[128];
    int  n = 0;
    int  first_line = 1;

    while (fgets(line, sizeof(line), fp) != NULL) {
        if (first_line) {          /* skip header row */
            first_line = 0;
            continue;
        }

        char date[DATE_LEN], prize[16], number[NUMBER_LEN];
        if (sscanf(line, "%10[^,],%15[^,],%6s", date, prize, number) != 3) {
            continue;              /* blank or malformed line */
        }

        prize_type_t type;
        if (!prize_from_name(prize, &type)) {
            continue;
        }

        /* find the draw with this date, or start a new one */
        int idx = -1;
        for (int i = 0; i < n; i++) {
            if (strcmp(draws[i].draw_date, date) == 0) {
                idx = i;
                break;
            }
        }
        if (idx == -1) {
            if (n >= max_draws) {
                continue;
            }
            idx = n++;
            memset(&draws[idx], 0, sizeof(draws[idx]));
            strcpy(draws[idx].draw_date, date);
        }

        draw_t *d = &draws[idx];
        if (d->count >= MAX_WINNERS) {
            continue;
        }
        d->winners[d->count].type = type;
        strcpy(d->winners[d->count].number, number);
        d->count++;
    }

    fclose(fp);
    return n;
}
