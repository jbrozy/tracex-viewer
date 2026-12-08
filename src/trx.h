/*
 * trx.h - Parser fuer TraceX-Dateien (ThreadX / Azure RTOS / Eclipse ThreadX Trace-Puffer)
 *
 * Aufbau einer .trx-Datei (siehe tx_trace.h):
 *   [Control Header 48 Byte][Objekt-Registry][Trace-Puffer (Ringpuffer, 32 Byte je Eintrag)]
 * Alle Zeiger im Header sind Zieladressen; Dateioffset = Zeiger - trace_base_address.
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
    TRX_CAT_THREAD_STATE = 0,  /* Resume, Suspend, Running, Time-Slice */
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
    uint32_t address;      /* Objektadresse im Ziel */
    uint32_t param1;
    uint32_t param2;
    uint8_t  type;
    uint8_t  available;    /* !=0: Eintrag als frei markiert (Objekt geloescht) */
    char     name[64];
    uint32_t ref_count;    /* wie oft taucht die Adresse in Events auf */
} TrxObject;

typedef struct {
    uint32_t context;      /* Thread-Zeiger, 0xFFFFFFFF = ISR, 0xF0F0F0F0 = Init */
    uint32_t priority;     /* Thread-Kontext: Prioritaet (untere 16 Bit) */
    uint32_t event_id;
    uint32_t raw_timestamp;
    uint32_t info[4];
    uint64_t time;         /* entrollte Zeit relativ zum ersten Event */
    int32_t  lane;         /* Index in TrxFile.lanes */
    int32_t  owner;        /* Lane, die von diesem bis zum naechsten Event die CPU hat; -1 = Leerlauf */
    uint32_t owner_ctx;
    uint32_t slot;         /* Position im Ringpuffer */
} TrxEvent;

typedef struct {
    uint32_t context;
    char     name[64];
    uint64_t exec_time;    /* CPU-Zeit nach dem Scheduler-Modell (siehe trx.c) */
    uint32_t event_count;
    int      kind;         /* 0 = Thread, 1 = ISR, 2 = Init */
} TrxLane;

typedef struct {
    TrxHeader header;
    int       big_endian;
    size_t    file_size;

    TrxObject *objects;
    int        object_count;

    TrxEvent  *events;     /* chronologisch, ohne leere Slots */
    int        event_count;
    int        slot_count;
    int        wrapped;    /* Ringpuffer ist uebergelaufen */

    TrxLane   *lanes;
    int        lane_count;

    uint64_t   total_time;
    uint64_t   idle_time;  /* Zeit, in der kein Thread lief */
    char       error[256];
} TrxFile;

int         trx_load(const char *path, TrxFile *out);
void        trx_free(TrxFile *f);

const char *trx_event_name(uint32_t id);
TrxCategory trx_event_category(uint32_t id);
const char *trx_event_info_label(uint32_t id, int field); /* NULL = Rohwert ohne Bedeutung */
const char *trx_obj_type_name(uint8_t type);
const char *trx_thread_state_name(uint32_t state);
int         trx_event_info_is_state(uint32_t id, int field);

const TrxObject *trx_find_object(const TrxFile *f, uint32_t address);
const char      *trx_context_name(const TrxFile *f, uint32_t context);

#endif
