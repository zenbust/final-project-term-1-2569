#include "analysis.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Returns 1 if s is exactly `digits` characters, all '0'..'9'. */
static int is_valid_number(const char *s, int digits)
{
    if ((int)strlen(s) != digits) {
        return 0;
    }
    for (int i = 0; i < digits; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return 0;
        }
    }
    return 1;
}

/* Returns 1 if this prize type is used for the requested digit count. */
static int prize_matches(prize_type_t type, int digits)
{
    if (digits == 2) {
        return type == PRIZE_BACK2;
    }
    return type == PRIZE_FRONT3 || type == PRIZE_BACK3;
}

/* Warshall's algorithm: turns r into its transitive closure. */
static void transitive_closure(int r[ANALYSIS_NODES][ANALYSIS_NODES])
{
    for (int k = 0; k < ANALYSIS_NODES; k++) {
        for (int i = 0; i < ANALYSIS_NODES; i++) {
            for (int j = 0; j < ANALYSIS_NODES; j++) {
                if (r[i][k] && r[k][j]) {
                    r[i][j] = 1;
                }
            }
        }
    }
}

/* Returns 1 if every active node reaches every other active node in r. */
static int all_active_reach(int r[ANALYSIS_NODES][ANALYSIS_NODES],
                            const int active[ANALYSIS_NODES])
{
    for (int i = 0; i < ANALYSIS_NODES; i++) {
        for (int j = 0; j < ANALYSIS_NODES; j++) {
            if (active[i] && active[j] && !r[i][j]) {
                return 0;
            }
        }
    }
    return 1;
}

double analysis_binomial_pmf(int n, int k, double p)
{
    if (k < 0 || k > n) {
        return 0.0;
    }

    /* C(n,k) built step by step to avoid huge factorials */
    double c = 1.0;
    for (int i = 1; i <= k; i++) {
        c = c * (n - k + i) / i;
    }
    return c * pow(p, k) * pow(1.0 - p, n - k);
}

double analysis_binomial_tail(int n, int k, double p)
{
    if (k <= 0) {
        return 1.0;
    }
    double sum = 0.0;
    for (int j = k; j <= n; j++) {
        sum += analysis_binomial_pmf(n, j, p);
    }
    return sum;
}

int analysis_compute(const draw_t *draws, int n_draws, int digits, stats_t *out)
{
    if (draws == NULL || out == NULL || (digits != 2 && digits != 3)) {
        return -1;
    }

    memset(out, 0, sizeof(*out));
    out->digits    = digits;
    out->space     = (digits == 2) ? 100 : 1000;
    out->p         = 1.0 / out->space;
    out->has_graph = (digits == 2);

    /* 1. frequencies, and graph edges (2-digit numbers only) */
    for (int d = 0; d < n_draws; d++) {
        for (int w = 0; w < draws[d].count; w++) {
            const winner_t *win = &draws[d].winners[w];

            if (!prize_matches(win->type, digits) ||
                !is_valid_number(win->number, digits)) {
                continue;
            }

            out->count[atoi(win->number)]++;
            out->total++;

            if (digits == 2) {
                int a = win->number[0] - '0';   /* tens  */
                int b = win->number[1] - '0';   /* units */
                out->edges[a][b]++;
            }
        }
    }

    /* 2. graph results (degrees, expected degree, connectivity) */
    if (out->has_graph) {
        for (int a = 0; a < ANALYSIS_NODES; a++) {
            for (int b = 0; b < ANALYSIS_NODES; b++) {
                out->out_deg[a]  += out->edges[a][b];
                out->in_deg[b]   += out->edges[a][b];
                out->total_edges += out->edges[a][b];
            }
        }

        /* Under a fair lottery each digit is the tens (or units) digit
         * with probability 1/10, so each degree ~ Binomial(total, 1/10). */
        out->exp_deg = out->total / 10.0;
        for (int i = 0; i < ANALYSIS_NODES; i++) {
            out->out_tail[i] = analysis_binomial_tail(out->total, out->out_deg[i], 0.1);
            out->in_tail[i]  = analysis_binomial_tail(out->total, out->in_deg[i], 0.1);
        }

        int active[ANALYSIS_NODES];
        for (int i = 0; i < ANALYSIS_NODES; i++) {
            active[i] = (out->out_deg[i] + out->in_deg[i]) > 0;
            out->active_nodes += active[i];
        }

        if (out->active_nodes > 0) {
            int strong[ANALYSIS_NODES][ANALYSIS_NODES];
            int weak[ANALYSIS_NODES][ANALYSIS_NODES];

            for (int i = 0; i < ANALYSIS_NODES; i++) {
                for (int j = 0; j < ANALYSIS_NODES; j++) {
                    strong[i][j] = (i == j) || (out->edges[i][j] > 0);
                    weak[i][j]   = (i == j) || (out->edges[i][j] > 0)
                                            || (out->edges[j][i] > 0);
                }
            }
            transitive_closure(strong);
            transitive_closure(weak);

            out->strongly_connected = all_active_reach(strong, active);
            out->weakly_connected   = all_active_reach(weak, active);
        }
    }

    /* 3. binomial comparison of "how many numbers appeared k times" */
    for (int v = 0; v < out->space; v++) {
        int k = out->count[v];
        if (k > ANALYSIS_MAX_FREQ) {
            k = ANALYSIS_MAX_FREQ;
        }
        out->obs_freq[k]++;
    }
    for (int k = 0; k < ANALYSIS_MAX_FREQ; k++) {
        out->exp_freq[k] = out->space * analysis_binomial_pmf(out->total, k, out->p);
    }
    out->exp_freq[ANALYSIS_MAX_FREQ] =
        out->space * analysis_binomial_tail(out->total, ANALYSIS_MAX_FREQ, out->p);

    return 0;
}

int analysis_top(const stats_t *s, int top_n, int *numbers, int *counts)
{
    int used[ANALYSIS_MAX_SPACE] = {0};
    int found = 0;

    for (int t = 0; t < top_n; t++) {
        int best = -1;
        for (int v = 0; v < s->space; v++) {
            if (!used[v] && s->count[v] > 0 &&
                (best == -1 || s->count[v] > s->count[best])) {
                best = v;
            }
        }
        if (best == -1) {
            break;
        }
        used[best]     = 1;
        numbers[found] = best;
        counts[found]  = s->count[best];
        found++;
    }
    return found;
}
