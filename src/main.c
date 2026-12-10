/*
 * TraceX Viewer: shows ThreadX trace files (.trx) with raylib.
 *
 *   tracex_viewer [file.trx] [--hz FREQUENCY] [--time | --sequence] [--light]
 *
 * The default is the automatic axis: when many visible events land on the same pixel,
 * events are drawn in order, otherwise on real time.
 *
 * Look based on the gf2 debugger (github.com/nakst/gf): colours from uiThemeDark and
 * uiThemeClassic in luigi2.h, flat panels with 1 px edges, one font size.
 * Font: JetBrains Mono, embedded in the binary, drawn with DrawTextEx.
 */
#include "raylib.h"
#include "trx.h"
#include "fonts_embedded.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Theme (values from luigi2.h) ---------- */

typedef struct {
    Color panel1, panel2, border;
    Color text, dim, selected, textSelected;
    Color btn, btnHover, btnPress;
    Color textbox, textboxFocus;
    Color codeFocused, codeBg;
    Color num, str, op, pre, comment;
    Color isr, ok, init;
    Color lane[10];
} Theme;

#define HEX(v) { (unsigned char)((v) >> 16), (unsigned char)((v) >> 8), (unsigned char)(v), 255 }

static const Theme DARK = {
    .panel1 = HEX(0x252B31), .panel2 = HEX(0x14181E), .border = HEX(0x000000),
    .text = HEX(0xFFFFFF),
    .dim = HEX(0xA0A6AB),            /* luigi: 0x787D81, lightened for 4.5:1 contrast */
    .selected = HEX(0x94BEFE), .textSelected = HEX(0x000000),
    .btn = HEX(0x383D41), .btnHover = HEX(0x4B5874), .btnPress = HEX(0x0D0D0F),
    .textbox = HEX(0x31353C), .textboxFocus = HEX(0x4D4D59),
    .codeFocused = HEX(0x505055), .codeBg = HEX(0x212126),
    .num = HEX(0xC3F5D3), .str = HEX(0xF5DDD1), .op = HEX(0xF5D499), .pre = HEX(0xF5F3D1), .comment = HEX(0xB4B4B4),
    .isr = HEX(0xFF5A6E),            /* luigi accent1 0xF01231, lightened for text */
    .ok = HEX(0x45F94E), .init = HEX(0xB4B4B4),
    /* pastels at the brightness of the gf2 syntax colours, far apart in hue */
    .lane = { HEX(0xC3F5D3), HEX(0xF5D499), HEX(0x9FD8F5), HEX(0xF5B8C8), HEX(0xD2C1F5),
              HEX(0xF2A77A), HEX(0x8FE3D6), HEX(0xE3EE8F), HEX(0xB9C9FF), HEX(0xF5DDD1) },
};

static const Theme CLASSIC = {
    .panel1 = HEX(0xF0F0F0), .panel2 = HEX(0xFFFFFF), .border = HEX(0x404040),
    .text = HEX(0x000000), .dim = HEX(0x404040),
    .selected = HEX(0x94BEFE), .textSelected = HEX(0x000000),
    .btn = HEX(0xE0E0E0), .btnHover = HEX(0xF0F0F0), .btnPress = HEX(0xA0A0A0),
    .textbox = HEX(0xF8F8F8), .textboxFocus = HEX(0xFFFFFF),
    .codeFocused = HEX(0xE0E0E0), .codeBg = HEX(0xFFFFFF),
    .num = HEX(0x213EF1), .str = HEX(0x037E01), .op = HEX(0x7F0480), .pre = HEX(0x545D70), .comment = HEX(0xA11F20),
    .isr = HEX(0xA11F20), .ok = HEX(0x037E01), .init = HEX(0x707070),
    .lane = { HEX(0x213EF1), HEX(0x037E01), HEX(0x7F0480), HEX(0x8A5A00), HEX(0x00707A),
              HEX(0xB0480A), HEX(0x545D70), HEX(0x3A6E2E), HEX(0x6B4FA0), HEX(0x1F6FA8) },
};

static const Theme *T = &DARK;
#define LANE_N 10

/* ---------- Font: JetBrains Mono ---------- */

#define FONT_PX 18           /* line height of the font in logical pixels (em about 13.6 px) */

static Font  g_font, g_bold;
static float g_dpi = 0;
static float g_lh = FONT_PX;  /* actual font height (fallback font: integer multiple) */
static float g_spacing = 0;  /* compensates the truncated advance, rounded to whole pixels */
static float CW = 8;         /* character width */
#define LH  g_lh
#define ROW 24.0f            /* row height in lists */
#define PAD 6.0f

static float snap(float v) { return roundf(v * g_dpi) / g_dpi; }

static void text(const char *s, float x, float y, Color c)
{
    DrawTextEx(g_font, s, (Vector2){ snap(x), snap(y) }, LH, g_spacing, c);
}
static void text_b(const char *s, float x, float y, Color c)
{
    DrawTextEx(g_bold, s, (Vector2){ snap(x), snap(y) }, LH, g_spacing, c);
}
static float text_w(const char *s) { return MeasureTextEx(g_font, s, LH, g_spacing).x; }
static float ty(float y, float h) { return y + (h - LH) / 2; }

static void text_clip(const char *s, float x, float y, float maxw, Color c)
{
    if (maxw <= CW) return;
    int maxc = (int)(maxw / CW);
    int n = 0;
    for (const char *p = s; *p; p++) if (((unsigned char)*p & 0xC0) != 0x80) n++;
    if (n <= maxc) { text(s, x, y, c); return; }
    char buf[256];
    int keep = maxc - 1, k = 0, i = 0;
    while (s[i] && k < keep && i < (int)sizeof buf - 8) {
        int len = 1;
        while ((((unsigned char)s[i + len]) & 0xC0) == 0x80) len++;
        memcpy(buf + i, s + i, (size_t)len);
        i += len;
        k++;
    }
    memcpy(buf + i, "\xE2\x80\xA6", 4);
    text(buf, x, y, c);
}

static Font load_font(const unsigned char *data, int len, int px)
{
    static int cps[400];
    static int ncp = 0;
    if (!ncp) {
        for (int c = 32; c < 127; c++) cps[ncp++] = c;
        for (int c = 160; c < 256; c++) cps[ncp++] = c;
        int extra[] = { 0x2191, 0x2193, 0x2192, 0x2190, 0x2026, 0x2013, 0x201E, 0x201C, 0x25B2, 0x25BC, 0x2248 };
        for (size_t i = 0; i < sizeof extra / sizeof extra[0]; i++) cps[ncp++] = extra[i];
    }
    Font f = LoadFontFromMemory(".ttf", data, len, px, cps, ncp);
    if (f.texture.id == 0 || f.texture.id == GetFontDefault().texture.id || f.glyphCount == 0) {
        fprintf(stderr, "tracex_viewer: could not load JetBrains Mono, using the raylib default font\n");
        return GetFontDefault();
    }
    SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    return f;
}

/* load the font in physical pixels (Retina: doubled), compensate spacing to the pixel */
static void load_fonts(void)
{
    Vector2 d = GetWindowScaleDPI();
    float dpi = d.x >= 1 ? d.x : 1;
    if (dpi == g_dpi) return;
    if (g_dpi > 0) {
        if (g_font.texture.id != GetFontDefault().texture.id) UnloadFont(g_font);
        if (g_bold.texture.id != GetFontDefault().texture.id) UnloadFont(g_bold);
    }
    g_dpi = dpi;
    int px = (int)roundf(FONT_PX * dpi);
    g_font = load_font(jbm_regular, jbm_regular_len, px);
    g_bold = load_font(jbm_bold, jbm_bold_len, px);
    /* JetBrains Mono: advance 600 units, raylib scales by px/(ascent-descent) = px/1320
     * and truncates. Give the remainder back as spacing in whole physical pixels. */
    float exact = 600.0f * (float)px / 1320.0f;
    float trunc = floorf(exact);
    if (g_font.texture.id == GetFontDefault().texture.id) {
        g_lh = 20;          /* draw the fallback font (base 10 px) only at integer multiples */
        g_spacing = 2;
    } else {
        g_lh = FONT_PX;
        g_spacing = roundf(exact - trunc) / dpi;
    }
    CW = text_w("0");
}

/* frames and fills */
static void box(Rectangle r, Color fill)
{
    DrawRectangleRec(r, fill);
    DrawRectangleLinesEx(r, 1, T->border);
}

/* ---------- Formatting ---------- */

static void fmt_grouped(char *out, size_t n, unsigned long long v)
{
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%llu", v);
    size_t len = strlen(tmp), o = 0;
    for (size_t i = 0; i < len && o + 2 < n; i++) {
        out[o++] = tmp[i];
        size_t rest = len - i - 1;
        if (rest > 0 && rest % 3 == 0) out[o++] = ',';
    }
    out[o] = 0;
}


static double g_hz = 0;        /* clock of the timestamp source (--hz or the "Clock" field), 0 = ticks */

/* "200000000", "200M", "200 MHz", "1.5 GHz", "32,768", "32k" -> Hz; -1 for invalid input, 0 for empty.
 * Commas are digit grouping and are ignored. */
static double parse_hz(const char *in)
{
    char buf[64];
    size_t k = 0;
    for (const char *p = in; *p && k + 1 < sizeof buf; p++) {
        if (*p == ' ' || *p == '_' || *p == '\'' || *p == ',') continue;
        buf[k++] = (char)tolower((unsigned char)*p);
    }
    buf[k] = 0;
    if (!buf[0]) return 0;
    char *end;
    double v = strtod(buf, &end);
    if (end == buf || v <= 0) return -1;
    double mul = 1;
    if (*end == 'g') { mul = 1e9; end++; }
    else if (*end == 'm') { mul = 1e6; end++; }
    else if (*end == 'k') { mul = 1e3; end++; }
    if (!strcmp(end, "hz") || !*end) return v * mul;
    return -1;
}

static void fmt_hz(char *out, size_t n, double hz)
{
    const char *u = "Hz";
    double v = hz;
    if (hz >= 1e9)      { v = hz / 1e9; u = "GHz"; }
    else if (hz >= 1e6) { v = hz / 1e6; u = "MHz"; }
    else if (hz >= 1e3) { v = hz / 1e3; u = "kHz"; }
    snprintf(out, n, "%.6f", v);
    char *e = out + strlen(out) - 1;          /* drop trailing zeros and point: 200.000000 -> 200 */
    while (e > out && *e == '0') *e-- = 0;
    if (*e == '.') *e = 0;
    snprintf(out + strlen(out), n - strlen(out), " %s", u);
}

static void fmt_time(char *out, size_t n, double ticks)
{
    if (g_hz > 0) {
        double s = ticks / g_hz, a = fabs(s);
        if (a == 0)        snprintf(out, n, "0 s");
        else if (a < 1e-6) snprintf(out, n, "%.0f ns", s * 1e9);
        else if (a < 1e-3) snprintf(out, n, "%.2f µs", s * 1e6);
        else if (a < 1)    snprintf(out, n, "%.3f ms", s * 1e3);
        else               snprintf(out, n, "%.6f s", s);
        return;
    }
    char g[40];
    fmt_grouped(g, sizeof g, (unsigned long long)(ticks < 0 ? -ticks : ticks));
    snprintf(out, n, "%s%s", ticks < 0 ? "-" : "", g);
}

/* delta between events: always in µs with a clock, so values in a column compare at a glance */
static void fmt_delta(char *out, size_t n, double ticks)
{
    if (g_hz <= 0) {
        char t[48];
        fmt_time(t, sizeof t, ticks);
        snprintf(out, n, "+%s", t);
        return;
    }
    double us = ticks / g_hz * 1e6;
    unsigned long long ip = (unsigned long long)us;
    int frac = (int)llround((us - (double)ip) * 100);
    if (frac >= 100) { ip++; frac -= 100; }
    char g[40];
    fmt_grouped(g, sizeof g, ip);
    snprintf(out, n, "+%s.%02d µs", g, frac);
}

static int str_icontains(const char *hay, const char *needle)
{
    if (!needle[0]) return 1;
    for (; *hay; hay++) {
        const char *h = hay, *q = needle;
        while (*h && *q && tolower((unsigned char)*h) == tolower((unsigned char)*q)) { h++; q++; }
        if (!*q) return 1;
    }
    return 0;
}

/* ---------- Application state ---------- */

typedef struct { uint32_t id; uint32_t count; } IdCount;
typedef enum { TAB_EVENTS, TAB_OBJECTS, TAB_STATS, TAB_METRICS } Tab;

typedef struct {
    TrxFile f;
    int     loaded;
    char    path[1024];
    char    pending[1024];   /* file to load in the next frame (loading state) */

    char    snack[300];
    char    info[300];       /* persistent note about the loaded file (e.g. missing time source) */
    int     no_time;         /* timestamps carry no information: only the sequence axis makes sense */
    char    hz_edit[32];     /* "Clock" input field */
    int     hz_active;
    double  snack_until;

    double  view_start, view_span;
    int     seq_mode;        /* axis actually shown */
    int     axis_pref;       /* 0 auto, 1 time, 2 sequence */
    double  view_changed_at; /* for auto: re-evaluate only once the view has settled */
    double  last_start, last_span;
    float   crowding;        /* share of events that overlap on the time axis */
    float   view_px;         /* width of the timeline in pixels */
    int     sel;
    int     hover_event;

    Tab     tab;
    float   split;
    float   lane_scroll;

    int    *rows;
    int     row_count;
    float   table_scroll, obj_scroll, stat_scroll, detail_scroll;
    int     lane_filter;
    char    search[64];
    int     search_active;
    int     help_open;

    /* range for the metrics, in (fractional) event-index units so that it survives an
     * axis switch: segment k = [k, k+1) is the time from event k to k+1 */
    int     has_range;
    double  rng_a, rng_b;
    double  rng_anchor;      /* fixed edge while dragging */
    float   metric_scroll;
    int     has_isr_enter;   /* trace contains ISR_ENTER: count interrupts by it */

    IdCount *id_counts;
    int      id_count_n;

    int     drag_mode;       /* 0 none, 1 timeline, 2 splitter, 3 table scrollbar, 4 overview, 5 range */
    Vector2 drag_origin;
    double  drag_view_start;
    float   drag_value;
    int     drag_moved;
    int     click_used;      /* one click per frame */
} App;

