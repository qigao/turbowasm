#include "database_worker.h"
#include "database_policy.h"
#include "runtime_alloc.h"
#include <cflow/executor.h>
#include <cflow/scheduler.h>
#include <errno.h>
#include <core/clock.h>
#include <threads/threads.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct worker_impl worker_impl;
typedef struct worker_slot {
    worker_impl *worker;
    tw_db_worker_call call;
    tw_db_worker_result result;
    atomic_bool cancelled;
    bool occupied; /* Wasm owner only */
    bool active, waiting; /* database owner only */
    bool woke; /* protected by worker->gate, including foreign wake */
    cflow_waitable waitable;
} worker_slot;

struct worker_impl {
    tw_db_bridge *bridge;
    tw_db_worker_config config;
    cflow_executor executor;
    cflow_scheduler scheduler;
    cflow_mailbox completions;
    sync_thread_t thread;
    sync_mutex_t gate;
    sync_cond_t changed;
    bool started, initialized, notified, stopping; /* under gate */
    worker_slot *ready; /* database owner only: one selected FIFO record */
    size_t next_active; /* round-robin continuation cursor */
    worker_slot *slots;
    uint8_t *results;
    const void *owner;
    tw_db_status fault;
};

static bool owner(const worker_impl *p) {
    return p->owner==sync_thread_current_token();
}

static uint8_t *result_bytes(worker_slot *s) {
    return s->worker->results+(size_t)(s-s->worker->slots)*s->worker->config.result_bytes;
}

static bool interrupted(void *context) {
    worker_slot *s=context;
    return atomic_load_explicit(&s->cancelled,memory_order_acquire)||
        hrtime()>=s->call.deadline_ns;
}

/* Select one accepted slot on the database owner. Execute the native work
   after the Executor callback returns: native close/drain may block and
   must not run inside a Scheduler callback. This pointer is not a queue. */
static void select_work(void *context) {
    worker_slot *s=context;
    worker_impl *p=s->worker;
    if(p->ready)abort();
    p->ready=s;
}

static void finalized(void *context) {
    worker_slot *s=context;
    worker_impl *p=s->worker;
    uint64_t index=(uint64_t)(s-p->slots);
    const cflow_event_view event={1,&cmeta_type_uint64,&index};
    /* Every occupied slot owns one mailbox position. The database owner is
       the sole producer. Publish after the descriptor and native work have
       returned. After publishing, do not touch the slot: the Wasm owner may
       reuse it immediately. */
    if(cflow_mailbox_try_send(&p->completions,&event)!=CFLOW_MAILBOX_OK)
        abort();
}

/* The single wait gate protects both the readiness bit and the sleep
   notification. Native I/O may wake on a producer thread; Timer may wake on
   the database owner, or a waitable may deliver inline during arm. All use
   this one signal-only path. No provider/guest call or queue admission here. */
static void signal_locked(worker_impl *p) {
    p->notified=true;
    sync_cond_signal(&p->changed);
}

static void ready_wait(void *context) {
    worker_slot *s=context;
    worker_impl *p=s->worker;
    sync_mutex_lock(&p->gate);
    s->woke=true;
    signal_locked(p);
    sync_mutex_unlock(&p->gate);
    /* No slot or worker access after the gate is released. */
}

static bool wait_woke(worker_slot *s) {
    worker_impl *p=s->worker;
    sync_mutex_lock(&p->gate);
    const bool woke=s->woke;
    sync_mutex_unlock(&p->gate);
    return woke;
}

static bool runnable(worker_slot *s) {
    return s->active&&(!s->waiting||interrupted(s)||wait_woke(s));
}

