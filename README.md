# final-project-term-1-2569
Please use "src" folder for all C source files.\
Please use "include" folder for all header files.

## Running
Run from the project root, then open http://localhost:8080

## Pages and objectives
| Page | Objective | Code |
|---|---|---|
| My Tickets `/tickets` | A, 3.1, 3.2 | `main.c`, `ticket_store.c`, `prize_check.c` |
| Money `/money` | B, 3.3, 3.4 | `money.c` |
| Draw Results `/draws` (check a number) | C | `prize_check.c` |
| Number Analysis `/analysis` | extra | `analysis.c` |
| vs. Investing `/invest` | D, 3.5 | `benchmark.c` |

## Index price files (vs. Investing page)
Put daily prices in `data/sp500.csv` (S&P 500) and/or `data/set.csv` (SET Index).
On finance.yahoo.com search `^GSPC` or `^SET.BK` -> Historical Data -> Download.
The Yahoo CSV works as-is; a simple `date,close` file also works (dates YYYY-MM-DD).