static App app;

static void snackbar(const char *msg)
{
    snprintf(app.snack, sizeof app.snack, "%s", msg);
    app.snack_until = GetTime() + 8.0;
}

static Color lane_color(int lane)
{
    if (lane < 0 || lane >= app.f.lane_count) return T->dim;
    TrxLane *l = &app.f.lanes[lane];
    if (l->kind == 1) return T->isr;
    if (l->kind == 2) return T->init;
    return T->lane[lane % LANE_N];
}

static Color tick_color(const TrxEvent *e)
{
    switch (trx_event_category(e->event_id)) {
    case TRX_CAT_THREAD_STATE: return T->text;
    case TRX_CAT_ISR:          return T->isr;
    case TRX_CAT_USER:         return T->ok;
    default:                   return T->dim;
    }
}

static const char *category_name(TrxCategory c)
{
    switch (c) {
    case TRX_CAT_THREAD_STATE: return "Thread state";
    case TRX_CAT_ISR:          return "Interrupt";
    case TRX_CAT_API:          return "ThreadX-API";
    case TRX_CAT_USER:         return "User event";
    default:                   return "Unknown event";
    }
}

static double ev_u(int i) { return app.seq_mode ? (double)i : (double)app.f.events[i].time; }

static double full_end(void)
{
    int n = app.f.event_count;
    if (n == 0) return 1;
    if (app.seq_mode) return (double)n;
    double avg = n > 1 ? (double)app.f.total_time / (n - 1) : 1;
    return (double)app.f.total_time + (avg < 1 ? 1 : avg);
}

static double seg_end(int i) { return i + 1 < app.f.event_count ? ev_u(i + 1) : full_end(); }

static int lower_bound_u(double v)
{
    int lo = 0, hi = app.f.event_count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (ev_u(mid) < v) lo = mid + 1; else hi = mid;
    }
    return lo;
}

/* ---------- Range and metrics ---------- */

static double min_span(void);
static void view_clamp(void);

static double avg_dt(void)
{
    int n = app.f.event_count;
    double a = n > 1 ? (double)app.f.total_time / (n - 1) : 1;
    return a < 1 ? 1 : a;
}

/* length of segment k on the time axis; after the last event as in full_end() */
static double seg_dt_axis(int k)
{
    return k + 1 < app.f.event_count ? (double)(app.f.events[k + 1].time - app.f.events[k].time) : avg_dt();
}

static double s_to_t(double s)
{
    int n = app.f.event_count;
    if (n == 0) return 0;
    if (s < 0) s = 0;
    if (s > n) s = n;
    int k = (int)floor(s);
    if (k >= n) k = n - 1;
    return (double)app.f.events[k].time + (s - k) * seg_dt_axis(k);
}

static double t_to_s(double t)
{
    int n = app.f.event_count;
    if (n == 0 || t <= (double)app.f.events[0].time) return 0;
    int lo = 0, hi = n;                    /* first event with time > t */
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if ((double)app.f.events[mid].time <= t) lo = mid + 1; else hi = mid;
    }
    int k = lo - 1;
    double dt = seg_dt_axis(k);
    double fr = dt > 0 ? (t - (double)app.f.events[k].time) / dt : 0;
    if (fr > 1) fr = 1;
    return k + fr;
}

/* axis units <-> index units */
static double u_to_s(double u)
{
    if (!app.seq_mode) return t_to_s(u);
    double n = app.f.event_count;
    return u < 0 ? 0 : u > n ? n : u;
}
static double s_to_u(double s) { return app.seq_mode ? s : s_to_t(s); }

typedef struct {
    int     valid;
    const TrxEvent *events;   /* which file the values belong to */
    int     lanes_n;
    double  s0, s1;

    int     first, last;      /* events in the range: first .. last-1 */
    double  dur, idle, idle_longest;
    int     switches;         /* CPU goes to a different thread */
    int     from_idle;        /* of those, from idle */
    int     to_idle;          /* CPU goes idle */
    int     isr;
    double *cpu, *longest;    /* per lane */
    int    *acts;             /* how often the lane gets the CPU */
} Metrics;

static Metrics g_met;

static void range_get(double *s0, double *s1)
{
    if (app.has_range) { *s0 = app.rng_a; *s1 = app.rng_b; }
    else { *s0 = 0; *s1 = app.f.event_count; }
}

/* Event k is in the range if s0 <= k < s1 (event k starts segment k).
 * Time: segment k counts proportionally; there is no measurement after the last event. */
static const Metrics *metrics(void)
{
    TrxFile *f = &app.f;
    Metrics *M = &g_met;
    double s0, s1;
    range_get(&s0, &s1);
    if (M->valid && M->events == f->events && M->lanes_n == f->lane_count && M->s0 == s0 && M->s1 == s1) return M;

    int nl = f->lane_count, n = f->event_count;
    double *cpu = realloc(M->cpu, sizeof(double) * (size_t)(nl ? nl : 1));
    double *lng = realloc(M->longest, sizeof(double) * (size_t)(nl ? nl : 1));
    int *acts = realloc(M->acts, sizeof(int) * (size_t)(nl ? nl : 1));
    if (!cpu || !lng || !acts) { M->cpu = cpu; M->longest = lng; M->acts = acts; M->valid = 0; return NULL; }
    memset(M, 0, sizeof *M);
    M->cpu = cpu; M->longest = lng; M->acts = acts;
    memset(cpu, 0, sizeof(double) * (size_t)nl);
    memset(lng, 0, sizeof(double) * (size_t)nl);
    memset(acts, 0, sizeof(int) * (size_t)nl);
    M->valid = 1; M->events = f->events; M->lanes_n = nl; M->s0 = s0; M->s1 = s1;

    /* time per owner, with contiguous runs */
    int run_owner = -2;
    double run_len = 0;
    #define CLOSE_RUN() do { \
        if (run_owner >= 0 && run_len > M->longest[run_owner]) M->longest[run_owner] = run_len; \
        if (run_owner == -1 && run_len > M->idle_longest) M->idle_longest = run_len; } while (0)
    int k0 = (int)floor(s0), k1 = (int)ceil(s1);
    if (k0 < 0) k0 = 0;
    if (k1 > n) k1 = n;
    for (int k = k0; k < k1; k++) {
        double ov = fmin(s1, k + 1.0) - fmax(s0, (double)k);
        if (ov <= 0) continue;
        double dt = k + 1 < n ? (double)(f->events[k + 1].time - f->events[k].time) : 0;
        double d = ov * dt;
        int o = f->events[k].owner;
        if (o >= nl) o = -1;
        if (o >= 0) M->cpu[o] += d; else M->idle += d;
        M->dur += d;
        if (o != run_owner) { CLOSE_RUN(); run_owner = o; run_len = 0; }
        run_len += d;
    }
    CLOSE_RUN();
    #undef CLOSE_RUN

    /* things that happen at event positions */
    M->first = (int)ceil(s0);
    M->last = (int)ceil(s1);
    if (M->first < 0) M->first = 0;
    if (M->last > n) M->last = n;
    for (int k = M->first; k < M->last; k++) {
        const TrxEvent *e = &f->events[k];
        if (k > 0) {
            int prev = f->events[k - 1].owner, cur = e->owner;
            if (cur != prev) {
                if (cur >= 0 && cur < nl) {
                    M->switches++;
                    M->acts[cur]++;
                    if (prev < 0) M->from_idle++;
                } else M->to_idle++;
            }
        }
        if (app.has_isr_enter) { if (e->event_id == 3) M->isr++; }
        else if (e->context == TRX_CTX_ISR && (k == 0 || f->events[k - 1].context != TRX_CTX_ISR)) M->isr++;
    }
    return M;
}

static void range_clear(void) { app.has_range = 0; }

static void zoom_to_range(void)
{
    if (!app.has_range) return;
    double u0 = s_to_u(app.rng_a), u1 = s_to_u(app.rng_b);
    double w = fmax(u1 - u0, min_span());
    app.view_span = w * 1.1;
    view_clamp();
    app.view_start = (u0 + u1) / 2 - app.view_span / 2;
    view_clamp();
}

/* rate for display: per second with a clock, otherwise per million ticks, without a time source per 1000 events */
static void fmt_rate(char *out, size_t n, double count, double dur, int events)
{
    double v;
    const char *unit;
    if (!app.no_time && g_hz > 0 && dur > 0) { v = count / (dur / g_hz); unit = "/s"; }
    else if (!app.no_time && dur > 0)        { v = count / dur * 1e6; unit = " per M ticks"; }
    else if (events > 0)                      { v = count / events * 1000; unit = " per 1,000 events"; }
    else { snprintf(out, n, "–"); return; }
    char g[48];
    if (v >= 100) fmt_grouped(g, sizeof g, (unsigned long long)llround(v));
    else { snprintf(g, sizeof g, "%.2f", v); }
    snprintf(out, n, "%s%s", g, unit);
}

static void view_fit(void)
{
    double end = full_end();
    app.view_start = -end * 0.01;
    app.view_span = end * 1.02;
}

static double min_span(void) { return app.seq_mode ? 6.0 : 8.0; }

static void view_clamp(void)
{
    double end = full_end();
    if (app.view_span < min_span()) app.view_span = min_span();
    if (app.view_span > end * 1.5) app.view_span = end * 1.5;
    if (app.view_span >= end * 1.02) {          /* whole trace fits: centre it, no panning */
        app.view_start = (end - app.view_span) / 2;
        return;
    }
    /* at most 2 % past the start and end, so half the view is never empty */
    double lo = -app.view_span * 0.02, hi = end - app.view_span * 0.98;
    if (app.view_start < lo) app.view_start = lo;
    if (app.view_start > hi) app.view_start = hi;
}

static void view_center_on(int i, int force)
{
    if (i < 0) return;
    double u = ev_u(i);
    if (force) app.view_start = u - app.view_span * 0.5;
    else {
        /* pan only as far as needed to show the event, do not re-centre */
        if (u >= app.view_start + app.view_span * 0.02 && u <= app.view_start + app.view_span * 0.98) return;
        if (u < app.view_start) app.view_start = u - app.view_span * 0.1;
        else app.view_start = u - app.view_span * 0.9;
    }
    view_clamp();
}

static void zoom_to_selection(void)
{
    if (app.sel < 0) return;
    app.view_span = app.seq_mode ? 40 : fmax(min_span(), (double)app.f.total_time / (app.f.event_count / 40.0 + 1));
    view_center_on(app.sel, 1);
}

/* convert the view between axes, keeping the visible event range */
static void switch_axis(int to_seq)
{
    if (to_seq == app.seq_mode || app.f.event_count == 0) return;
    int n = app.f.event_count;
    int i0 = lower_bound_u(app.view_start);
    int i1 = lower_bound_u(app.view_start + app.view_span);
    if (i0 >= n) i0 = n - 1;
    if (i1 >= n) i1 = n - 1;
    if (i1 <= i0) i1 = i0 + 1 < n ? i0 + 1 : i0;
    app.seq_mode = to_seq;
    if (to_seq) {
        app.view_start = i0;
        app.view_span = fmax((double)(i1 - i0), min_span());
    } else {
        app.view_start = (double)app.f.events[i0].time;
        app.view_span = fmax((double)(app.f.events[i1].time - app.f.events[i0].time), min_span());
    }
    view_clamp();
    app.last_start = app.view_start;
    app.last_span = app.view_span;
}

/* How much do the visible events overlap when drawn on the time axis? */
static float measure_crowding(void)
{
    int n = app.f.event_count;
    int i0 = lower_bound_u(app.view_start);
    int i1 = lower_bound_u(app.view_start + app.view_span);
    if (i1 > n) i1 = n;
    if (i1 - i0 < 24 || app.view_px < 50) return -1;
    double t0 = (double)app.f.events[i0].time, t1 = (double)app.f.events[i1 - 1].time;
    if (t1 <= t0) return 1;
    double scale = app.view_px / (t1 - t0);
    int crowded = 0;
    for (int i = i0 + 1; i < i1; i++)
        if ((double)(app.f.events[i].time - app.f.events[i - 1].time) * scale < 3.0) crowded++;
    return (float)crowded / (float)(i1 - i0 - 1);
}

/* auto mode: sequence axis from 45 % overlapping events, back to time below 20 % */
static void auto_axis(void)
{
    if (app.no_time) return;
    float c = measure_crowding();
    if (c < 0) return;
    app.crowding = c;
    if (app.axis_pref != 0) return;
    if (!app.seq_mode && c > 0.45f) switch_axis(1);
    else if (app.seq_mode && c < 0.20f) switch_axis(0);
}

static void set_axis_pref(int pref)
{
    if (app.no_time) pref = 2;   /* without a time source there is no time axis */
    app.axis_pref = pref;
    if (pref == 1) switch_axis(0);
    else if (pref == 2) switch_axis(1);
    else auto_axis();
}

static void rebuild_rows(void)
{
    if (!app.rows) app.rows = malloc(sizeof(int) * (size_t)(app.f.event_count + 1));
    app.row_count = 0;
    for (int i = 0; i < app.f.event_count; i++) {
        TrxEvent *e = &app.f.events[i];
        if (app.lane_filter >= 0 && e->lane != app.lane_filter) {
            uint32_t ctx = app.f.lanes[app.lane_filter].context;
            int touches = (e->event_id == 1 || e->event_id == 2) && e->info[0] == ctx;
            if (!touches) continue;
        }
        if (app.search[0]) {
            int hit = str_icontains(trx_event_name(e->event_id), app.search) ||
                      str_icontains(app.f.lanes[e->lane].name, app.search);
            for (int k = 0; k < 4 && !hit; k++) {
                const TrxObject *o = trx_find_object(&app.f, e->info[k]);
                if (o && str_icontains(o->name, app.search)) hit = 1;
            }
            if (!hit) continue;
        }
        app.rows[app.row_count++] = i;
    }
    if (app.table_scroll > app.row_count) app.table_scroll = 0;
}

static int row_of_event(int ev)
{
    int lo = 0, hi = app.row_count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (app.rows[mid] < ev) lo = mid + 1; else hi = mid;
    }
    return (lo < app.row_count && app.rows[lo] == ev) ? lo : -1;
}