static void progress_slot(worker_slot *s) {
    worker_impl *p=s->worker;
    const bool starting=s->call.phase==TW_DB_WORKER_START;
    if(s->waiting) {
        /* Delivered wake is consumed: cancelling it could discard a Timer
           value or close a live native I/O publisher. An outstanding
           registration must be disarmed outside the gate: native cancel
           may wait for an in-flight waker acquiring that same gate. */
        if(!wait_woke(s))cflow_waitable_cancel(&s->waitable);
        s->waitable=(cflow_waitable){0};
        s->waiting=false;
        sync_mutex_lock(&p->gate);
        s->woke=false;
        sync_mutex_unlock(&p->gate);
    }
    tw_db_worker_step step;
    if(starting&&interrupted(s)) {
        step=tw_db_worker_done((tw_db_worker_result){TW_DB_CANCELLED_NO_EFFECT,0,0});
    } else {
        step=p->config.step(p->config.context,&s->call,result_bytes(s),p->config.result_bytes);
    }
    if(step.kind==TW_DB_WORKER_DONE) {
        s->result=step.result;
        s->active=false;
        finalized(s);
        return; /* Never touch s after publishing the mailbox receipt. */
    }
    if(s->call.phase==TW_DB_WORKER_WAIT_FAILED)abort();
    s->call.phase=TW_DB_WORKER_RESUME;
    if(step.kind==TW_DB_WORKER_AGAIN)return;
    if(step.kind!=TW_DB_WORKER_WAIT)abort();
    s->waitable=step.waitable;
    s->waiting=true;
    /* The previous registration was consumed/disarmed before this arm.
       An inline delivery may set woke before arm returns. */
    if(!cflow_waitable_arm(&s->waitable,(cflow_waker){ready_wait,s})) {
        /* The provider still owns the native operation. Report failure
           directly to its cleanup step, never retry arm or execute SQL again. */
        s->waitable=(cflow_waitable){0};
        s->waiting=false;
        s->call.phase=TW_DB_WORKER_WAIT_FAILED;
    }
}

static bool progress_active(worker_impl *p) {
    /* No additional queue: only database-owner state is read before an
       active slot is selected; inactive slots may belong to the Wasm owner. */
    for(size_t i=0;i<p->config.operations;++i) {
        size_t index=p->next_active;
        if(++p->next_active==p->config.operations)p->next_active=0;
        worker_slot *s=&p->slots[index];
        if(runnable(s)) {
            progress_slot(s);
            return true;
        }
    }
    return false;
}

static bool next_deadline(worker_impl *p,cflow_deadline *out) {
    bool found=cflow_scheduler_owner_next_deadline(&p->scheduler,out);
    for(size_t i=0;i<p->config.operations;++i) {
        worker_slot *s=&p->slots[i];
        if(s->active&&(!found||s->call.deadline_ns<out->ns)) {
            out->ns=s->call.deadline_ns;
            found=true;
        }
    }
    return found;
}

/* Called after Executor queue publication and on explicit interruption.
   Latch the signal under the wait gate, so an early wake cannot be lost
   between an empty drive quantum and sleep. Never enter the Executor here. */
static void signal_owner(void *context) {
    worker_impl *p=context;
    sync_mutex_lock(&p->gate);
    signal_locked(p);
    sync_mutex_unlock(&p->gate);
}

static void database_owner(void *context) {
    worker_impl *p=context;
    const size_t capacity=p->config.operations;
    bool ok=cflow_executor_owner_init_with_capacity(&p->executor,capacity,
        signal_owner,p);
    if(ok) {
        ok=cflow_scheduler_owner_bind_delayed(&p->scheduler,&p->executor,
            capacity,p->config.operations);
        if(!ok)cflow_executor_destroy(&p->executor);
    }
    sync_mutex_lock(&p->gate);
    p->initialized=ok;
    p->started=true;
    sync_cond_broadcast(&p->changed);
    sync_mutex_unlock(&p->gate);
    if(!ok)return;

    for(;;) {
        /* One bounded shared FIFO quantum. Native work runs on this same
           thread, but outside the Scheduler/Executor callback. */
        const bool dispatched=cflow_scheduler_run_one(&p->scheduler);
        worker_slot *s=p->ready;
        p->ready=NULL;
        if(s) {
            s->active=true;
            s->call.scheduler=&p->scheduler;
            s->call.started_ns=hrtime();
            progress_slot(s);
        }
        /* One continuation per dispatch quantum, even under sustained
           admission or a large result. WAIT never occupies the owner. */
        const bool advanced=progress_active(p);
        if(dispatched||advanced)continue;
        sync_mutex_lock(&p->gate);
        if(p->stopping) {
            sync_mutex_unlock(&p->gate);
            break;
        }
        if(!p->notified) {
            cflow_deadline next;
            if(next_deadline(p,&next)) {
                const uint64_t now=hrtime();
                if(next.ns>now) {
                    const int status=sync_cond_timedwait(&p->changed,&p->gate,
                        next.ns-now);
                    if(status!=SALTS_OK&&status!=-ETIMEDOUT)abort();
                }
            } else {
                sync_cond_wait(&p->changed,&p->gate);
            }
        }
        p->notified=false;
        sync_mutex_unlock(&p->gate);
    }

    /* Wasm owner seals admission only after all receipts are consumed.
       No pending descriptor or borrowed callback can survive this join. */
    if(!cflow_scheduler_wait_idle(&p->scheduler)||
        cflow_executor_pending(&p->executor)!=0u)abort();
    cflow_scheduler_destroy(&p->scheduler);
    if(!cflow_executor_shutdown(&p->executor)||
        !cflow_executor_wait_idle(&p->executor))abort();
    cflow_executor_destroy(&p->executor);
}

