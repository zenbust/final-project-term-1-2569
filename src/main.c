/*
 * main.c
 *
 * Purpose:  Lottery tracker web server (port 8080). Serves the home page,
 *           ticket list/add form, draw results and number analysis, plus
 *           /style.css from public/.
 *
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Depends on: analysis.h, storage.h, ticket_store.h, OS socket headers
 * Notes:    Temporary all-in-one server. Run from the project root.
 *           Pages are built in C; styling lives in public/style.css.
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET sock_t;
    #define SOCK_INVALID INVALID_SOCKET
    #define CLOSE_SOCKET(s) closesocket(s)
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <unistd.h>
    typedef int sock_t;
    #define SOCK_INVALID (-1)
    #define CLOSE_SOCKET(s) close(s)
#endif

#include "analysis.h"
#include "storage.h"
#include "ticket_store.h"

#define PORT        8080
#define MAX_DRAWS   60
#define PAGE_SIZE   65536
#define MAX_TICKETS 500
#define TICKET_FILE "data/tickets.csv"
#define CSS_FILE    "public/style.css"

static draw_t   draws[MAX_DRAWS];
static stats_t  stats2, stats3;
static ticket_t tickets[MAX_TICKETS];
static int      n_tickets;
static char     page[PAGE_SIZE];
static size_t   page_len;

/* ------------------------------------------------------------------ */
/* Page building helpers                                               */
/* ------------------------------------------------------------------ */

/* Appends formatted text to the page, never past the buffer. */
static void add(const char *fmt, ...)
{
    if (page_len >= PAGE_SIZE - 1) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(page + page_len, PAGE_SIZE - page_len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        page_len += (size_t)n;
        if (page_len > PAGE_SIZE - 1) {
            page_len = PAGE_SIZE - 1;
        }
    }
}

/* Starts a new page: html head, stylesheet link, top bar and nav. */
static void add_head(const char *title)
{
    page_len = 0;
    add("<!DOCTYPE html><html><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>%s</title><link rel='stylesheet' href='/style.css'></head><body>"
        "<header class='topbar'><div class='topbar-inner'>"
        "<a class='brand' href='/'><span class='brand-mark'>L</span>Lottery Tracker</a>"
        "<nav class='nav'><a href='/'>Home</a><a href='/tickets'>My Tickets</a>"
        "<a href='/draws'>Draw Results</a><a href='/analysis'>Number Analysis</a></nav>"
        "</div></header><main class='container'>", title);
}

/* Closes the page opened by add_head. */
static void add_foot(void)
{
    add("</main><footer class='footer'>Thai Lottery Tracker, course project. "
        "Past results do not predict future draws.</footer></body></html>");
}

/* Top-10 bar chart for one stats_t. */
static void add_chart(const stats_t *s)
{
    int nums[10], cnts[10];
    int k = analysis_top(s, 10, nums, cnts);

    add("<div class='chart'>");
    for (int i = 0; i < k; i++) {
        add("<div class='row'><span class='lbl'>%0*d</span>"
            "<span class='track'><span class='bar' style='width:%d%%'></span></span>"
            "<span class='val'>%d</span></div>",
            s->digits, nums[i], cnts[i] * 100 / cnts[0], cnts[i]);
    }
    add("</div>");
}

/* "Is it random?" table plus a plain-words verdict. */
static void add_chance(const stats_t *s)
{
    add("<p class='muted'>%d winning numbers counted. Each of the %d possible "
        "numbers has a 1 in %d chance every time.</p>",
        s->total, s->space, s->space);

    add("<div class='table-wrap'><table class='data'><thead><tr>"
        "<th>Times a number appeared</th><th class='num'>Observed</th>"
        "<th class='num'>Expected by chance</th></tr></thead><tbody>");
    for (int k = 0; k <= ANALYSIS_MAX_FREQ; k++) {
        add("<tr><td>%d%s</td><td class='num'>%d</td><td class='num'>%.1f</td></tr>",
            k, k == ANALYSIS_MAX_FREQ ? " or more" : "",
            s->obs_freq[k], s->exp_freq[k]);
    }
    add("</tbody></table></div>");

    int unusual = 0;
    for (int v = 0; v < s->space; v++) {
        if (s->count[v] > 0 &&
            analysis_binomial_tail(s->total, s->count[v], s->p) < 0.05) {
            unusual++;
        }
    }
    int ok = (unusual * 10 <= s->space);
    add("<div class='verdict %s'><strong>%s</strong>"
        "%d of %d numbers appeared more often than chance usually allows.</div>",
        ok ? "verdict-ok" : "verdict-warn",
        ok ? "Consistent with chance" : "Differs from chance",
        unusual, s->space);
}

