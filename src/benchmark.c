/*
 * benchmark.c
 *
 * Purpose:  Implements benchmark.h (objective D, proposal 3.5).
 * Created:  2026-12-08
 */

#include "benchmark.h"
#include "money.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 1 if s looks like YYYY-MM-DD. */
static int is_iso_date(const char *s)
{
    if (strlen(s) != 10) return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) { if (s[i] != '-') return 0; }
        else if (!isdigit((unsigned char)s[i])) return 0;
    }
    return 1;
}

/* Removes spaces, quotes and the line ending around a CSV field, in place. */
static char *clean_field(char *s)
{
    while (*s == ' ' || *s == '"') s++;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' ||
                     s[n - 1] == ' '  || s[n - 1] == '"')) {
        s[--n] = '\0';
    }
    return s;
}

/* Splits line at commas into fields[]. Returns field count. */
static int split_csv(char *line, char **fields, int max)
{
    int n = 0;
    char *p = line;
    while (n < max) {
        char *comma = strchr(p, ',');
        if (comma != NULL) *comma = '\0';
        fields[n++] = clean_field(p);
        if (comma == NULL) break;
        p = comma + 1;
    }
    return n;
}

/* case-insensitive equal */
static int same_word(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    }
    return *a == *b;
}

static int by_date(const void *a, const void *b)
{
    return strcmp(((const price_point_t *)a)->date, ((const price_point_t *)b)->date);
}

int benchmark_load(const char *path, price_series_t *s)
{
    s->count = 0;
    FILE *fp = fopen(path, "r");
    if (fp == NULL) return -1;

    char line[512];
    int  date_col = 0, close_col = 1;
    int  first = 1;

    while (s->count < BENCH_MAX_PRICES && fgets(line, sizeof(line), fp) != NULL) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;

        char *f[16];
        int nf = split_csv(line, f, 16);

        if (first) {
            first = 0;
            if (!is_iso_date(f[0])) {            /* header row: find columns */
                int adj = -1, plain = -1;
                for (int i = 0; i < nf; i++) {
                    if (same_word(f[i], "date"))           date_col = i;
                    else if (same_word(f[i], "adj close")) adj = i;
                    else if (same_word(f[i], "close") ||
                             same_word(f[i], "price"))     plain = i;
                }
                close_col = adj >= 0 ? adj : (plain >= 0 ? plain : 1);
                continue;
            }
        }
        if (nf <= date_col || nf <= close_col || !is_iso_date(f[date_col])) continue;

        char *end;
        double close = strtod(f[close_col], &end);
        if (end == f[close_col] || close <= 0.0) continue;   /* e.g. "null" */

        strcpy(s->points[s->count].date, f[date_col]);
        s->points[s->count].close = close;
        s->count++;
    }
    fclose(fp);

    qsort(s->points, (size_t)s->count, sizeof(price_point_t), by_date);
    return s->count;
}

double benchmark_close_on(const price_series_t *s, const char *date)
{
    /* binary search: last point with point.date <= date */
    int lo = 0, hi = s->count - 1, best = 0;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (strcmp(s->points[mid].date, date) <= 0) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return s->points[best].close;
}

int benchmark_compare(const ticket_t *tickets, int n_tickets,
                      const price_series_t *s, bench_result_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s->count == 0) return -1;

    const price_point_t *first = &s->points[0];
    const price_point_t *last  = &s->points[s->count - 1];

    for (int i = 0; i < n_tickets; i++) {
        double amount = tickets[i].price * tickets[i].quantity;
        out->invested += amount;
        out->units    += amount / benchmark_close_on(s, tickets[i].draw_date);
        if (strcmp(tickets[i].draw_date, first->date) < 0) out->before_data++;
        if (strcmp(tickets[i].draw_date, last->date)  > 0) out->after_data++;
    }
    strcpy(out->end_date, last->date);
    out->end_close = last->close;
    out->value     = out->units * last->close;
    out->profit    = out->value - out->invested;
    out->roi       = money_roi(out->invested, out->value);
    return 0;
}
