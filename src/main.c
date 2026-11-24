/*
 * main.c
 *
 * Purpose:  Serves the lottery number analysis page on port 8080.
 *           Loads data/draws.csv, runs analysis, builds one HTML page.
 *
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Depends on: storage.h, analysis.h, OS socket headers
 * Notes:    Temporary all-in-one server. Run from the project root.
 *           Every request gets the same page. Later this is split
 *           into server.c / http.c / router.c.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "ticket_store.h"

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

#define PORT       8080
#define MAX_DRAWS  60
#define PAGE_SIZE  65536

static draw_t  draws[MAX_DRAWS];
static stats_t stats2, stats3;
static char    page[PAGE_SIZE];
static size_t  page_len;

#define MAX_TICKETS 500
#define TICKET_FILE "data/tickets.csv"

static ticket_t tickets[MAX_TICKETS];
static int      n_tickets;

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

static void add_head(const char *title)
{
    page_len = 0;
    add("<!DOCTYPE html><html><head><meta charset='utf-8'><title>%s</title><style>"
        "body{font-family:sans-serif;max-width:760px;margin:0 auto;padding:0 1em 2em;color:#222}"
        "nav{background:#2e7d32;padding:10px;margin:0 -1em 1em}"
        "nav a{color:#fff;margin-right:16px;text-decoration:none;font-weight:bold}"
        "h2{margin-top:2em;border-bottom:2px solid #ddd}"
        "table{border-collapse:collapse;margin:1em 0}"
        "td,th{border:1px solid #ccc;padding:4px 10px;text-align:center}"
        ".row{display:flex;align-items:center;margin:3px 0}"
        ".lbl{width:50px;font-family:monospace}"
        ".bar{background:#2e7d32;height:18px;display:inline-block}"
        ".val{margin-left:8px}"
        ".grid td{width:34px;height:28px;padding:0}"
        ".verdict{background:#f1f8e9;padding:10px;border-left:4px solid #2e7d32}"
        "</style></head><body>"
        "<nav><a href='/'>Home</a><a href='/tickets'>My Tickets</a><a href='/draws'>Draw Results</a>"
        "<a href='/analysis'>Number Analysis</a></nav>", title);
}

/* Top-10 bar chart for one stats_t. */
static void add_chart(const stats_t *s)
{
    int nums[10], cnts[10];
    int k = analysis_top(s, 10, nums, cnts);

    add("<div class='chart'>");
    for (int i = 0; i < k; i++) {
        add("<div class='row'><span class='lbl'>%0*d</span>"
            "<span class='bar' style='width:%d%%'></span>"
            "<span class='val'>%d</span></div>",
            s->digits, nums[i], cnts[i] * 100 / cnts[0], cnts[i]);
    }
    add("</div>");
}

/* "Random or not?" table plus a plain-words verdict. */
static void add_chance(const stats_t *s)
{
    add("<p>%d winning numbers counted. Each of the %d possible numbers "
        "has a 1 in %d chance every time.</p>", s->total, s->space, s->space);
    add("<table><tr><th>Times a number appeared</th><th>Observed</th>"
        "<th>Expected by chance</th></tr>");
    for (int k = 0; k <= ANALYSIS_MAX_FREQ; k++) {
        add("<tr><td>%d%s</td><td>%d</td><td>%.1f</td></tr>",
            k, k == ANALYSIS_MAX_FREQ ? " or more" : "",
            s->obs_freq[k], s->exp_freq[k]);
    }
    add("</table>");

    int unusual = 0;
    for (int v = 0; v < s->space; v++) {
        if (s->count[v] > 0 &&
            analysis_binomial_tail(s->total, s->count[v], s->p) < 0.05) {
            unusual++;
        }
    }
    add("<p class='verdict'>%d of %d numbers appeared more often than chance "
        "usually allows. %s</p>", unusual, s->space,
        unusual * 10 <= s->space
            ? "That is within what random draws produce: no number is favored."
            : "That is more than expected, so the results differ from chance.");
}

/* 10x10 grid: row = tens digit, column = units digit, cell = times won. */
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
            add("<td style='background:rgba(46,125,50,%.2f)'>%d</td>",
                c ? 0.25 + 0.75 * c / max : 0.0, c);
        }
        add("</tr>");
    }
    add("</table>");
}

static void build_home(int n_draws)
{
    add_head("Lottery Tracker");
    add("<h1>Thai Lottery Tracker</h1>"
        "<p>Track your lottery purchases and study past draw results.</p>"
        "<p>Draws on record: <b>%d</b> (past 12 months)</p>"
        "<ul><li><a href='/tickets'>My Tickets</a>: record the tickets you bought</li>"
        "<li><a href='/draws'>Draw Results</a>: the winning numbers we collected</li>"
        "<li><a href='/analysis'>Number Analysis</a>: do winning numbers differ from chance?</li></ul>"
        "</body></html>", n_draws);
}