static void set_search(const char *s)
{
    snprintf(app.search, sizeof app.search, "%s", s);
    app.lane_filter = -1;
    rebuild_rows();
    app.table_scroll = 0;
    app.tab = TAB_EVENTS;
}

static int cmp_idcount(const void *a, const void *b)
{
    const IdCount *x = a, *y = b;
    return (x->count < y->count) - (x->count > y->count);
}

static void build_id_counts(void)
{
    free(app.id_counts);
    app.id_counts = NULL;
    app.id_count_n = 0;
    int cap = 0;
    for (int i = 0; i < app.f.event_count; i++) {
        uint32_t id = app.f.events[i].event_id;
        int k = 0;
        for (; k < app.id_count_n; k++) if (app.id_counts[k].id == id) break;
        if (k == app.id_count_n) {
            if (app.id_count_n == cap) {
                cap = cap ? cap * 2 : 32;
                app.id_counts = realloc(app.id_counts, sizeof(IdCount) * (size_t)cap);
            }
            app.id_counts[app.id_count_n++] = (IdCount){ id, 0 };
        }
        app.id_counts[k].count++;
    }
    qsort(app.id_counts, (size_t)app.id_count_n, sizeof(IdCount), cmp_idcount);
}

/* check timestamps: all equal (time source returns 0, e.g. DWT counter off) or
 * only +1 per event (_tx_trace_simulated_time, TX_TRACE_TIME_SOURCE not defined) */
static void check_time_source(void)
{
    TrxFile *f = &app.f;
    app.no_time = 0;
    app.info[0] = 0;
    if (f->event_count < 2) return;
    int plus_one = 1;
    for (int i = 1; i < f->event_count && plus_one; i++)
        if (f->events[i].time - f->events[i - 1].time != 1) plus_one = 0;
    if (f->total_time == 0) {
        app.no_time = 1;
        snprintf(app.info, sizeof app.info, "All timestamps are %08X: the time source (TX_TRACE_TIME_SOURCE) was not running, e.g. the DWT cycle counter was not enabled. Only the order is available.", f->events[0].raw_timestamp);
    } else if (plus_one) {
        app.no_time = 1;
        snprintf(app.info, sizeof app.info, "Timestamps only count 1, 2, 3 (TX_TRACE_TIME_SOURCE not defined, simulated time). Only the order is available.");
    }
}

static void open_file(const char *path)
{
    TrxFile nf;
    if (!trx_load(path, &nf)) { snackbar(nf.error); return; }
    if (app.loaded) trx_free(&app.f);
    free(app.rows);
    app.rows = NULL;
    app.f = nf;
    app.loaded = 1;
    snprintf(app.path, sizeof app.path, "%s", path);
    if (nf.error[0]) snackbar(nf.error);
    app.sel = app.f.event_count ? 0 : -1;
    app.lane_filter = -1;
    app.search[0] = 0;
    app.table_scroll = app.obj_scroll = app.stat_scroll = app.lane_scroll = app.detail_scroll = 0;
    app.metric_scroll = 0;
    app.has_range = 0;
    g_met.valid = 0;
    app.has_isr_enter = 0;
    for (int i = 0; i < app.f.event_count; i++)
        if (app.f.events[i].event_id == 3) { app.has_isr_enter = 1; break; }
    rebuild_rows();
    build_id_counts();
    check_time_source();
    if (app.no_time) app.axis_pref = 2;
    app.seq_mode = app.axis_pref == 2;
    view_fit();
    app.view_changed_at = 0;
    SetWindowTitle(TextFormat("%s - TraceX Viewer", GetFileName(path)));
}

/* view: -1 = leave the view alone (click in the timeline), 0 = just make visible, 1 = centre */
static void select_event(int i, int view)
{
    if (i < 0 || i >= app.f.event_count) return;
    app.sel = i;
    app.detail_scroll = 0;
    if (view >= 0) view_center_on(i, view);
}

static void reveal_row(int r, float visible)
{
    if (r < 0) return;
    if (r < app.table_scroll) app.table_scroll = (float)r;
    if (r > app.table_scroll + visible - 2) app.table_scroll = (float)r - visible + 2;
    if (app.table_scroll < 0) app.table_scroll = 0;
}

/* ---------- Input helpers ---------- */

/* A macOS trackpad with "tap to click" delivers press and release in the same frame.
 * raylib only keeps the state and loses the click (raylib issue #4749).
 * With TRX_GLFW_HOOK (set by CMake and the Makefile, raylib linked statically) the viewer
 * hooks in front of raylib's GLFW callback, latches every event and passes it on.
 * Without the switch the normal raylib behaviour applies. */
static int g_latch_press, g_latch_release;

#if defined(TRX_GLFW_HOOK)
typedef struct GLFWwindow GLFWwindow;
typedef void (*GLFWmousebuttonfun)(GLFWwindow *, int, int, int);
GLFWwindow *glfwGetCurrentContext(void);
GLFWmousebuttonfun glfwSetMouseButtonCallback(GLFWwindow *, GLFWmousebuttonfun);

static GLFWmousebuttonfun g_raylib_mouse_cb;

static void mouse_cb(GLFWwindow *w, int button, int action, int mods)
{
    if (button == 0) {
        if (action == 1) g_latch_press = 1;
        else if (action == 0) g_latch_release = 1;
    }
    if (g_raylib_mouse_cb) g_raylib_mouse_cb(w, button, action, mods);
}

static void install_mouse_hook(void)
{
    GLFWwindow *w = glfwGetCurrentContext();
    if (w) g_raylib_mouse_cb = glfwSetMouseButtonCallback(w, mouse_cb);
}
#else
static void install_mouse_hook(void) { }
#endif

static int mpress(void)   { return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || g_latch_press; }
static int mrelease(void) { return IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || g_latch_release; }

/* keys: raylib's queue also contains presses that were released again in the same frame */
static int g_keys[32], g_key_n;

static void collect_keys(void)
{
    int k;
    g_key_n = 0;
    while ((k = GetKeyPressed()) != 0 && g_key_n < 32) g_keys[g_key_n++] = k;
}

static int key_hit(int key)
{
    for (int i = 0; i < g_key_n; i++) if (g_keys[i] == key) return 1;
    return IsKeyPressed(key);
}

#define ROW_H ROW
#define TOOLBAR_H 34.0f
#define STATUS_H  24.0f
#define TABS_H    28.0f
#define HEAD_H    24.0f
#define LABEL_W   (CW * 24 + PAD * 2)
#define SPLIT     5.0f

static int mouse_in(Rectangle r) { return CheckCollisionPointRec(GetMousePosition(), r); }
static int modal(void) { return app.help_open; }

static int clicked(Rectangle r)
{
    if (app.click_used || app.drag_mode || modal()) return 0;
    if (mouse_in(r) && mpress()) { app.click_used = 1; return 1; }
    return 0;
}

static void hand(Rectangle r) { if (mouse_in(r) && !modal()) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND); }

/* colour for event names, based on the gf2 syntax colours */
static Color cat_color(const TrxEvent *e)
{
    switch (trx_event_category(e->event_id)) {
    case TRX_CAT_THREAD_STATE: return T->op;
    case TRX_CAT_ISR:          return T->isr;
    case TRX_CAT_USER:         return T->ok;
    case TRX_CAT_API:          return T->text;
    default:                   return T->dim;
    }
}

/* ---------- Controls in the style of luigi ---------- */

/* button; checked = latched (like an active toggle in gf2) */
static int button(float x, float y, const char *label, int checked, float *out_w)
{
    float w = text_w(label) + PAD * 2 + 4;
    Rectangle r = { x, y, w, 24 };
    if (out_w) *out_w = w;
    int hot = mouse_in(r) && !modal();
    Color bg = checked ? T->selected : T->btn;
    if (hot && !checked) bg = IsMouseButtonDown(MOUSE_BUTTON_LEFT) ? T->btnPress : T->btnHover;
    box(r, bg);
    text(label, x + PAD + 2, ty(y, 24), checked ? T->textSelected : T->text);
    hand(r);
    return clicked(r);
}

static void scrollbar(Rectangle track, float pos, float visible, float total, int drag_id, float *target)
{
    DrawRectangleRec(track, T->panel1);
    DrawRectangle((int)track.x, (int)track.y, 1, (int)track.height, T->border);
    if (total <= visible) return;
    float th = fmaxf(track.height * visible / total, 24);
    float y = track.y + (track.height - th) * (pos / (total - visible));
    Rectangle thumb = { track.x + 2, y, track.width - 3, th };
    int hot = mouse_in(thumb) || app.drag_mode == drag_id;
    box(thumb, hot ? T->btnHover : T->btn);
    if (mouse_in(track) && mpress() && !app.drag_mode && !app.click_used && !modal()) {
        app.click_used = 1;
        app.drag_mode = drag_id;
        app.drag_origin = GetMousePosition();
        if (!(GetMouseY() >= y && GetMouseY() <= y + th)) {
            float rel = (GetMouseY() - track.y - th / 2) / (track.height - th);
            *target = rel * (total - visible);
        }
        app.drag_value = *target;
    }
    if (app.drag_mode == drag_id) {
        float dy = GetMouseY() - app.drag_origin.y;
        *target = app.drag_value + dy * (total - visible) / (track.height - th);
    }
    if (*target < 0) *target = 0;
    if (*target > total - visible) *target = total - visible;
}

/* list header: columns with separators as in gf2 */
typedef struct { const char *title; int chars; } Col;

static float col_w(const Col *c) { return CW * (float)c->chars + PAD * 2; }

static void table_header(Rectangle r, const Col *cols, int n)
{
    DrawRectangleRec((Rectangle){ r.x, r.y, r.width, HEAD_H }, T->panel1);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)HEAD_H);
    float x = r.x;
    for (int c = 0; c < n; c++) {
        text(cols[c].title, x + PAD, ty(r.y, HEAD_H), T->dim);
        x += col_w(&cols[c]);
        DrawRectangle((int)x - 1, (int)r.y + 4, 1, (int)HEAD_H - 8, T->btn);
    }
    EndScissorMode();
    DrawRectangle((int)r.x, (int)(r.y + HEAD_H - 1), (int)r.width, 1, T->border);
}

/* ---------- Toolbar ---------- */

static void draw_toolbar(float W)
{
    DrawRectangle(0, 0, (int)W, (int)TOOLBAR_H, T->panel1);
    DrawRectangle(0, (int)TOOLBAR_H - 1, (int)W, 1, T->border);
    float x = PAD, y = 5, w;

    if (app.loaded) {
        static const char *axes[] = { "Auto", "Time", "Sequence" };
        for (int i = 0; i < 3; i++) {
            if (button(x, y, axes[i], app.axis_pref == i, &w)) set_axis_pref(i);
            x += w - 1;
        }
        x += PAD * 2;
        if (button(x, y, "Show all", 0, &w)) view_fit();
        x += w + PAD;
        if (button(x, y, "Zoom to selected", 0, &w)) zoom_to_selection();
        x += w + PAD * 3;

        /* enter the clock of the time source by hand */
        text("Clock", x, ty(0, TOOLBAR_H), app.no_time ? T->dim : T->text);
        x += text_w("Clock") + PAD;
        Rectangle hr = { x, y, CW * 13 + PAD * 2, 24 };
        int hot = mouse_in(hr) && !modal() && !app.no_time;
        box(hr, app.hz_active ? T->textboxFocus : T->textbox);
        if (app.hz_active) DrawRectangleLinesEx(hr, 1, T->selected);
        if (hot) SetMouseCursor(MOUSE_CURSOR_IBEAM);
        if (mpress() && !modal()) {
            if (hot && !app.click_used) {
                app.click_used = 1;
                if (!app.hz_active) {
                    app.hz_active = 1;
                    app.search_active = 0;
                    if (g_hz > 0) fmt_hz(app.hz_edit, sizeof app.hz_edit, g_hz); else app.hz_edit[0] = 0;
                }
            } else if (!hot && app.hz_active) app.hz_active = 0;
        }
        if (app.hz_active) {
            text_clip(app.hz_edit, hr.x + PAD, ty(y, 24), hr.width - PAD * 2, T->text);
            if ((int)(GetTime() * 2) % 2 == 0)
                DrawRectangle((int)(hr.x + PAD + fminf(text_w(app.hz_edit), hr.width - PAD * 2)), (int)y + 4, 1, 16, T->text);
        } else if (app.no_time) {
            text_clip("no time source", hr.x + PAD, ty(y, 24), hr.width - PAD * 2, T->dim);
        } else if (g_hz > 0) {
            char h[32];
            fmt_hz(h, sizeof h, g_hz);
            text_clip(h, hr.x + PAD, ty(y, 24), hr.width - PAD * 2, T->num);
        } else {
            text_clip("in ticks", hr.x + PAD, ty(y, 24), hr.width - PAD * 2, T->dim);
        }
        x += hr.width + PAD * 3;
    }

    /* right: theme and keyboard shortcuts */
    float hw = text_w("Keys F1") + PAD * 2 + 4;
    float tw = text_w(T == &DARK ? "Light" : "Dark") + PAD * 2 + 4;
    float rx = W - PAD - hw;
    if (button(rx, y, "Keys F1", app.help_open, NULL)) app.help_open = 1;
    rx -= PAD + tw;
    if (button(rx, y, T == &DARK ? "Light" : "Dark", 0, NULL)) T = (T == &DARK) ? &CLASSIC : &DARK;

    /* file and key figures in between */
    if (app.loaded) {
        char meta[300], a[40], b[40], d[48];
        fmt_grouped(a, sizeof a, (unsigned long long)app.f.event_count);
        fmt_grouped(b, sizeof b, (unsigned long long)app.f.slot_count);
        fmt_time(d, sizeof d, (double)app.f.total_time);
        if (app.no_time) snprintf(d, sizeof d, "no time");
        snprintf(meta, sizeof meta, "%s  %s/%s events  %s  %s%s%s", GetFileName(app.path), a, b,
                 app.f.big_endian ? "BE" : "LE", d, (g_hz > 0 || app.no_time) ? "" : " ticks",
                 app.f.wrapped ? "  buffer wrapped" : "");
        float maxw = rx - PAD * 2 - x;
        text_clip(meta, x, ty(0, TOOLBAR_H), maxw, T->dim);
        text_clip(GetFileName(app.path), x, ty(0, TOOLBAR_H), maxw, T->text);
    } else {
        text("TraceX Viewer", x, ty(0, TOOLBAR_H), T->text);
    }
}

