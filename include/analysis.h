#ifndef ANALYSIS_H
#define ANALYSIS_H

#include "types.h"

#define ANALYSIS_MAX_SPACE 1000
#define ANALYSIS_MAX_FREQ 5
#define ANALYSIS_NODES 10

typedef struct {
    int    digits;                          /* 2 or 3 */
    int    space;                           /* 10^digits possible numbers */
    int    total;                           /* numbers counted (the n of the binomial) */
    int    count[ANALYSIS_MAX_SPACE];       /* count[v] = times number v appeared */

    /* Digit-pair digraph: built from 2-digit numbers only.
     * A winning number "ab" is the edge a -> b (a = tens, b = units).
     * edges[][] is the adjacency matrix with multiplicities. */
    int    has_graph;                       /* 1 if digits == 2, else 0 */
    int    edges[ANALYSIS_NODES][ANALYSIS_NODES];
    int    out_deg[ANALYSIS_NODES];         /* times the digit was the tens digit */
    int    in_deg[ANALYSIS_NODES];          /* times the digit was the units digit */
    int    total_edges;                     /* = sum(out_deg) = sum(in_deg) = total */
    double exp_deg;                         /* expected degree under fairness = total / 10 */
    double out_tail[ANALYSIS_NODES];        /* P(X >= out_deg), X ~ Binomial(total, 1/10) */
    double in_tail[ANALYSIS_NODES];         /* P(X >= in_deg),  X ~ Binomial(total, 1/10) */
    int    active_nodes;                    /* digits with at least one edge */
    int    strongly_connected;              /* over active digits */
    int    weakly_connected;                /* over active digits */

    /* Binomial comparison of number frequencies */
    double p;                               /* 1 / space */
    int    obs_freq[ANALYSIS_MAX_FREQ + 1]; /* how many numbers appeared exactly k times */
    double exp_freq[ANALYSIS_MAX_FREQ + 1]; /* expected = space * P(X = k) */
} stats_t;

int analysis_compute(const draw_t *draws, int n_draws, int digits, stats_t *out);
double analysis_binomial_pmf(int n, int k, double p);
double analysis_binomial_tail(int n, int k, double p);
int analysis_top(const stats_t *s, int top_n, int *numbers, int *counts);

#endif
