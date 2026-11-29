#ifndef TURBOWASM_DATABASE_BRIDGE_INTERNAL_H
#define TURBOWASM_DATABASE_BRIDGE_INTERNAL_H
#include "database_bridge.h"
#include "database_lifecycle_internal.h"

typedef struct bridge_impl {
    tw_db_manager manager;
    tw_db_dispatch dispatch;
    const void *instance_identity;
    void *execution_identity;
    uint8_t *scratch;
    size_t request_capacity,result_capacity;
    bool bound,stopped,detached,inside_resume,notified,component_mode;
    uint64_t waiting;
    turbowasm_host_wait wait;
} bridge_impl;

/* Shared owner-only, already authenticated import execution. The request
 * must be in host storage; manager reserves/copies it before dispatch.
 * Native callbacks see the same bridge/worker in either frontend. */
turbowasm_status tw_db_bridge_submit_request(tw_db_bridge *bridge,uint64_t owner,uint32_t opcode,
    const uint8_t *bytes,size_t size,uint64_t *out_operation,tw_db_status *out_status);
tw_db_status tw_db_bridge_cancel_request(tw_db_bridge *bridge,uint64_t operation);
turbowasm_status tw_db_bridge_await_request(tw_db_bridge *bridge,turbowasm_host_call *call,
    uint64_t operation,tw_db_operation_state *out_state,tw_db_status *out_status);
/* Common wake admission checks completion before either execution frontend records a host wait. */
tw_db_status tw_db_bridge_wait_ready(bridge_impl *p,const void *execution);
bool tw_db_bridge_wait_matches(const bridge_impl *p,turbowasm_host_wait actual);
#endif