/* 10x10 grid: row = first digit, column = second digit, cell = times won. */
static void add_grid(const stats_t *s)
{
    int max = 1;
    for (int a = 0; a < 10; a++)
        for (int b = 0; b < 10; b++)
            if (s->edges[a][b] > max) max = s->edges[a][b];

    add("<table class='grid'><tr><th></th>");
    for (int b = 0; b < 10; b++) add("<th>%d</th>", b);
    add("</tr>");
    for (int a = 0; a < 10; a++) {
        add("<tr><th>%d</th>", a);
        for (int b = 0; b < 10; b++) {
            int c = s->edges[a][b];
            if (c == 0) {
                add("<td class='heat zero'>0</td>");
            } else {
                add("<td class='heat%s' style='background:rgba(46,125,50,%.2f)'>%d</td>",
                    c * 2 > max ? " hot" : "", 0.2 + 0.8 * c / max, c);
            }
        }
        add("</tr>");
    }
    add("</table>");
}

/* ------------------------------------------------------------------ */
/* Pages                                                               */
/* ------------------------------------------------------------------ */

static void build_home(int n_draws)
{
    add_head("Lottery Tracker");
    add("<div class='page-title'><h1>Thai Lottery Tracker</h1>"
        "<p class='lead'>Record your tickets and study past draw results. "
        "%d draws on record.</p></div>"
        "<div class='card-grid'>"
        "<a class='card link-card' href='/tickets'><span class='step'>1</span>"
        "<h2>My Tickets</h2><p>Record the tickets you bought.</p>"
        "<span class='go'>Open</span></a>"
        "<a class='card link-card' href='/draws'><span class='step'>2</span>"
        "<h2>Draw Results</h2><p>The winning numbers we collected.</p>"
        "<span class='go'>Open</span></a>"
        "<a class='card link-card' href='/analysis'><span class='step'>3</span>"
        "<h2>Number Analysis</h2><p>Do winning numbers differ from chance?</p>"
        "<span class='go'>Open</span></a></div>", n_draws);
    add_foot();
}

static void build_draws(int n_draws)
{
    add_head("Draw Results");
    add("<div class='page-title'><h1>Draw Results</h1>"
        "<p class='lead'>Winning numbers from the past 12 months.</p></div>"
        "<section class='card'><div class='table-wrap'><table class='data'>"
        "<thead><tr><th>Date</th><th>Back 2</th><th>Front 3</th><th>Back 3</th>"
        "</tr></thead><tbody>");
    for (int d = 0; d < n_draws; d++) {
        char b2[16] = "", f3[32] = "", b3[32] = "";
        for (int w = 0; w < draws[d].count; w++) {
            const winner_t *x = &draws[d].winners[w];
            if (x->type == PRIZE_BACK2) {
                snprintf(b2, sizeof(b2), "%s", x->number);
            } else if (x->type == PRIZE_FRONT3) {
                snprintf(f3 + strlen(f3), sizeof(f3) - strlen(f3), "%s ", x->number);
            } else if (x->type == PRIZE_BACK3) {
                snprintf(b3 + strlen(b3), sizeof(b3) - strlen(b3), "%s ", x->number);
            }
        }
        add("<tr><td class='date'>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>",
            draws[d].draw_date, b2, f3, b3);
    }
    add("</tbody></table></div></section>");
    add_foot();
}