/* ---------- Timeline ---------- */

/* ruler labels: unit and decimals to match the tick spacing */
static void fmt_ruler(char *out, size_t n, double u, double step)
{
    if (g_hz <= 0) { fmt_grouped(out, n, (unsigned long long)(u < 0 ? 0 : u)); return; }
    double s = u / g_hz, st = step / g_hz;
    const char *unit = "s";
    double mul = 1;
    /* unit such that a step is at least 0.1 units: 500 µs -> "245.5 ms" */
    if (st < 1e-7)      { unit = "ns"; mul = 1e9; }
    else if (st < 1e-4) { unit = "µs"; mul = 1e6; }
    else if (st < 0.1)  { unit = "ms"; mul = 1e3; }
    double v = s * mul, sv = st * mul;
    if (fabs(v) < sv * 1e-6) v = 0;   /* no "-0" */
    int dec = 0;                      /* as many decimals as the step needs: 0.25 -> 2 */
    while (dec < 6 && fabs(sv * pow(10, dec) - round(sv * pow(10, dec))) > 1e-6 * sv * pow(10, dec)) dec++;
    snprintf(out, n, "%.*f %s", dec, v, unit);
}

static double nice_step(double raw)
{
    if (raw <= 0) return 1;
    double e = pow(10, floor(log10(raw)));
    double m = raw / e;
    double s = m <= 1 ? 1 : m <= 2 ? 2 : m <= 5 ? 5 : 10;   /* round up, never smaller than requested */
    return s * e;
}

static double x_to_s(float x, Rectangle tl)
{
    return u_to_s(app.view_start + (x - tl.x) / tl.width * app.view_span);
}

/* start dragging a range; edge 1/2 = grab the left/right edge of an existing range */
static void range_begin(double s_at, int edge, float grab_dx)
{
    app.drag_mode = 5;
    app.drag_origin = GetMousePosition();
    app.drag_moved = edge != 0;
    app.drag_value = grab_dx;
    if (edge == 1) app.rng_anchor = app.rng_b;
    else if (edge == 2) app.rng_anchor = app.rng_a;
    else app.rng_anchor = s_at;
}

static void draw_timeline(Rectangle pane)
{
    TrxFile *f = &app.f;
    DrawRectangleRec(pane, T->panel2);

    float head_h = 16 + HEAD_H;
    Rectangle overview = { pane.x + LABEL_W, pane.y, pane.width - LABEL_W, 16 };
    Rectangle ruler    = { overview.x, pane.y + 16, overview.width, HEAD_H };
    Rectangle lanes    = { pane.x, pane.y + head_h, pane.width, pane.height - head_h };
    Rectangle tl       = { overview.x, lanes.y, overview.width, lanes.height };
    float tw = tl.width;
    Vector2 m = GetMousePosition();
    app.view_px = tw;

    #define XOF(u) (float)(tl.x + ((u) - app.view_start) / app.view_span * tw)

    /* header on the left */
    DrawRectangleRec((Rectangle){ pane.x, pane.y, LABEL_W, head_h }, T->panel1);
    {
        char c[64];
        snprintf(c, sizeof c, "%s%s", app.seq_mode ? "Sequence" : "Time", app.axis_pref == 0 ? " (auto)" : "");
        text_clip(c, pane.x + PAD, ty(pane.y, 16) + 2, LABEL_W - PAD * 2, T->op);
        if (app.seq_mode) text_clip("Event index", pane.x + PAD, ty(ruler.y, HEAD_H), LABEL_W - PAD * 2, T->dim);
        else if (g_hz > 0) {
            char hz[64], g[40];
            fmt_hz(g, sizeof g, g_hz);
            snprintf(hz, sizeof hz, "Clock %s", g);
            text_clip(hz, pane.x + PAD, ty(ruler.y, HEAD_H), LABEL_W - PAD * 2, T->dim);
        } else text_clip("Time in ticks", pane.x + PAD, ty(ruler.y, HEAD_H), LABEL_W - PAD * 2, T->dim);
    }

    /* overview of the whole trace */
    {
        DrawRectangleRec(overview, T->codeBg);
        int cols = (int)overview.width;
        double end = full_end();
        static int hist[8192];
        if (cols > 8192) cols = 8192;
        memset(hist, 0, sizeof(int) * (size_t)cols);
        int mx = 1;
        for (int i = 0; i < f->event_count; i++) {
            int c = (int)(ev_u(i) / end * cols);
            if (c >= 0 && c < cols && ++hist[c] > mx) mx = hist[c];
        }
        for (int c = 0; c < cols; c++) {
            if (!hist[c]) continue;
            float h = 12 * (0.25f + 0.75f * (float)hist[c] / (float)mx);
            DrawRectangle((int)overview.x + c, (int)(overview.y + 14 - h), 1, (int)ceilf(h), T->codeFocused);
        }
        float vx0 = fmaxf(overview.x + (float)(app.view_start / end) * overview.width, overview.x);
        float vx1 = fminf(overview.x + (float)((app.view_start + app.view_span) / end) * overview.width, overview.x + overview.width);
        if (vx1 - vx0 < 3) vx1 = vx0 + 3;
        DrawRectangleRec((Rectangle){ vx0, overview.y, vx1 - vx0, 16 }, Fade(T->selected, 0.25f));
        DrawRectangleLinesEx((Rectangle){ vx0, overview.y, vx1 - vx0, 16 }, 1, T->selected);
        if (app.has_range) {
            float ra = overview.x + (float)(s_to_u(app.rng_a) / end) * overview.width;
            float rb = overview.x + (float)(s_to_u(app.rng_b) / end) * overview.width;
            if (rb - ra < 2) rb = ra + 2;
            DrawRectangleRec((Rectangle){ ra, overview.y + 13, rb - ra, 3 }, T->op);
        }
        hand(overview);
        if (clicked(overview)) app.drag_mode = 4;
        if (app.drag_mode == 4) {
            double u = (m.x - overview.x) / overview.width * end;
            app.view_start = u - app.view_span / 2;
            view_clamp();
        }
    }

    /* ruler */
    DrawRectangleRec(ruler, T->panel1);
    /* step: next round value at which the longest label plus a gap fits */
    double uf = (!app.seq_mode && g_hz > 0) ? g_hz : 1;   /* round steps in seconds, not in ticks */
    double step = nice_step(app.view_span / uf * CW * 8 / tw) * uf;
    for (int guard = 0; guard < 40; guard++) {
        char probe[48];
        double umax = fmax(fabs(app.view_start), fabs(app.view_start + app.view_span));
        if (app.seq_mode) fmt_grouped(probe, sizeof probe, (unsigned long long)umax);
        else fmt_ruler(probe, sizeof probe, umax + step * 0.37, step);   /* odd value = full length */
        if (step / app.view_span * tw >= text_w(probe) + CW * 3) break;
        step = nice_step(step / uf * 1.01) * uf;
    }
    double first = ceil(fmax(app.view_start, 0) / step) * step;
    for (double u = first; u < app.view_start + app.view_span; u += step) {
        float x = XOF(u);
        DrawRectangle((int)x, (int)(ruler.y + HEAD_H - 6), 1, 6, T->dim);
        DrawRectangle((int)x, (int)lanes.y, 1, (int)lanes.height, T->codeBg);
        char lb[48];
        if (app.seq_mode) fmt_grouped(lb, sizeof lb, (unsigned long long)(u < 0 ? 0 : u));
        else fmt_ruler(lb, sizeof lb, u, step);
        text(lb, x + 3, ty(ruler.y, HEAD_H) - 2, T->num);
    }

    /* range for the metrics: drag on the ruler, Shift+drag in the lanes */
    float ra = 0, rb = 0;
    int edge = 0;
    int shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (app.has_range) {
        ra = XOF(s_to_u(app.rng_a));
        rb = XOF(s_to_u(app.rng_b));
        if (rb - ra < 1) rb = ra + 1;
        float ca = fmaxf(ra, ruler.x), cb = fminf(rb, ruler.x + ruler.width);
        if (cb > ca) DrawRectangleRec((Rectangle){ ca, ruler.y, cb - ca, ruler.height }, Fade(T->op, 0.28f));
        if (ra >= ruler.x && ra <= ruler.x + ruler.width) DrawRectangle((int)ra, (int)ruler.y, 2, (int)ruler.height, T->op);
        if (rb >= ruler.x && rb <= ruler.x + ruler.width) DrawRectangle((int)rb - 1, (int)ruler.y, 2, (int)ruler.height, T->op);

        const Metrics *M = metrics();
        if (M) {
            char lb[96], d[48];
            if (app.no_time) fmt_grouped(d, sizeof d, (unsigned long long)(M->last - M->first));
            else { fmt_time(d, sizeof d, M->dur); if (g_hz <= 0) strcat(d, " ticks"); }
            snprintf(lb, sizeof lb, "%s%s  %d switches", d, app.no_time ? " events" : "", M->switches);
            float lw = text_w(lb) + PAD * 2;
            float lx;
            if (cb - ca >= lw + 4) lx = (ca + cb - lw) / 2;
            else if (rb + 4 + lw <= ruler.x + ruler.width) lx = rb + 4;
            else lx = fmaxf(ra - 4 - lw, ruler.x);
            Rectangle lr = { lx, ruler.y + 2, lw, ruler.height - 4 };
            DrawRectangleRec(lr, T->panel2);
            DrawRectangleLinesEx(lr, 1, T->op);
            text(lb, lx + PAD, ty(lr.y, lr.height), T->op);
        }
        if (mouse_in(ruler) && !modal() && !app.drag_mode) {
            float da = fabsf(m.x - ra), db = fabsf(m.x - rb);
            if (da <= 5 && da <= db) edge = 1;
            else if (db <= 5) edge = 2;
        }
    }
    if (mouse_in(ruler) && !modal()) SetMouseCursor(edge || app.drag_mode == 5 ? MOUSE_CURSOR_RESIZE_EW : MOUSE_CURSOR_IBEAM);
    if (clicked(ruler)) {
        float grab = edge == 1 ? m.x - ra : edge == 2 ? m.x - rb : 0;
        range_begin(x_to_s(m.x, tl), edge, grab);
    }

    DrawRectangle((int)pane.x, (int)(lanes.y - 1), (int)pane.width, 1, T->border);
    DrawRectangle((int)(pane.x + LABEL_W - 1), (int)pane.y, 1, (int)pane.height, T->border);

    /* lanes */
    int nl = f->lane_count;
    float lane_h = nl ? lanes.height / (float)nl : 40;
    lane_h = fminf(fmaxf(lane_h, ROW), 52);
    float content_h = lane_h * (float)nl;
    float max_scroll = content_h > lanes.height ? content_h - lanes.height : 0;
    if (app.lane_scroll > max_scroll) app.lane_scroll = max_scroll;

    int hover_lane = -1;
    if (mouse_in(lanes) && !modal()) {
        hover_lane = (int)((m.y - lanes.y + app.lane_scroll) / lane_h);
        if (hover_lane >= nl) hover_lane = -1;
    }

    BeginScissorMode((int)lanes.x, (int)lanes.y, (int)lanes.width, (int)lanes.height);
    for (int l = 0; l < nl; l++) {
        float y = lanes.y + l * lane_h - app.lane_scroll;
        Rectangle lr = { lanes.x, y, LABEL_W - 1, lane_h };
        int sel = l == app.lane_filter;
        int hot = mouse_in(lr) && !modal();
        DrawRectangleRec(lr, sel ? T->selected : (hot ? T->btnHover : T->panel1));
        Color fg = sel ? T->textSelected : T->text;
        DrawRectangle((int)(lr.x + PAD), (int)(y + (lane_h >= 44 ? 7 : (lane_h - 10) / 2)), 10, 10, lane_color(l));
        DrawRectangleLines((int)(lr.x + PAD), (int)(y + (lane_h >= 44 ? 7 : (lane_h - 10) / 2)), 10, 10, T->border);
        float tx = lr.x + PAD + 10 + PAD;
        float maxw = LABEL_W - (tx - lr.x) - PAD;
        if (lane_h >= 44) {
            text_clip(f->lanes[l].name, tx, y + 3, maxw, fg);
            char st[64];
            double pct = f->total_time ? 100.0 * (double)f->lanes[l].exec_time / (double)f->total_time : 0;
            char pc[16];
            snprintf(pc, sizeof pc, "%.1f", pct);
            snprintf(st, sizeof st, "%s%%  %u events", pc, f->lanes[l].event_count);
            text_clip(st, tx, y + 3 + LH, maxw, sel ? T->textSelected : T->dim);
        } else {
            text_clip(f->lanes[l].name, tx, ty(y, lane_h), maxw, fg);
        }
        DrawRectangle((int)lanes.x, (int)(y + lane_h - 1), (int)lanes.width, 1, T->codeBg);
        hand(lr);
        if (clicked(lr)) {
            app.lane_filter = sel ? -1 : l;
            rebuild_rows();
            app.tab = TAB_EVENTS;
        }
    }
    EndScissorMode();

    BeginScissorMode((int)tl.x, (int)tl.y, (int)tl.width, (int)tl.height);
    if (app.has_range) DrawRectangleRec((Rectangle){ ra, tl.y, rb - ra, tl.height }, Fade(T->op, 0.10f));
    int n = f->event_count;
    int i0 = lower_bound_u(app.view_start) - 1;
    if (i0 < 0) i0 = 0;
    int i1 = lower_bound_u(app.view_start + app.view_span) + 1;
    if (i1 > n) i1 = n;
    double px_per_event = (i1 - i0) > 0 ? tw / (double)(i1 - i0) : tw;

    /* execution bars: who has the CPU according to the scheduler model (idle = no bar) */
    float bar_h = fminf(lane_h * 0.45f, 18);
    int run_start = i0;
    for (int i = i0; i < i1; i++) {
        int last = (i + 1 >= i1) || f->events[i + 1].owner != f->events[run_start].owner;
        if (!last) continue;
        int l = f->events[run_start].owner;
        if (l < 0) { run_start = i + 1; continue; }
        float x0 = fmaxf(XOF(ev_u(run_start)), tl.x - 2);
        float x1 = fminf(XOF(seg_end(i)), tl.x + tw + 2);
        if (x1 - x0 < 1) x1 = x0 + 1;
        float y = lanes.y + l * lane_h - app.lane_scroll + (lane_h - bar_h) / 2;
        DrawRectangleRec((Rectangle){ x0, y, x1 - x0, bar_h }, Fade(lane_color(l), T == &DARK ? 0.55f : 0.35f));
        if (x1 - x0 > 3) DrawRectangleLinesEx((Rectangle){ x0, y, x1 - x0, bar_h }, 1, lane_color(l));
        run_start = i + 1;
    }

    /* event markers */
    int hover = -1;
    float hover_d = 8;
    int last_px[64];
    float label_end[64];
    for (int k = 0; k < 64; k++) { last_px[k] = -100000; label_end[k] = -1e9f; }
    for (int i = i0; i < i1; i++) {
        TrxEvent *e = &f->events[i];
        float x = XOF(app.seq_mode ? ev_u(i) + 0.5 : ev_u(i));
        int l = e->lane;
        float y = lanes.y + l * lane_h - app.lane_scroll;
        int px = (int)x;
        int slot = l < 64 ? l : 63;
        if (px == last_px[slot] && px_per_event < 1.0) continue;
        last_px[slot] = px;

        TrxCategory cat = trx_event_category(e->event_id);
        float mh = cat == TRX_CAT_API ? bar_h + 4 : bar_h + 10;
        DrawRectangle(px, (int)(y + (lane_h - mh) / 2), cat == TRX_CAT_USER ? 2 : 1, (int)mh, tick_color(e));

        if ((e->event_id == 1 || e->event_id == 2) && px_per_event > 2.0) {
            for (int t = 0; t < nl; t++) {
                if (f->lanes[t].context != e->info[0]) continue;
                float yy = lanes.y + t * lane_h - app.lane_scroll + (lane_h - bar_h) / 2;
                Color tc = lane_color(t);
                float s = 4;
                if (e->event_id == 1)
                    DrawTriangle((Vector2){ x, yy - 1 }, (Vector2){ x - s, yy - 1 - s * 1.3f }, (Vector2){ x + s, yy - 1 - s * 1.3f }, tc);
                else
                    DrawTriangle((Vector2){ x - s, yy + bar_h + 1 + s * 1.3f }, (Vector2){ x + s, yy + bar_h + 1 + s * 1.3f }, (Vector2){ x, yy + bar_h + 1 }, tc);
                break;
            }
        }
        if (lane_h >= 40 && x + 3 > label_end[slot]) {
            /* label only if there is room up to the next event in the same lane */
            float room = tl.x + tw - x;
            for (int j = i + 1; j < n; j++)
                if (f->events[j].lane == l) { room = XOF(app.seq_mode ? ev_u(j) + 0.5 : ev_u(j)) - x; break; }
            const char *nm = trx_event_name(e->event_id);
            if (room > CW * 6) {
                text_clip(nm, x + 3, y + 1, room - CW, T->dim);
                label_end[slot] = x + 3 + fminf(text_w(nm), room - CW);
            }
        }

        if (l == hover_lane && mouse_in(tl)) {
            float d = fabsf(m.x - x);
            if (d < hover_d) { hover_d = d; hover = i; }
        }
    }

    /* selection */
    if (app.sel >= 0 && app.sel < n) {
        float x = XOF(app.seq_mode ? ev_u(app.sel) + 0.5 : ev_u(app.sel));
        DrawRectangle((int)x, (int)tl.y, 1, (int)tl.height, T->selected);
        float y = lanes.y + f->events[app.sel].lane * lane_h - app.lane_scroll;
        DrawRectangleLinesEx((Rectangle){ x - 4, y + 2, 9, lane_h - 4 }, 2, T->selected);
    }
    if (app.has_range) {
        DrawRectangle((int)ra, (int)tl.y, 1, (int)tl.height, T->op);
        DrawRectangle((int)rb - 1, (int)tl.y, 1, (int)tl.height, T->op);
    }
    EndScissorMode();

    /* interaction */
    if (mouse_in(tl) && !modal()) {
        float wheel = GetMouseWheelMove();
        if (wheel != 0 && !IsKeyDown(KEY_LEFT_SHIFT) && !IsKeyDown(KEY_RIGHT_SHIFT)) {
            double u = app.view_start + (m.x - tl.x) / tw * app.view_span;
            app.view_span *= pow(0.82, wheel);
            view_clamp();
            app.view_start = u - (m.x - tl.x) / tw * app.view_span;
            view_clamp();
        } else if (wheel != 0) {
            app.view_start -= wheel * app.view_span * 0.1;
            view_clamp();
        }
        if (shift && !app.drag_mode) SetMouseCursor(MOUSE_CURSOR_IBEAM);
        if (clicked(tl)) {
            if (shift) range_begin(x_to_s(m.x, tl), 0, 0);
            else {
                app.drag_mode = 1;
                app.drag_origin = m;
                app.drag_view_start = app.view_start;
                app.drag_moved = 0;
            }
        }
        if (hover >= 0 && !app.drag_mode && !shift) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    } else if (mouse_in(lanes) && max_scroll > 0 && !modal()) {
        app.lane_scroll = fminf(fmaxf(app.lane_scroll - GetMouseWheelMove() * lane_h, 0), max_scroll);
    }
    if (app.drag_mode == 1) {
        float dx = m.x - app.drag_origin.x;
        if (fabsf(dx) > 3) app.drag_moved = 1;
        if (app.drag_moved) {
            SetMouseCursor(MOUSE_CURSOR_RESIZE_EW);
            app.view_start = app.drag_view_start - dx / tw * app.view_span;
            view_clamp();
        }
        if (mrelease() && !app.drag_moved) {
            if (hover >= 0) select_event(hover, -1);
            else if (hover_lane >= 0) {
                double u = app.view_start + (m.x - tl.x) / tw * app.view_span;
                int k = lower_bound_u(u);
                for (int j = k < n ? k : n - 1; j >= 0; j--)
                    if (f->events[j].lane == hover_lane) { select_event(j, -1); break; }
            }
            reveal_row(row_of_event(app.sel), 8);
        }
    }
    if (app.drag_mode == 5) {
        SetMouseCursor(MOUSE_CURSOR_RESIZE_EW);
        if (fabsf(m.x - app.drag_origin.x) > 3) app.drag_moved = 1;
        if (app.drag_moved) {
            /* at the edge of the timeline the view follows */
            if (m.x > tl.x + tw - 2) { app.view_start += app.view_span * 0.015; view_clamp(); }
            else if (m.x < tl.x + 2) { app.view_start -= app.view_span * 0.015; view_clamp(); }
            float x = fminf(fmaxf(m.x - app.drag_value, tl.x), tl.x + tw);
            double s = x_to_s(x, tl);
            double a = fmin(app.rng_anchor, s), b = fmax(app.rng_anchor, s);
            if (app.seq_mode) {           /* sequence axis: always whole events */
                a = floor(a);
                b = ceil(b);
                if (b <= a) b = a + 1;
            }
            double nmax = f->event_count;
            app.rng_a = fmax(0, fmin(a, nmax));
            app.rng_b = fmax(0, fmin(b, nmax));
            app.has_range = app.rng_b > app.rng_a;
        }
        if (mrelease() && !app.drag_moved) range_clear();   /* a click without dragging clears the range */
    }
    app.hover_event = hover;

    /* Tooltip */
    if (hover >= 0 && !app.drag_mode && !modal()) {
        TrxEvent *e = &f->events[hover];
        char l2[200], t[48], idx[32];
        fmt_time(t, sizeof t, (double)e->time);
        fmt_grouped(idx, sizeof idx, (unsigned long long)hover);
        snprintf(l2, sizeof l2, "#%s  %s  %s%s", idx, f->lanes[e->lane].name, t, g_hz > 0 ? "" : " ticks");
        const char *l1 = trx_event_name(e->event_id);
        float w = fmaxf(text_w(l1), text_w(l2)) + PAD * 2;
        float h = LH * 2 + PAD * 2;
        float x = m.x + 14, y = m.y + 14;
        if (x + w > pane.x + pane.width) x = m.x - w - 6;
        if (y + h > GetScreenHeight()) y = m.y - h - 6;
        box((Rectangle){ x, y, w, h }, T->panel1);
        text(l1, x + PAD, y + PAD, cat_color(e));
        text(l2, x + PAD, y + PAD + LH, T->dim);
    }
    #undef XOF
}

