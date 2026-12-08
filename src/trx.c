#include "trx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Event names (event IDs from tx_trace.h) ---------- */

typedef struct {
    uint32_t    id;
    const char *name;
    const char *info[4];
} EventDef;

static const EventDef EVENT_DEFS[] = {
    {1,   "THREAD_RESUME",        {"Thread", "Previous state", "Stack pointer", "Next thread"}},
    {2,   "THREAD_SUSPEND",       {"Thread", "New state", "Stack pointer", "Next thread"}},
    {3,   "ISR_ENTER",            {"Stack pointer", "ISR number", "System state", "Preempt disable"}},
    {4,   "ISR_EXIT",             {"Stack pointer", "ISR number", "System state", "Preempt disable"}},
    {5,   "TIME_SLICE",           {"Next thread", "System state", "Preempt disable", "Stack pointer"}},
    {6,   "RUNNING",              {0, 0, 0, 0}},

    {10,  "BLOCK_ALLOCATE",       {"Block pool", "Memory", "Wait option", "Free blocks"}},
    {11,  "BLOCK_POOL_CREATE",    {"Block pool", "Pool start", "Block count", "Block size"}},
    {12,  "BLOCK_POOL_DELETE",    {"Block pool", "Stack pointer", 0, 0}},
    {13,  "BLOCK_POOL_INFO_GET",  {"Block pool", 0, 0, 0}},
    {14,  "BLOCK_POOL_PERF_INFO_GET", {"Block pool", 0, 0, 0}},
    {15,  "BLOCK_POOL_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {16,  "BLOCK_POOL_PRIORITIZE",{"Block pool", "Suspended", "Stack pointer", 0}},
    {17,  "BLOCK_RELEASE",        {"Block pool", "Memory", "Suspended", "Stack pointer"}},

    {20,  "BYTE_ALLOCATE",        {"Byte pool", "Memory", "Requested", "Wait option"}},
    {21,  "BYTE_POOL_CREATE",     {"Byte pool", "Pool start", "Pool size", "Stack pointer"}},
    {22,  "BYTE_POOL_DELETE",     {"Byte pool", "Stack pointer", 0, 0}},
    {23,  "BYTE_POOL_INFO_GET",   {"Byte pool", 0, 0, 0}},
    {24,  "BYTE_POOL_PERF_INFO_GET", {"Byte pool", 0, 0, 0}},
    {25,  "BYTE_POOL_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {26,  "BYTE_POOL_PRIORITIZE", {"Byte pool", "Suspended", "Stack pointer", 0}},
    {27,  "BYTE_RELEASE",         {"Byte pool", "Memory", "Suspended", "Free bytes"}},

    {30,  "EVENT_FLAGS_CREATE",   {"Event flags", "Stack pointer", 0, 0}},
    {31,  "EVENT_FLAGS_DELETE",   {"Event flags", "Stack pointer", 0, 0}},
    {32,  "EVENT_FLAGS_GET",      {"Event flags", "Requested flags", "Current flags", "Get option"}},
    {33,  "EVENT_FLAGS_INFO_GET", {"Event flags", 0, 0, 0}},
    {34,  "EVENT_FLAGS_PERF_INFO_GET", {"Event flags", 0, 0, 0}},
    {35,  "EVENT_FLAGS_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {36,  "EVENT_FLAGS_SET",      {"Event flags", "Flags to set", "Set option", "Suspended"}},
    {37,  "EVENT_FLAGS_SET_NOTIFY", {"Event flags", 0, 0, 0}},

    {40,  "INTERRUPT_CONTROL",    {"New interrupt mask", "Stack pointer", 0, 0}},

    {50,  "MUTEX_CREATE",         {"Mutex", "Inherit", "Stack pointer", 0}},
    {51,  "MUTEX_DELETE",         {"Mutex", "Stack pointer", 0, 0}},
    {52,  "MUTEX_GET",            {"Mutex", "Wait option", "Owner", "Owner count"}},
    {53,  "MUTEX_INFO_GET",       {"Mutex", 0, 0, 0}},
    {54,  "MUTEX_PERF_INFO_GET",  {"Mutex", 0, 0, 0}},
    {55,  "MUTEX_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {56,  "MUTEX_PRIORITIZE",     {"Mutex", "Suspended", "Stack pointer", 0}},
    {57,  "MUTEX_PUT",            {"Mutex", "Owner", "Owner count", "Stack pointer"}},

    {60,  "QUEUE_CREATE",         {"Queue", "Message size", "Queue start", "Queue size"}},
    {61,  "QUEUE_DELETE",         {"Queue", "Stack pointer", 0, 0}},
    {62,  "QUEUE_FLUSH",          {"Queue", "Stack pointer", 0, 0}},
    {63,  "QUEUE_FRONT_SEND",     {"Queue", "Source", "Wait option", "Enqueued"}},
    {64,  "QUEUE_INFO_GET",       {"Queue", 0, 0, 0}},
    {65,  "QUEUE_PERF_INFO_GET",  {"Queue", 0, 0, 0}},
    {66,  "QUEUE_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {67,  "QUEUE_PRIORITIZE",     {"Queue", "Suspended", "Stack pointer", 0}},
    {68,  "QUEUE_RECEIVE",        {"Queue", "Destination", "Wait option", "Enqueued"}},
    {69,  "QUEUE_SEND",           {"Queue", "Source", "Wait option", "Enqueued"}},
    {70,  "QUEUE_SEND_NOTIFY",    {"Queue", 0, 0, 0}},

    {80,  "SEMAPHORE_CEILING_PUT",{"Semaphore", "Count", "Suspended", "Ceiling"}},
    {81,  "SEMAPHORE_CREATE",     {"Semaphore", "Initial count", "Stack pointer", 0}},
    {82,  "SEMAPHORE_DELETE",     {"Semaphore", "Stack pointer", 0, 0}},
    {83,  "SEMAPHORE_GET",        {"Semaphore", "Wait option", "Count", "Stack pointer"}},
    {84,  "SEMAPHORE_INFO_GET",   {"Semaphore", 0, 0, 0}},
    {85,  "SEMAPHORE_PERF_INFO_GET", {"Semaphore", 0, 0, 0}},
    {86,  "SEMAPHORE_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {87,  "SEMAPHORE_PRIORITIZE", {"Semaphore", "Suspended", "Stack pointer", 0}},
    {88,  "SEMAPHORE_PUT",        {"Semaphore", "Count", "Suspended", "Ceiling"}},
    {89,  "SEMAPHORE_PUT_NOTIFY", {"Semaphore", 0, 0, 0}},

    {100, "THREAD_CREATE",        {"Thread", "Priority", "Stack pointer", "Stack size"}},
    {101, "THREAD_DELETE",        {"Thread", "Stack pointer", 0, 0}},
    {102, "THREAD_ENTRY_EXIT_NOTIFY", {"Thread", "Thread state", 0, 0}},
    {103, "THREAD_IDENTIFY",      {0, 0, 0, 0}},
    {104, "THREAD_INFO_GET",      {"Thread", "Thread state", 0, 0}},
    {105, "THREAD_PERF_INFO_GET", {"Thread", "Thread state", 0, 0}},
    {106, "THREAD_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
    {107, "THREAD_PREEMPTION_CHANGE", {"Thread", "New threshold", "Old threshold", "Thread state"}},
    {108, "THREAD_PRIORITY_CHANGE", {"Thread", "New priority", "Old priority", "Thread state"}},
    {109, "THREAD_RELINQUISH",    {"Stack pointer", "Next thread", 0, 0}},
    {110, "THREAD_RESET",         {"Thread", "Thread state", 0, 0}},
    {111, "THREAD_RESUME_API",    {"Thread", "Thread state", "Stack pointer", 0}},
    {112, "THREAD_SLEEP",         {"Ticks", "Thread state", "Stack pointer", 0}},
    {113, "THREAD_STACK_ERROR_NOTIFY", {0, 0, 0, 0}},
    {114, "THREAD_SUSPEND_API",   {"Thread", "Thread state", "Stack pointer", 0}},
    {115, "THREAD_TERMINATE",     {"Thread", "Thread state", "Stack pointer", 0}},
    {116, "THREAD_TIME_SLICE_CHANGE", {"Thread", "New time slice", "Old time slice", 0}},
    {117, "THREAD_WAIT_ABORT",    {"Thread", "Thread state", 0, 0}},

    {120, "TIME_GET",             {"Current time", "Stack pointer", 0, 0}},
    {121, "TIME_SET",             {"New time", 0, 0, 0}},
    {122, "TIMER_ACTIVATE",       {"Timer", 0, 0, 0}},
    {123, "TIMER_CHANGE",         {"Timer", "Initial ticks", "Reload ticks", 0}},
    {124, "TIMER_CREATE",         {"Timer", "Initial ticks", "Reload ticks", "Auto activate"}},
    {125, "TIMER_DEACTIVATE",     {"Timer", "Stack pointer", 0, 0}},
    {126, "TIMER_DELETE",         {"Timer", 0, 0, 0}},
    {127, "TIMER_INFO_GET",       {"Timer", 0, 0, 0}},
    {128, "TIMER_PERF_INFO_GET",  {"Timer", 0, 0, 0}},
    {129, "TIMER_PERF_SYS_INFO_GET", {0, 0, 0, 0}},
};

static const EventDef *find_def(uint32_t id)
{
    size_t n = sizeof(EVENT_DEFS) / sizeof(EVENT_DEFS[0]);
    for (size_t i = 0; i < n; i++)
        if (EVENT_DEFS[i].id == id) return &EVENT_DEFS[i];
    return NULL;
}

const char *trx_event_name(uint32_t id)
{
    static char buf[4][32];
    static int  ring = 0;
    const EventDef *d = find_def(id);
    if (d) return d->name;
    char *b = buf[ring++ & 3];
    if (id >= TRX_USER_EVENT_START) snprintf(b, 32, "USER_%u", id);
    else snprintf(b, 32, "EVENT_%u", id);
    return b;
}

TrxCategory trx_event_category(uint32_t id)
{
    if (id == 1 || id == 2 || id == 5 || id == 6) return TRX_CAT_THREAD_STATE;
    if (id == 3 || id == 4) return TRX_CAT_ISR;
    if (id >= TRX_USER_EVENT_START) return TRX_CAT_USER;
    if (find_def(id)) return TRX_CAT_API;
    return TRX_CAT_OTHER;
}

const char *trx_event_info_label(uint32_t id, int field)
{
    const EventDef *d = find_def(id);
    if (!d || field < 0 || field > 3) return NULL;
    return d->info[field];
}

int trx_event_info_is_state(uint32_t id, int field)
{
    const char *l = trx_event_info_label(id, field);
    if (!l) return 0;
    return strstr(l, "state") != NULL && strstr(l, "System") == NULL;
}

const char *trx_obj_type_name(uint8_t type)
{
    switch (type) {
    case TRX_OBJ_THREAD:      return "Thread";
    case TRX_OBJ_TIMER:       return "Timer";
    case TRX_OBJ_QUEUE:       return "Queue";
    case TRX_OBJ_SEMAPHORE:   return "Semaphore";
    case TRX_OBJ_MUTEX:       return "Mutex";
    case TRX_OBJ_EVENT_FLAGS: return "Event flags";
    case TRX_OBJ_BLOCK_POOL:  return "Block pool";
    case TRX_OBJ_BYTE_POOL:   return "Byte pool";
    default:                  return "Other";
    }
}

const char *trx_thread_state_name(uint32_t s)
{
    static const char *names[] = {
        "READY", "COMPLETED", "TERMINATED", "SUSPENDED", "SLEEP", "QUEUE_SUSP",
        "SEMAPHORE_SUSP", "EVENT_FLAG", "BLOCK_MEMORY", "BYTE_MEMORY", "IO_DRIVER",
        "FILE", "TCP_IP", "MUTEX_SUSP", "PRIORITY_CHANGE"
    };
    if (s < sizeof(names) / sizeof(names[0])) return names[s];
    return NULL;
}

/* ---------- Reading ---------- */

typedef struct {
    const uint8_t *data;
    size_t size;
    int be;
} Reader;

static uint32_t rd32(const Reader *r, size_t off)
{
    const uint8_t *p = r->data + off;
    if (r->be) return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}

static uint16_t rd16(const Reader *r, size_t off)
{
    const uint8_t *p = r->data + off;
    if (r->be) return (uint16_t)((p[0] << 8) | p[1]);
    return (uint16_t)((p[1] << 8) | p[0]);
}

static int ptr_to_off(const TrxFile *f, uint32_t ptr, size_t *off)
{
    if (ptr < f->header.trace_base_address) return 0;
    size_t o = (size_t)(ptr - f->header.trace_base_address);
    if (o > f->file_size) return 0;
    *off = o;
    return 1;
}

const TrxObject *trx_find_object(const TrxFile *f, uint32_t address)
{
    if (address == 0) return NULL;
    for (int i = 0; i < f->object_count; i++)
        if (f->objects[i].address == address) return &f->objects[i];
    return NULL;
}

const char *trx_context_name(const TrxFile *f, uint32_t context)
{
    if (context == TRX_CTX_ISR) return "Interrupt";
    if (context == TRX_CTX_INIT) return "Initialization";
    for (int i = 0; i < f->lane_count; i++)
        if (f->lanes[i].context == context) return f->lanes[i].name;
    return "?";
}

static int lane_for(TrxFile *f, uint32_t ctx, int *cap)
{
    for (int i = 0; i < f->lane_count; i++)
        if (f->lanes[i].context == ctx) return i;
    if (f->lane_count == *cap) {
        *cap = *cap ? *cap * 2 : 16;
        f->lanes = realloc(f->lanes, sizeof(TrxLane) * (size_t)*cap);
    }
    TrxLane *l = &f->lanes[f->lane_count];
    memset(l, 0, sizeof(*l));
    l->context = ctx;
    if (ctx == TRX_CTX_ISR) { l->kind = 1; snprintf(l->name, sizeof l->name, "Interrupt"); }
    else if (ctx == TRX_CTX_INIT) { l->kind = 2; snprintf(l->name, sizeof l->name, "Initialization"); }
    else {
        const TrxObject *o = trx_find_object(f, ctx);
        if (o && o->name[0]) snprintf(l->name, sizeof l->name, "%s", o->name);
        else snprintf(l->name, sizeof l->name, "Thread 0x%08X", ctx);
    }
    return f->lane_count++;
}

int trx_load(const char *path, TrxFile *f)
{
    memset(f, 0, sizeof(*f));

    FILE *fp = fopen(path, "rb");
    if (!fp) { snprintf(f->error, sizeof f->error, "Cannot open file: %s", path); return 0; }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 48) { fclose(fp); snprintf(f->error, sizeof f->error, "File too small for a TraceX header (%ld bytes)", sz); return 0; }
    uint8_t *data = malloc((size_t)sz);
    if (!data || fread(data, 1, (size_t)sz, fp) != (size_t)sz) {
        fclose(fp); free(data);
        snprintf(f->error, sizeof f->error, "Read error");
        return 0;
    }
    fclose(fp);
    f->file_size = (size_t)sz;

    Reader r = { data, (size_t)sz, 0 };
    if (rd32(&r, 0) != TRX_HEADER_ID) {
        r.be = 1;
        if (rd32(&r, 0) != TRX_HEADER_ID) {
            free(data);
            snprintf(f->error, sizeof f->error, "Not a TraceX file: header ID 0x%08X instead of 0x54585442 (\"TXTB\")", rd32(&r, 0));
            return 0;
        }
    }
    f->big_endian = r.be;

    TrxHeader *h = &f->header;
    h->id                 = rd32(&r, 0);
    h->timer_valid_mask   = rd32(&r, 4);
    h->trace_base_address = rd32(&r, 8);
    h->registry_start     = rd32(&r, 12);
    h->reserved1          = rd16(&r, 16);
    h->registry_name_size = rd16(&r, 18);
    h->registry_end       = rd32(&r, 20);
    h->buffer_start       = rd32(&r, 24);
    h->buffer_end         = rd32(&r, 28);
    h->buffer_current     = rd32(&r, 32);

    size_t reg_s, reg_e, buf_s, buf_e, buf_c;
    if (!ptr_to_off(f, h->registry_start, &reg_s) || !ptr_to_off(f, h->registry_end, &reg_e) ||
        !ptr_to_off(f, h->buffer_start, &buf_s) || !ptr_to_off(f, h->buffer_end, &buf_e) ||
        !ptr_to_off(f, h->buffer_current, &buf_c)) {
        free(data);
        snprintf(f->error, sizeof f->error, "Header pointers lie outside the file (base 0x%08X)", h->trace_base_address);
        return 0;
    }

    /* --- Object registry --- */
    size_t entry_size = 16u + h->registry_name_size;
    if (reg_e > reg_s && entry_size > 16) {
        int max = (int)((reg_e - reg_s) / entry_size);
        f->objects = calloc((size_t)max + 1, sizeof(TrxObject));
        for (int i = 0; i < max; i++) {
            size_t o = reg_s + (size_t)i * entry_size;
            if (o + entry_size > f->file_size) break;
            uint32_t addr = rd32(&r, o + 4);
            if (addr == 0) continue;
            TrxObject *ob = &f->objects[f->object_count++];
            ob->available = data[o];
            ob->type      = data[o + 1];
            ob->address   = addr;
            ob->param1    = rd32(&r, o + 8);
            ob->param2    = rd32(&r, o + 12);
            size_t n = h->registry_name_size < sizeof(ob->name) - 1 ? h->registry_name_size : sizeof(ob->name) - 1;
            memcpy(ob->name, data + o + 16, n);
            ob->name[n] = 0;
            for (size_t k = 0; k < n && ob->name[k]; k++)
                if ((unsigned char)ob->name[k] < 32) ob->name[k] = '?';
        }
    }

    /* --- Trace buffer (ring): the oldest entry is at buffer_current --- */
    if (buf_e <= buf_s || buf_e > f->file_size) {
        free(data);
        snprintf(f->error, sizeof f->error, "Invalid trace buffer");
        return 0;
    }
    int slots = (int)((buf_e - buf_s) / 32);
    int cur   = (int)((buf_c - buf_s) / 32);
    if (cur < 0 || cur >= slots) cur = 0;
    f->slot_count = slots;
    f->events = calloc((size_t)slots + 1, sizeof(TrxEvent));

    uint32_t mask = h->timer_valid_mask ? h->timer_valid_mask : 0xFFFFFFFFu;
    int lane_cap = 0;
    uint64_t t = 0;
    uint32_t prev_raw = 0;
    int have_prev = 0;

    for (int k = 0; k < slots; k++) {
        int s = (cur + k) % slots;
        size_t o = buf_s + (size_t)s * 32;
        uint32_t id = rd32(&r, o + 8);
        if (id == 0) continue;
        TrxEvent *e = &f->events[f->event_count++];
        e->context       = rd32(&r, o + 0);
        e->priority      = rd32(&r, o + 4);
        e->event_id      = id;
        e->raw_timestamp = rd32(&r, o + 12);
        for (int i = 0; i < 4; i++) e->info[i] = rd32(&r, o + 16 + 4 * (size_t)i);
        e->slot = (uint32_t)s;
        if (have_prev) t += (uint64_t)((e->raw_timestamp - prev_raw) & mask);
        prev_raw = e->raw_timestamp;
        have_prev = 1;
        e->time = t;
    }
    /* Wrapped: the slot at buffer_current (the next one to be overwritten) is already in use */
    {
        size_t o_cur = buf_s + (size_t)cur * 32;
        f->wrapped = rd32(&r, o_cur + 8) != 0 && cur != 0;
    }
    f->total_time = f->event_count ? f->events[f->event_count - 1].time : 0;

    /* --- Lanes: all registered threads first, then whatever appears in events --- */
    for (int i = 0; i < f->object_count; i++)
        if (f->objects[i].type == TRX_OBJ_THREAD) lane_for(f, f->objects[i].address, &lane_cap);
    for (int i = 0; i < f->event_count; i++) {
        TrxEvent *e = &f->events[i];
        e->lane = lane_for(f, e->context, &lane_cap);
        f->lanes[e->lane].event_count++;
        for (int k = 0; k < 4; k++) {
            if (e->info[k] == 0) continue;
            for (int j = 0; j < f->object_count; j++)
                if (f->objects[j].address == e->info[k]) { f->objects[j].ref_count++; break; }
        }
    }
    /* Interrupt and init go last */
    for (int pass = 0; pass < 2; pass++) {
        int kind = pass == 0 ? 2 : 1;
        for (int i = 0; i < f->lane_count; i++) {
            if (f->lanes[i].kind != kind) continue;
            TrxLane tmp = f->lanes[i];
            memmove(&f->lanes[i], &f->lanes[i + 1], sizeof(TrxLane) * (size_t)(f->lane_count - i - 1));
            f->lanes[f->lane_count - 1] = tmp;
            break;
        }
    }
    for (int i = 0; i < f->event_count; i++)
        for (int l = 0; l < f->lane_count; l++)
            if (f->lanes[l].context == f->events[i].context) { f->events[i].lane = l; break; }

    /* Scheduler model: who has the CPU between event i and i+1?
     * ThreadX records the next thread (0 = idle):
     *   THREAD_SUSPEND / THREAD_RESUME: info 4, TIME_SLICE: info 1, RELINQUISH: info 2.
     * Events in ISR context have no duration without ISR_ENTER/EXIT: the time after them
     * belongs to the thread the scheduler resumes after the interrupt. */
    {
        uint32_t run = 0;   /* 0 = idle */
        for (int i = 0; i < f->event_count; i++) {
            TrxEvent *e = &f->events[i];
            int isr = e->context == TRX_CTX_ISR;
            if (e->context == TRX_CTX_INIT) run = TRX_CTX_INIT;
            else if (!isr) run = e->context;
            switch (e->event_id) {
            case 1:   if (e->info[3]) run = e->info[3]; break;
            case 2:   run = e->info[3]; break;
            case 5:   if (e->info[0]) run = e->info[0]; break;
            case 109: if (e->info[1]) run = e->info[1]; break;
            default:  break;
            }
            e->owner_ctx = run;
        }
        for (int i = 0; i < f->event_count; i++) {
            TrxEvent *e = &f->events[i];
            e->owner = e->owner_ctx ? lane_for(f, e->owner_ctx, &lane_cap) : -1;
        }
        /* lane_for may have added new threads: move interrupt/init back to the end */
        for (int pass = 0; pass < 2; pass++) {
            int kind = pass == 0 ? 2 : 1;
            for (int i = 0; i < f->lane_count - 1; i++) {
                if (f->lanes[i].kind != kind) continue;
                TrxLane tmp = f->lanes[i];
                memmove(&f->lanes[i], &f->lanes[i + 1], sizeof(TrxLane) * (size_t)(f->lane_count - i - 1));
                f->lanes[f->lane_count - 1] = tmp;
                break;
            }
        }
        for (int i = 0; i < f->event_count; i++) {
            TrxEvent *e = &f->events[i];
            e->lane = -1;
            e->owner = -1;
            for (int l = 0; l < f->lane_count; l++) {
                if (f->lanes[l].context == e->context) e->lane = l;
                if (e->owner_ctx && f->lanes[l].context == e->owner_ctx) e->owner = l;
            }
        }
        for (int l = 0; l < f->lane_count; l++) f->lanes[l].exec_time = 0;
        f->idle_time = 0;
        for (int i = 0; i + 1 < f->event_count; i++) {
            uint64_t dt = f->events[i + 1].time - f->events[i].time;
            if (f->events[i].owner >= 0) f->lanes[f->events[i].owner].exec_time += dt;
            else f->idle_time += dt;
        }
    }

    free(data);
    if (f->event_count == 0) {
        snprintf(f->error, sizeof f->error, "Trace buffer contains no events (%d slots)", slots);
    }
    return 1;
}

void trx_free(TrxFile *f)
{
    free(f->objects);
    free(f->events);
    free(f->lanes);
    memset(f, 0, sizeof(*f));
}
