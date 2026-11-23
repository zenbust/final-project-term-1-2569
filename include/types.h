#ifndef TYPES_H
#define TYPES_H

/* Winning numbers per Thai government lottery draw:
 * 1 first + 5 second + 10 third + 50 fourth + 100 fifth
 * + 2 front-3 + 2 back-3 + 1 back-2 = 171 */
#define MAX_WINNERS 171

/* ---- Field sizes (each includes room for the '\0') ---- */
#define DATE_LEN 11
#define NUMBER_LEN 6

/* Which prize a winning number belongs to */
typedef enum {
    PRIZE_FIRST,
    PRIZE_SECOND,
    PRIZE_THIRD,
    PRIZE_FOURTH,
    PRIZE_FIFTH,
    PRIZE_FRONT3,
    PRIZE_BACK3,
    PRIZE_BACK2,
    PRIZE_COUNT
} prize_type_t;

/* One winning number and the prize it won */
typedef struct {
    prize_type_t type;
    char number[NUMBER_LEN];
} winner_t;

/* One draw's date and all of its winning numbers */
typedef struct {
    char draw_dates[DATE_LEN];
    winner_t winners[MAX_WINNERS];
    int count;
} draw_t;

/* One purchase record entered by the user */
typedef struct {
    int id;
    char number[NUMBER_LEN];
    char draw_date[DATE_LEN];
    double price;
    int quantity;
    double prize_won;
} ticket_t;

/* One row of the benchmark index price file */
typedef struct {
    char date[DATE_LEN];
    double close;
} price_point_t;

#endif