/* ---------- Tabs and search ---------- */

static void draw_tabs(Rectangle r)
{
    DrawRectangleRec(r, T->panel1);
    DrawRectangle((int)r.x, (int)(r.y + TABS_H - 1), (int)r.width, 1, T->border);
    const char *names[] = { "Events", "Objects", "Statistics", "Metrics" };
    float x = r.x + PAD;
    for (int i = 0; i < 4; i++) {
        char label[64];
        if (i == TAB_EVENTS) {
            char a[32];
            fmt_grouped(a, sizeof a, (unsigned long long)app.row_count);
            snprintf(label, sizeof label, "%s %s", names[i], a);
        } else snprintf(label, sizeof label, "%s", names[i]);
        float w = text_w(label) + PAD * 3;
        int on = (int)app.tab == i;
        Rectangle tr = { x, r.y + 4, w, TABS_H - 4 };
        int hot = mouse_in(tr) && !modal();
        if (on) {
            DrawRectangleRec((Rectangle){ tr.x, tr.y, tr.width, tr.height }, T->panel2);
            DrawRectangleLinesEx((Rectangle){ tr.x, tr.y, tr.width, tr.height + 2 }, 1, T->border);
            DrawRectangle((int)tr.x + 1, (int)(r.y + TABS_H - 1), (int)tr.width - 2, 1, T->panel2);
        } else if (hot) {
            DrawRectangleRec(tr, T->btnHover);
        }
        text(label, x + PAD * 1.5f, ty(tr.y, tr.height), on || hot ? T->text : T->dim);
        hand(tr);
        if (clicked(tr)) app.tab = (Tab)i;
        x += w + 2;
    }
    if (app.tab == TAB_EVENTS && app.lane_filter >= 0) {
        x += PAD * 2;
        char b[96];
        snprintf(b, sizeof b, "Context: %s  [x]", app.f.lanes[app.lane_filter].name);
        float w;
        if (button(x, r.y + 2, b, 1, &w)) { app.lane_filter = -1; rebuild_rows(); }
    }

    /* search field */
    float sw = fminf(CW * 34, r.width * 0.36f);
    Rectangle sr = { r.x + r.width - sw - PAD, r.y + 2, sw, 23 };
    int hot = mouse_in(sr) && !modal();
    box(sr, app.search_active ? T->textboxFocus : T->textbox);
    if (app.search_active) DrawRectangleLinesEx(sr, 1, T->selected);
    if (hot) SetMouseCursor(MOUSE_CURSOR_IBEAM);
    if (mpress() && !modal()) {
        if (hot && !app.click_used) { app.search_active = 1; app.click_used = 1; }
        else if (!hot) app.search_active = 0;
    }
    float tx = sr.x + PAD;
    if (app.search[0]) {
        text_clip(app.search, tx, ty(sr.y, sr.height), sr.width - PAD * 2 - CW * 3, T->text);
        Rectangle xr = { sr.x + sr.width - CW * 3, sr.y, CW * 3, sr.height };
        text("x", xr.x + CW, ty(sr.y, sr.height), mouse_in(xr) ? T->text : T->dim);
        hand(xr);
        if (mouse_in(xr) && mpress() && !modal()) {
            app.search[0] = 0; app.search_active = 0; rebuild_rows(); app.click_used = 1;
        }
    } else if (!app.search_active) {
        text_clip("Search (/)", tx, ty(sr.y, sr.height), sr.width - PAD * 2, T->dim);
    }
    if (app.search_active && ((int)(GetTime() * 2) % 2 == 0)) {
        float cx = tx + fminf(text_w(app.search), sr.width - PAD * 2 - CW * 3);
        DrawRectangle((int)cx, (int)(sr.y + 4), 1, (int)(sr.height - 8), T->text);
    }
}

/* ---------- Event list ---------- */

