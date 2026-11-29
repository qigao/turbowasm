#ifndef TURBOWASM_DATABASE_CODEC_H
#define TURBOWASM_DATABASE_CODEC_H

/* Shared freestanding host/guest wire codec. All views borrow caller storage.
 * Reader/writer objects and referenced buffers must be valid for the call. */
#include <database_types.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tw_db_bytes {
    const uint8_t *data;
    size_t size;
} tw_db_bytes;

typedef struct tw_db_reader {
    const uint8_t *data;
    size_t remaining;
} tw_db_reader;

typedef struct tw_db_value {
    tw_db_value_kind kind;
    tw_db_bytes payload;
} tw_db_value;

/* Zero allocation. Reader views borrow the supplied immutable request bytes.
 * A failed read does not advance the reader or publish an output. */
bool tw_db_read_value(tw_db_reader *reader, uint32_t max_bytes, tw_db_value *out);
bool tw_db_read_bytes(tw_db_reader *reader, uint32_t max_bytes, tw_db_bytes *out);

/* Canonical result writer. Each write checks full bounds and leaves the
 * logical writer position unchanged on failure. No allocation. */
typedef struct tw_db_writer {
    uint8_t *data;
    size_t capacity, size;
} tw_db_writer;
bool tw_db_write_u32(tw_db_writer *writer,uint32_t value);
bool tw_db_write_u64(tw_db_writer *writer,uint64_t value);
bool tw_db_write_bytes(tw_db_writer *writer,tw_db_bytes bytes);
bool tw_db_write_text(tw_db_writer *writer,tw_db_bytes bytes);
bool tw_db_write_value(tw_db_writer *writer,uint32_t max_bytes,tw_db_value value);

/* Typed values use native C scalars; byte/text payloads remain counted views.
 * No native struct padding or machine byte order is written to the wire. */
typedef struct tw_db_parameter {
    tw_db_value_kind kind;
    union {
        bool boolean;
        int64_t i64;
        uint64_t u64;
        double f64;
        tw_db_bytes bytes;
    } as;
} tw_db_parameter;

bool tw_db_read_u32(tw_db_reader *reader,uint32_t *out);
bool tw_db_read_u64(tw_db_reader *reader,uint64_t *out);
bool tw_db_read_parameter(tw_db_reader *reader,uint32_t max_bytes,tw_db_parameter *out);
bool tw_db_write_parameter(tw_db_writer *writer,uint32_t max_bytes,tw_db_parameter value);

/* Canonical name grammar and supported Redis command arity (zero: unsupported). */
bool tw_db_name_valid(tw_db_bytes name);
uint32_t tw_db_redis_arity(uint32_t command);

/* Encode one complete request at the writer's current position. A failure
 * leaves its logical size unchanged; bytes beyond that size are scratch.
 * Source views must not overlap the destination request buffer. The host
 * still authorizes, validates and bounds every request independently. */
bool tw_db_write_open_request(tw_db_writer *writer,tw_db_bytes alias);
bool tw_db_write_sql_request(tw_db_writer *writer,tw_db_bytes name,
    const tw_db_parameter *parameters,uint32_t count);
bool tw_db_write_redis_request(tw_db_writer *writer,tw_db_redis_command command,
    const tw_db_bytes *arguments,uint32_t count);

#ifdef __cplusplus
}
#endif
#endif
