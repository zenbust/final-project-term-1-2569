/*
 * ticket_store.h
 *
 * Purpose:  Loads and appends ticket records in a CSV file.
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Depends on: types.h
 * Used by:    main.c
 */

#ifndef TICKET_STORE_H
#define TICKET_STORE_H

#include "types.h"

/*
 * ticket_load
 *
 * Reads "id,number,draw_date,price,quantity,prize_won" rows (header skipped).
 * Returns the number of tickets loaded (up to max), or 0 if the file
 * does not exist yet.
 */
int ticket_load(const char *path, ticket_t *tickets, int max);

/*
 * ticket_append
 *
 * Appends one ticket to the file, writing the header first if the file
 * is new. Returns 0 on success, -1 on error.
 */
int ticket_append(const char *path, const ticket_t *t);

#endif