static void build_draws(int n_draws)
{
    add_head("Draw Results");
    add("<h1>Draw Results</h1><table><tr><th>Date</th><th>Back 2</th>"
        "<th>Front 3</th><th>Back 3</th></tr>");
    for (int d = 0; d < n_draws; d++) {
        char b2[16] = "", f3[32] = "", b3[32] = "";
        for (int w = 0; w < draws[d].count; w++) {
            const winner_t *x = &draws[d].winners[w];
            if (x->type == PRIZE_BACK2)       snprintf(b2, sizeof(b2), "%s", x->number);
            else if (x->type == PRIZE_FRONT3) snprintf(f3 + strlen(f3), sizeof(f3) - strlen(f3), "%s ", x->number);
            else if (x->type == PRIZE_BACK3)  snprintf(b3 + strlen(b3), sizeof(b3) - strlen(b3), "%s ", x->number);
        }
        add("<tr><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>",
            draws[d].draw_date, b2, f3, b3);
    }
    add("</table></body></html>");
}

static void build_analysis(int n_draws)
{
    add_head("Number Analysis");
    add("<h1>Number Analysis: Do Winning Numbers Follow a Pattern?</h1>"
        "<p>Based on %d draws from the past 12 months.</p>", n_draws);
    add("<h2>Most frequent 2-digit numbers (back 2)</h2>");
    add_chart(&stats2);
    add("<h2>Most frequent 3-digit numbers (front 3 and back 3)</h2>");
    add_chart(&stats3);
    add("<h2>Winning 2-digit endings map</h2>"
        "<p>Rows: first digit. Columns: second digit. Darker cells won more often.</p>");
    add_grid(&stats2);
    add("<h2>Is it random? 2-digit numbers</h2>");
    add_chance(&stats2);
    add("<h2>Is it random? 3-digit numbers</h2>");
    add_chance(&stats3);
    add("<p><small>Past results do not predict future draws.</small></p></body></html>");
}

static void build_404(void)
{
    add_head("Not found");
    add("<h1>404</h1><p>Page not found.</p></body></html>");
}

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
        if (i == 4 || i == 7) { if (s[i] != '-') return 0; }
        else if (!isdigit((unsigned char)s[i])) return 0;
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
    for (int i = 0; i < 6; i++)
        if (!isdigit((unsigned char)num[i])) return "Ticket number must be exactly 6 digits.";

    if (!valid_date(date)) return "Draw date must look like 2026-12-01.";

    char *end;
    double price = strtod(price_s, &end);
    if (*end != '\0' || price <= 0 || price > 1000000) return "Price must be a positive number.";

    long qty = strtol(qty_s, &end, 10);
    if (*end != '\0' || qty < 1 || qty > 10000) return "Quantity must be between 1 and 10000.";

    if (n_tickets >= MAX_TICKETS) return "Ticket list is full.";

    ticket_t t;
    t.id = 1;
    for (int i = 0; i < n_tickets; i++)
        if (tickets[i].id >= t.id) t.id = tickets[i].id + 1;
    strcpy(t.number, num);
    strcpy(t.draw_date, date);
    t.price     = price;
    t.quantity  = (int)qty;
    t.prize_won = 0.0;

    if (ticket_append(TICKET_FILE, &t) != 0) return "Could not write data/tickets.csv.";
    tickets[n_tickets++] = t;
    return NULL;
}

static void build_tickets(void)
{
    add_head("My Tickets");
    add("<h1>My Tickets</h1>"
        "<form method='POST' action='/tickets/add'>"
        "<p>Ticket number (6 digits): <input name='number' maxlength='6' pattern='[0-9]{6}' required></p>"
        "<p>Draw date: <input type='date' name='draw_date' required></p>"
        "<p>Price per ticket (baht): <input type='number' name='price' step='0.01' min='0.01' value='80' required></p>"
        "<p>Quantity: <input type='number' name='quantity' min='1' value='1' required></p>"
        "<p><button type='submit'>Add ticket</button></p></form>"
        "<h2>Recorded tickets</h2>");

    if (n_tickets == 0) {
        add("<p>No tickets yet.</p>");
    } else {
        add("<table><tr><th>ID</th><th>Number</th><th>Draw date</th>"
            "<th>Price</th><th>Qty</th></tr>");
        for (int i = 0; i < n_tickets; i++) {
            add("<tr><td>%d</td><td>%s</td><td>%s</td><td>%.2f</td><td>%d</td></tr>",
                tickets[i].id, tickets[i].number, tickets[i].draw_date,
                tickets[i].price, tickets[i].quantity);
        }
        add("</table>");
    }
    add("</body></html>");
}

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
            add("<h1>Could not add ticket</h1><p>%s</p>"
                "<p><a href='/tickets'>Back</a></p></body></html>", err);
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