static void draw_events_table(Rectangle r)
{
    TrxFile *f = &app.f;
    Col cols[] = {
        { "#", 6 }, { g_hz > 0 ? "Time" : "Ticks", 12 }, { "Delta", 14 },
        { "Context", 14 }, { "Event", 24 },
        { "Info 1", 12 }, { "Info 2", 12 }, { "Info 3", 12 }, { "Info 4", 12 },
    };
    int ncol = (int)(sizeof cols / sizeof cols[0]);
    DrawRectangleRec(r, T->panel2);
    table_header((Rectangle){ r.x, r.y, r.width - 12, r.height }, cols, ncol);

    Rectangle body = { r.x, r.y + HEAD_H, r.width - 12, r.height - HEAD_H };
    float visible = body.height / ROW;
    if (mouse_in(body) && !modal()) app.table_scroll -= GetMouseWheelMove() * 3;
    app.table_scroll = fminf(fmaxf(app.table_scroll, 0), fmaxf(0, app.row_count - visible + 1));

    if (app.row_count == 0) {
        int filt = app.search[0] || app.lane_filter >= 0;
        text(filt ? "No event matches the filter." : "The buffer contains no events.", body.x + PAD, body.y + PAD, T->text);
        text(filt ? "Esc clears the search and the context filter." : "Header is valid, but all slots are empty.", body.x + PAD, body.y + PAD + LH, T->dim);
    }

    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    int first = (int)app.table_scroll;
    float yoff = -(app.table_scroll - first) * ROW;
    for (int k = 0; k <= (int)visible + 1; k++) {
        int ri = first + k;
        if (ri >= app.row_count) break;
        int ei = app.rows[ri];
        TrxEvent *e = &f->events[ei];
        float y = body.y + yoff + k * ROW;
        Rectangle rr = { body.x, y, body.width, ROW };
        int hot = mouse_in(rr) && mouse_in(body) && !modal();
        int sel = ei == app.sel;
        if (sel) DrawRectangleRec(rr, T->selected);
        else if (hot || ei == app.hover_event) DrawRectangleRec(rr, T->codeFocused);
        Color c_text = sel ? T->textSelected : T->text;
        Color c_dim  = sel ? T->textSelected : T->dim;
        Color c_num  = sel ? T->textSelected : T->num;
        Color c_str  = sel ? T->textSelected : T->str;

        float yy = ty(y, ROW);
        float cx = r.x;
        char buf[72];
        fmt_grouped(buf, sizeof buf, (unsigned long long)ei);
        text_clip(buf, cx + PAD, yy, col_w(&cols[0]) - PAD, c_dim); cx += col_w(&cols[0]);
        fmt_time(buf, sizeof buf, (double)e->time);
        text_clip(buf, cx + PAD, yy, col_w(&cols[1]) - PAD, c_num); cx += col_w(&cols[1]);
        if (ei > 0) {
            char d[80];
            fmt_delta(d, sizeof d, (double)(e->time - f->events[ei - 1].time));
            float dx = cx + col_w(&cols[2]) - PAD - text_w(d);   /* right-aligned: digits line up */
            text_clip(d, fmaxf(dx, cx + PAD), yy, col_w(&cols[2]) - PAD, c_dim);
        }
        cx += col_w(&cols[2]);
        DrawRectangle((int)(cx + PAD), (int)(y + ROW / 2 - 4), 8, 8, lane_color(e->lane));
        text_clip(f->lanes[e->lane].name, cx + PAD + 14, yy, col_w(&cols[3]) - PAD - 14, c_text); cx += col_w(&cols[3]);
        text_clip(trx_event_name(e->event_id), cx + PAD, yy, col_w(&cols[4]) - PAD, sel ? T->textSelected : cat_color(e));
        cx += col_w(&cols[4]);
        int link_clicked = 0;
        for (int i = 0; i < 4; i++) {
            if (cx > body.x + body.width) break;
            float cw = col_w(&cols[5 + i]);
            const char *lbl = trx_event_info_label(e->event_id, i);
            const TrxObject *o = trx_find_object(f, e->info[i]);
            if (o && o->name[0]) {
                float lw = fminf(text_w(o->name), cw - PAD);
                Rectangle lr = { cx + PAD, y + 3, lw, ROW - 6 };
                text_clip(o->name, cx + PAD, yy, cw - PAD, c_str);
                if (mouse_in(lr) && hot) {
                    DrawRectangle((int)(cx + PAD), (int)(yy + LH - 2), (int)lw, 1, c_str);
                    SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
                    if (mpress() && !app.click_used) {
                        app.click_used = 1;
                        link_clicked = 1;
                        set_search(o->name);
                    }
                }
            } else if (lbl || e->info[i]) {
                snprintf(buf, sizeof buf, "%08X", e->info[i]);
                text(buf, cx + PAD, yy, lbl ? c_num : c_dim);
            }
            cx += cw;
        }
        if (link_clicked) break;
        hand(rr);
        if (clicked(rr)) select_event(ei, 0);
    }
    EndScissorMode();

    scrollbar((Rectangle){ r.x + r.width - 12, r.y, 12, r.height }, app.table_scroll, visible, (float)app.row_count + 1, 3, &app.table_scroll);
}

/* ---------- Details (like the watch window in gf2) ---------- */

static float KEYW(void) { return CW * 17; }

static void kv(float x, float *y, float w, const char *k, const char *v, Color vc)
{
    text_clip(k, x, *y, KEYW() - CW, T->dim);
    text_clip(v, x + KEYW(), *y, w - KEYW(), vc);
    *y += LH + 4;
}

static void draw_details(Rectangle r)
{
    TrxFile *f = &app.f;
    DrawRectangleRec(r, T->panel2);
    DrawRectangle((int)r.x, (int)r.y, 1, (int)r.height, T->border);
    DrawRectangleRec((Rectangle){ r.x + 1, r.y, r.width - 1, TABS_H }, T->panel1);
    DrawRectangle((int)r.x, (int)(r.y + TABS_H - 1), (int)r.width, 1, T->border);
    text("Details", r.x + PAD * 2, ty(r.y, TABS_H), T->text);
    Rectangle body = { r.x + 1, r.y + TABS_H, r.width - 1, r.height - TABS_H };
    float x = body.x + PAD * 2, w = body.width - PAD * 4;

    if (app.sel < 0 || app.sel >= f->event_count) {
        text("No event selected.", x, body.y + PAD, T->text);
        text("Click an event in the timeline or the list.", x, body.y + PAD + LH, T->dim);
        return;
    }
    if (mouse_in(body) && !modal()) app.detail_scroll = fmaxf(0, app.detail_scroll - GetMouseWheelMove() * ROW);

    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    float y = body.y + PAD - app.detail_scroll, y0 = y;
    TrxEvent *e = &f->events[app.sel];
    TrxCategory cat = trx_event_category(e->event_id);
    TrxLane *ln = &f->lanes[e->lane];

    text_b(trx_event_name(e->event_id), x, y, cat_color(e));
    y += LH;
    text(category_name(cat), x, y, T->dim);
    y += LH + PAD;

    char buf[160], t[64], a[32], b[32];
    fmt_grouped(a, sizeof a, (unsigned long long)app.sel);
    fmt_grouped(b, sizeof b, (unsigned long long)f->event_count);
    snprintf(buf, sizeof buf, "%s / %s", a, b);
    kv(x, &y, w, "index", buf, T->num);
    snprintf(buf, sizeof buf, "%u", e->slot);
    kv(x, &y, w, "slot", buf, T->num);
    snprintf(buf, sizeof buf, "%u", e->event_id);
    kv(x, &y, w, "event_id", buf, T->num);
    fmt_time(t, sizeof t, (double)e->time);
    snprintf(buf, sizeof buf, "%s%s", t, g_hz > 0 ? "" : " ticks");
    kv(x, &y, w, "time", buf, T->num);
    if (app.sel > 0) {
        fmt_delta(buf, sizeof buf, (double)(e->time - f->events[app.sel - 1].time));
        kv(x, &y, w, "delta", buf, T->num);
    }
    snprintf(buf, sizeof buf, "0x%08X", e->raw_timestamp);
    kv(x, &y, w, "timestamp", buf, T->num);
    kv(x, &y, w, "context", ln->name, lane_color(e->lane));
    if (ln->kind == 0) {
        snprintf(buf, sizeof buf, "0x%08X", e->context);
        kv(x, &y, w, "thread", buf, T->num);
        snprintf(buf, sizeof buf, "%u", e->priority & 0xFFFF);
        if (e->priority >> 16) snprintf(buf + strlen(buf), sizeof buf - strlen(buf), " (upper %u)", e->priority >> 16);
        kv(x, &y, w, "priority", buf, T->num);
    } else {
        snprintf(buf, sizeof buf, "0x%08X", e->priority);
        kv(x, &y, w, "priority field", buf, T->num);
    }

    y += PAD;
    DrawRectangle((int)x, (int)y, (int)w, 1, T->btn);
    y += PAD;
    text("Info fields", x, y, T->op);
    y += LH + 4;
    int any = 0;
    for (int i = 0; i < 4; i++) if (trx_event_info_label(e->event_id, i) || e->info[i]) any = 1;
    if (!any) { text("none", x, y, T->dim); y += LH + 4; }
    for (int i = 0; i < 4 && any; i++) {
        const char *lbl = trx_event_info_label(e->event_id, i);
        char k[48];
        snprintf(k, sizeof k, "%s", lbl ? lbl : TextFormat("info%d", i + 1));
        snprintf(buf, sizeof buf, "0x%08X  %u", e->info[i], e->info[i]);
        text_clip(k, x, y, KEYW() - CW, lbl ? T->text : T->dim);
        text_clip(buf, x + KEYW(), y, w - KEYW(), lbl ? T->num : T->dim);
        y += LH + 2;
        const TrxObject *o = trx_find_object(f, e->info[i]);
        const char *extra = NULL;
        if (o) extra = TextFormat("= %s \"%s\"", trx_obj_type_name(o->type), o->name);
        else if (trx_event_info_is_state(e->event_id, i) && trx_thread_state_name(e->info[i]))
            extra = TextFormat("= %s", trx_thread_state_name(e->info[i]));
        else if (lbl && strstr(lbl, "Wait option")) {
            if (e->info[i] == 0xFFFFFFFFu) extra = "= TX_WAIT_FOREVER";
            else if (e->info[i] == 0) extra = "= TX_NO_WAIT";
        }
        if (extra) { text_clip(extra, x + KEYW(), y, w - KEYW(), T->str); y += LH + 2; }
        y += 4;
    }

    y += PAD;
    float bw;
    const char *fl = TextFormat("Only %s", ln->name);
    if (button(x, y, fl, app.lane_filter == e->lane, &bw)) {
        app.lane_filter = app.lane_filter == e->lane ? -1 : e->lane;
        rebuild_rows();
        reveal_row(row_of_event(app.sel), 10);
    }
    y += 24 + PAD;

    float content = y + PAD - y0;
    if (app.detail_scroll > content - body.height) app.detail_scroll = fmaxf(0, content - body.height);
    EndScissorMode();
}

/* ---------- Objects ---------- */

static void draw_objects(Rectangle r)
{
    TrxFile *f = &app.f;
    Col cols[] = { { "Type", 12 }, { "Name", 24 }, { "Address", 10 }, { "Param 1", 10 },
                   { "Param 2", 10 }, { "Refs", 9 }, { "Status", 9 } };
    int ncol = (int)(sizeof cols / sizeof cols[0]);
    DrawRectangleRec(r, T->panel2);
    table_header(r, cols, ncol);

    Rectangle body = { r.x, r.y + HEAD_H, r.width, r.height - HEAD_H };
    float visible = body.height / ROW;
    if (mouse_in(body) && !modal()) app.obj_scroll -= GetMouseWheelMove() * 3;
    app.obj_scroll = fminf(fmaxf(app.obj_scroll, 0), fmaxf(0, f->object_count - visible + 1));

    if (f->object_count == 0) {
        text("The object registry is empty.", body.x + PAD, body.y + PAD, T->text);
        text("The target registered no objects, events show addresses only.", body.x + PAD, body.y + PAD + LH, T->dim);
    }

    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    int first = (int)app.obj_scroll;
    for (int k = 0; k <= (int)visible + 1; k++) {
        int i = first + k;
        if (i >= f->object_count) break;
        TrxObject *o = &f->objects[i];
        float y = body.y + k * ROW;
        Rectangle rr = { body.x, y, body.width, ROW };
        int hot = mouse_in(rr) && mouse_in(body) && !modal();
        if (hot) DrawRectangleRec(rr, T->codeFocused);
        float yy = ty(y, ROW), cx = r.x;
        char b[48];
        text_clip(trx_obj_type_name(o->type), cx + PAD, yy, col_w(&cols[0]) - PAD, T->op); cx += col_w(&cols[0]);
        float nx = cx + PAD;
        if (o->type == TRX_OBJ_THREAD)
            for (int l = 0; l < f->lane_count; l++)
                if (f->lanes[l].context == o->address) {
                    DrawRectangle((int)nx, (int)(y + ROW / 2 - 4), 8, 8, lane_color(l));
                    nx += 14;
                    break;
                }
        text_clip(o->name[0] ? o->name : "(no name)", nx, yy, col_w(&cols[1]) - (nx - cx), T->str); cx += col_w(&cols[1]);
        snprintf(b, sizeof b, "%08X", o->address); text(b, cx + PAD, yy, T->num); cx += col_w(&cols[2]);
        snprintf(b, sizeof b, "%08X", o->param1);  text(b, cx + PAD, yy, T->dim); cx += col_w(&cols[3]);
        snprintf(b, sizeof b, "%08X", o->param2);  text(b, cx + PAD, yy, T->dim); cx += col_w(&cols[4]);
        fmt_grouped(b, sizeof b, o->ref_count);   text(b, cx + PAD, yy, T->num); cx += col_w(&cols[5]);
        text(o->available ? "deleted" : "active", cx + PAD, yy, T->dim);
        hand(rr);
        if (clicked(rr)) {
            if (o->type == TRX_OBJ_THREAD) {
                app.search[0] = 0;
                app.lane_filter = -1;
                for (int l = 0; l < f->lane_count; l++) if (f->lanes[l].context == o->address) app.lane_filter = l;
                rebuild_rows();
                app.table_scroll = 0;
                app.tab = TAB_EVENTS;
            } else set_search(o->name);
        }
    }
    EndScissorMode();
}

/* ---------- Statistics ---------- */

