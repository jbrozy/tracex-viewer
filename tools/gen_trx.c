/*
 * gen_trx.c - erzeugt eine synthetische TraceX-Datei zum Testen des Viewers.
 *
 *   gen_trx [-o datei.trx] [-s slots] [-n events] [-b]
 *     -s  Groesse des Ringpuffers in Eintraegen (Standard 4096)
 *     -n  Anzahl erzeugter Events (Standard 6000, > slots erzeugt einen Ueberlauf)
 *     -b  Big-Endian schreiben
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BASE       0x20010000u
#define NAME_SIZE  32
#define REG_SLOTS  24
#define CTX_ISR    0xFFFFFFFFu
#define CTX_INIT   0xF0F0F0F0u

static uint8_t *buf;
static int big_endian;

static void w32(size_t off, uint32_t v)
{
    uint8_t *p = buf + off;
    if (big_endian) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (uint8_t)v; }
    else            { p[3] = v >> 24; p[2] = v >> 16; p[1] = v >> 8; p[0] = (uint8_t)v; }
}
static void w16(size_t off, uint16_t v)
{
    uint8_t *p = buf + off;
    if (big_endian) { p[0] = v >> 8; p[1] = (uint8_t)v; }
    else            { p[1] = v >> 8; p[0] = (uint8_t)v; }
}

typedef struct { uint8_t type; uint32_t addr; uint32_t p1, p2; const char *name; } Obj;

enum { T_SENSOR, T_CONTROL, T_CANRX, T_LOGGER, T_WATCHDOG, T_UI, T_COUNT };
static Obj objs[] = {
    {1, 0x20001000, 4, 0, "sensor_task"},
    {1, 0x20001200, 2, 0, "control_loop"},
    {1, 0x20001400, 3, 0, "can_rx"},
    {1, 0x20001600, 10, 0, "logger"},
    {1, 0x20001800, 1, 0, "watchdog"},
    {1, 0x20001A00, 12, 0, "ui_task"},
    {3, 0x20002000, 16, 8, "can_queue"},
    {3, 0x20002100, 32, 4, "log_queue"},
    {4, 0x20002200, 0, 0, "adc_sem"},
    {5, 0x20002300, 1, 0, "i2c_mutex"},
    {6, 0x20002400, 0, 0, "sys_events"},
    {8, 0x20002500, 0x8000, 0, "heap"},
    {7, 0x20002600, 32, 64, "msg_pool"},
    {2, 0x20002700, 10, 10, "tick_timer"},
};
#define OBJ(i) (objs[i].addr)
enum { O_CANQ = 6, O_LOGQ, O_ADCSEM, O_I2C, O_EVT, O_HEAP, O_POOL, O_TIMER };

static size_t buf_start;
static int slots, wpos;
static uint32_t now;

static uint32_t rnd(uint32_t n) { return (uint32_t)(rand() % (int)n); }

static void ev(uint32_t ctx, uint32_t prio, uint32_t id, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    size_t o = buf_start + (size_t)wpos * 32;
    w32(o, ctx); w32(o + 4, prio); w32(o + 8, id); w32(o + 12, now);
    w32(o + 16, a); w32(o + 20, b); w32(o + 24, c); w32(o + 28, d);
    wpos = (wpos + 1) % slots;
}

int main(int argc, char **argv)
{
    const char *out = "beispiel.trx";
    int n = 6000;
    slots = 4096;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) slots = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-n") && i + 1 < argc) n = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-b")) big_endian = 1;
        else { fprintf(stderr, "Aufruf: %s [-o datei.trx] [-s slots] [-n events] [-b]\n", argv[0]); return 1; }
    }
    if (slots < 16) slots = 16;
    srand(42);

    size_t reg_start = 48, entry = 16 + NAME_SIZE;
    size_t reg_end = reg_start + REG_SLOTS * entry;
    buf_start = reg_end;
    size_t buf_end = buf_start + (size_t)slots * 32;
    buf = calloc(1, buf_end);

    /* Registry; leere Eintraege sind "available" = 1 */
    int nobj = (int)(sizeof objs / sizeof objs[0]);
    for (int i = 0; i < REG_SLOTS; i++) {
        size_t o = reg_start + (size_t)i * entry;
        if (i >= nobj) { buf[o] = 1; continue; }
        buf[o] = 0; buf[o + 1] = objs[i].type;
        w32(o + 4, objs[i].addr); w32(o + 8, objs[i].p1); w32(o + 12, objs[i].p2);
        strncpy((char *)buf + o + 16, objs[i].name, NAME_SIZE - 1);
    }

    now = 0xFFFF0000u; /* Zeitstempel laeuft im Trace ueber */
    int count = 0;

    /* Initialisierung */
    for (int i = 0; i < nobj && count < n; i++, count++) {
        now += 40 + rnd(30);
        uint32_t id = objs[i].type == 1 ? 100 : objs[i].type == 3 ? 60 : objs[i].type == 4 ? 81 :
                      objs[i].type == 5 ? 50 : objs[i].type == 6 ? 30 : objs[i].type == 8 ? 21 :
                      objs[i].type == 7 ? 11 : 124;
        ev(CTX_INIT, 0, id, objs[i].addr, objs[i].p1, 0x20030000 + (uint32_t)i * 0x400, objs[i].p2);
    }

    int run = T_WATCHDOG;
    #define TP(t) OBJ(t), objs[t].p1
    while (count < n) {
        int r = (int)rnd(100);
        now += 20 + rnd(400);

        if (r < 18) {
            /* Timer- oder CAN-Interrupt weckt einen Thread */
            uint32_t isr = rnd(2) ? 15 : 36;
            uint32_t sp = 0x20008F00 - rnd(64) * 4;
            ev(CTX_ISR, 1, 3, sp, isr, 1, 0); count++;
            now += 5 + rnd(20);
            int woken;
            if (isr == 36) { ev(CTX_ISR, 1, 69, OBJ(O_CANQ), 0x20009000, 0, 1 + rnd(4)); woken = T_CANRX; }
            else           { ev(CTX_ISR, 1, 88, OBJ(O_ADCSEM), 1, 1, 0); woken = T_SENSOR; }
            count++;
            now += 3 + rnd(10);
            ev(CTX_ISR, 1, 1, OBJ(woken), 3 + rnd(4), sp, OBJ(woken)); count++;
            now += 4 + rnd(10);
            ev(CTX_ISR, 1, 4, sp, isr, 1, 0); count++;
            if (objs[woken].p1 < objs[run].p1) { now += 2; ev(OBJ(woken), objs[woken].p1, 6, 0, 0, 0, 0); count++; run = woken; }
        } else if (r < 40) {
            /* Thread blockiert und gibt ab */
            int next = (int)rnd(T_COUNT);
            if (next == run) next = (next + 1) % T_COUNT;
            uint32_t state = run == T_CANRX ? 5 : run == T_SENSOR ? 6 : run == T_LOGGER ? 5 : 4;
            if (state == 5) ev(TP(run), 68, run == T_CANRX ? OBJ(O_CANQ) : OBJ(O_LOGQ), 0x2000A000, 0xFFFFFFFF, 0);
            else if (state == 6) ev(TP(run), 83, OBJ(O_ADCSEM), 0xFFFFFFFF, 0, 0x20008000);
            else ev(TP(run), 112, 10 + rnd(90), 0, 0x20008000, 0);
            count++;
            now += 6 + rnd(12);
            ev(TP(run), 2, OBJ(run), state, 0x20008000, OBJ(next)); count++;
            now += 8 + rnd(10);
            run = next;
            ev(TP(run), 6, 0, 0, 0, 0); count++;
        } else if (r < 55) {
            ev(TP(run), 52, OBJ(O_I2C), 0xFFFFFFFF, 0, 0); count++;
            now += 80 + rnd(300);
            ev(TP(run), 57, OBJ(O_I2C), OBJ(run), 0, 0x20008000); count++;
        } else if (r < 66) {
            uint32_t mem = 0x20020000 + rnd(1024) * 16;
            uint32_t sz = 16 * (1 + rnd(32));
            ev(TP(run), 20, OBJ(O_HEAP), mem, sz, 0); count++;
            now += 50 + rnd(200);
            ev(TP(run), 27, OBJ(O_HEAP), mem, 0, 0x6000 + rnd(0x1000)); count++;
        } else if (r < 74) {
            ev(TP(run), 69, OBJ(O_LOGQ), 0x2000B000, 0, rnd(4)); count++;
        } else if (r < 80) {
            ev(TP(run), 36, OBJ(O_EVT), 1u << rnd(8), 0, rnd(2)); count++;
        } else if (r < 86) {
            uint32_t mem = 0x20028000 + rnd(32) * 64;
            ev(TP(run), 10, OBJ(O_POOL), mem, 0, 20 + rnd(10)); count++;
            now += 30 + rnd(100);
            ev(TP(run), 17, OBJ(O_POOL), mem, 0, 0x20008000); count++;
        } else if (r < 92) {
            ev(TP(run), 4096 + rnd(4), rnd(1000), rnd(0xFFFF), 0, 0); count++;
        } else if (r < 96) {
            int next = (int)rnd(T_COUNT);
            ev(TP(run), 5, OBJ(next), 0, 0, 0x20008000); count++;
            run = next;
        } else {
            ev(TP(run), 120, now / 1000, 0x20008000, 0, 0); count++;
        }
    }

    /* Header */
    w32(0, 0x54585442u);
    w32(4, 0xFFFFFFFFu);
    w32(8, BASE);
    w32(12, BASE + (uint32_t)reg_start);
    w16(16, 0);
    w16(18, NAME_SIZE);
    w32(20, BASE + (uint32_t)reg_end);
    w32(24, BASE + (uint32_t)buf_start);
    w32(28, BASE + (uint32_t)buf_end);
    w32(32, BASE + (uint32_t)(buf_start + (size_t)wpos * 32));

    FILE *fp = fopen(out, "wb");
    if (!fp) { perror(out); return 1; }
    fwrite(buf, 1, buf_end, fp);
    fclose(fp);
    printf("%s: %d Events geschrieben, %d Slots, %s\n", out, count, slots, big_endian ? "Big-Endian" : "Little-Endian");
    free(buf);
    return 0;
}
