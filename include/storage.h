/*
 * storage.h
 *
 * Purpose:  Reads lottery draw data from a CSV file.
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Depends on: types.h
 * Used by:    main.c, handlers
 */

#ifndef STORAGE_H
#define STORAGE_H

#include "types.h"

/*
 * storage_load_draws
 *
 * Reads a CSV with header "draw_date,prize,number". Prize words:
 * first, second, third, fourth, fifth, front3, back3, back2.
 * Rows with a bad prize word, or too many winners for one draw, are skipped.
 *
 * path:      file to read
 * draws:     output array
 * max_draws: size of the array
 *
 * Returns the number of draws loaded, or -1 if the file cannot be opened.
 */
int storage_load_draws(const char *path, draw_t *draws, int max_draws);

#endif