static void fail_admission(worker_impl *p,uint64_t operation) {
    /* The provider was never entered, including a full/closed executor.
       Do not claim an accepted native effect or automatically retry. */
    if(tw_db_bridge_complete(p->bridge,operation,TW_DB_FAILED_NO_EFFECT,0,NULL,0)!=TW_DB_OK)
        abort();
}

static void dispatch_start(void *context,tw_db_bridge *bridge,const tw_db_work *work) {
    worker_impl *p=context;
    if(!owner(p)||bridge!=p->bridge) abort();
    if(p->fault!=TW_DB_OK) {fail_admission(p,work->operation);return;}
    worker_slot *s=NULL;
    for(size_t i=0;i<p->config.operations;++i) {
        if(!p->slots[i].occupied) {s=&p->slots[i];break;}
    }
    const uint64_t now=hrtime();
    if(!s||p->config.timeout_ns>UINT64_MAX-now) {
        fail_admission(p,work->operation);return;
    }
    s->occupied=true;
    s->call=(tw_db_worker_call){.work=*work,.deadline_ns=now+p->config.timeout_ns,
        .interrupted=interrupted,.interrupt_context=s,.phase=TW_DB_WORKER_START};
    s->result=(tw_db_worker_result){0};
    atomic_store_explicit(&s->cancelled,false,memory_order_release);
    const cflow_executor_task task={select_work,NULL,NULL,s};
    if(cflow_executor_try_post_task(&p->executor,&task)!=CFLOW_ADMISSION_ACCEPTED) {
        s->occupied=false;
        fail_admission(p,work->operation);
    }
}

static void dispatch_cancel(void *context,tw_db_bridge *bridge,uint64_t operation) {
    worker_impl *p=context;
    if(!owner(p)||bridge!=p->bridge) abort();
    for(size_t i=0;i<p->config.operations;++i) {
        worker_slot *s=&p->slots[i];
        if(s->occupied&&s->call.work.operation==operation) {
            atomic_store_explicit(&s->cancelled,true,memory_order_release);
            signal_owner(p);
            return;
        }
    }
    /* The bridge notifies only a still-running admitted native dispatch. */
    abort();
}

