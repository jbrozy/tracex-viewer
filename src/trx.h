/*
 * trx.h - parser for TraceX files (ThreadX / Azure RTOS / Eclipse ThreadX trace buffers)
 *
 * Layout of a .trx file (see tx_trace.h):
 *   [control header 48 bytes][object registry][trace buffer (ring buffer, 32 bytes per entry)]
 * All pointers in the header are target addresses; file offset = pointer - trace_base_address.
 */
#ifndef TRX_H
#define TRX_H

#include <stdint.h>
#include <stddef.h>

#define TRX_HEADER_ID          0x54585442u  /* "TXTB" */
#define TRX_CTX_ISR            0xFFFFFFFFu
#define TRX_CTX_INIT           0xF0F0F0F0u
#define TRX_USER_EVENT_START   4096u

typedef enum {
    TRX_OBJ_UNKNOWN = 0,
    TRX_OBJ_THREAD = 1,
    TRX_OBJ_TIMER = 2,
    TRX_OBJ_QUEUE = 3,
    TRX_OBJ_SEMAPHORE = 4,
    TRX_OBJ_MUTEX = 5,
    TRX_OBJ_EVENT_FLAGS = 6,
    TRX_OBJ_BLOCK_POOL = 7,
    TRX_OBJ_BYTE_POOL = 8
} TrxObjType;

typedef enum {
    TRX_CAT_THREAD_STATE = 0,  /* resume, suspend, running, time slice */
    TRX_CAT_ISR,
    TRX_CAT_API,
    TRX_CAT_USER,
    TRX_CAT_OTHER,
    TRX_CAT_COUNT
} TrxCategory;

typedef struct {
    uint32_t id;
    uint32_t timer_valid_mask;
    uint32_t trace_base_address;
    uint32_t registry_start;
    uint16_t reserved1;
    uint16_t registry_name_size;
    uint32_t registry_end;
    uint32_t buffer_start;
    uint32_t buffer_end;
    uint32_t buffer_current;
} TrxHeader;

typedef struct {
    uint32_t address;      /* object address on the target */
    uint32_t param1;
    uint32_t param2;
    uint8_t  type;
    uint8_t  available;    /* !=0: entry marked free (object deleted) */
    char     name[64];
    uint32_t ref_count;    /* how often the address appears in events */
} TrxObject;

typedef struct {
    uint32_t context;      /* thread pointer, 0xFFFFFFFF = ISR, 0xF0F0F0F0 = init */
    uint32_t priority;     /* thread context: priority (lower 16 bits) */
    uint32_t event_id;
    uint32_t raw_timestamp;
    uint32_t info[4];
    uint64_t time;         /* unwrapped time relative to the first event */
    int32_t  lane;         /* index into TrxFile.lanes */
    int32_t  owner;        /* lane that has the CPU from this event to the next; -1 = idle */
    uint32_t owner_ctx;
    uint32_t slot;         /* position in the ring buffer */
} TrxEvent;

typedef struct {
    uint32_t context;
    char     name[64];
    uint64_t exec_time;    /* CPU time from the scheduler model (see trx.c) */
    uint32_t event_count;
    int      kind;         /* 0 = thread, 1 = ISR, 2 = init */
} TrxLane;

typedef struct {
    TrxHeader header;
    int       big_endian;
    size_t    file_size;

    TrxObject *objects;
    int        object_count;

    TrxEvent  *events;     /* chronological, without empty slots */
    int        event_count;
    int        slot_count;
    int        wrapped;    /* ring buffer has wrapped */

    TrxLane   *lanes;
    int        lane_count;

    uint64_t   total_time;
    uint64_t   idle_time;  /* time in which no thread ran */
    char       error[256];
} TrxFile;

int         trx_load(const char *path, TrxFile *out);
void        trx_free(TrxFile *f);

const char *trx_event_name(uint32_t id);
TrxCategory trx_event_category(uint32_t id);
const char *trx_event_info_label(uint32_t id, int field); /* NULL = raw value without meaning */
const char *trx_obj_type_name(uint8_t type);
const char *trx_thread_state_name(uint32_t state);
int         trx_event_info_is_state(uint32_t id, int field);

const TrxObject *trx_find_object(const TrxFile *f, uint32_t address);
const char      *trx_context_name(const TrxFile *f, uint32_t context);

#endif
