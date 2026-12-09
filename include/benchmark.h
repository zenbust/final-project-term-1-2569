/*
 * benchmark.h
 *
 * Purpose:  "What if the same money had gone into an index?"
 *           (proposal 3.5, objective D). Reads an index price file and
 *           values the user's lottery spending as if it had bought the index.
 * Created:  2026-12-08
 *
 * Price file (CSV, in data/), either layout works:
 *   date,close                                  simple
 *   Date,Open,High,Low,Close,Adj Close,Volume   downloaded from Yahoo Finance
 * Dates must be YYYY-MM-DD. "Adj Close" is used if present, else "Close".
 *
 * Depends on: types.h (ticket_t, price_point_t)
 * Used by:    main.c (vs. Investing page)
 */

#ifndef BENCHMARK_H
#define BENCHMARK_H

#include "types.h"

#define BENCH_MAX_PRICES 6000      /* about 24 years of trading days */

typedef struct {
    price_point_t points[BENCH_MAX_PRICES];   /* sorted, oldest first */
    int           count;
} price_series_t;

typedef struct {
    double invested;     /* same baht the user spent on tickets          */
    double units;        /* index units those baht would have bought     */
    double value;        /* units x latest close                         */
    double profit;       /* value - invested                             */
    double roi;          /* profit / invested x 100                      */
    char   end_date[DATE_LEN];
    double end_close;
    int    before_data;  /* tickets older than the price file            */
    int    after_data;   /* tickets newer than the price file            */
} bench_result_t;

/* Reads a price file. Returns number of prices, or -1 if it cannot be opened. */
int benchmark_load(const char *path, price_series_t *s);

/* Close on the last trading day on or before date
 * (the first close if date is before the file starts). */
double benchmark_close_on(const price_series_t *s, const char *date);

/* Values every ticket purchase as index units. Returns 0, or -1 if s is empty. */
int benchmark_compare(const ticket_t *tickets, int n_tickets,
                      const price_series_t *s, bench_result_t *out);

#endif
