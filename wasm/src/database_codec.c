#include "database_codec.h"

static bool take(tw_db_reader *r, size_t n, tw_db_bytes *out) {
    if (n > r->remaining) return false;
    *out = (tw_db_bytes){r->data, n};
    if (n) r->data += n;
    r->remaining -= n;
    return true;
}

bool tw_db_read_u32(tw_db_reader *r, uint32_t *out) {
    tw_db_bytes b;
    if (!take(r, 4, &b)) return false;
    *out = (uint32_t)b.data[0] | ((uint32_t)b.data[1] << 8) |
        ((uint32_t)b.data[2] << 16) | ((uint32_t)b.data[3] << 24);
    return true;
}

bool tw_db_read_bytes(tw_db_reader *reader, uint32_t max_bytes, tw_db_bytes *out) {
    tw_db_reader r = *reader;
    tw_db_bytes b;
    uint32_t n;
    if (!tw_db_read_u32(&r, &n) || n > max_bytes || !take(&r, n, &b)) return false;
    *reader = r;
    *out = b;
    return true;
}

/* Strict UTF-8: reject overlong forms, surrogates, out-of-range code points
 * and truncated continuations. Text is counted; U+0000 is not a terminator. */
static bool utf8(tw_db_bytes s) {
    size_t i = 0;
    while (i < s.size) {
        uint8_t a = s.data[i++];
        uint32_t cp, min;
        unsigned n;
        if (a < 0x80) continue;
        if (a >= 0xc2 && a <= 0xdf) { cp = a & 31u; min = 0x80; n = 1; }
        else if (a >= 0xe0 && a <= 0xef) { cp = a & 15u; min = 0x800; n = 2; }
        else if (a >= 0xf0 && a <= 0xf4) { cp = a & 7u; min = 0x10000; n = 3; }
        else return false;
        if (n > s.size - i) return false;
        while (n--) {
            uint8_t b = s.data[i++];
            if ((b & 0xc0u) != 0x80u) return false;
            cp = (cp << 6) | (b & 63u);
        }
        if (cp < min || cp > 0x10ffffu || (cp >= 0xd800 && cp <= 0xdfff))
            return false;
    }
    return true;
}

