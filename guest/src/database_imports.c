#include <turbodb/db.h>

/* Compile only this translation unit with Clang's experimental-mv target ABI
 * and -mmultivalue. Public functions use scalar/pointer C signatures; raw
 * aggregate returns are private and lower to the exact Wasm multi-results. */
_Static_assert(sizeof(uintptr_t)==4 && sizeof(size_t)==4,"database guest requires wasm32");
typedef struct {uint32_t status;uint64_t value;} pair64;
typedef struct {uint32_t status,value;} pair32;
typedef struct {uint32_t status,outcome;uint64_t size;} triple;
#define DB_IMPORT(name) __attribute__((import_module("turbodb:db"),import_name(name)))
extern pair64 raw_submit(uint32_t,uint64_t,uint64_t,uint64_t) DB_IMPORT("submit");
extern pair32 raw_poll(uint64_t) DB_IMPORT("poll");
extern pair32 raw_await(uint64_t) DB_IMPORT("await");
extern triple raw_receipt(uint64_t) DB_IMPORT("receipt");
extern pair64 raw_read(uint64_t,uint64_t,uint64_t,uint64_t) DB_IMPORT("read");
extern pair64 raw_take(uint64_t) DB_IMPORT("take_resource");
extern uint32_t raw_cancel(uint64_t) DB_IMPORT("cancel");
extern uint32_t raw_drop(uint64_t) DB_IMPORT("drop");
#undef DB_IMPORT

tw_db_status tw_db_guest_submit(tw_db_opcode opcode,uint64_t owner,
    const void *request,size_t size,uint64_t *operation) {
    pair64 r=raw_submit((uint32_t)opcode,owner,(uint64_t)(uintptr_t)request,(uint64_t)size);
    *operation=r.value;return (tw_db_status)r.status;
}
tw_db_status tw_db_guest_poll(uint64_t operation,tw_db_operation_state *state) {
    pair32 r=raw_poll(operation);*state=(tw_db_operation_state)r.value;return (tw_db_status)r.status;
}
tw_db_status tw_db_guest_await(uint64_t operation,tw_db_operation_state *state) {
    pair32 r=raw_await(operation);*state=(tw_db_operation_state)r.value;return (tw_db_status)r.status;
}
tw_db_status tw_db_guest_receipt(uint64_t operation,tw_db_outcome *outcome,uint64_t *size) {
    triple r=raw_receipt(operation);*outcome=(tw_db_outcome)r.outcome;*size=r.size;return (tw_db_status)r.status;
}
tw_db_status tw_db_guest_read(uint64_t operation,uint64_t offset,void *dst,size_t capacity,uint64_t *copied) {
    pair64 r=raw_read(operation,offset,(uint64_t)(uintptr_t)dst,(uint64_t)capacity);
    *copied=r.value;return (tw_db_status)r.status;
}
tw_db_status tw_db_guest_take(uint64_t operation,uint64_t *resource) {
    pair64 r=raw_take(operation);*resource=r.value;return (tw_db_status)r.status;
}
tw_db_status tw_db_guest_cancel(uint64_t operation) {return (tw_db_status)raw_cancel(operation);}
tw_db_status tw_db_guest_drop(uint64_t operation) {return (tw_db_status)raw_drop(operation);}
