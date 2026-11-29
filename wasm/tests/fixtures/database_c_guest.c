#include <turbodb/db.h>

/* Real readonly SQLite qualification, entered as a resumable guest. No CRT,
 * test-only imports, direct host DB access, or fabricated provider response. */
static const tw_db_bytes denied={(const uint8_t *)"secret",6};
static const tw_db_bytes readonly={(const uint8_t *)"readonly",8};
static const tw_db_bytes query={(const uint8_t *)"item.get",8};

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
    CHECK(tw_db_guest_close(resource,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    return 0;
}
int qualify_database(void) {
    uint64_t operation=99,connection,cursor,size,copied;
    uint8_t bytes[112],scratch[64];
    CHECK(tw_db_guest_open_sql(readonly,scratch,1,&operation)==TW_DB_INVALID_REQUEST&&operation==0);
    CHECK(tw_db_guest_open_sql(denied,scratch,sizeof scratch,&operation)==TW_DB_DENIED&&operation==0);
    CHECK(tw_db_guest_open_sql(readonly,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size==0);
    CHECK(tw_db_guest_take(operation,&connection)==TW_DB_OK&&connection);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_cancel(operation)==TW_DB_INVALID_HANDLE);
    const tw_db_parameter id={.kind=TW_DB_I64,.as.i64=7};
    CHECK(tw_db_guest_query(connection,query,&id,1,scratch,sizeof scratch,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size>=16&&size<=sizeof bytes);
    CHECK(tw_db_guest_read(operation,0,bytes,16,&copied)==TW_DB_OK&&copied==16);
    CHECK(tw_db_guest_read(operation,16,bytes+16,(size_t)size-16,&copied)==TW_DB_OK&&copied==size-16);
    tw_db_reader metadata={bytes,(size_t)size};
    uint32_t columns,flags;
    uint64_t rows;
    CHECK(tw_db_read_u32(&metadata,&columns)&&columns==7);
    CHECK(tw_db_read_u32(&metadata,&flags)&&flags==1);
    CHECK(tw_db_read_u64(&metadata,&rows)&&rows==2);
    for(uint32_t i=0;i<columns;++i) {
        tw_db_bytes column;
        CHECK(tw_db_read_bytes(&metadata,64,&column)&&column.size);
        if(i==0)CHECK(column.size==2&&column.data[0]=='i'&&column.data[1]=='d');
    }
    CHECK(!metadata.remaining);
    CHECK(tw_db_guest_take(operation,&cursor)==TW_DB_OK&&cursor);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(tw_db_guest_fetch(cursor,1,&operation)==TW_DB_OK&&operation);
    CHECK(terminal(operation,&size)==0&&size>=34&&size<=sizeof bytes);
    CHECK(tw_db_guest_read(operation,0,bytes,17,&copied)==TW_DB_OK&&copied==17);
    CHECK(tw_db_guest_read(operation,17,bytes+17,(size_t)size-17,&copied)==TW_DB_OK&&copied==size-17);
    tw_db_reader page={bytes,(size_t)size};
    uint32_t count,eof;
    CHECK(tw_db_read_u32(&page,&count)&&count==1);
    CHECK(tw_db_read_u32(&page,&eof)&&eof==0);
    CHECK(tw_db_read_u32(&page,&columns)&&columns==7);
    tw_db_parameter value;
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_I64&&value.as.i64==7);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_BLOB&&value.as.bytes.size==4);
    CHECK(value.as.bytes.data[0]==0&&value.as.bytes.data[1]==0xff&&
        value.as.bytes.data[2]==0x61&&value.as.bytes.data[3]==0);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_NULL);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_BLOB&&!value.as.bytes.size);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_TEXT&&!value.as.bytes.size);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_F64&&value.as.f64==1.5);
    CHECK(tw_db_read_parameter(&page,64,&value)&&value.kind==TW_DB_TEXT&&value.as.bytes.size==3);
    CHECK(value.as.bytes.data[0]==0xe4&&value.as.bytes.data[1]==0xb8&&value.as.bytes.data[2]==0xad&&!page.remaining);
    CHECK(tw_db_guest_drop(operation)==TW_DB_OK);
    CHECK(close_resource(cursor)==0);
    CHECK(close_resource(connection)==0);
    return 0;
}
#undef CHECK