static void build_analysis(int n_draws)
{
    add_head("Number Analysis");
    add("<div class='page-title'><h1>Number Analysis</h1>"
        "<p class='lead'>Do winning numbers follow a pattern? Based on %d draws "
        "from the past 12 months.</p></div>", n_draws);

    add("<div class='card-grid two'>");
    add("<section class='card'><h2>Most frequent 2-digit numbers (back 2)</h2>");
    add_chart(&stats2);
    add("</section>");
    add("<section class='card'><h2>Most frequent 3-digit numbers (front 3 and back 3)</h2>");
    add_chart(&stats3);
    add("</section></div>");

    add("<section class='card'><h2>Winning 2-digit endings map</h2>"
        "<p class='muted'>Rows: first digit. Columns: second digit. "
        "Darker cells won more often.</p>");
    add_grid(&stats2);
    add("</section>");

    add("<div class='card-grid two'>");
    add("<section class='card'><h2>Is it random? 2-digit numbers</h2>");
    add_chance(&stats2);
    add("</section>");
    add("<section class='card'><h2>Is it random? 3-digit numbers</h2>");
    add_chance(&stats3);
    add("</section></div>");

    add_foot();
}

static void build_tickets(void)
{
    add_head("My Tickets");
    add("<div class='page-title'><h1>My Tickets</h1></div>"
        "<section class='card'><h2>Add a ticket</h2>"
        "<form method='POST' action='/tickets/add' class='form-grid'>"
        "<label class='field'><span>Ticket number</span>"
        "<input class='ticket-input' name='number' maxlength='6' "
        "pattern='[0-9]{6}' required><small class='hint'>6 digits</small></label>"
        "<label class='field'><span>Draw date</span>"
        "<input type='date' name='draw_date' required></label>"
        "<label class='field'><span>Price per ticket (baht)</span>"
        "<input type='number' name='price' step='0.01' min='0.01' value='80' required></label>"
        "<label class='field'><span>Quantity</span>"
        "<input type='number' name='quantity' min='1' value='1' required></label>"
        "<div class='form-actions'><button class='btn' type='submit'>Add ticket</button></div>"
        "</form></section>"
        "<section class='card'><h2>Recorded tickets</h2>");

    if (n_tickets == 0) {
        add("<p class='empty'>No tickets yet.</p>");
    } else {
        add("<div class='table-wrap'><table class='data'><thead><tr>"
            "<th>ID</th><th>Number</th><th>Draw date</th>"
            "<th class='num'>Price</th><th class='num'>Qty</th></tr></thead><tbody>");
        for (int i = 0; i < n_tickets; i++) {
            add("<tr><td>%d</td><td class='date'>%s</td><td class='date'>%s</td>"
                "<td class='num'>%.2f</td><td class='num'>%d</td></tr>",
                tickets[i].id, tickets[i].number, tickets[i].draw_date,
                tickets[i].price, tickets[i].quantity);
        }
        add("</tbody></table></div>");
    }
    add("</section>");
    add_foot();
}

static void build_404(void)
{
    add_head("Not found");
    add("<div class='page-title'><h1>404</h1>"
        "<p class='lead'>Page not found.</p></div>");
    add_foot();
}

/* ------------------------------------------------------------------ */
/* Request handling helpers                                            */
/* ------------------------------------------------------------------ */

static void send_all(sock_t c, const char *data, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        int n = send(c, data + sent, (int)(len - sent), 0);
        if (n <= 0) {
            return;
        }
        sent += (size_t)n;
    }
}

