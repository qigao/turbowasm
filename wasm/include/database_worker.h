#ifndef TURBOWASM_DATABASE_WORKER_H
#define TURBOWASM_DATABASE_WORKER_H

#include "database_bridge.h"
#include <cflow/event.h>
#include <cflow/scheduler.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tw_db_worker { void *impl; } tw_db_worker;

typedef enum tw_db_worker_phase {
    TW_DB_WORKER_START, TW_DB_WORKER_RESUME, TW_DB_WORKER_WAIT_FAILED
} tw_db_worker_phase;

typedef struct tw_db_worker_call {
    tw_db_work work;
    uint64_t deadline_ns;
    bool (*interrupted)(void *context);
    void *interrupt_context;
    cflow_scheduler *scheduler; /* borrowed on the database owner */
    tw_db_worker_phase phase;
    uint64_t started_ns;
} tw_db_worker_call;

typedef struct tw_db_worker_result {
    tw_db_outcome outcome;
    uintptr_t native_resource;
    size_t size;
} tw_db_worker_result;

typedef enum tw_db_worker_step_kind {
    TW_DB_WORKER_DONE=1, TW_DB_WORKER_AGAIN, TW_DB_WORKER_WAIT
} tw_db_worker_step_kind;

typedef struct tw_db_worker_step {
    tw_db_worker_step_kind kind;
    tw_db_worker_result result; /* only DONE transfers a receipt */
    cflow_waitable waitable;    /* only WAIT borrows a waitable */
} tw_db_worker_step;

static inline tw_db_worker_step tw_db_worker_done(tw_db_worker_result result) {
    tw_db_worker_step step = {TW_DB_WORKER_DONE, result, {NULL, NULL}};
    return step;
}

/* One provider lifecycle, on the dedicated database owner outside callbacks.
 * START admits native work once; AGAIN advances one bounded step; WAIT borrows
 * a single-consumer, one-shot waitable. Its wake may execute inline, on this
 * owner through the supplied Scheduler, or on a native producer thread. The
 * waker only latches readiness/signals the existing owner condition, never
 * drives native work or guest execution. On wake resume once; interruption
 * disarms an outstanding WAIT outside the owner's gate before resume.
 * WAIT_FAILED reports rejected arm and requires checked native cleanup + DONE.
 * A resumed interrupted operation must settle (not wait or restart). DONE
 * certifies no retained operation/request/waker, including all producer
 * callback tails (the provider must fence any taken waker not fenced by
 * waitable cancel). Only DONE publishes a receipt and permits slot reuse.
 * Native resources, call and result storage remain pinned through DONE.
 * Never enter the bridge, retain guest pointers or exceed result capacity.
 * Interruption after admission alone does not prove CANCELLED_NO_EFFECT. */
typedef tw_db_worker_step (*tw_db_worker_step_fn)(void *context,
    const tw_db_worker_call *call,uint8_t *result,size_t capacity);

typedef struct tw_db_worker_config {
    uint32_t operations;
    size_t result_bytes, host_bytes;
    uint64_t timeout_ns;
    tw_db_worker_step_fn step;
    void *context;
} tw_db_worker_config;

/* Host composition. Initialize on the WASM owner before bridge init.
 * The bridge handle's address and provider context must remain stable until
 * all work and native resources drain. Use at least the bridge's operation
 * capacity and at most its result-byte limit. host_bytes bounds the worker's
 * own logical storage. The single native owner thread, condition/mutex,
 * shared Owner Executor, delayed Scheduler and completion mailbox have
 * separately bounded platform/CFlow storage. No additional worker or
 * ready queue. The host accounts for those resources separately. */
tw_db_status tw_db_worker_init(tw_db_worker *worker,tw_db_bridge *bridge,
    const tw_db_worker_config *config,tw_db_dispatch *out_dispatch);

/* Borrowed, single-consumer CFlow waitable. Arm a nonblocking owner wake
 * and drive progress on that owner, never run WASM from a producer callback.
 * Completion may arrive before arm. Disarm and retain waker context until
 * worker destruction has joined the producer. */
cflow_waitable tw_db_worker_waitable(tw_db_worker *worker);

/* Transfer at most one drained worker receipt to the bridge. PENDING means
 * no ready record. On rejected completion preserve the slot and stop progress
 * with a sticky error; do not reinterpret an invalid native receipt or retry.
 * The host separately wakes/resumes the exact guest execution if needed. */
tw_db_status tw_db_worker_progress(tw_db_worker *worker);

/* After bridge shutdown reaches DONE and the waitable is disarmed, destroy
 * on the owner. BUSY preserves active worker storage. Successful destroy
 * joins the database owner (which destroys its borrowed Scheduler and
 * Executor on that thread) before freeing any mailbox/callback state.
 * The control-plane join is not a guest import. */
tw_db_status tw_db_worker_destroy(tw_db_worker *worker);
#ifdef __cplusplus
}
#endif

#endif