tw_db_status tw_db_worker_init(tw_db_worker *worker,tw_db_bridge *bridge,
    const tw_db_worker_config *config,tw_db_dispatch *out_dispatch) {
    if(!worker||worker->impl||!bridge||bridge->impl||!config||!out_dispatch||
        !config->step||!config->operations||!config->result_bytes||
        !config->timeout_ns) return TW_DB_INVALID_REQUEST;
    size_t budget=config->host_bytes;
    if(!tw_db_budget_take(&budget,1,sizeof(worker_impl))||
        !tw_db_budget_take(&budget,config->operations,sizeof(worker_slot))||
        !tw_db_budget_take(&budget,config->operations,config->result_bytes)) return TW_DB_LIMIT;
    worker_impl *p=turbowasm_rt_calloc(1,sizeof(*p));
    if(!p)return TW_DB_OUT_OF_MEMORY;
    p->bridge=bridge;p->config=*config;p->owner=sync_thread_current_token();
    p->slots=turbowasm_rt_calloc(config->operations,sizeof(*p->slots));
    p->results=turbowasm_rt_calloc(config->operations,config->result_bytes);
    if(!p->slots||!p->results)goto failed;
    for(size_t i=0;i<config->operations;++i) {
        p->slots[i].worker=p;
        atomic_init(&p->slots[i].cancelled,false);
    }
    const cflow_event_type schema={1,&cmeta_type_uint64};
    if(cflow_mailbox_init(&p->completions,&schema,1,config->operations)!=CFLOW_MAILBOX_OK)
        goto failed;
    sync_mutex_init(&p->gate);
    sync_cond_init(&p->changed);
    if(!p->gate||!p->changed)goto failed_sync;
    if(sync_thread_create(&p->thread,database_owner,p)!=SALTS_OK)
        goto failed_sync;
    /* The Executor and Scheduler must be created on their captured owner,
       not the Wasm thread. Publish the dispatch only after that init. */
    sync_mutex_lock(&p->gate);
    while(!p->started)sync_cond_wait(&p->changed,&p->gate);
    const bool initialized=p->initialized;
    sync_mutex_unlock(&p->gate);
    if(!initialized) {
        if(sync_thread_join(&p->thread)!=SALTS_OK)abort();
        goto failed_sync;
    }
    worker->impl=p;
    *out_dispatch=(tw_db_dispatch){p,dispatch_start,dispatch_cancel};
    return TW_DB_OK;
failed_sync:
    sync_cond_destroy(&p->changed);
    sync_mutex_destroy(&p->gate);
    cflow_mailbox_destroy(&p->completions);
failed:
    turbowasm_rt_free(p->results);
    turbowasm_rt_free(p->slots);
    turbowasm_rt_free(p);
    return TW_DB_OUT_OF_MEMORY;
}

cflow_waitable tw_db_worker_waitable(tw_db_worker *worker) {
    worker_impl *p=worker->impl;
    return cflow_mailbox_as_waitable(&p->completions);
}

tw_db_status tw_db_worker_progress(tw_db_worker *worker) {
    worker_impl *p=worker->impl;
    if(!owner(p))return TW_DB_WRONG_STATE;
    if(p->fault!=TW_DB_OK)return p->fault;
    uint64_t index=0;
    cflow_event_id id=0;
    const cmeta_type_desc *type=NULL;
    cflow_mailbox_status s=cflow_mailbox_try_receive(&p->completions,&id,&type,&index,sizeof index);
    if(s==CFLOW_MAILBOX_EMPTY)return TW_DB_PENDING;
    if(s!=CFLOW_MAILBOX_OK||id!=1||index>=p->config.operations||!p->slots[index].occupied)
        abort();
    worker_slot *slot=&p->slots[index];
    tw_db_worker_result receipt=slot->result;
    if(receipt.size>p->config.result_bytes) {
        p->fault=TW_DB_LIMIT;return p->fault;
    }
    tw_db_status status=tw_db_bridge_complete(p->bridge,slot->call.work.operation,
        receipt.outcome,receipt.native_resource,result_bytes(slot),receipt.size);
    if(status!=TW_DB_OK) {p->fault=status;return status;}
    if(receipt.size)memset(result_bytes(slot),0,receipt.size);
    slot->occupied=false;
    return TW_DB_OK;
}

tw_db_status tw_db_worker_destroy(tw_db_worker *worker) {
    worker_impl *p=worker->impl;
    if(!p)return TW_DB_OK;
    if(!owner(p))return TW_DB_WRONG_STATE;
    for(size_t i=0;i<p->config.operations;++i)
        if(p->slots[i].occupied)return TW_DB_BUSY;
    sync_mutex_lock(&p->gate);
    p->stopping=true;
    sync_cond_signal(&p->changed);
    sync_mutex_unlock(&p->gate);
    if(sync_thread_join(&p->thread)!=SALTS_OK)return TW_DB_BUSY;
    sync_cond_destroy(&p->changed);
    sync_mutex_destroy(&p->gate);
    cflow_mailbox_destroy(&p->completions);
    turbowasm_rt_free(p->results);
    turbowasm_rt_free(p->slots);
    turbowasm_rt_free(p);
    worker->impl=NULL;
    return TW_DB_OK;
}
