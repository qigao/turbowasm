#include <turbodb/db.h>

/* Real readonly SQLite qualification, entered as a resumable guest. No CRT,
 * test-only imports, direct host DB access, or fabricated provider response. */
static const uint8_t denied[]={6,0,0,0,'s','e','c','r','e','t'};
static const uint8_t readonly[]={8,0,0,0,'r','e','a','d','o','n','l','y'};
static const uint8_t query[]={8,0,0,0,'i','t','e','m','.','g','e','t',1,0,0,0,
    TW_DB_I64,8,0,0,0,7,0,0,0,0,0,0,0};
static const uint8_t one[]={1,0,0,0};

#define CHECK(expr) do {if(!(expr))return __LINE__;} while(0)
static int terminal(uint64_t operation,uint64_t *size) {
    tw_db_operation_state state;tw_db_outcome outcome;
    CHECK(tw_db_guest_poll(operation,&state)==TW_DB_OK&&state==TW_DB_RUNNING);
    CHECK(tw_db_guest_await(operation,&state)==TW_DB_OK&&state==TW_DB_TERMINAL);
    CHECK(tw_db_guest_receipt(operation,&outcome,size)==TW_DB_OK&&outcome==TW_DB_SUCCESS);
    return 0;
}
static int close_resource(uint64_t resource) {
    uint64_t operation,size;
    CHECK(tw_db_guest_submit(TW_DB_CLOSE,resource,0,0,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    return 0;
}
int qualify_database(void) {
    uint64_t operation=99,connection,cursor,size,copied;
    uint8_t bytes[112];
    CHECK(tw_db_guest_submit(TW_DB_OPEN_SQL,0,denied,sizeof denied,&operation)==TW_DB_DENIED&&operation==0);
    CHECK(tw_db_guest_submit(TW_DB_OPEN_SQL,0,readonly,sizeof readonly,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_take(operation,&connection)==TW_DB_OK&&connection);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_cancel(operation)==TW_DB_INVALID_HANDLE);
    CHECK(tw_db_guest_submit(TW_DB_QUERY,connection,query,sizeof query,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size>=16&&size<=sizeof bytes);
    CHECK(tw_db_guest_read(operation,0,bytes,16,&copied)==TW_DB_OK&&copied==16);
    CHECK(bytes[0]==7&&bytes[4]==1&&bytes[8]==2);
    CHECK(tw_db_guest_take(operation,&cursor)==TW_DB_OK&&cursor);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_submit(TW_DB_FETCH,cursor,one,sizeof one,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size>=34&&size<=sizeof bytes);
    CHECK(tw_db_guest_read(operation,17,bytes,17,&copied)==TW_DB_OK&&copied==17);
    CHECK(bytes[0]==7&&bytes[8]==TW_DB_BLOB&&bytes[9]==4&&
        bytes[13]==0&&bytes[14]==0xff&&bytes[15]==0x61&&bytes[16]==0);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(close_resource(cursor)==0);
    CHECK(close_resource(connection)==0);
    return 0;
}
#undef CHECK