bool tw_db_name_valid(tw_db_bytes s) {
    if(!s.size||!s.data)return false;
    bool first = true;
    for (size_t i = 0; i < s.size; ++i) {
        uint8_t b = s.data[i];
        if (first) {
            if (b < 'a' || b > 'z') return false;
            first = false;
        } else if (b == '.') {
            first = true;
        } else if (!((b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') ||
                     b == '_' || b == '-')) return false;
    }
    return !first;
}

static bool valid_value(tw_db_value_kind kind,tw_db_bytes b) {
    if(b.size&&!b.data)return false;
    switch (kind) {
    case TW_DB_NULL: if (b.size != 0) return false; break;
    case TW_DB_BOOL: if (b.size != 1 || b.data[0] > 1) return false; break;
    case TW_DB_I64: case TW_DB_U64: case TW_DB_F64:
        if (b.size != 8) return false;
        break;
    case TW_DB_TEXT: if (!utf8(b)) return false; break;
    case TW_DB_BLOB: break;
    default: return false;
    }
    return true;
}

bool tw_db_read_value(tw_db_reader *reader,uint32_t max_bytes,tw_db_value *out) {
    tw_db_reader r=*reader;
    tw_db_bytes tag,b;
    if(!take(&r,1,&tag)||!tw_db_read_bytes(&r,max_bytes,&b)||
        !valid_value((tw_db_value_kind)tag.data[0],b))return false;
    *reader=r;
    *out=(tw_db_value){(tw_db_value_kind)tag.data[0],b};
    return true;
}

static bool room(const tw_db_writer *w,size_t n) {
    return w->size<=w->capacity&&n<=w->capacity-w->size;
}

/* Freestanding overlap-safe copy; no host libc or WASI import. */
static void copy_bytes(uint8_t *dst,const uint8_t *src,size_t n) {
    if((uintptr_t)dst>(uintptr_t)src&&(uintptr_t)dst-(uintptr_t)src<n) {
        while(n){--n;dst[n]=src[n];}
    } else {
        for(size_t i=0;i<n;++i)dst[i]=src[i];
    }
}

static void write_raw(tw_db_writer *w,const void *bytes,size_t n) {
    if(n)copy_bytes(w->data+w->size,bytes,n);
    w->size+=n;
}

bool tw_db_write_u32(tw_db_writer *w,uint32_t value) {
    if(!room(w,4))return false;
    uint8_t b[4];
    for(unsigned i=0;i<4;++i)b[i]=(uint8_t)(value>>(8u*i));
    write_raw(w,b,4);
    return true;
}

bool tw_db_write_u64(tw_db_writer *w,uint64_t value) {
    if(!room(w,8))return false;
    uint8_t b[8];
    for(unsigned i=0;i<8;++i)b[i]=(uint8_t)(value>>(8u*i));
    write_raw(w,b,8);
    return true;
}

bool tw_db_write_bytes(tw_db_writer *w,tw_db_bytes b) {
    if(b.size>UINT32_MAX||(b.size&&!b.data)||!room(w,4)||
        b.size>w->capacity-w->size-4)return false;
    (void)tw_db_write_u32(w,(uint32_t)b.size);
    write_raw(w,b.data,b.size);
    return true;
}

bool tw_db_write_text(tw_db_writer *w,tw_db_bytes b) {
    return (!b.size||b.data)&&utf8(b)&&tw_db_write_bytes(w,b);
}

bool tw_db_write_value(tw_db_writer *w,uint32_t max_bytes,tw_db_value v) {
    if(v.payload.size>max_bytes||!valid_value(v.kind,v.payload)||
        !room(w,5)||v.payload.size>w->capacity-w->size-5)return false;
    uint8_t tag=(uint8_t)v.kind;
    write_raw(w,&tag,1);
    return tw_db_write_bytes(w,v.payload);
}

bool tw_db_read_u64(tw_db_reader *r,uint64_t *out) {
    tw_db_bytes b;
    if(!take(r,8,&b))return false;
    uint64_t bits=0;
    for(unsigned i=0;i<8;++i)bits|=(uint64_t)b.data[i]<<(8u*i);
    *out=bits;
    return true;
}

_Static_assert(sizeof(double)==sizeof(uint64_t),"binary64 required");
_Static_assert(sizeof(int64_t)==sizeof(uint64_t),"64-bit integer required");

bool tw_db_read_parameter(tw_db_reader *reader,uint32_t max_bytes,tw_db_parameter *out) {
    tw_db_reader r=*reader;
    tw_db_value v;
    if(!tw_db_read_value(&r,max_bytes,&v))return false;
    tw_db_parameter p;
    p.kind=v.kind;
    uint64_t bits;
    tw_db_reader scalar={v.payload.data,v.payload.size};
    switch(v.kind) {
    case TW_DB_NULL:p.as.bytes=(tw_db_bytes){NULL,0};break;
    case TW_DB_BOOL:p.as.boolean=v.payload.data[0]!=0;break;
    case TW_DB_I64:
        if(!tw_db_read_u64(&scalar,&bits))return false;
        copy_bytes((uint8_t *)&p.as.i64,(const uint8_t *)&bits,sizeof bits);
        break;
    case TW_DB_U64:
        if(!tw_db_read_u64(&scalar,&p.as.u64))return false;
        break;
    case TW_DB_F64:
        if(!tw_db_read_u64(&scalar,&bits))return false;
        copy_bytes((uint8_t *)&p.as.f64,(const uint8_t *)&bits,sizeof bits);
        break;
    case TW_DB_TEXT:case TW_DB_BLOB:p.as.bytes=v.payload;break;
    default:return false;
    }
    *reader=r;
    *out=p;
    return true;
}

bool tw_db_write_parameter(tw_db_writer *writer,uint32_t max_bytes,tw_db_parameter p) {
    uint8_t numeric[8];
    uint64_t bits;
    tw_db_value v={p.kind,{NULL,0}};
    switch(p.kind) {
    case TW_DB_NULL:break;
    case TW_DB_BOOL:numeric[0]=(uint8_t)p.as.boolean;v.payload=(tw_db_bytes){numeric,1};break;
    case TW_DB_I64:copy_bytes((uint8_t *)&bits,(const uint8_t *)&p.as.i64,sizeof bits);break;
    case TW_DB_U64:bits=p.as.u64;break;
    case TW_DB_F64:copy_bytes((uint8_t *)&bits,(const uint8_t *)&p.as.f64,sizeof bits);break;
    case TW_DB_TEXT:case TW_DB_BLOB:v.payload=p.as.bytes;break;
    default:return false;
    }
    if(p.kind==TW_DB_I64||p.kind==TW_DB_U64||p.kind==TW_DB_F64) {
        tw_db_writer scalar={numeric,sizeof numeric,0};
        if(!tw_db_write_u64(&scalar,bits))return false;
        v.payload=(tw_db_bytes){numeric,sizeof numeric};
    }
    return tw_db_write_value(writer,max_bytes,v);
}

uint32_t tw_db_redis_arity(uint32_t command) {
    switch(command) {
    case TW_DB_GET:case TW_DB_DEL:case TW_DB_EXISTS:return 1;
    case TW_DB_SET:case TW_DB_HGET:return 2;
    case TW_DB_HSET:return 3;
    default:return 0;
    }
}

bool tw_db_write_open_request(tw_db_writer *writer,tw_db_bytes alias) {
    return tw_db_name_valid(alias)&&tw_db_write_bytes(writer,alias);
}

bool tw_db_write_sql_request(tw_db_writer *writer,tw_db_bytes name,
    const tw_db_parameter *parameters,uint32_t count) {
    tw_db_writer w=*writer;
    if((count&&!parameters)||!tw_db_name_valid(name)||
        !tw_db_write_bytes(&w,name)||!tw_db_write_u32(&w,count))return false;
    for(uint32_t i=0;i<count;++i)
        if(!tw_db_write_parameter(&w,UINT32_MAX,parameters[i]))return false;
    *writer=w;
    return true;
}

bool tw_db_write_redis_request(tw_db_writer *writer,tw_db_redis_command command,
    const tw_db_bytes *arguments,uint32_t count) {
    tw_db_writer w=*writer;
    uint32_t expected=tw_db_redis_arity((uint32_t)command);
    if(!expected||count!=expected||!arguments||!arguments[0].size||
        !tw_db_write_u32(&w,(uint32_t)command)||!tw_db_write_u32(&w,count))return false;
    for(uint32_t i=0;i<count;++i)
        if(!tw_db_write_bytes(&w,arguments[i]))return false;
    *writer=w;
    return true;
}
