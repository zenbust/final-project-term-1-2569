/*
 * guilloche.c
 *
 * Purpose:  Implements guilloche.h - a stand-in, see the note there.
 *           Each ring is a hypotrochoid (the curve a Spirograph draws):
 *             x = (R - r) cos t + d cos((R - r) / r * t)
 *             y = (R - r) sin t - d sin((R - r) / r * t)
 */

#include "guilloche.h"

#include <math.h>
#include <stdio.h>

#define G_SIZE   520          /* viewBox width and height */
#define G_STEPS  1400         /* points per curve         */
#define G_RINGS  5

/* Appends formatted text; returns 0, or -1 when the buffer is full. */
static int put(char *out, size_t size, size_t *len, const char *fmt, double a, double b)
{
    if (*len >= size) return -1;
    int n = snprintf(out + *len, size - *len, fmt, a, b);
    if (n < 0 || (size_t)n >= size - *len) return -1;
    *len += (size_t)n;
    return 0;
}

int guilloche_svg(char *out, size_t size, long seed, const char *color, double opacity)
{
    const double pi = 3.14159265358979323846;
    const double c  = G_SIZE / 2.0;
    size_t len = 0;

    int n = snprintf(out, size,
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 %d %d'>"
        "<g fill='none' stroke='%s' stroke-opacity='%.2f' stroke-width='0.8'>",
        G_SIZE, G_SIZE, color, opacity);
    if (n < 0 || (size_t)n >= size) return -1;
    len = (size_t)n;

    for (int ring = 0; ring < G_RINGS; ring++) {
        /* the seed's digits choose the petal counts, so the shape is stable */
        int    petals = 7 + (int)((seed / (ring + 1)) % 9);
        double R      = 240.0 - ring * 34.0;
        double r      = R / petals;
        double d      = r * (1.6 + 0.25 * ring);
        double scale  = (R - 8.0) / (R - r + d);   /* keep inside the square */

        if (put(out, size, &len, "<path d='M%.1f %.1f", c + (R - r + d) * scale, c) < 0) return -1;
        for (int i = 1; i <= G_STEPS; i++) {
            double t = 2.0 * pi * i / G_STEPS;
            double k = (R - r) / r;
            double x = ((R - r) * cos(t) + d * cos(k * t)) * scale;
            double y = ((R - r) * sin(t) - d * sin(k * t)) * scale;
            if (put(out, size, &len, "L%.1f %.1f", c + x, c + y) < 0) return -1;
        }
        n = snprintf(out + len, size - len, "Z'/>");
        if (n < 0 || (size_t)n >= size - len) return -1;
        len += (size_t)n;
    }

    n = snprintf(out + len, size - len, "</g></svg>");
    if (n < 0 || (size_t)n >= size - len) return -1;
    len += (size_t)n;
    return (int)len;
}
