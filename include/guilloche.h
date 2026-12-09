/*
 * guilloche.h
 *
 * Purpose:  Draws the decorative "banknote rosette" behind the home page
 *           hero as an SVG image (served at /pattern.svg).
 *
 * NOTE:     This file was missing from the project zip, so this is a
 *           stand-in with the same function signature main.c uses.
 *           If you have your own guilloche.c / guilloche.h, keep yours.
 */

#ifndef GUILLOCHE_H
#define GUILLOCHE_H

#include <stddef.h>

/*
 * guilloche_svg
 *
 * Writes a complete SVG document into out.
 * seed:    number that picks the shape (same seed = same rosette)
 * color:   stroke colour, e.g. "#ffffff"
 * opacity: stroke opacity 0..1
 *
 * Returns the SVG length in bytes, or -1 if it did not fit in out.
 */
int guilloche_svg(char *out, size_t size, long seed, const char *color, double opacity);

#endif