static void draw_stats(Rectangle r)
{
    TrxFile *f = &app.f;
    DrawRectangleRec(r, T->panel2);
    float colw = (r.width - PAD * 6) / 2;
    float x0 = r.x + PAD * 2, x1 = x0 + colw + PAD * 2;
    if (mouse_in(r) && !modal()) app.stat_scroll = fmaxf(0, app.stat_scroll - GetMouseWheelMove() * ROW);
    float y = r.y + PAD - app.stat_scroll;

    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    text("Execution time per context", x0, y, T->op);
    text("Event types (click filters)", x1, y, T->op);
    float ya = y + LH + PAD, yb = ya;

    float namew = CW * 16;
    for (int l = 0; l < f->lane_count; l++) {
        TrxLane *ln = &f->lanes[l];
        double frac = f->total_time ? (double)ln->exec_time / (double)f->total_time : 0;
        text_clip(ln->name, x0, ty(ya, ROW), namew - CW, T->text);
        float bx = x0 + namew, bw = colw - namew - CW * 22;
        DrawRectangleRec((Rectangle){ bx, ya + 6, bw, ROW - 12 }, T->codeBg);
        DrawRectangleRec((Rectangle){ bx, ya + 6, (float)(bw * frac), ROW - 12 }, lane_color(l));
        char t[48], b[96], pc[16];
        fmt_time(t, sizeof t, (double)ln->exec_time);
        snprintf(pc, sizeof pc, "%5.1f%%", frac * 100);
        snprintf(b, sizeof b, "%s  %s", pc, t);
        text(b, bx + bw + CW, ty(ya, ROW), T->num);
        ya += ROW;
    }
    {
        double frac = f->total_time ? (double)f->idle_time / (double)f->total_time : 0;
        text_clip("Idle", x0, ty(ya, ROW), namew - CW, T->dim);
        float bx = x0 + namew, bw = colw - namew - CW * 22;
        DrawRectangleRec((Rectangle){ bx, ya + 6, bw, ROW - 12 }, T->codeBg);
        DrawRectangleRec((Rectangle){ bx, ya + 6, (float)(bw * frac), ROW - 12 }, T->codeFocused);
        char t[48], b[96], pc[16];
        fmt_time(t, sizeof t, (double)f->idle_time);
        snprintf(pc, sizeof pc, "%5.1f%%", frac * 100);
        snprintf(b, sizeof b, "%s  %s", pc, t);
        text(b, bx + bw + CW, ty(ya, ROW), T->num);
        ya += ROW;
    }
    text("Who has the CPU follows from the next thread that", x0, ya + PAD, T->dim);
    text("ThreadX records on resume/suspend (0 = idle).", x0, ya + PAD + LH, T->dim);

    uint32_t maxc = app.id_count_n ? app.id_counts[0].count : 1;
    for (int k = 0; k < app.id_count_n; k++) {
        IdCount *c = &app.id_counts[k];
        Rectangle rr = { x1 - PAD, yb, colw + PAD, ROW };
        int hot = mouse_in(rr) && !modal();
        if (hot) DrawRectangleRec(rr, T->codeFocused);
        TrxEvent tmp = { 0 };
        tmp.event_id = c->id;
        tmp.lane = -1;
        float nw = CW * 25;
        text_clip(trx_event_name(c->id), x1, ty(yb, ROW), nw - CW, cat_color(&tmp));
        float bx = x1 + nw, bw = colw - nw - CW * 8;
        DrawRectangleRec((Rectangle){ bx, yb + 6, bw, ROW - 12 }, T->codeBg);
        TrxCategory cat = trx_event_category(c->id);
        DrawRectangleRec((Rectangle){ bx, yb + 6, bw * c->count / maxc, ROW - 12 },
                         cat == TRX_CAT_ISR ? T->isr : cat == TRX_CAT_USER ? T->ok : T->selected);
        char b[32];
        fmt_grouped(b, sizeof b, c->count);
        text(b, bx + bw + CW, ty(yb, ROW), T->num);
        hand(rr);
        if (clicked(rr)) set_search(trx_event_name(c->id));
        yb += ROW;
    }
    float content = fmaxf(ya + LH * 2, yb) + app.stat_scroll - r.y + PAD;
    if (app.stat_scroll > content - r.height) app.stat_scroll = fmaxf(0, content - r.height);
    EndScissorMode();
}
/* metrics for the selected range, or for the whole trace without a range */
static void draw_metrics(Rectangle r)
{
    TrxFile *f = &app.f;
    DrawRectangleRec(r, T->panel2);
    const Metrics *M = metrics();
    if (!M) { text("Out of memory for the metrics.", r.x + PAD * 2, r.y + PAD, T->isr); return; }
    int events = M->last - M->first;
    int timed = !app.no_time && M->dur > 0;

    /* header: which range, buttons */
    float hh = 24 + PAD * 2;
    DrawRectangleRec((Rectangle){ r.x, r.y, r.width, hh }, T->panel1);
    DrawRectangle((int)r.x, (int)(r.y + hh - 1), (int)r.width, 1, T->border);
    float bx = r.x + r.width - PAD * 2, w;
    if (app.has_range) {
        float w1 = text_w("Clear range") + PAD * 2 + 4;
        float w2 = text_w("Zoom to range") + PAD * 2 + 4;
        bx -= w1;
        if (button(bx, r.y + PAD, "Clear range", 0, &w)) range_clear();
        bx -= w2 + 4;
        if (button(bx, r.y + PAD, "Zoom to range", 0, &w)) zoom_to_range();
    }
    {
        char h[256];
        if (app.has_range && events > 0) {
            char a[32], b[32], ta[48], tb[48];
            fmt_grouped(a, sizeof a, (unsigned long long)M->first);
            fmt_grouped(b, sizeof b, (unsigned long long)(M->last - 1));
            if (app.no_time) snprintf(h, sizeof h, "Range: events #%s to #%s", a, b);
            else {
                fmt_time(ta, sizeof ta, s_to_t(M->s0));
                fmt_time(tb, sizeof tb, s_to_t(M->s1));
                snprintf(h, sizeof h, "Range: %s to %s%s, events #%s to #%s", ta, tb, g_hz > 0 ? "" : " ticks", a, b);
            }
        } else if (app.has_range) snprintf(h, sizeof h, "Range without events");
        else snprintf(h, sizeof h, "Whole trace. For a range, drag on the time ruler or Shift+drag in the lanes.");
        text_clip(h, r.x + PAD * 2, ty(r.y + PAD, 24), bx - r.x - PAD * 4, app.has_range ? T->op : T->dim);
    }

    Rectangle body = { r.x, r.y + hh, r.width, r.height - hh };
    if (mouse_in(body) && !modal()) app.metric_scroll = fmaxf(0, app.metric_scroll - GetMouseWheelMove() * ROW);
    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    float x0 = body.x + PAD * 2, y0 = body.y + PAD - app.metric_scroll;

    /* left: key figures */
    float kw = CW * 26, lw = CW * 50;
    float y = y0;
    text("Key figures", x0, y, T->op);
    y += LH + PAD;
    char v[96], t1[48], t2[48];
    #define KV(label, val) do { text(label, x0, ty(y, ROW), T->dim); text(val, x0 + kw, ty(y, ROW), T->num); y += ROW; } while (0)

    if (app.no_time) snprintf(v, sizeof v, "– (no time source)");
    else { fmt_time(t1, sizeof t1, M->dur); snprintf(v, sizeof v, "%s%s", t1, g_hz > 0 ? "" : " ticks"); }
    KV("Duration", v);
    fmt_grouped(v, sizeof v, (unsigned long long)events);
    KV("Events", v);
    fmt_grouped(v, sizeof v, (unsigned long long)M->switches);
    KV("Context switches", v);
    fmt_rate(v, sizeof v, M->switches, timed ? M->dur : 0, events);
    KV("  Rate", v);
    if (timed && M->switches > 0) {
        fmt_time(t1, sizeof t1, M->dur / M->switches);
        snprintf(v, sizeof v, "%s%s", t1, g_hz > 0 ? "" : " ticks");
    } else snprintf(v, sizeof v, "–");
    KV("  mean interval", v);
    fmt_grouped(v, sizeof v, (unsigned long long)M->from_idle);
    KV("  of those from idle", v);
    fmt_grouped(v, sizeof v, (unsigned long long)M->to_idle);
    KV("Switches to idle", v);
    fmt_grouped(v, sizeof v, (unsigned long long)M->isr);
    KV(app.has_isr_enter ? "Interrupts (ISR_ENTER)" : "Interrupts", v);
    fmt_rate(v, sizeof v, M->isr, timed ? M->dur : 0, events);
    KV("  Rate", v);
    if (timed) {
        char pc[16];
        snprintf(pc, sizeof pc, "%.1f", 100.0 * M->idle / M->dur);
        fmt_time(t1, sizeof t1, M->idle);
        snprintf(v, sizeof v, "%s %%  %s", pc, t1);
        KV("Idle", v);
        fmt_time(t2, sizeof t2, M->idle_longest);
        KV("  longest period", t2);
    }
    #undef KV
    y += PAD;
    text("Context switch: the scheduler gives the CPU", x0, y, T->dim); y += LH;
    text("to a different thread (same scheduler model", x0, y, T->dim); y += LH;
    text("as in Statistics).", x0, y, T->dim); y += LH;
    float left_end = y;

    /* right (or below): per context */
    static const Col cols[] = { { "Context", 18 }, { "CPU share", 20 }, { "CPU time", 13 }, { "Activated", 10 }, { "Longest run", 14 } };
    int nc = (int)(sizeof cols / sizeof cols[0]);
    float tw = 0;
    for (int c = 0; c < nc; c++) tw += col_w(&cols[c]);
    float tx = x0 + lw + PAD * 2, ty0 = y0;
    if (tx + tw > body.x + body.width - PAD) { tx = x0; ty0 = left_end + PAD * 2; }
    text("Per context", tx, ty0, T->op);
    float hy = ty0 + LH + PAD;
    table_header((Rectangle){ tx, hy, tw, HEAD_H }, cols, nc);

    /* sorted by CPU time, interrupt lanes have no time of their own */
    static int order[4096];
    int on = 0;
    for (int l = 0; l < f->lane_count && on < 4096; l++) if (f->lanes[l].kind != 1) order[on++] = l;
    for (int i = 1; i < on; i++) {
        int k = order[i], j = i - 1;
        while (j >= 0 && (M->cpu[order[j]] < M->cpu[k] || (M->cpu[order[j]] == M->cpu[k] && M->acts[order[j]] < M->acts[k]))) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = k;
    }
    float ry = hy + HEAD_H;
    for (int i = 0; i < on; i++) {
        int l = order[i];
        int active = M->cpu[l] > 0 || M->acts[l] > 0;
        float cx = tx;
        DrawRectangle((int)(cx + PAD), (int)(ry + (ROW - 10) / 2), 10, 10, lane_color(l));
        text_clip(f->lanes[l].name, cx + PAD + 10 + PAD, ty(ry, ROW), col_w(&cols[0]) - PAD * 3 - 10, active ? T->text : T->dim);
        cx += col_w(&cols[0]);
        double frac = timed ? M->cpu[l] / M->dur : 0;
        float bw = CW * 11;
        DrawRectangleRec((Rectangle){ cx + PAD, ry + 6, bw, ROW - 12 }, T->codeBg);
        DrawRectangleRec((Rectangle){ cx + PAD, ry + 6, (float)(bw * frac), ROW - 12 }, lane_color(l));
        if (timed) { snprintf(v, sizeof v, "%5.1f%%", frac * 100); } else snprintf(v, sizeof v, "    –");
        text(v, cx + PAD + bw + CW, ty(ry, ROW), T->num);
        cx += col_w(&cols[1]);
        if (timed) fmt_time(v, sizeof v, M->cpu[l]); else snprintf(v, sizeof v, "–");
        text_clip(v, cx + PAD, ty(ry, ROW), col_w(&cols[2]) - PAD * 2, T->num);
        cx += col_w(&cols[2]);
        fmt_grouped(v, sizeof v, (unsigned long long)M->acts[l]);
        text(v, cx + PAD, ty(ry, ROW), T->num);
        cx += col_w(&cols[3]);
        if (timed) fmt_time(v, sizeof v, M->longest[l]); else snprintf(v, sizeof v, "–");
        text_clip(v, cx + PAD, ty(ry, ROW), col_w(&cols[4]) - PAD * 2, T->num);
        DrawRectangle((int)tx, (int)(ry + ROW - 1), (int)tw, 1, T->codeBg);
        ry += ROW;
    }
    if (!timed && !app.no_time) text("No time passes in the range (equal timestamps).", tx, ry + PAD, T->dim);
    if (g_hz <= 0 && !app.no_time) text("Times in ticks, rates per million ticks. Set \"Clock\" at the top for seconds.", tx, ry + PAD + LH, T->dim);

    float content = fmaxf(left_end, ry + LH * 3) + app.metric_scroll - body.y + PAD;
    if (app.metric_scroll > content - body.height) app.metric_scroll = fmaxf(0, content - body.height);
    EndScissorMode();
}

/* ---------- Keyboard ---------- */