/* Sends public/style.css. Returns 0 on success, -1 if it cannot be read. */
static int send_css(sock_t client)
{
    FILE *fp = fopen(CSS_FILE, "rb");
    if (fp == NULL) {
        return -1;
    }
    static char css[65536];
    size_t len = fread(css, 1, sizeof(css), fp);
    fclose(fp);

    char head[256];
    int hl = snprintf(head, sizeof(head),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/css; charset=utf-8\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n", len);
    send_all(client, head, (size_t)hl);
    send_all(client, css, len);
    return 0;
}

/* Reads a full request, including the body of a POST. Returns bytes read. */
static int read_request(sock_t c, char *buf, size_t size)
{
    size_t got = 0;
    while (got < size - 1) {
        int n = recv(c, buf + got, (int)(size - 1 - got), 0);
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
        buf[got] = '\0';

        char *end = strstr(buf, "\r\n\r\n");
        if (end != NULL) {
            size_t head_len = (size_t)(end + 4 - buf);
            long   cl = 0;
            const char *p = strstr(buf, "Content-Length:");
            if (p == NULL) p = strstr(buf, "content-length:");
            if (p != NULL) cl = strtol(p + 15, NULL, 10);
            if (got >= head_len + (size_t)cl) {
                break;
            }
        }
    }
    buf[got] = '\0';
    return (int)got;
}

/* Finds key in "a=1&b=2", URL-decodes the value into out. */
static int form_get(const char *body, const char *key, char *out, size_t size)
{
    size_t klen = strlen(key);
    const char *p = body;
    while (*p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            p += klen + 1;
            size_t i = 0;
            while (*p && *p != '&') {
                char c = *p;
                if (c == '+') {
                    c = ' ';
                } else if (c == '%' && isxdigit((unsigned char)p[1])
                                    && isxdigit((unsigned char)p[2])) {
                    char h[3] = { p[1], p[2], '\0' };
                    c = (char)strtol(h, NULL, 16);
                    p += 2;
                }
                if (i + 1 < size) out[i++] = c;
                p++;
            }
            out[i] = '\0';
            return 1;
        }
        while (*p && *p != '&') p++;
        if (*p == '&') p++;
    }
    return 0;
}

/* Returns 1 if s looks like YYYY-MM-DD. */
static int valid_date(const char *s)
{
    if (strlen(s) != 10) return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (s[i] != '-') return 0;
        } else if (!isdigit((unsigned char)s[i])) {
            return 0;
        }
    }
    return 1;
}

/* Validates the form body and appends a ticket. Returns NULL on success,
 * otherwise an error message. */
