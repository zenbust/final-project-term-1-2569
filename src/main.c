/*
 * main.c
 *
 * Purpose:  Serves the Lottery Tracker web app on port 8080.
 *           Loads data/draws.csv and data/tickets.csv, builds each page.
 *
 *           Pages:  /          Home
 *                   /tickets   My Tickets      (objective A, 3.1, 3.2)
 *                   /money     Money           (objective B, 3.3, 3.4)
 *                   /draws     Draw Results    (objective C, check a number)
 *                   /analysis  Number Analysis
 *                   /invest    vs. Investing   (objective D, 3.5)
 *
 * Author:   Your Name
 * Created:  2026-11-24
 *
 * Depends on: storage.h, analysis.h, prize_check.h, money.h,
 *             benchmark.h, ticket_store.h, guilloche.h, OS socket headers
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
#include "guilloche.h"
#include "prize_check.h"
#include "money.h"
#include "benchmark.h"

#define PATTERN_TICKET 112569L    /* CPE111, year 2569: seed for the rosette */
#define PATTERN_SIZE   (192 * 1024)

static char pattern_svg[PATTERN_SIZE];
static int  pattern_len = -1;

#define PORT       8080
#define MAX_DRAWS  60
#define PAGE_SIZE  262144   /* 500 tickets x ~240 bytes of row markup fits */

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

static int  form_get(const char *body, const char *key, char *out, size_t size);
static void add_baht(double v, int show_sign);

/* One nav link; marked active when key matches the current page. */
static void add_nav_link(const char *href, const char *key,
                         const char *label, const char *active)
{
    add("<a href='%s'%s>%s</a>", href,
        strcmp(key, active) == 0 ? " class='active' aria-current='page'" : "",
        label);
}

/* Page start: <head>, top bar with navigation, opens <main>.
 * active: "home", "tickets", "money", "draws", "analysis", "invest"
 *         or "" for none. */
static void add_head(const char *title, const char *active)
{
    page_len = 0;
    add("<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width, initial-scale=1'>"
        "<meta name='color-scheme' content='only light'>"
        "<title>%s · Lottery Tracker</title>"
        "<link rel='stylesheet' href='/style.css'></head><body>"
        "<header class='topbar'><div class='topbar-inner'>"
        "<a class='brand' href='/'><span class='brand-mark'>฿</span>"
        "<span>Lottery Tracker</span></a><nav class='nav'>", title);
    add_nav_link("/",         "home",     "Home",            active);
    add_nav_link("/tickets",  "tickets",  "My Tickets",      active);
    add_nav_link("/money",    "money",    "Money",           active);
    add_nav_link("/draws",    "draws",    "Draw Results",    active);
    add_nav_link("/analysis", "analysis", "Number Analysis", active);
    add_nav_link("/invest",   "invest",   "vs. Investing",   active);
    add("</nav></div></header><main class='container'>");
}

/* Page end: closes <main>, footer, document. */
static void add_foot(void)
{
    add("</main><footer class='footer'>CPE111 Term Project · "
        "Government Lottery Tracking Program<br>"
        "Past results do not predict future draws. Play responsibly.</footer>"
        "</body></html>");
}

/* Appends one character, HTML-escaped. */
static void add_esc_char(char ch)
{
    switch (ch) {
        case '&':  add("&amp;");  break;
        case '<':  add("&lt;");   break;
        case '>':  add("&gt;");   break;
        case '"':  add("&quot;"); break;
        case '\'': add("&#39;");  break;
        default:   add("%c", ch); break;
    }
}

/* Appends text from a data file, HTML-escaped so it can't break the page. */
static void add_esc(const char *s)
{
    for (; *s; s++) {
        add_esc_char(*s);
    }
}

/* A number drawn as separate digit boxes, like a printed ticket. */
static void add_digits(const char *num)
{
    add("<span class='digits'>");
    for (const char *p = num; *p; p++) {
        add("<span>");
        add_esc_char(*p);
        add("</span>");
    }
    add("</span>");
}

/* Page title block with a short lead sentence. */
static void add_page_title(const char *title, const char *lead)
{
    add("<div class='page-title'><h1>%s</h1><p class='lead'>%s</p></div>",
        title, lead);
}

/* Top-10 bar chart for one stats_t. */
static void add_chart(const stats_t *s)
{
    int nums[10], cnts[10];
    int k = analysis_top(s, 10, nums, cnts);

    if (k == 0) {
        add("<p class='muted'>No numbers to show yet.</p>");
        return;
    }
    add("<div class='chart'>");
    for (int i = 0; i < k; i++) {
        add("<div class='row'><span class='lbl'>%0*d</span>"
            "<span class='track'><span class='bar' style='width:%d%%'></span></span>"
            "<span class='val'>%d</span></div>",
            s->digits, nums[i], cnts[i] * 100 / cnts[0], cnts[i]);
    }
    add("</div>");
}