/* "Clock" field: Enter applies, Esc discards, empty = ticks */
static void handle_hz_input(void)
{
    if (!app.hz_active) return;
    int c;
    while ((c = GetCharPressed()) > 0) {
        size_t n = strlen(app.hz_edit);
        if (c >= 32 && c < 127 && n + 1 < sizeof app.hz_edit) { app.hz_edit[n] = (char)c; app.hz_edit[n + 1] = 0; }
    }
    if ((key_hit(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && app.hz_edit[0])
        app.hz_edit[strlen(app.hz_edit) - 1] = 0;
    if (key_hit(KEY_ESCAPE)) app.hz_active = 0;
    if (key_hit(KEY_ENTER) || key_hit(KEY_KP_ENTER)) {
        double v = parse_hz(app.hz_edit);
        if (v < 0) snackbar(TextFormat("\"%s\" is not a clock rate. Examples: 200000000, 200M, 200 MHz", app.hz_edit));
        else { g_hz = v; app.hz_active = 0; app.snack[0] = 0; }
    }
}

static void handle_search_input(void)
{
    if (!app.search_active) return;
    int changed = 0, c;
    while ((c = GetCharPressed()) > 0) {
        size_t n = strlen(app.search);
        if (c >= 32 && c < 127 && n + 1 < sizeof app.search) { app.search[n] = (char)c; app.search[n + 1] = 0; changed = 1; }
    }
    if ((key_hit(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && app.search[0]) {
        app.search[strlen(app.search) - 1] = 0;
        changed = 1;
    }
    if (key_hit(KEY_ENTER) || key_hit(KEY_ESCAPE)) app.search_active = 0;
    if (changed) { rebuild_rows(); app.table_scroll = 0; app.tab = TAB_EVENTS; }
}

static void handle_keys(void)
{
    if (app.help_open) {
        if (key_hit(KEY_ESCAPE) || key_hit(KEY_ENTER) || key_hit(KEY_F1)) app.help_open = 0;
        GetCharPressed();
        return;
    }
    if (app.search_active || app.hz_active) return;
    int ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
    if (key_hit(KEY_F1)) { app.help_open = 1; return; }
    if (key_hit(KEY_T)) T = (T == &CLASSIC) ? &DARK : &CLASSIC;
    if (!app.loaded) return;
    if ((ctrl && key_hit(KEY_F)) || key_hit(KEY_SLASH)) { app.search_active = 1; GetCharPressed(); return; }

    int step = 0;
    if (key_hit(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN) || key_hit(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT)) step = 1;
    if (key_hit(KEY_UP) || IsKeyPressedRepeat(KEY_UP) || key_hit(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT)) step = -1;
    if (key_hit(KEY_PAGE_DOWN)) step = 20;
    if (key_hit(KEY_PAGE_UP)) step = -20;
    if (step && app.row_count) {
        int r = row_of_event(app.sel);
        if (r < 0) {
            int lo = 0;
            while (lo < app.row_count && app.rows[lo] < app.sel) lo++;
            r = step > 0 ? lo - 1 : lo;
        }
        r += step;
        if (r < 0) r = 0;
        if (r >= app.row_count) r = app.row_count - 1;
        select_event(app.rows[r], 0);
        reveal_row(r, (GetScreenHeight() * (1 - app.split) - 160) / ROW_H);
    }
    if (key_hit(KEY_HOME)) view_fit();
    if (key_hit(KEY_M)) set_axis_pref((app.axis_pref + 1) % 3);
    if (key_hit(KEY_Z)) zoom_to_selection();
    if (key_hit(KEY_EQUAL) || key_hit(KEY_KP_ADD)) { double c = app.view_start + app.view_span / 2; app.view_span *= 0.7; view_clamp(); app.view_start = c - app.view_span / 2; view_clamp(); }
    if (key_hit(KEY_MINUS) || key_hit(KEY_KP_SUBTRACT)) { double c = app.view_start + app.view_span / 2; app.view_span /= 0.7; view_clamp(); app.view_start = c - app.view_span / 2; view_clamp(); }
    if (key_hit(KEY_ONE)) app.tab = TAB_EVENTS;
    if (key_hit(KEY_TWO)) app.tab = TAB_OBJECTS;
    if (key_hit(KEY_THREE)) app.tab = TAB_STATS;
    if (key_hit(KEY_FOUR)) app.tab = TAB_METRICS;
    if (key_hit(KEY_ESCAPE)) {
        if (app.has_range) range_clear();   /* first the range, then filter and search */
        else if (app.lane_filter >= 0 || app.search[0]) { app.lane_filter = -1; app.search[0] = 0; rebuild_rows(); }
    }
}

/* ---------- Dialog: keyboard shortcuts ---------- */

static void draw_help(float W, float H)
{
    DrawRectangle(0, 0, (int)W, (int)H, Fade(BLACK, 0.4f));
    static const char *rows[][2] = {
        { "Mouse wheel",          "zoom the timeline around the pointer" },
        { "Drag, Shift+wheel",    "pan the timeline" },
        { "Click",                "select an event" },
        { "Arrows, Page Up/Down", "previous / next event" },
        { "Z",                    "zoom to the selected event" },
        { "Home",                 "show the whole trace" },
        { "M",                    "axis: auto, time, sequence" },
        { "/ or Ctrl+F",          "search" },
        { "Drag on time ruler",   "select a range for the metrics" },
        { "Shift+drag",           "select a range in the lanes" },
        { "Click on time ruler",  "clear the range" },
        { "Esc",                  "clear the range, then search and filter" },
        { "1, 2, 3, 4",           "Events, Objects, Statistics, Metrics" },
        { "T",                    "light / dark theme" },
        { "F1",                   "open this dialog" },
    };
    int n = (int)(sizeof rows / sizeof rows[0]);
    float kw = CW * 24;
    float w = kw + CW * 40 + PAD * 4;
    float h = TABS_H + PAD * 2 + n * (LH + 4) + PAD * 2 + 24 + PAD * 2;
    Rectangle d = { roundf((W - w) / 2), roundf((H - h) / 2), w, h };
    box(d, T->panel2);
    DrawRectangleRec((Rectangle){ d.x + 1, d.y + 1, d.width - 2, TABS_H - 1 }, T->panel1);
    DrawRectangle((int)d.x, (int)(d.y + TABS_H), (int)d.width, 1, T->border);
    text("Keyboard shortcuts", d.x + PAD * 2, ty(d.y, TABS_H), T->text);
    float y = d.y + TABS_H + PAD * 2;
    for (int i = 0; i < n; i++) {
        text(rows[i][0], d.x + PAD * 2, y, T->op);
        text(rows[i][1], d.x + PAD * 2 + kw, y, T->text);
        y += LH + 4;
    }
    float bw = text_w("Close") + PAD * 2 + 4;
    app.help_open = 0;   /* so the button in the dialog is clickable */
    int close = button(d.x + d.width - PAD * 2 - bw, d.y + d.height - PAD * 2 - 24, "Close", 0, NULL);
    app.help_open = !close;
    if (app.help_open && mpress() && !mouse_in(d) && !app.click_used) {
        app.help_open = 0;
        app.click_used = 1;
    }
}

/* ---------- Empty state and loading state ---------- */

static void draw_empty(Rectangle r)
{
    DrawRectangleRec(r, T->panel2);
    float x = r.x + PAD * 3, y = r.y + PAD * 3;
    text("No trace file open.", x, y, T->text);
    text("Drop a ThreadX .trx file into this window, or start with:", x, y + LH + 4, T->dim);
    Rectangle code = { x, y + LH * 2 + 14, CW * 44 + PAD * 2, ROW };
    box(code, T->codeBg);
    text("tracex_viewer file.trx --hz 1000000", code.x + PAD, ty(code.y, ROW), T->num);
    text("--hz is the clock of the timestamp source. Without it the viewer works in ticks.", x, code.y + ROW + PAD, T->dim);
}

static void draw_loading(Rectangle r, const char *name)
{
    DrawRectangleRec(r, T->panel2);
    text(TextFormat("Reading %s ...", name), r.x + PAD * 3, r.y + PAD * 3, T->text);
}

/* ---------- Status bar ---------- */

static void draw_status(float W, float H)
{
    float y = H - STATUS_H;
    DrawRectangle(0, (int)y, (int)W, (int)STATUS_H, T->panel1);
    DrawRectangle(0, (int)y, (int)W, 1, T->border);
    float right_x = W - PAD;
    if (app.loaded) {
        char a[64], b[64], c[160];
        if (app.seq_mode) snprintf(c, sizeof c, "Index %.0f  width %.0f events", fmax(0, app.view_start), app.view_span);
        else {
            fmt_time(a, sizeof a, fmax(0, app.view_start));
            fmt_time(b, sizeof b, app.view_span);
            snprintf(c, sizeof c, "From %s  width %s%s", a, b, g_hz > 0 ? "" : " ticks");
        }
        right_x = W - PAD - text_w(c);
        text(c, right_x, ty(y, STATUS_H), T->dim);
        const Metrics *M = app.has_range ? metrics() : NULL;
        if (M) {
            char d[48], rt[64], r2[200];
            if (app.no_time) { fmt_grouped(d, sizeof d, (unsigned long long)(M->last - M->first)); strcat(d, " events"); }
            else { fmt_time(d, sizeof d, M->dur); if (g_hz <= 0) strcat(d, " ticks"); }
            fmt_rate(rt, sizeof rt, M->switches, app.no_time ? 0 : M->dur, M->last - M->first);
            snprintf(r2, sizeof r2, "Range %s: %d context switches, %s", d, M->switches, rt);
            right_x -= text_w(r2) + CW * 3;
            text(r2, right_x, ty(y, STATUS_H), T->op);
        }
    }
    if (app.snack[0]) {
        if (GetTime() > app.snack_until) app.snack[0] = 0;
        else {
            text_clip(TextFormat("Error: %s", app.snack), PAD, ty(y, STATUS_H), right_x - PAD * 3, T->isr);
            return;
        }
    }
    if (app.loaded && app.info[0]) { text_clip(app.info, PAD, ty(y, STATUS_H), right_x - PAD * 3, T->op); return; }
    if (app.loaded && g_hz <= 0 && !app.no_time) {
        text_clip("Times in ticks. For seconds, enter the clock of the time source under \"Clock\" at the top (e.g. 200 MHz).",
                  PAD, ty(y, STATUS_H), right_x - PAD * 3, T->dim);
        return;
    }
    text("F1 keyboard shortcuts", PAD, ty(y, STATUS_H), T->dim);
}

/* ---------- main ---------- */

int main(int argc, char **argv)
{
    const char *file = NULL;
    const char *shot = NULL;       /* --screenshot image.png: render frames, save the image, quit */
    int shot_tab = 0, shot_w = 1440, shot_h = 900, shot_help = 0, shot_full = 0;
    const char *shot_search = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--hz") && i + 1 < argc) {
            g_hz = parse_hz(argv[++i]);
            if (g_hz < 0) { fprintf(stderr, "--hz %s: not a valid clock rate (e.g. 200000000, 200M, \"200 MHz\")\n", argv[i]); return 1; }
        }
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--tab") && i + 1 < argc) shot_tab = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &shot_w, &shot_h);
        else if (!strcmp(argv[i], "--search") && i + 1 < argc) shot_search = argv[++i];
        else if (!strcmp(argv[i], "--keys")) shot_help = 1;
        else if (!strcmp(argv[i], "--full")) shot_full = 1;
        else if (!strcmp(argv[i], "--sequence")) { app.axis_pref = 2; app.seq_mode = 1; }
        else if (!strcmp(argv[i], "--time")) app.axis_pref = 1;
        else if (!strcmp(argv[i], "--light")) T = &CLASSIC;
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf("Usage: %s [file.trx] [--hz CLOCK] [--time | --sequence] [--light]\n"
                   "  CLOCK: frequency of the time source, e.g. 200000000, 200M or \"200 MHz\"\n", argv[0]);
            return 0;
        } else file = argv[i];
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | (shot ? 0 : FLAG_WINDOW_HIGHDPI));
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(shot_w, shot_h, "TraceX Viewer");
    SetWindowMinSize(1000, 600);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    install_mouse_hook();
    load_fonts();

    app.sel = -1;
    app.hover_event = -1;
    app.lane_filter = -1;
    app.split = 0.5f;
    if (file) snprintf(app.pending, sizeof app.pending, "%s", file);
    int frames = 0, configured = 0;

    while (!WindowShouldClose()) {
        load_fonts();  /* only reloads when the window moves to a monitor with a different scale */
        collect_keys();
        SetMouseCursor(MOUSE_CURSOR_DEFAULT);
        app.click_used = 0;
        if (IsFileDropped()) {
            FilePathList dropped = LoadDroppedFiles();
            if (dropped.count > 0) snprintf(app.pending, sizeof app.pending, "%s", dropped.paths[0]);
            UnloadDroppedFiles(dropped);
        }

        handle_keys();          /* first, so Esc/Enter in a field does not also clear filters */
        handle_hz_input();
        handle_search_input();

        float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
        BeginDrawing();
        ClearBackground(T->panel1);

        Rectangle content = { 0, TOOLBAR_H, W, H - TOOLBAR_H - STATUS_H };
        if (app.pending[0]) {
            draw_loading(content, GetFileName(app.pending));
        } else if (!app.loaded) {
            draw_empty(content);
        } else {
            float tl_h = floorf((content.height - SPLIT) * app.split);
            Rectangle timeline = { 0, content.y, W, tl_h };
            Rectangle splitter = { 0, content.y + tl_h, W, SPLIT };
            float lower_y = splitter.y + SPLIT;
            float lower_h = content.y + content.height - lower_y;

            draw_timeline(timeline);

            DrawRectangleRec(splitter, T->panel1);
            DrawRectangle(0, (int)splitter.y, (int)W, 1, T->border);
            DrawRectangle(0, (int)(splitter.y + SPLIT - 1), (int)W, 1, T->border);
            if (mouse_in(splitter) && !modal()) {
                SetMouseCursor(MOUSE_CURSOR_RESIZE_NS);
                if (clicked(splitter)) app.drag_mode = 2;
            }
            if (app.drag_mode == 2) {
                SetMouseCursor(MOUSE_CURSOR_RESIZE_NS);
                app.split = fminf(fmaxf((GetMouseY() - content.y) / content.height, 0.25f), 0.75f);
            }

            float dw = app.tab == TAB_EVENTS ? fminf(CW * 46, W * 0.34f) : 0;
            Rectangle lower = { 0, lower_y, W - dw, lower_h };
            Rectangle tabs = { lower.x, lower.y, lower.width, TABS_H };
            Rectangle body = { lower.x, lower.y + TABS_H, lower.width, lower.height - TABS_H };
            if (app.tab == TAB_EVENTS) draw_events_table(body);
            else if (app.tab == TAB_OBJECTS) draw_objects(body);
            else if (app.tab == TAB_STATS) draw_stats(body);
            else draw_metrics(body);
            draw_tabs(tabs);
            if (dw) draw_details((Rectangle){ lower.x + lower.width, lower_y, dw, lower_h });
        }
        /* End drags only at the end of the frame: a trackpad tap delivers press and release
         * in the same frame, so the drag starts after the release check.
         * It also always ends once the button is no longer held, so a missed release
         * cannot lock up the controls. */
        if (app.drag_mode && (mrelease() || !IsMouseButtonDown(MOUSE_BUTTON_LEFT))) app.drag_mode = 0;

        if (app.loaded) {
            if (app.view_start != app.last_start || app.view_span != app.last_span) {
                app.view_changed_at = GetTime();
                app.last_start = app.view_start;
                app.last_span = app.view_span;
            }
            /* evaluate only once the view has rested for 0.35 s, or it jumps under the pointer */
            if (app.axis_pref == 0 && !app.drag_mode && GetTime() - app.view_changed_at > 0.35 && app.view_px > 0) {
                app.view_changed_at = 1e18;
                auto_axis();
            }
        }

        draw_toolbar(W);
        draw_status(W, H);
        if (app.help_open) draw_help(W, H);
        g_latch_press = g_latch_release = 0;   /* the next events arrive in EndDrawing */
        EndDrawing();

        /* load after the frame so the loading state is visible */
        if (app.pending[0]) {
            char p[1024];
            snprintf(p, sizeof p, "%s", app.pending);
            app.pending[0] = 0;
            open_file(p);
        }

        if (shot && app.loaded && !configured) {
            configured = 1;
            if (shot_search) set_search(shot_search);
            app.tab = (Tab)shot_tab;
            if (app.f.event_count > 200 && !shot_full) {
                app.sel = app.rows && app.row_count ? app.rows[app.row_count / 2] : app.f.event_count / 2;
                app.view_span = app.seq_mode ? 70 : (double)app.f.total_time / 60.0;
                view_center_on(app.sel, 1);
                int r = row_of_event(app.sel);
                app.table_scroll = r > 4 ? (float)r - 4 : 0;
            }
            app.help_open = shot_help;
        }
        if (shot && ++frames == (shot_full ? 60 : 4)) { TakeScreenshot(shot); break; }
    }

    if (app.loaded) trx_free(&app.f);
    free(app.rows);
    free(app.id_counts);
    CloseWindow();
    return 0;
}