static const char *add_ticket_from_form(const char *body)
{
    char num[16], date[16], price_s[32], qty_s[16];
    if (!form_get(body, "number", num, sizeof(num)) ||
        !form_get(body, "draw_date", date, sizeof(date)) ||
        !form_get(body, "price", price_s, sizeof(price_s)) ||
        !form_get(body, "quantity", qty_s, sizeof(qty_s))) {
        return "Missing field.";
    }

    if (strlen(num) != 6) return "Ticket number must be exactly 6 digits.";
    for (int i = 0; i < 6; i++) {
        if (!isdigit((unsigned char)num[i])) return "Ticket number must be exactly 6 digits.";
    }

    if (!valid_date(date)) return "Draw date must look like 2026-12-01.";

    char *end;
    double price = strtod(price_s, &end);
    if (*end != '\0' || price <= 0 || price > 1000000) return "Price must be a positive number.";

    long qty = strtol(qty_s, &end, 10);
    if (*end != '\0' || qty < 1 || qty > 10000) return "Quantity must be between 1 and 10000.";

    if (n_tickets >= MAX_TICKETS) return "Ticket list is full.";

    ticket_t t;
    t.id = 1;
    for (int i = 0; i < n_tickets; i++) {
        if (tickets[i].id >= t.id) t.id = tickets[i].id + 1;
    }
    strcpy(t.number, num);
    strcpy(t.draw_date, date);
    t.price     = price;
    t.quantity  = (int)qty;
    t.prize_won = 0.0;

    if (ticket_append(TICKET_FILE, &t) != 0) return "Could not write data/tickets.csv.";
    tickets[n_tickets++] = t;
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Report data for the discrete math report (printed at startup)       */
/* ------------------------------------------------------------------ */

static void print_report(void)
{
    printf("\n=== REPORT DATA (2-digit) ===\n");
    printf("n = %d numbers, p = 1/100\n\n", stats2.total);

    printf("Adjacency matrix (row = tens digit, column = units digit)\n    ");
    for (int b = 0; b < 10; b++) printf("%3d", b);
    printf("\n");
    for (int a = 0; a < 10; a++) {
        printf("%2d |", a);
        for (int b = 0; b < 10; b++) printf("%3d", stats2.edges[a][b]);
        printf("\n");
    }

    printf("\ndigit  out  in   expected  P(out>=)  P(in>=)\n");
    int so = 0, si = 0;
    for (int i = 0; i < 10; i++) {
        printf("  %d    %2d   %2d    %.1f      %.3f     %.3f\n",
               i, stats2.out_deg[i], stats2.in_deg[i], stats2.exp_deg,
               stats2.out_tail[i], stats2.in_tail[i]);
        so += stats2.out_deg[i];
        si += stats2.in_deg[i];
    }
    printf("sum out=%d  sum in=%d  n=%d\n", so, si, stats2.total);
    printf("strongly connected: %d, weakly connected: %d\n",
           stats2.strongly_connected, stats2.weakly_connected);

    printf("\nBinomial comparison, 2-digit (n=%d, p=1/100)\n", stats2.total);
    for (int k = 0; k <= ANALYSIS_MAX_FREQ; k++)
        printf("  k=%d  observed=%d  expected=%.2f\n", k, stats2.obs_freq[k], stats2.exp_freq[k]);

    printf("\nBinomial comparison, 3-digit (n=%d, p=1/1000)\n", stats3.total);
    for (int k = 0; k <= ANALYSIS_MAX_FREQ; k++)
        printf("  k=%d  observed=%d  expected=%.2f\n", k, stats3.obs_freq[k], stats3.exp_freq[k]);
    printf("=== END ===\n\n");
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

int main(void)
{
    int n = storage_load_draws("data/draws.csv", draws, MAX_DRAWS);
    if (n < 0) {
        printf("Cannot open data/draws.csv (run from the project root)\n");
        return 1;
    }
    analysis_compute(draws, n, 2, &stats2);
    analysis_compute(draws, n, 3, &stats3);
    n_tickets = ticket_load(TICKET_FILE, tickets, MAX_TICKETS);
    print_report();

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("WSAStartup failed\n");
        return 1;
    }
#endif

    sock_t server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == SOCK_INVALID) {
        printf("socket failed\n");
        return 1;
    }

    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(PORT);

    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(server, 5) != 0) {
        printf("bind/listen failed (is port %d in use?)\n", PORT);
        return 1;
    }
    printf("Open http://localhost:%d in your browser (Ctrl+C to stop)\n", PORT);

    for (;;) {
        sock_t client = accept(server, NULL, NULL);
        if (client == SOCK_INVALID) {
            continue;
        }

        char req[4096];
        int  got = read_request(client, req, sizeof(req));
        if (got <= 0) {
            CLOSE_SOCKET(client);
            continue;
        }

        char method[8] = "", path[64] = "";
        sscanf(req, "%7s %63s", method, path);

        const char *body = strstr(req, "\r\n\r\n");
        body = (body != NULL) ? body + 4 : "";

        /* stylesheet */
        if (strcmp(path, "/style.css") == 0) {
            if (send_css(client) == 0) {
                CLOSE_SOCKET(client);
                continue;
            }
        }

        const char *status = "200 OK";

        if (strcmp(method, "POST") == 0 && strcmp(path, "/tickets/add") == 0) {
            const char *err = add_ticket_from_form(body);
            if (err == NULL) {
                const char *redirect =
                    "HTTP/1.1 303 See Other\r\nLocation: /tickets\r\n"
                    "Content-Length: 0\r\nConnection: close\r\n\r\n";
                send_all(client, redirect, strlen(redirect));
                CLOSE_SOCKET(client);
                continue;
            }
            status = "400 Bad Request";
            add_head("Error");
            add("<div class='alert alert-error'><h2>Could not add ticket</h2>"
                "<p>%s</p></div><p><a href='/tickets'>Back to My Tickets</a></p>", err);
            add_foot();
        }
        else if (strcmp(path, "/") == 0)         build_home(n);
        else if (strcmp(path, "/tickets") == 0)  build_tickets();
        else if (strcmp(path, "/draws") == 0)    build_draws(n);
        else if (strcmp(path, "/analysis") == 0) build_analysis(n);
        else { status = "404 Not Found";         build_404(); }

        char head[256];
        int hl = snprintf(head, sizeof(head),
            "HTTP/1.1 %s\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Content-Length: %zu\r\n"
            "Connection: close\r\n\r\n", status, page_len);

        send_all(client, head, (size_t)hl);
        send_all(client, page, page_len);
        CLOSE_SOCKET(client);
    }
}