/* "Random or not?" table plus a plain-words verdict. */
static void add_chance(const stats_t *s)
{
    add("<p class='muted'>%d winning numbers counted. Each of the %d possible "
        "numbers has a 1 in %d chance every time.</p>", s->total, s->space, s->space);
    add("<div class='table-wrap'><table class='data'><thead><tr>"
        "<th>Times a number appeared</th><th>Observed</th>"
        "<th>Expected by chance</th></tr></thead><tbody>");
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
    int random_ok = unusual * 10 <= s->space;
    add("<div class='verdict %s'><strong>%s</strong> %d of %d numbers appeared "
        "more often than chance usually allows. %s</div>",
        random_ok ? "verdict-ok" : "verdict-warn",
        random_ok ? "Looks random." : "Differs from chance.",
        unusual, s->space,
        random_ok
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

    add("<div class='table-wrap'><table class='grid'><tr><th></th>");
    for (int b = 0; b < 10; b++) add("<th>%d</th>", b);
    add("</tr>");
    for (int a = 0; a < 10; a++) {
        add("<tr><th>%d</th>", a);
        for (int b = 0; b < 10; b++) {
            int    c     = s->edges[a][b];
            double alpha = c ? 0.25 + 0.75 * c / max : 0.0;
            add("<td class='heat%s' style='background:rgba(27,94,32,%.2f)' "
                "title='%d%d: %d time%s'>%d</td>",
                c == 0 ? " zero" : (alpha > 0.55 ? " hot" : ""),
                alpha, a, b, c, c == 1 ? "" : "s", c);
        }
        add("</tr>");
    }
    add("</table></div>");
}

static void build_home(int n_draws)
{
    const char *latest = NULL;   /* dates are YYYY-MM-DD, so strcmp orders them */
    for (int d = 0; d < n_draws; d++) {
        if (latest == NULL || strcmp(draws[d].draw_date, latest) > 0) {
            latest = draws[d].draw_date;
        }
    }
    if (latest == NULL) latest = "–";

    add_head("Home", "home");
    add("<section class='hero'>"
        "<div class='hero-text'><p class='eyebrow'>CPE111 · Semester 1/2569</p>"
        "<h1>Thai Lottery Tracker</h1>"
        "<p>Record the tickets you buy and see what past draws really look like. "
        "Small purchases add up. Clear numbers help you decide.</p>"
        "<div class='hero-actions'><a class='btn btn-gold' href='/tickets'>Record a ticket</a>"
        "<a class='btn btn-ghost' href='/analysis'>See the analysis</a></div></div>"
        "<p class='serial' title='The rosette behind this panel is drawn by the C "
        "server from this number'>No. %06ld</p></section>", PATTERN_TICKET);

    add("<div class='card-grid stats'>"
        "<div class='card stat'><span class='stat-label'>Draws on record</span>"
        "<span class='stat-value'>%d</span><span class='stat-note'>past 12 months</span></div>"
        "<div class='card stat'><span class='stat-label'>Tickets recorded</span>"
        "<span class='stat-value'>%d</span><span class='stat-note'>saved in data/tickets.csv</span></div>"
        "<div class='card stat'><span class='stat-label'>Latest draw</span>"
        "<span class='stat-value stat-date'>", n_draws, n_tickets);
    add_esc(latest);
    add("</span><span class='stat-note'>most recent result loaded</span></div></div>");

    add("<h2 class='section-title'>Where to next</h2><div class='card-grid'>"
        "<a class='card link-card' href='/tickets'><span class='step'>01</span>"
        "<h3>My Tickets</h3><p>Record the tickets you bought: number, draw date, price and quantity.</p>"
        "<span class='go'>Open →</span></a>"
        "<a class='card link-card' href='/draws'><span class='step'>02</span>"
        "<h3>Draw Results</h3><p>The winning 2- and 3-digit numbers we collected for each draw.</p>"
        "<span class='go'>Open →</span></a>"
        "<a class='card link-card' href='/analysis'><span class='step'>03</span>"
        "<h3>Number Analysis</h3><p>Do winning numbers follow a pattern, or is it pure chance?</p>"
        "<span class='go'>Open →</span></a>"
        "<a class='card link-card' href='/money'><span class='step'>04</span>"
        "<h3>Money</h3><p>Total spent against total won, your net result and ROI, month by month.</p>"
        "<span class='go'>Open →</span></a>"
        "<a class='card link-card' href='/invest'><span class='step'>05</span>"
        "<h3>vs. Investing</h3><p>What the same money would be worth today in a stock index.</p>"
        "<span class='go'>Open →</span></a></div>");
    add_foot();
}

/* All winning numbers of one prize type in a draw, as digit boxes. */
static void add_prize_cell(const draw_t *d, prize_type_t type)
{
    add("<td><div class='digit-list'>");
    int any = 0;
    for (int w = 0; w < d->count; w++) {
        if (d->winners[w].type == type) {
            add_digits(d->winners[w].number);
            any = 1;
        }
    }
    if (!any) add("<span class='muted'>–</span>");
    add("</div></td>");
}

/* "Check a number" card on the Draw Results page (objective C).
 * query holds number=...&date=... when the form was sent. */
static void add_check_form(int n_draws, const char *query)
{
    char num[16] = "", date[16] = "";
    form_get(query, "number", num, sizeof(num));
    form_get(query, "date", date, sizeof(date));

    add("<section class='card check-card'><h2>Check a number</h2>"
        "<form class='form-grid' method='GET' action='/draws'>"
        "<label class='field'><span>Ticket number</span>"
        "<input class='ticket-input' name='number' maxlength='6' pattern='[0-9]{6}' "
        "inputmode='numeric' placeholder='123456' required value='");
    add_esc(num);
    add("'></label><label class='field'><span>Draw</span><select name='date'>");
    for (int d = 0; d < n_draws; d++) {
        add("<option%s>", strcmp(draws[d].draw_date, date) == 0 ? " selected" : "");
        add_esc(draws[d].draw_date);
        add("</option>");
    }
    add("</select></label><div class='form-actions'>"
        "<button class='btn' type='submit'>Check</button></div></form>");

    if (num[0] != '\0') {
        int ok = strlen(num) == 6;
        for (int i = 0; ok && i < 6; i++) ok = isdigit((unsigned char)num[i]);

        prize_hit_t hits[PRIZE_MAX_HITS];
        int nh = ok ? prize_check_detail(num, date, draws, n_draws, hits, PRIZE_MAX_HITS) : 0;

        if (!ok) {
            add("<div class='alert alert-error'><p>Ticket number must be exactly 6 digits.</p></div>");
        } else if (nh < 0) {
            add("<div class='alert alert-error'><p>No results loaded for that draw.</p></div>");
        } else if (nh == 0) {
            add("<div class='check-result none'>");
            add_digits(num);
            add("<p>No prize on ");
            add_esc(date);
            add(".</p></div>");
        } else {
            double total = 0.0;
            add("<div class='check-result won'>");
            add_digits(num);
            add("<p><strong>Winner on ");
            add_esc(date);
            add("!</strong></p><ul>");
            for (int i = 0; i < nh; i++) {
                add("<li>%s <b>", hits[i].name);
                add_baht(hits[i].amount, 0);
                add("</b></li>");
                total += hits[i].amount;
            }
            add("</ul><p>Total per ticket <b>");
            add_baht(total, 0);
            add("</b></p></div>");
        }
    }
    add("</section>");
}

static void build_draws(int n_draws, const char *query)
{
    add_head("Draw Results", "draws");
    add_page_title("Draw Results",
                   "Winning numbers collected from past government lottery draws.");
    if (n_draws > 0) add_check_form(n_draws, query);
    add("<div class='card'>");
    if (n_draws == 0) {
        add("<p class='empty'>No draws loaded. Add rows to data/draws.csv.</p>");
    } else {
        add("<div class='table-wrap'><table class='data'><thead><tr><th>Draw date</th>"
            "<th>1st prize</th><th>Back 2</th><th>Front 3</th><th>Back 3</th>"
            "</tr></thead><tbody>");
        for (int d = 0; d < n_draws; d++) {
            add("<tr><td class='date'>");
            add_esc(draws[d].draw_date);
            add("</td>");
            add_prize_cell(&draws[d], PRIZE_FIRST);
            add_prize_cell(&draws[d], PRIZE_BACK2);
            add_prize_cell(&draws[d], PRIZE_FRONT3);
            add_prize_cell(&draws[d], PRIZE_BACK3);
            add("</tr>");
        }
        add("</tbody></table></div>");
    }
    add("</div>");
    add_foot();
}

static void build_analysis(int n_draws)
{
    add_head("Number Analysis", "analysis");
    add("<div class='page-title'><h1>Number Analysis</h1>"
        "<p class='lead'>Do winning numbers follow a pattern? "
        "Based on <b>%d</b> draws from the past 12 months.</p></div>", n_draws);

    add("<div class='card-grid two'>"
        "<section class='card'><h2>Top 2-digit numbers</h2>"
        "<p class='muted'>Back 2 prize, most frequent first.</p>");
    add_chart(&stats2);
    add("</section><section class='card'><h2>Top 3-digit numbers</h2>"
        "<p class='muted'>Front 3 and back 3 prizes combined.</p>");
    add_chart(&stats3);
    add("</section></div>");

    add("<section class='card'><h2>Winning 2-digit endings map</h2>"
        "<p class='muted'>Rows: first digit. Columns: second digit. "
        "Darker cells won more often.</p>");
    add_grid(&stats2);
    add("</section>");

    add("<div class='card-grid two'><section class='card'><h2>Is it random? 2-digit</h2>");
    add_chance(&stats2);
    add("</section><section class='card'><h2>Is it random? 3-digit</h2>");
    add_chance(&stats3);
    add("</section></div>");
    add_foot();
}

static void build_404(void)
{
    add_head("Not found", "");
    add("<div class='card center'><p class='big'>404</p>"
        "<p>We couldn't find that page.</p>"
        "<a class='btn' href='/'>Back to Home</a></div>");
    add_foot();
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

#define MAX_STATIC_FILE (1024 * 1024)

/* Sends a file from disk with the given content type, or a 404 if it
 * cannot be read. Read on every request so CSS edits show on refresh.
 * The whole file is read first, so Content-Length always matches what
 * is sent, even if the file is being saved at the same moment. */
static void send_file(sock_t c, const char *path, const char *ctype)
{
    static char data[MAX_STATIC_FILE];
    size_t len = 0;
    int    ok  = 0;

    FILE *f = fopen(path, "rb");
    if (f != NULL) {
        len = fread(data, 1, sizeof(data), f);
        ok  = !ferror(f) && feof(f);       /* whole file read, not too big */
        fclose(f);
    }
    if (!ok) {
        const char *nf = "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n"
                         "Content-Length: 9\r\nConnection: close\r\n\r\nNot found";
        send_all(c, nf, strlen(nf));
        return;
    }

    char head[256];
    int hl = snprintf(head, sizeof(head),
        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-cache\r\nConnection: close\r\n\r\n", ctype, len);
    send_all(c, head, (size_t)hl);
    send_all(c, data, len);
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

/* Appends an amount of baht with thousands separators, e.g. 6,000,000.00.
 * show_sign: 1 = always print + or − in front, 0 = only for negatives. */
static void add_baht(double v, int show_sign)
{
    char digits[32];
    snprintf(digits, sizeof(digits), "%.2f", v < 0 ? -v : v);

    char  *dot  = strchr(digits, '.');
    size_t ilen = (size_t)(dot - digits);

    if (v < 0 && v <= -0.005)  add("&minus;");
    else if (show_sign)        add("+");
    add("฿");
    for (size_t i = 0; i < ilen; i++) {
        add("%c", digits[i]);
        size_t left = ilen - i - 1;
        if (left > 0 && left % 3 == 0) add(",");
    }
    add("%s", dot);
}

/* Spending summary for the My Tickets page (proposal 3.3 and 3.4).
 * The numbers come from money_totals() in money.c. */
static void add_ticket_summary(int n_draws)
{
    money_totals_t m;
    money_totals(tickets, n_tickets, draws, n_draws, &m);

    add("<aside class='summary'><section class='card ledger'>"
        "<h2>Money summary</h2>"
        "<dl><div class='ledger-row'><dt>Total spent</dt><dd>");
    add_baht(m.spent, 0);
    add("</dd></div><div class='ledger-row'><dt>Prizes won</dt><dd>");
    add_baht(m.won, 0);
    add("</dd></div></dl>"
        "<div class='net %s'><span class='net-label'>Net result</span>"
        "<span class='net-value'>", m.net < -0.005 ? "loss" : "gain");
    add_baht(m.net, 1);
    add("</span>");
    if (m.spent > 0) {
        add("<span class='net-roi'>ROI %s%.1f%%</span>",
            m.roi < -0.05 ? "&minus;" : "+", m.roi < 0 ? -m.roi : m.roi);
    }
    add("</div>");

    add("<ul class='ledger-notes'>"
        "<li><b>%d</b> of %d ticket record%s checked, <b>%d</b> won a prize</li>",
        m.checked, m.records, m.records == 1 ? "" : "s", m.winners);
    if (m.pending > 0) {
        add("<li><b>%d</b> waiting for results (draw not loaded yet)</li>", m.pending);
    }
    add("</ul>");
    if (m.net < -0.005) {
        add("<p class='ledger-tip'>Every ฿80 ticket pays back about ฿48 on average "
            "over the long run. The rest is the cost of playing.</p>");
    }
    add("<p class='ledger-links'><a href='/money'>Month by month →</a>"
        "<a href='/invest'>Compare with investing →</a></p>");
    add("</section></aside>");
}

/* "Won ฿2,000" plus the names of the prizes, e.g. "Back 3 + Back 2". */
static void add_win_result(const prize_hit_t *hits, int n_hits, int quantity)
{
    double per_ticket = 0.0;
    for (int i = 0; i < n_hits; i++) per_ticket += hits[i].amount;

    add("<span class='result won'>Won ");
    add_baht(per_ticket * quantity, 0);
    add("</span><span class='prize-names'>");
    for (int i = 0; i < n_hits; i++) {
        add("%s%s", i > 0 ? " + " : "", hits[i].name);
    }
    add("</span>");
}

static void build_tickets(int n_draws)
{
    add_head("My Tickets", "tickets");
    add_page_title("My Tickets",
                   "Write down every ticket you buy, so the small amounts don't go unnoticed.");

    add("<div class='tickets-layout'>");
    add_ticket_summary(n_draws);
    add("<div class='tickets-main'>");

    add("<section class='card'><h2>Add a ticket</h2>"
        "<form class='form-grid' method='POST' action='/tickets/add'>"
        "<label class='field'><span>Ticket number</span>"
        "<input class='ticket-input' name='number' maxlength='6' pattern='[0-9]{6}' "
        "inputmode='numeric' placeholder='123456' required>"
        "<small class='hint'>Exactly 6 digits</small></label>"
        "<label class='field'><span>Draw date</span>"
        "<input type='date' name='draw_date' required>"
        "<small class='hint'>The draw this ticket is for</small></label>"
        "<label class='field'><span>Price per ticket (฿)</span>"
        "<input type='number' name='price' step='0.01' min='0.01' value='80' required>"
        "<small class='hint'>Official price is 80 baht</small></label>"
        "<label class='field'><span>Quantity</span>"
        "<input type='number' name='quantity' min='1' value='1' required>"
        "<small class='hint'>Tickets with this number</small></label>"
        "<div class='form-actions'><button class='btn' type='submit'>Add ticket</button></div>"
        "</form></section>");

    add("<section class='card'><h2>Recorded tickets <span class='badge'>%d</span></h2>",
        n_tickets);
    if (n_tickets == 0) {
        add("<p class='empty'>No tickets yet. Add your first one above.</p>");
    } else {
        add("<div class='table-wrap'><table class='data'><thead><tr><th>#</th>"
            "<th>Number</th><th>Draw date</th><th class='num'>Price (฿)</th>"
            "<th class='num'>Qty</th><th>Result</th></tr></thead><tbody>");
        for (int i = 0; i < n_tickets; i++) {
            add("<tr><td class='muted'>%d</td><td>", tickets[i].id);
            add_digits(tickets[i].number);
            add("</td><td class='date'>");
            add_esc(tickets[i].draw_date);
            add("</td><td class='num'>%.2f</td><td class='num'>%d</td><td>",
                tickets[i].price, tickets[i].quantity);

            prize_hit_t hits[PRIZE_MAX_HITS];
            int nh = prize_check_detail(tickets[i].number, tickets[i].draw_date,
                                        draws, n_draws, hits, PRIZE_MAX_HITS);
            if (nh < 0) {
                add("<span class='result pending'>Waiting for results</span>");
            } else if (nh > 0) {
                add_win_result(hits, nh, tickets[i].quantity);
            } else {
                add("<span class='result none'>No prize</span>");
            }
            add("</td></tr>");
        }
        add("</tbody></table></div>");
    }
    add("</section>");
    add("</div></div>");   /* .tickets-main, .tickets-layout */
    add_foot();
}

/* ===== Money page (objective B: proposal 3.3 and 3.4) ===== */

/* one big number in a ticket-stub card */
static void add_money_stat(const char *label, double v, int sign, const char *note,
                           const char *cls)
{
    add("<div class='card stat'><span class='stat-label'>%s</span>"
        "<span class='stat-value money %s'>", label, cls);
    add_baht(v, sign);
    add("</span><span class='stat-note'>%s</span></div>", note);
}

static void build_money(int n_draws)
{
    money_totals_t m;
    money_month_t  months[MONEY_MAX_MONTHS];

    money_totals(tickets, n_tickets, draws, n_draws, &m);
    int nm = money_by_month(tickets, n_tickets, draws, n_draws, months, MONEY_MAX_MONTHS);

    add_head("Money", "money");
    add_page_title("Money",
                   "Total spent against total won, and how it adds up over time.");

    if (n_tickets == 0) {
        add("<div class='card'><p class='empty'>No tickets yet. "
            "<a href='/tickets'>Record your first ticket</a>.</p></div>");
        add_foot();
        return;
    }

    char note[96];
    add("<div class='card-grid stats'>");
    snprintf(note, sizeof(note), "%d ticket%s in %d record%s",
             m.tickets, m.tickets == 1 ? "" : "s", m.records, m.records == 1 ? "" : "s");
    add_money_stat("Total spent", m.spent, 0, note, "");
    snprintf(note, sizeof(note), "%d of %d checked records won", m.winners, m.checked);
    add_money_stat("Total won", m.won, 0, note, "");
    add_money_stat("Net result", m.net, 1,
                   m.net < -0.005 ? "money lost overall" : "money gained overall",
                   m.net < -0.005 ? "loss" : "gain");
    add("<div class='card stat'><span class='stat-label'>Return on investment</span>"
        "<span class='stat-value money %s'>%s%.1f%%</span>"
        "<span class='stat-note'>net result ÷ total spent</span></div></div>",
        m.roi < -0.05 ? "loss" : "gain",
        m.roi < -0.05 ? "&minus;" : "+", m.roi < 0 ? -m.roi : m.roi);

    if (m.pending > 0) {
        add("<p class='muted'><b>%d</b> record%s still waiting for results: "
            "spent is counted, prizes are not yet.</p>",
            m.pending, m.pending == 1 ? " is" : "s are");
    }
    if (m.spent > 0) {
        add("<div class='verdict %s'><strong>For every ฿100 spent, ",
            m.net < -0.005 ? "verdict-warn" : "verdict-ok");
        add_baht(m.won / m.spent * 100.0, 0);
        add(" came back.</strong>");
        if (m.biggest_win > 0) {
            add("Biggest single win: ");
            add_baht(m.biggest_win, 0);
            add(".");
        } else {
            add("No prizes won yet.");
        }
        add("</div>");
    }

    /* month by month: spent vs won bars + running net */
    double top = 0.0;
    for (int i = 0; i < nm; i++) {
        if (months[i].spent > top) top = months[i].spent;
        if (months[i].won   > top) top = months[i].won;
    }
    add("<section class='card' style='margin-top:20px'><h2>Spent vs. won by month</h2>"
        "<p class='muted'>Grouped by draw date. <span class='key spent'></span> spent "
        "<span class='key won'></span> won</p>"
        "<div class='table-wrap'><table class='data'><thead><tr><th>Month</th>"
        "<th class='num'>Tickets</th><th class='num'>Spent</th><th class='num'>Won</th>"
        "<th class='num'>Net</th><th class='num'>Running total</th>"
        "<th class='duo-col'></th></tr></thead><tbody>");
    for (int i = 0; i < nm; i++) {
        double net = months[i].won - months[i].spent;
        add("<tr><td class='date'>%s</td><td class='num'>%d</td><td class='num'>",
            months[i].month, months[i].tickets);
        add_baht(months[i].spent, 0);
        add("</td><td class='num'>");
        add_baht(months[i].won, 0);
        add("</td><td class='num %s'>", net < -0.005 ? "neg" : "pos");
        add_baht(net, 1);
        add("</td><td class='num %s'>", months[i].running_net < -0.005 ? "neg" : "pos");
        add_baht(months[i].running_net, 1);
        add("</td><td class='duo-col'><div class='duo'>"
            "<span class='duo-bar spent' style='width:%.1f%%'></span>"
            "<span class='duo-bar won' style='width:%.1f%%'></span></div></td></tr>",
            top > 0 ? months[i].spent / top * 100.0 : 0.0,
            top > 0 ? months[i].won / top * 100.0 : 0.0);
    }
    add("</tbody></table></div></section>");
    add_foot();
}

/* ===== vs. Investing page (objective D: proposal 3.5) ===== */

typedef struct {
    const char *key;     /* used in the URL: /invest?index=key */
    const char *file;    /* price file in data/                */
    const char *name;    /* shown on the page                  */
    const char *symbol;  /* Yahoo Finance symbol to download    */
} index_info_t;

static const index_info_t INDEXES[] = {
    { "sp500", "data/sp500.csv", "S&amp;P 500", "^GSPC"  },
    { "set",   "data/set.csv",   "SET Index",   "^SET.BK" },
};
#define N_INDEXES ((int)(sizeof(INDEXES) / sizeof(INDEXES[0])))

static price_series_t prices;    /* large: kept static, not on the stack */

static void build_invest(int n_draws, const char *query)
{
    char key[16] = "";
    form_get(query, "index", key, sizeof(key));
    const index_info_t *ix = &INDEXES[0];
    for (int i = 0; i < N_INDEXES; i++) {
        if (strcmp(INDEXES[i].key, key) == 0) ix = &INDEXES[i];
    }

    add_head("vs. Investing", "invest");
    add_page_title("Lottery vs. Investing",
                   "What if every baht spent on tickets had bought a stock index instead?");

    add("<div class='index-tabs'>");
    for (int i = 0; i < N_INDEXES; i++) {
        add("<a href='/invest?index=%s'%s>%s</a>", INDEXES[i].key,
            &INDEXES[i] == ix ? " class='active'" : "", INDEXES[i].name);
    }
    add("</div>");

    int np = benchmark_load(ix->file, &prices);
    if (np <= 0) {
        add("<div class='card'><h2>Price file needed</h2>"
            "<p>To compare with the %s, put its daily prices in <code>%s</code>:</p><ol>"
            "<li>Open <b>finance.yahoo.com</b> and search for <code>%s</code>.</li>"
            "<li>Choose <b>Historical Data</b>, pick a period that covers your tickets, "
            "and download the CSV.</li>"
            "<li>Save it as <code>%s</code> and refresh this page.</li></ol>"
            "<p class='muted'>Any CSV with <code>date,close</code> columns "
            "(dates as YYYY-MM-DD) also works.</p></div>",
            ix->name, ix->file, ix->symbol, ix->file);
        add_foot();
        return;
    }
    if (n_tickets == 0) {
        add("<div class='card'><p class='empty'>No tickets yet. "
            "<a href='/tickets'>Record your first ticket</a>.</p></div>");
        add_foot();
        return;
    }

    money_totals_t m;
    bench_result_t b;
    money_totals(tickets, n_tickets, draws, n_draws, &m);
    benchmark_compare(tickets, n_tickets, &prices, &b);

    add("<p class='muted'>%d prices loaded from <code>%s</code>, ", np, ix->file);
    add_esc(prices.points[0].date);
    add(" to ");
    add_esc(b.end_date);
    add(".</p>");

    /* two ledgers side by side */
    add("<div class='card-grid two'>");
    for (int side = 0; side < 2; side++) {
        double in   = side == 0 ? m.spent : b.invested;
        double back = side == 0 ? m.won   : b.value;
        double net  = back - in;
        double roi  = money_roi(in, back);

        add("<section class='card ledger%s'><h2>%s</h2><dl>"
            "<div class='ledger-row'><dt>Money put in</dt><dd>",
            side == 0 ? "" : " ledger-index",
            side == 0 ? "Lottery tickets" : ix->name);
        add_baht(in, 0);
        add("</dd></div><div class='ledger-row'><dt>%s</dt><dd>",
            side == 0 ? "Prizes won" : "Worth today");
        add_baht(back, 0);
        add("</dd></div></dl><div class='net %s'><span class='net-label'>Net result</span>"
            "<span class='net-value'>", net < -0.005 ? "loss" : "gain");
        add_baht(net, 1);
        add("</span><span class='net-roi'>ROI %s%.1f%%</span></div></section>",
            roi < -0.05 ? "&minus;" : "+", roi < 0 ? -roi : roi);
    }
    add("</div>");

    /* plain-words verdict */
    double gap = b.value - m.won;
    add("<div class='verdict %s'><strong>", gap > 0.005 ? "verdict-warn" : "verdict-ok");
    if (gap > 0.005) {
        add("The index would have left you ");
        add_baht(gap, 0);
        add(" better off.</strong>The same money would be worth ");
        add_baht(b.value, 0);
        add(" today, against ");
        add_baht(m.won, 0);
        add(" back from prizes.");
    } else if (gap < -0.005) {
        add("Your tickets paid back ");
        add_baht(-gap, 0);
        add(" more than the index.</strong>Lucky wins can do that, "
            "but over many draws the lottery pays back less than it costs.");
    } else {
        add("Both gave the same result.</strong>");
    }
    add("</div>");

    /* bar chart: put in / lottery back / index worth */
    double top = m.spent;
    if (m.won   > top) top = m.won;
    if (b.value > top) top = b.value;
    add("<section class='card' style='margin-top:20px'><h2>Where the money ended up</h2>"
        "<div class='compare'>");
    const char  *lbl[3] = { "Put in", "Lottery paid back", "Index worth today" };
    const double val[3] = { m.spent, m.won, b.value };
    const char  *cls[3] = { "spent", "won", "index" };
    for (int i = 0; i < 3; i++) {
        add("<div class='compare-row'><span class='compare-lbl'>%s</span>"
            "<span class='compare-track'><span class='duo-bar %s' style='width:%.1f%%'></span>"
            "</span><span class='compare-val'>", lbl[i], cls[i],
            top > 0 ? val[i] / top * 100.0 : 0.0);
        add_baht(val[i], 0);
        add("</span></div>");
    }
    add("</div></section>");

    /* ticket by ticket */
    add("<section class='card'><h2>Ticket by ticket</h2>"
        "<p class='muted'>Each purchase buys index units at the close on its draw date "
        "(or the last trading day before it).</p>"
        "<div class='table-wrap'><table class='data'><thead><tr><th>#</th><th>Number</th>"
        "<th>Draw date</th><th class='num'>Spent</th><th class='num'>Index close</th>"
        "<th class='num'>Units</th><th class='num'>Worth today</th>"
        "<th class='num'>Lottery prize</th></tr></thead><tbody>");
    for (int i = 0; i < n_tickets; i++) {
        const ticket_t *t = &tickets[i];
        double spent = t->price * t->quantity;
        double close = benchmark_close_on(&prices, t->draw_date);
        double units = spent / close;
        double p     = prize_check(t->number, t->draw_date, draws, n_draws);

        add("<tr><td class='muted'>%d</td><td>", t->id);
        add_digits(t->number);
        add("</td><td class='date'>");
        add_esc(t->draw_date);
        add("</td><td class='num'>");
        add_baht(spent, 0);
        add("</td><td class='num'>%.2f</td><td class='num'>%.5f</td><td class='num'>",
            close, units);
        add_baht(units * b.end_close, 0);
        add("</td><td class='num'>");
        if (p == PRIZE_PENDING) add("<span class='result pending'>waiting</span>");
        else                    add_baht(p * t->quantity, 0);
        add("</td></tr>");
    }
    add("</tbody></table></div>");

    add("<ul class='ledger-notes' style='margin-top:12px'>"
        "<li>Worth today uses the close of %.2f on ", b.end_close);
    add_esc(b.end_date);
    add(".</li>");
    if (b.before_data > 0) {
        add("<li><b>%d</b> ticket%s older than the price file used its first price.</li>",
            b.before_data, b.before_data == 1 ? " is" : "s are");
    }
    if (b.after_data > 0) {
        add("<li><b>%d</b> ticket%s newer than the price file, so no growth is counted "
            "for %s yet.</li>", b.after_data, b.after_data == 1 ? " is" : "s are",
            b.after_data == 1 ? "it" : "them");
    }
    if (m.pending > 0) {
        add("<li><b>%d</b> ticket record%s waiting for results (prize counted as 0).</li>",
            m.pending, m.pending == 1 ? " is" : "s are");
    }
    add("<li>Only returns are compared; currency exchange and fees are ignored.</li></ul>"
        "</section>");
    add_foot();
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
    pattern_len = guilloche_svg(pattern_svg, sizeof(pattern_svg),
                                PATTERN_TICKET, "#ffffff", 0.32);
    if (pattern_len < 0) {
        printf("Warning: rosette pattern did not fit its buffer\n");
    }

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

        char method[8] = "", path[256] = "";
        sscanf(req, "%7s %255s", method, path);
        const char *query = "";               /* text after '?', e.g. number=123456&date=... */
        char *q = strchr(path, '?');
        if (q != NULL) {
            *q = '\0';
            query = q + 1;
        }

        if (strcmp(method, "GET") == 0 && strcmp(path, "/style.css") == 0) {
            send_file(client, "public/style.css", "text/css; charset=utf-8");
            CLOSE_SOCKET(client);
            continue;
        }
        if (strcmp(method, "GET") == 0 && strcmp(path, "/pattern.svg") == 0
                && pattern_len > 0) {
            char ph[192];
            int phl = snprintf(ph, sizeof(ph),
                "HTTP/1.1 200 OK\r\nContent-Type: image/svg+xml\r\n"
                "Content-Length: %d\r\nCache-Control: no-cache\r\n"
                "Connection: close\r\n\r\n", pattern_len);
            send_all(client, ph, (size_t)phl);
            send_all(client, pattern_svg, (size_t)pattern_len);
            CLOSE_SOCKET(client);
            continue;
        }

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
            add_head("Error", "tickets");
            add("<div class='card'><div class='alert alert-error'>"
                "<strong>Could not add ticket</strong><p>%s</p></div>"
                "<a class='btn' href='/tickets'>← Back to My Tickets</a></div>", err);
            add_foot();
        }
        else if (strcmp(path, "/") == 0)         build_home(n);
        else if (strcmp(path, "/tickets") == 0)  build_tickets(n);
        else if (strcmp(path, "/money") == 0)    build_money(n);
        else if (strcmp(path, "/draws") == 0)    build_draws(n, query);
        else if (strcmp(path, "/analysis") == 0) build_analysis(n);
        else if (strcmp(path, "/invest") == 0)   build_invest(n, query);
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
