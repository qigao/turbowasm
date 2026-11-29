#include "mir_backend.h"

#include "../instance_internal.h"
#include "../jit_simd_helper.h"
#include "../jit_memory_helper.h"
#include "../jit_table_helper.h"
#include "../jit_reference_helper.h"
#include "../jit_gc_helper.h"
#include "../jit_exception_helper.h"
#include "../relaxed_simd.h"
#include "../simd_exec_table.h"

#include "../reader.h"
#include "../runtime_alloc.h"
#include "../validation_context.h"
#include "../validate_type.h"

#include <mir-gen.h>
#include <mir.h>

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    TURBOWASM_MIR_CODE_MEMORY_LIMIT = 8u * 1024u * 1024u
};

typedef struct turbowasm_mir_backend_context {
    MIR_context_t mir;
    uint32_t next_module_id;
} turbowasm_mir_backend_context;

typedef struct turbowasm_mir_call_budget {
    uint32_t arguments;
    uint32_t results;
    uint32_t registers;
    bool references;
} turbowasm_mir_call_budget;

typedef struct turbowasm_mir_compiled {
    void *generated;
    uint32_t result_count;
    uint32_t param_count;
    /* Borrowed from the validated module, like the function's retained code. */
    const turbowasm_validation_func_type *type;
    uint32_t reference_local_count;
    uint32_t reference_register_count;
    uint32_t simd_slot_count;
    turbowasm_mir_call_budget calls;
} turbowasm_mir_compiled;

typedef struct turbowasm_mir_stack_value {
    uint32_t reg;
    uint8_t type;
} turbowasm_mir_stack_value;

typedef struct turbowasm_mir_text {
    char *data;
    size_t size;
    size_t capacity;
} turbowasm_mir_text;

static bool turbowasm_mir_text_reserve(
    turbowasm_mir_text *text,
    size_t extra) {
    size_t required;
    size_t capacity;
    char *next;

    if (text == NULL || extra > SIZE_MAX - text->size - 1u)
        return false;

    required = text->size + extra + 1u;
    if (required <= text->capacity)
        return true;

    capacity = text->capacity == 0u ? 256u : text->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2u)
            return false;
        capacity *= 2u;
    }

    next = (char *)realloc(text->data, capacity);
    if (next == NULL)
        return false;

    text->data = next;
    text->capacity = capacity;
    return true;
}

static bool turbowasm_mir_text_appendf(
    turbowasm_mir_text *text,
    const char *format,
    ...) {
    va_list args;
    va_list copy;
    int length;

    if (text == NULL || format == NULL)
        return false;

    va_start(args, format);
    va_copy(copy, args);
    length = vsnprintf(NULL, 0, format, copy);
    va_end(copy);
    if (length < 0 ||
        !turbowasm_mir_text_reserve(text, (size_t)length)) {
        va_end(args);
        return false;
    }

    vsnprintf(
        text->data + text->size,
        text->capacity - text->size,
        format,
        args);
    va_end(args);
    text->size += (size_t)length;
    return true;
}

static bool turbowasm_mir_integer_type(uint8_t type) {
    return type == 0x7fu || type == 0x7eu;
}

static bool turbowasm_mir_float_type(uint8_t type) {
    return type == 0x7du || type == 0x7cu;
}

static bool turbowasm_mir_scalar_type(uint8_t type) {
    return turbowasm_mir_integer_type(type) ||
           turbowasm_mir_float_type(type);
}

static bool turbowasm_mir_reference_type(uint8_t type) {
    return type == 0x70u || type == 0x6fu || type == 0x6eu || type == 0x69u;
}

static bool turbowasm_mir_value_type(uint8_t type) {
    return turbowasm_mir_scalar_type(type) || turbowasm_mir_reference_type(type);
}

static bool turbowasm_mir_read_indexed_memarg(
    const turbowasm_validation_context *validation,
    turbowasm_reader *reader,
    uint32_t *out_memory_index,
    uint64_t *out_offset) {
    uint32_t flags;
    uint32_t memory_index = 0u;
    uint64_t offset;

    if (validation == NULL || reader == NULL ||
        out_memory_index == NULL || out_offset == NULL)
        return false;
    if (!turbowasm_reader_uleb32(reader, &flags) ||
        flags >= UINT32_C(0x80))
        return false;
    if ((flags & UINT32_C(0x40)) != 0u &&
        !turbowasm_reader_uleb32(reader, &memory_index))
        return false;
    if (memory_index >= validation->memory_count)
        return false;
    if (validation->memories[memory_index].memory64) {
        if (!turbowasm_reader_uleb64(reader, &offset))
            return false;
    } else {
        uint32_t offset32;
        if (!turbowasm_reader_uleb32(reader, &offset32))
            return false;
        offset = offset32;
    }

    *out_memory_index = memory_index;
    *out_offset = offset;
    return true;
}

typedef struct turbowasm_mir_storage_op {
    uint32_t opcode;
    uint32_t primary;
    uint32_t secondary;
    bool table;
    uint64_t offset;
    uint8_t inputs[3];
    uint8_t input_count;
    uint8_t result;
} turbowasm_mir_storage_op;

static bool turbowasm_mir_storage_opcode(uint8_t opcode) {
    return (opcode >= 0x25u && opcode <= 0x26u) || (opcode >= 0x28u && opcode <= 0x40u) || opcode == 0xfcu || opcode == 0xfeu;
}

static uint8_t turbowasm_mir_memory_type(
    const turbowasm_validation_context *validation, uint32_t memory) {
    return validation->memories[memory].memory64 ? 0x7eu : 0x7fu;
}

static uint8_t turbowasm_mir_table_address_type(
    const turbowasm_validation_context *validation, uint32_t table) {
    return validation->tables[table].limits.table64 ? 0x7eu : 0x7fu;
}

static bool turbowasm_mir_decode_table_bulk(
    const turbowasm_validation_context *validation, turbowasm_reader *reader,
    uint32_t opcode, turbowasm_mir_storage_op *op) {
    if (opcode != TURBOWASM_JIT_TABLE_INIT && opcode != TURBOWASM_JIT_ELEMENT_DROP &&
        opcode != TURBOWASM_JIT_TABLE_COPY && opcode != TURBOWASM_JIT_TABLE_SIZE &&
        opcode != TURBOWASM_JIT_TABLE_GET && opcode != TURBOWASM_JIT_TABLE_SET &&
        opcode != TURBOWASM_JIT_TABLE_GROW && opcode != TURBOWASM_JIT_TABLE_FILL)
        return false;
    op->table = true;
    op->opcode = opcode;
    if (opcode == TURBOWASM_JIT_TABLE_INIT || opcode == TURBOWASM_JIT_ELEMENT_DROP) {
        if (!turbowasm_reader_uleb32(reader, &op->secondary) ||
            op->secondary >= validation->element_segment_count)
            return false;
        if (opcode == TURBOWASM_JIT_ELEMENT_DROP)
            return true;
    }
    if (!turbowasm_reader_uleb32(reader, &op->primary) ||
        op->primary >= validation->table_count)
        return false;
    if (opcode == TURBOWASM_JIT_TABLE_GET || opcode == TURBOWASM_JIT_TABLE_SET ||
        opcode == TURBOWASM_JIT_TABLE_GROW || opcode == TURBOWASM_JIT_TABLE_FILL) {
        uint8_t address = turbowasm_mir_table_address_type(validation, op->primary);
        uint8_t reference = validation->tables[op->primary].reference_type;
        if (!turbowasm_mir_reference_type(reference))
            return false;
        op->inputs[0] = opcode == TURBOWASM_JIT_TABLE_GROW ? reference : address;
        op->inputs[1] = opcode == TURBOWASM_JIT_TABLE_GROW ? address : reference;
        op->inputs[2] = address;
        op->input_count = opcode == TURBOWASM_JIT_TABLE_GET ? 1u :
            opcode == TURBOWASM_JIT_TABLE_FILL ? 3u : 2u;
        op->result = opcode == TURBOWASM_JIT_TABLE_GET ? reference :
            opcode == TURBOWASM_JIT_TABLE_GROW ? address : 0u;
        return true;
    }
    if (opcode == TURBOWASM_JIT_TABLE_SIZE) {
        op->result = turbowasm_mir_table_address_type(validation, op->primary);
        return true;
    }
    op->input_count = 3u;
    op->inputs[0] = turbowasm_mir_table_address_type(validation, op->primary);
    op->inputs[1] = op->inputs[2] = 0x7fu;
    if (opcode == TURBOWASM_JIT_TABLE_COPY) {
        if (!turbowasm_reader_uleb32(reader, &op->secondary) ||
            op->secondary >= validation->table_count)
            return false;
        op->inputs[1] = turbowasm_mir_table_address_type(validation, op->secondary);
        op->inputs[2] = op->inputs[0] == 0x7eu && op->inputs[1] == 0x7eu
            ? 0x7eu : 0x7fu;
    }
    return true;
}

/* Admission and emission consume the same decoded storage signature. */
static bool turbowasm_mir_decode_storage(
    const turbowasm_validation_context *validation,
    turbowasm_reader *reader, uint8_t opcode, turbowasm_mir_storage_op *op) {
    uint8_t address_type;
    memset(op, 0, sizeof(*op));
    op->opcode = opcode;
    if (opcode == TURBOWASM_JIT_TABLE_GET || opcode == TURBOWASM_JIT_TABLE_SET)
        return turbowasm_mir_decode_table_bulk(validation, reader, opcode, op);
    if (opcode == 0xfeu) {
        const turbowasm_atomic_descriptor *descriptor;
        uint32_t subopcode;
        uint8_t value_type;
        if (!turbowasm_reader_uleb32(reader, &subopcode))
            return false;
        if (subopcode == 3u) {
            uint8_t reserved;
            op->opcode = TURBOWASM_JIT_MEMORY_ATOMIC + subopcode;
            return turbowasm_reader_u8(reader, &reserved) && reserved == 0u;
        }
        descriptor = turbowasm_atomic_descriptor_find(subopcode);
        if (subopcode > 2u && descriptor == NULL)
            return false;
        if (!turbowasm_mir_read_indexed_memarg(
                validation, reader, &op->primary, &op->offset))
            return false;
        op->opcode = TURBOWASM_JIT_MEMORY_ATOMIC + subopcode;
        op->inputs[0] = turbowasm_mir_memory_type(validation, op->primary);
        if (subopcode <= 2u) {
            op->inputs[1] = subopcode == 2u ? 0x7eu : 0x7fu;
            op->inputs[2] = 0x7eu;
            op->input_count = subopcode == 0u ? 2u : 3u;
            op->result = 0x7fu;
        } else {
            value_type = descriptor->value_type == TURBOWASM_ATOMIC_I32 ? 0x7fu : 0x7eu;
            op->inputs[1] = op->inputs[2] = value_type;
            op->input_count = descriptor->kind == TURBOWASM_ATOMIC_LOAD ? 1u :
                descriptor->kind == TURBOWASM_ATOMIC_CMPXCHG ? 3u : 2u;
            op->result = descriptor->kind == TURBOWASM_ATOMIC_STORE ? 0u : value_type;
        }
        return true;
    }
    if (opcode >= 0x28u && opcode <= 0x3eu) {
        uint8_t value_type;
        if (!turbowasm_mir_read_indexed_memarg(
                validation, reader, &op->primary, &op->offset))
            return false;
        address_type = turbowasm_mir_memory_type(validation, op->primary);
        if (opcode == 0x2au || opcode == 0x38u)
            value_type = 0x7du;
        else if (opcode == 0x2bu || opcode == 0x39u)
            value_type = 0x7cu;
        else if (opcode == 0x28u || (opcode >= 0x2cu && opcode <= 0x2fu) ||
                 opcode == 0x36u || opcode == 0x3au || opcode == 0x3bu)
            value_type = 0x7fu;
        else
            value_type = 0x7eu;
        op->inputs[0] = address_type;
        op->input_count = 1u;
        if (opcode <= 0x35u)
            op->result = value_type;
        else {
            op->inputs[1] = value_type;
            op->input_count = 2u;
        }
        return true;
    }
    if (opcode == 0x3fu || opcode == 0x40u) {
        if (!turbowasm_reader_uleb32(reader, &op->primary) ||
            op->primary >= validation->memory_count)
            return false;
        op->result = turbowasm_mir_memory_type(validation, op->primary);
        if (opcode == 0x40u) {
            op->input_count = 1u;
            op->inputs[0] = op->result;
        }
        return true;
    }
    if (opcode == 0xfcu) {
        uint32_t subopcode;
        if (!turbowasm_reader_uleb32(reader, &subopcode))
            return false;
        if (subopcode >= TURBOWASM_JIT_TABLE_INIT)
            return subopcode <= TURBOWASM_JIT_TABLE_FILL &&
                turbowasm_mir_decode_table_bulk(validation, reader, subopcode, op);
        if (subopcode < 8u || subopcode > 11u)
            return false;
        op->opcode = TURBOWASM_JIT_MEMORY_BULK + subopcode;
        if (subopcode == 8u || subopcode == 9u) {
            if (!turbowasm_reader_uleb32(reader, &op->secondary) ||
                op->secondary >= validation->data_count)
                return false;
            if (subopcode == 9u)
                return true;
        }
        if (!turbowasm_reader_uleb32(reader, &op->primary) ||
            op->primary >= validation->memory_count)
            return false;
        address_type = turbowasm_mir_memory_type(validation, op->primary);
        op->input_count = 3u;
        op->inputs[0] = address_type;
        op->inputs[1] = 0x7fu;
        op->inputs[2] = subopcode == 8u ? 0x7fu : address_type;
        if (subopcode == 10u) {
            if (!turbowasm_reader_uleb32(reader, &op->secondary) ||
                op->secondary >= validation->memory_count)
                return false;
            op->inputs[1] = turbowasm_mir_memory_type(validation, op->secondary);
            op->inputs[2] = address_type == 0x7eu && op->inputs[1] == 0x7eu
                ? 0x7eu : 0x7fu;
        }
        return true;
    }
    return false;
}

static const char *turbowasm_mir_reg_prefix(uint8_t type) {
    switch (type) {
        case 0x7fu:
        case 0x7eu:
            return "r";
        case 0x7du:
            return "f";
        case 0x7cu:
            return "d";
        default:
            return NULL;
    }
}

static const char *turbowasm_mir_zero_literal(uint8_t type) {
    switch (type) {
        case 0x7fu:
        case 0x7eu:
            return "0";
        case 0x7du:
            return "0.0f";
        case 0x7cu:
            return "0.0";
        default:
            return NULL;
    }
}

static const char *turbowasm_mir_type_name(uint8_t type) {
    switch (type) {
        case 0x7fu:
        case 0x7eu:
            return "i64";
        case 0x7du:
            return "f";
        case 0x7cu:
            return "d";
        default:
            return NULL;
    }
}

static const char *turbowasm_mir_move_name(uint8_t type) {
    switch (type) {
        case 0x7fu:
        case 0x7eu:
            return "mov";
        case 0x7du:
            return "fmov";
        case 0x7cu:
            return "dmov";
        default:
            return NULL;
    }
}

static uint8_t turbowasm_mir_binary_type(uint8_t opcode) {
    if (opcode >= 0x6au && opcode <= 0x6cu)
        return 0x7fu;
    if (opcode >= 0x7cu && opcode <= 0x7eu)
        return 0x7eu;
    if (opcode >= 0x92u && opcode <= 0x95u)
        return 0x7du;
    if (opcode >= 0xa0u && opcode <= 0xa3u)
        return 0x7cu;
    return 0u;
}

static bool turbowasm_mir_decode_numeric(turbowasm_reader *reader, uint8_t opcode,
    uint32_t *decoded, turbowasm_numeric_signature *signature) {
    turbowasm_reader peek = *reader;
    uint32_t value = opcode;
    if (opcode == 0xfcu) {
        uint32_t subopcode;
        if (!turbowasm_reader_uleb32(&peek, &subopcode) || subopcode > 7u) return false;
        value = TURBOWASM_JIT_NUMERIC_SAT_BASE + subopcode;
    }
    if (turbowasm_mir_binary_type(opcode) != 0u ||
        !turbowasm_numeric_signature_get(value, signature)) return false;
    *reader = peek; *decoded = value;
    return true;
}

/* Cells, including their kind and owner identity, are materialized before the
 * next checkpoint. No GC or callback can observe an intermediate word copy. */
static bool turbowasm_mir_emit_cell_copy(turbowasm_mir_text *text,
    const char *destination, uint32_t destination_index,
    const char *source, uint32_t source_index) {
    size_t word, destination_base, source_base;
    _Static_assert(sizeof(turbowasm_value) % sizeof(uint64_t) == 0u,
        "MIR value cells require complete native words");
    if ((uint64_t)destination_index * sizeof(turbowasm_value) > SIZE_MAX - sizeof(turbowasm_value) ||
        (uint64_t)source_index * sizeof(turbowasm_value) > SIZE_MAX - sizeof(turbowasm_value))
        return false;
    destination_base = (size_t)destination_index * sizeof(turbowasm_value);
    source_base = (size_t)source_index * sizeof(turbowasm_value);
    for (word = 0u; word < sizeof(turbowasm_value); word += sizeof(uint64_t)) {
        if (!turbowasm_mir_text_appendf(text,
                "mov jit_value_word, i64:%zu(%s)\n"
                "mov i64:%zu(%s), jit_value_word\n",
                source_base + word, source, destination_base + word, destination))
            return false;
    }
    return true;
}

static bool turbowasm_mir_emit_cell_address(turbowasm_mir_text *text,
    const char *pointer, const char *array, uint32_t index) {
    if ((uint64_t)index * sizeof(turbowasm_value) > SIZE_MAX - sizeof(turbowasm_value))
        return false;
    return turbowasm_mir_text_appendf(text, "add %s, %s, %zu\n",
        pointer, array, (size_t)index * sizeof(turbowasm_value));
}

static bool turbowasm_mir_emit_null_cell(turbowasm_mir_text *text,
    const char *array, uint32_t index, uint8_t type) {
    turbowasm_value value = {0};
    size_t word, base;
    if (!turbowasm_zero_value(type, &value) ||
        (uint64_t)index * sizeof(value) > SIZE_MAX - sizeof(value))
        return false;
    base = (size_t)index * sizeof(value);
    for (word = 0u; word < sizeof(value); word += sizeof(int64_t)) {
        int64_t bits;
        memcpy(&bits, (const unsigned char *)&value + word, sizeof(bits));
        if (!turbowasm_mir_text_appendf(text, "mov i64:%zu(%s), %lld\n",
                base + word, array, (long long)bits))
            return false;
    }
    return true;
}

static bool turbowasm_mir_emit_argument_locals(
    turbowasm_mir_text *text,
    const turbowasm_validation_function *function) {
    uint32_t index;
    if (!turbowasm_mir_text_appendf(text, ", p:jit_args, p:jit_results, p:jit_call_args, p:jit_call_results, p:jit_ref_locals, p:jit_ref_regs\nlocal i64:jit_value_word\nlocal i64:jit_ref_arg\nlocal i64:jit_ref_out\nlocal i64:jit_ref_a\nlocal i64:jit_ref_b\n"))
        return false;
    for (index = 0u; index < function->local_count; ++index) {
        const char *name;
        if (turbowasm_mir_reference_type(function->local_types[index]) || function->local_types[index] == 0x7bu)
            continue;
        name = turbowasm_mir_type_name(function->local_types[index]);
        if (name == NULL || !turbowasm_mir_text_appendf(
                text, "local %s:l%u\n", name, index))
            return false;
    }
    return true;
}

static bool turbowasm_mir_emit_argument_loads(
    turbowasm_mir_text *text,
    const turbowasm_validation_func_type *type) {
    uint32_t index;
    const size_t maximum_index =
        (SIZE_MAX - offsetof(turbowasm_value, as)) / sizeof(turbowasm_value);
    for (index = 0u; index < type->param_count; ++index) {
        uint8_t value_type = type->params[index];
        if (turbowasm_mir_reference_type(value_type) || value_type == 0x7bu)
            continue;
        const char *move = turbowasm_mir_move_name(value_type);
        const char *memory_type = value_type == 0x7fu
            ? "i32" : turbowasm_mir_type_name(value_type);
        size_t offset;
        if (move == NULL || memory_type == NULL ||
            (size_t)index > maximum_index)
            return false;
        offset = (size_t)index * sizeof(turbowasm_value) +
            offsetof(turbowasm_value, as);
        /* Copy before any callback or self tail jump can change the frame. */
        if (!turbowasm_mir_text_appendf(text,
                "%s l%u, %s:%zu(jit_args)\n", move, index, memory_type, offset))
            return false;
    }
    return true;
}


static bool turbowasm_mir_emit_value_store(
    turbowasm_mir_text *text, const char *array, uint32_t index, uint8_t type,
    const char *prefix, uint32_t reg) {
    if (type == 0x7bu)
        return turbowasm_mir_emit_cell_address(text, "jit_ref_out", array, index) &&
            turbowasm_mir_text_appendf(text,
                "call tw_simd_value_store_p, tw_simd_value_store, jit_status, jit_ctx, %u, jit_ref_out\n"
                "bne jit_fail, jit_status, 0\n", reg);
    if (turbowasm_mir_reference_type(type))
        return turbowasm_mir_emit_cell_copy(text, array, index, "jit_ref_regs", reg);
    const char *move = turbowasm_mir_move_name(type);
    const char *memory_type = type == 0x7fu
        ? "i32" : turbowasm_mir_type_name(type);
    turbowasm_value_kind kind;
    size_t base;
    _Static_assert(sizeof(kind) == sizeof(int32_t), "MIR value kind width");
    if ((size_t)index > (SIZE_MAX - sizeof(turbowasm_value)) /
            sizeof(turbowasm_value) || move == NULL || memory_type == NULL ||
        prefix == NULL)
        return false;
    switch (type) {
        case 0x7fu: kind = TURBOWASM_VALUE_I32; break;
        case 0x7eu: kind = TURBOWASM_VALUE_I64; break;
        case 0x7du: kind = TURBOWASM_VALUE_F32; break;
        case 0x7cu: kind = TURBOWASM_VALUE_F64; break;
        default: return false;
    }
    base = (size_t)index * sizeof(turbowasm_value);
    return turbowasm_mir_text_appendf(text,
        "mov i32:%zu(%s), %u\n"
        "%s %s:%zu(%s), %s%u\n",
        base + offsetof(turbowasm_value, kind), array, (unsigned)kind,
        move, memory_type, base + offsetof(turbowasm_value, as), array, prefix, reg);
}


static bool turbowasm_mir_call_signature_supported(
    const turbowasm_validation_func_type *type) {
    uint32_t index;

    if (type == NULL || !type->defined ||
        type->result_count != 1u)
        return false;

    if (turbowasm_mir_integer_type(type->results[0])) {
        if (type->param_count > 2u)
            return false;
        for (index = 0u; index < type->param_count; ++index) {
            if (!turbowasm_mir_integer_type(type->params[index]))
                return false;
        }
        return true;
    }

    if (turbowasm_mir_float_type(type->results[0])) {
        if (type->param_count > 1u)
            return false;
        for (index = 0u; index < type->param_count; ++index) {
            if (type->params[index] != type->results[0])
                return false;
        }
        return true;
    }

    return false;
}

static void turbowasm_mir_record_call(
    turbowasm_jit_invocation_context *context,
    turbowasm_status status,
    turbowasm_trap trap) {
    if (context == NULL)
        return;
    context->call_status = status;
    context->call_trap = trap;
}

static const turbowasm_validation_func_type *
turbowasm_mir_context_function_type(
    turbowasm_jit_invocation_context *context,
    uint32_t function_index) {
    const turbowasm_module_impl *module;

    if (context == NULL || context->instance == NULL)
        return NULL;

    module = turbowasm_module_impl_get(context->instance->module);
    if (module == NULL)
        return NULL;

    return turbowasm_validation_context_function_type(
        &module->validation, function_index);
}

static bool turbowasm_mir_value_signature(
    const turbowasm_validation_func_type *type) {
    uint32_t index;
    if (type == NULL || !type->defined)
        return false;
    for (index = 0u; index < type->param_count; ++index) {
        if (!turbowasm_mir_value_type(type->params[index]) && type->params[index] != 0x7bu)
            return false;
    }
    for (index = 0u; index < type->result_count; ++index) {
        if (!turbowasm_mir_value_type(type->results[index]) && type->results[index] != 0x7bu)
            return false;
    }
    return true;
}

typedef struct turbowasm_mir_indirect_op {
    const turbowasm_validation_func_type *type;
    uint32_t type_index, table_index;
    uint8_t selector_type;
    bool tail;
} turbowasm_mir_indirect_op;

static bool turbowasm_mir_decode_indirect(const turbowasm_validation_context *validation,
    turbowasm_reader *reader, uint8_t opcode, turbowasm_mir_indirect_op *op) {
    bool by_reference = opcode == TURBOWASM_JIT_CALL_REF || opcode == TURBOWASM_JIT_RETURN_CALL_REF;
    memset(op, 0, sizeof(*op));
    if (!turbowasm_reader_uleb32(reader, &op->type_index))
        return false;
    op->type = turbowasm_validation_context_type(validation, op->type_index);
    if (!turbowasm_mir_value_signature(op->type) || op->type->param_count == UINT32_MAX)
        return false;
    if (!by_reference && (!turbowasm_reader_uleb32(reader, &op->table_index) ||
        op->table_index >= validation->table_count))
        return false;
    op->selector_type = by_reference ? 0x70u :
        turbowasm_mir_table_address_type(validation, op->table_index);
    op->tail = opcode == TURBOWASM_JIT_RETURN_CALL_REF || opcode == TURBOWASM_JIT_RETURN_CALL_INDIRECT;
    return true;
}

static int64_t turbowasm_mir_call_values(
    turbowasm_jit_invocation_context *context, int64_t function_index,
    const turbowasm_value *arguments, turbowasm_value *results) {
    const turbowasm_validation_func_type *type;
    turbowasm_status status;
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    size_t count = 0u;
    uint32_t index;
    type = function_index < 0 || (uint64_t)function_index > UINT32_MAX ? NULL :
        turbowasm_mir_context_function_type(context, (uint32_t)function_index);
    if (!turbowasm_mir_value_signature(type)) {
        turbowasm_mir_record_call(context, TURBOWASM_TYPE_MISMATCH, trap);
        return TURBOWASM_TYPE_MISMATCH;
    }
    status = turbowasm_jit_direct_call(context, (uint32_t)function_index,
        arguments, type->param_count, results, type->result_count, &count, &trap);
    if (status == TURBOWASM_OK) {
        if (count != type->result_count)
            status = TURBOWASM_TYPE_MISMATCH;
        for (index = 0u; status == TURBOWASM_OK && index < count; ++index) {
            if (!turbowasm_value_matches_semantic(context->instance,
                    &results[index], &type->result_semantics[index]))
                status = TURBOWASM_TYPE_MISMATCH;
        }
    }
    turbowasm_mir_record_call(context, status, trap);
    return (int64_t)status;
}

static int64_t turbowasm_mir_tail_values(
    turbowasm_jit_invocation_context *context, int64_t function_index,
    const turbowasm_value *arguments) {
    const turbowasm_validation_func_type *type;
    turbowasm_status status;
    type = function_index < 0 || (uint64_t)function_index > UINT32_MAX ? NULL :
        turbowasm_mir_context_function_type(context, (uint32_t)function_index);
    if (!turbowasm_mir_value_signature(type)) {
        turbowasm_mir_record_call(context, TURBOWASM_TYPE_MISMATCH,
            TURBOWASM_TRAP_NONE);
        return TURBOWASM_TYPE_MISMATCH;
    }
    status = turbowasm_jit_request_tail_call(context, (uint32_t)function_index,
        arguments, type->param_count);
    turbowasm_mir_record_call(context, status, TURBOWASM_TRAP_NONE);
    return (int64_t)status;
}

static int64_t turbowasm_mir_call_integer(
    turbowasm_jit_invocation_context *context,
    uint32_t function_index,
    const int64_t *raw_arguments,
    uint32_t raw_count) {
    const turbowasm_validation_func_type *type;
    turbowasm_value arguments[2] = {{0}};
    turbowasm_value result = {0};
    size_t result_count = 0u;
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    turbowasm_status status;
    uint32_t index;
    int64_t raw_result = 0;

    type = turbowasm_mir_context_function_type(
        context, function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        !turbowasm_mir_integer_type(type->results[0]) ||
        type->param_count != raw_count) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return 0;
    }

    for (index = 0u; index < type->param_count; ++index) {
        if (type->params[index] == 0x7fu) {
            arguments[index].kind = TURBOWASM_VALUE_I32;
            arguments[index].as.i32 =
                (int32_t)(uint32_t)raw_arguments[index];
        } else {
            arguments[index].kind = TURBOWASM_VALUE_I64;
            arguments[index].as.i64 = raw_arguments[index];
        }
    }

    status = turbowasm_jit_direct_call(
        context,
        function_index,
        arguments,
        type->param_count,
        &result,
        1u,
        &result_count,
        &trap);
    turbowasm_mir_record_call(context, status, trap);

    if (status != TURBOWASM_OK || result_count != 1u)
        return 0;

    if (type->results[0] == 0x7fu &&
        result.kind == TURBOWASM_VALUE_I32) {
        raw_result = (int64_t)result.as.i32;
    } else if (type->results[0] == 0x7eu &&
               result.kind == TURBOWASM_VALUE_I64) {
        raw_result = result.as.i64;
    } else {
        turbowasm_mir_record_call(
            context, TURBOWASM_TYPE_MISMATCH,
            TURBOWASM_TRAP_NONE);
        return 0;
    }

    return raw_result;
}

static int64_t turbowasm_mir_call_i64_0(
    turbowasm_jit_invocation_context *context,
    int64_t function_index) {
    return turbowasm_mir_call_integer(
        context, (uint32_t)function_index, NULL, 0u);
}

static int64_t turbowasm_mir_call_i64_1(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    int64_t a0) {
    const int64_t args[1] = {a0};
    return turbowasm_mir_call_integer(
        context, (uint32_t)function_index, args, 1u);
}

static int64_t turbowasm_mir_call_i64_2(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    int64_t a0,
    int64_t a1) {
    const int64_t args[2] = {a0, a1};
    return turbowasm_mir_call_integer(
        context, (uint32_t)function_index, args, 2u);
}

static float turbowasm_mir_call_f32_0(
    turbowasm_jit_invocation_context *context,
    int64_t function_index) {
    const turbowasm_validation_func_type *type;
    turbowasm_value result = {0};
    size_t result_count = 0u;
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->result_count != 1u ||
        type->results[0] != 0x7du ||
        type->param_count != 0u) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return 0.0f;
    }

    status = turbowasm_jit_direct_call(
        context, (uint32_t)function_index,
        NULL, 0u,
        &result, 1u,
        &result_count, &trap);
    turbowasm_mir_record_call(context, status, trap);

    if (status != TURBOWASM_OK || result_count != 1u ||
        result.kind != TURBOWASM_VALUE_F32) {
        if (status == TURBOWASM_OK)
            turbowasm_mir_record_call(
                context, TURBOWASM_TYPE_MISMATCH,
                TURBOWASM_TRAP_NONE);
        return 0.0f;
    }
    return result.as.f32;
}

static float turbowasm_mir_call_f32_1(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    float a0) {
    const turbowasm_validation_func_type *type;
    turbowasm_value argument = {0};
    turbowasm_value result = {0};
    size_t result_count = 0u;
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->result_count != 1u ||
        type->results[0] != 0x7du ||
        type->param_count != 1u ||
        type->params[0] != 0x7du) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return 0.0f;
    }

    argument.kind = TURBOWASM_VALUE_F32;
    argument.as.f32 = a0;

    status = turbowasm_jit_direct_call(
        context, (uint32_t)function_index,
        &argument, 1u,
        &result, 1u,
        &result_count, &trap);
    turbowasm_mir_record_call(context, status, trap);

    if (status != TURBOWASM_OK || result_count != 1u ||
        result.kind != TURBOWASM_VALUE_F32) {
        if (status == TURBOWASM_OK)
            turbowasm_mir_record_call(
                context, TURBOWASM_TYPE_MISMATCH,
                TURBOWASM_TRAP_NONE);
        return 0.0f;
    }
    return result.as.f32;
}

static double turbowasm_mir_call_f64_0(
    turbowasm_jit_invocation_context *context,
    int64_t function_index) {
    const turbowasm_validation_func_type *type;
    turbowasm_value result = {0};
    size_t result_count = 0u;
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->result_count != 1u ||
        type->results[0] != 0x7cu ||
        type->param_count != 0u) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return 0.0;
    }

    status = turbowasm_jit_direct_call(
        context, (uint32_t)function_index,
        NULL, 0u,
        &result, 1u,
        &result_count, &trap);
    turbowasm_mir_record_call(context, status, trap);

    if (status != TURBOWASM_OK || result_count != 1u ||
        result.kind != TURBOWASM_VALUE_F64) {
        if (status == TURBOWASM_OK)
            turbowasm_mir_record_call(
                context, TURBOWASM_TYPE_MISMATCH,
                TURBOWASM_TRAP_NONE);
        return 0.0;
    }
    return result.as.f64;
}

static double turbowasm_mir_call_f64_1(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    double a0) {
    const turbowasm_validation_func_type *type;
    turbowasm_value argument = {0};
    turbowasm_value result = {0};
    size_t result_count = 0u;
    turbowasm_trap trap = TURBOWASM_TRAP_NONE;
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->result_count != 1u ||
        type->results[0] != 0x7cu ||
        type->param_count != 1u ||
        type->params[0] != 0x7cu) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return 0.0;
    }

    argument.kind = TURBOWASM_VALUE_F64;
    argument.as.f64 = a0;

    status = turbowasm_jit_direct_call(
        context, (uint32_t)function_index,
        &argument, 1u,
        &result, 1u,
        &result_count, &trap);
    turbowasm_mir_record_call(context, status, trap);

    if (status != TURBOWASM_OK || result_count != 1u ||
        result.kind != TURBOWASM_VALUE_F64) {
        if (status == TURBOWASM_OK)
            turbowasm_mir_record_call(
                context, TURBOWASM_TYPE_MISMATCH,
                TURBOWASM_TRAP_NONE);
        return 0.0;
    }
    return result.as.f64;
}

static int64_t turbowasm_mir_tail_0(
    turbowasm_jit_invocation_context *context,
    int64_t function_index) {
    const turbowasm_validation_func_type *type;
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->param_count != 0u) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return (int64_t)TURBOWASM_UNSUPPORTED;
    }

    status = turbowasm_jit_request_tail_call(
        context, (uint32_t)function_index, NULL, 0u);
    turbowasm_mir_record_call(
        context, status, TURBOWASM_TRAP_NONE);
    return (int64_t)status;
}

static int64_t turbowasm_mir_tail_integer(
    turbowasm_jit_invocation_context *context,
    uint32_t function_index,
    const int64_t *raw_arguments,
    uint32_t raw_count) {
    const turbowasm_validation_func_type *type;
    turbowasm_value arguments[2] = {{0}};
    turbowasm_status status;
    uint32_t index;

    type = turbowasm_mir_context_function_type(
        context, function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        !turbowasm_mir_integer_type(type->results[0]) ||
        type->param_count != raw_count) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return (int64_t)TURBOWASM_UNSUPPORTED;
    }

    for (index = 0u; index < raw_count; ++index) {
        if (type->params[index] == 0x7fu) {
            arguments[index].kind = TURBOWASM_VALUE_I32;
            arguments[index].as.i32 =
                (int32_t)(uint32_t)raw_arguments[index];
        } else if (type->params[index] == 0x7eu) {
            arguments[index].kind = TURBOWASM_VALUE_I64;
            arguments[index].as.i64 = raw_arguments[index];
        } else {
            turbowasm_mir_record_call(
                context, TURBOWASM_UNSUPPORTED,
                TURBOWASM_TRAP_NONE);
            return (int64_t)TURBOWASM_UNSUPPORTED;
        }
    }

    status = turbowasm_jit_request_tail_call(
        context, function_index, arguments, raw_count);
    turbowasm_mir_record_call(
        context, status, TURBOWASM_TRAP_NONE);
    return (int64_t)status;
}

static int64_t turbowasm_mir_tail_i64_1(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    int64_t a0) {
    const int64_t arguments[1] = {a0};
    return turbowasm_mir_tail_integer(
        context, (uint32_t)function_index,
        arguments, 1u);
}

static int64_t turbowasm_mir_tail_i64_2(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    int64_t a0,
    int64_t a1) {
    const int64_t arguments[2] = {a0, a1};
    return turbowasm_mir_tail_integer(
        context, (uint32_t)function_index,
        arguments, 2u);
}

static int64_t turbowasm_mir_tail_f32_1(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    float a0) {
    const turbowasm_validation_func_type *type;
    turbowasm_value argument = {0};
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->results[0] != 0x7du ||
        type->param_count != 1u ||
        type->params[0] != 0x7du) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return (int64_t)TURBOWASM_UNSUPPORTED;
    }

    argument.kind = TURBOWASM_VALUE_F32;
    argument.as.f32 = a0;
    status = turbowasm_jit_request_tail_call(
        context, (uint32_t)function_index,
        &argument, 1u);
    turbowasm_mir_record_call(
        context, status, TURBOWASM_TRAP_NONE);
    return (int64_t)status;
}

static int64_t turbowasm_mir_tail_f64_1(
    turbowasm_jit_invocation_context *context,
    int64_t function_index,
    double a0) {
    const turbowasm_validation_func_type *type;
    turbowasm_value argument = {0};
    turbowasm_status status;

    type = turbowasm_mir_context_function_type(
        context, (uint32_t)function_index);
    if (!turbowasm_mir_call_signature_supported(type) ||
        type->results[0] != 0x7cu ||
        type->param_count != 1u ||
        type->params[0] != 0x7cu) {
        turbowasm_mir_record_call(
            context, TURBOWASM_UNSUPPORTED,
            TURBOWASM_TRAP_NONE);
        return (int64_t)TURBOWASM_UNSUPPORTED;
    }

    argument.kind = TURBOWASM_VALUE_F64;
    argument.as.f64 = a0;
    status = turbowasm_jit_request_tail_call(
        context, (uint32_t)function_index,
        &argument, 1u);
    turbowasm_mir_record_call(
        context, status, TURBOWASM_TRAP_NONE);
    return (int64_t)status;
}

static int64_t turbowasm_mir_call_status(
    turbowasm_jit_invocation_context *context) {
    return context == NULL
        ? (int64_t)TURBOWASM_INVALID_ARGUMENT
        : (int64_t)context->call_status;
}

static int64_t turbowasm_mir_checkpoint(
    turbowasm_jit_invocation_context *context) {
    return (int64_t)turbowasm_jit_execution_checkpoint(context);
}

static bool turbowasm_mir_scan_scalar_locals(
    const turbowasm_validation_context *validation,
    uint32_t function_index,
    const turbowasm_validation_function *function,
    uint32_t *out_register_count,
    uint8_t *out_result_type) {
    const turbowasm_validation_func_type *type;
    turbowasm_reader reader;
    uint8_t *types = NULL;
    uint32_t stack_size = 0u;
    uint32_t register_count = 0u;
    uint32_t index;
    uint8_t result_type;
    bool float_function;
    bool ok = false;

    if (validation == NULL || function == NULL ||
        function->imported || function->code == NULL)
        return false;

    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (type == NULL || !type->defined ||
        function->local_count < type->param_count ||
        type->result_count != 1u)
        return false;

    result_type = type->results[0];
    if (!turbowasm_mir_integer_type(result_type) &&
        !turbowasm_mir_float_type(result_type))
        return false;

    float_function = turbowasm_mir_float_type(result_type);

    if (float_function) {
        for (index = 0u; index < type->param_count; ++index) {
            if (type->params[index] != result_type)
                return false;
        }
        for (index = 0u; index < function->local_count; ++index) {
            if (function->local_types[index] != result_type)
                return false;
        }
    } else {
        for (index = 0u; index < type->param_count; ++index) {
            if (!turbowasm_mir_integer_type(type->params[index]))
                return false;
        }
        for (index = 0u; index < function->local_count; ++index) {
            if (!turbowasm_mir_integer_type(
                    function->local_types[index]))
                return false;
        }
    }

    if (function->code_size == 0u)
        return false;

    types = (uint8_t *)calloc(
        (size_t)function->code_size + 1u,
        sizeof(*types));
    if (types == NULL)
        return false;

    turbowasm_reader_init(
        &reader, function->code, function->code_size);

    while (turbowasm_reader_remaining(&reader) != 0u) {
        uint8_t opcode;

        if (!turbowasm_reader_u8(&reader, &opcode))
            goto done;

        switch (opcode) {
            case 0x10u: { /* call */
                uint32_t callee_index;
                const turbowasm_validation_function *callee;
                const turbowasm_validation_func_type *callee_type;
                uint32_t arg_index;
                uint32_t base;

                if (!turbowasm_reader_uleb32(
                        &reader, &callee_index))
                    goto done;

                callee = turbowasm_validation_context_function(
                    validation, callee_index);
                callee_type =
                    turbowasm_validation_context_function_type(
                        validation, callee_index);
                if (callee == NULL || callee->imported ||
                    !turbowasm_mir_call_signature_supported(
                        callee_type))
                    goto done;

                if (float_function) {
                    if (callee_type->results[0] != result_type)
                        goto done;
                    for (arg_index = 0u;
                         arg_index < callee_type->param_count;
                         ++arg_index) {
                        if (callee_type->params[arg_index] !=
                            result_type)
                            goto done;
                    }
                } else {
                    if (!turbowasm_mir_integer_type(
                            callee_type->results[0]))
                        goto done;
                }

                if (stack_size < callee_type->param_count)
                    goto done;
                base = stack_size - callee_type->param_count;
                for (arg_index = 0u;
                     arg_index < callee_type->param_count;
                     ++arg_index) {
                    if (types[base + arg_index] !=
                        callee_type->params[arg_index])
                        goto done;
                }

                stack_size = base;
                types[stack_size++] =
                    callee_type->results[0];
                ++register_count;
                break;
            }
            case 0x12u: { /* return_call */
                uint32_t callee_index;
                const turbowasm_validation_function *callee;
                const turbowasm_validation_func_type *callee_type;
                uint32_t arg_index;
                uint32_t base;

                if (!turbowasm_reader_uleb32(
                        &reader, &callee_index))
                    goto done;

                callee = turbowasm_validation_context_function(
                    validation, callee_index);
                callee_type =
                    turbowasm_validation_context_function_type(
                        validation, callee_index);
                if (callee == NULL || callee->imported ||
                    !turbowasm_mir_call_signature_supported(
                        callee_type) ||
                    callee_type->results[0] != result_type ||
                    stack_size < callee_type->param_count)
                    goto done;

                base = stack_size - callee_type->param_count;
                for (arg_index = 0u;
                     arg_index < callee_type->param_count;
                     ++arg_index) {
                    if (types[base + arg_index] !=
                        callee_type->params[arg_index])
                        goto done;
                }

                /*
                 * T3 initially admits only terminal straight-line direct
                 * tail calls.  The final function-end byte is structural and
                 * is not executed after the transfer.
                 */
                if (turbowasm_reader_remaining(&reader) != 1u ||
                    reader.cursor[0] != 0x0bu)
                    goto done;

                if (out_register_count != NULL)
                    *out_register_count = register_count;
                if (out_result_type != NULL)
                    *out_result_type = result_type;
                ok = true;
                goto done;
            }
            case 0x20u: { /* local.get */
                uint32_t local_index;
                if (!turbowasm_reader_uleb32(
                        &reader, &local_index) ||
                    local_index >= function->local_count)
                    goto done;
                types[stack_size++] =
                    function->local_types[local_index];
                ++register_count;
                break;
            }
            case 0x21u: /* local.set */
            case 0x22u: { /* local.tee */
                uint32_t local_index;
                uint8_t local_type;
                if (!turbowasm_reader_uleb32(
                        &reader, &local_index) ||
                    local_index >= function->local_count ||
                    stack_size == 0u)
                    goto done;
                local_type = function->local_types[local_index];
                if (types[stack_size - 1u] != local_type)
                    goto done;
                if (opcode == 0x21u)
                    --stack_size;
                break;
            }
            case 0x41u: { /* i32.const */
                int32_t value;
                if (float_function ||
                    !turbowasm_reader_sleb32(&reader, &value))
                    goto done;
                (void)value;
                types[stack_size++] = 0x7fu;
                ++register_count;
                break;
            }
            case 0x42u: { /* i64.const */
                int64_t value;
                if (float_function ||
                    !turbowasm_reader_sleb64(&reader, &value))
                    goto done;
                (void)value;
                types[stack_size++] = 0x7eu;
                ++register_count;
                break;
            }
            case 0x43u: { /* f32.const */
                uint32_t bits;
                float value;
                if (!float_function || result_type != 0x7du ||
                    !turbowasm_reader_u32le(&reader, &bits))
                    goto done;
                memcpy(&value, &bits, sizeof(value));
                if (!isfinite(value))
                    goto done;
                types[stack_size++] = 0x7du;
                ++register_count;
                break;
            }
            case 0x44u: { /* f64.const */
                turbowasm_reader bytes;
                uint64_t bits = 0u;
                double value;
                if (!float_function || result_type != 0x7cu ||
                    !turbowasm_reader_slice(&reader, 8u, &bytes))
                    goto done;
                for (index = 0u; index < 8u; ++index)
                    bits |= (uint64_t)bytes.cursor[index] << (8u * index);
                memcpy(&value, &bits, sizeof(value));
                if (!isfinite(value))
                    goto done;
                types[stack_size++] = 0x7cu;
                ++register_count;
                break;
            }
            case 0x6au: case 0x6bu: case 0x6cu:
            case 0x7cu: case 0x7du: case 0x7eu:
            case 0x92u: case 0x93u: case 0x94u: case 0x95u:
            case 0xa0u: case 0xa1u: case 0xa2u: case 0xa3u: {
                uint8_t expected =
                    turbowasm_mir_binary_type(opcode);
                if (expected == 0u ||
                    (float_function
                        ? expected != result_type
                        : !turbowasm_mir_integer_type(expected)) ||
                    stack_size < 2u ||
                    types[stack_size - 1u] != expected ||
                    types[stack_size - 2u] != expected)
                    goto done;
                --stack_size;
                types[stack_size - 1u] = expected;
                ++register_count;
                break;
            }
            case 0x0bu: /* end */
                if (turbowasm_reader_remaining(&reader) != 0u ||
                    stack_size != 1u ||
                    types[0] != result_type)
                    goto done;
                if (out_register_count != NULL)
                    *out_register_count = register_count;
                if (out_result_type != NULL)
                    *out_result_type = result_type;
                ok = true;
                goto done;
            default:
                goto done;
        }
    }

done:
    free(types);
    return ok;
}



static uint8_t turbowasm_mir_simd_splat_scalar_type(
    const turbowasm_simd_exec_descriptor *descriptor) {
    if (descriptor == NULL || descriptor->vector_desc == NULL)
        return 0u;

    switch (descriptor->vector_desc->lane_kind) {
        case SALTS_SIMD_LANE_I8:
        case SALTS_SIMD_LANE_U8:
        case SALTS_SIMD_LANE_I16:
        case SALTS_SIMD_LANE_U16:
        case SALTS_SIMD_LANE_I32:
        case SALTS_SIMD_LANE_U32:
            return 0x7fu;
        case SALTS_SIMD_LANE_I64:
        case SALTS_SIMD_LANE_U64:
            return 0x7eu;
        case SALTS_SIMD_LANE_F32:
            return 0x7du;
        case SALTS_SIMD_LANE_F64:
            return 0x7cu;
        default:
            return 0u;
    }
}

typedef struct turbowasm_mir_simd_immediate {
    const uint8_t *code;
    uint32_t size;
    uint8_t inputs[2], input_count, output;
} turbowasm_mir_simd_immediate;

static bool turbowasm_mir_decode_simd_immediate(
    const turbowasm_validation_context *validation, turbowasm_reader *reader,
    turbowasm_mir_simd_immediate *out) {
    turbowasm_reader peek = *reader;
    turbowasm_mir_simd_immediate op = {0};
    const turbowasm_simd_exec_descriptor *descriptor;
    uint32_t opcode;
    uint8_t lane;
    bool has_lane = false;
    op.code = peek.cursor;
    if (!turbowasm_reader_uleb32(&peek, &opcode) ||
        (descriptor = turbowasm_simd_exec_descriptor_find(opcode)) == NULL) return false;
    op.output = 0x7bu;
    switch (descriptor->kind) {
        case TURBOWASM_SIMD_EXEC_MEMORY_EXTEND:
        case TURBOWASM_SIMD_EXEC_MEMORY_SPLAT:
        case TURBOWASM_SIMD_EXEC_MEMORY_ZERO:
        case TURBOWASM_SIMD_EXEC_MEMORY_LOAD_LANE:
        case TURBOWASM_SIMD_EXEC_MEMORY_STORE_LANE: {
            uint32_t memory;
            uint64_t offset;
            if (!turbowasm_mir_read_indexed_memarg(validation, &peek, &memory, &offset)) return false;
            op.inputs[0] = turbowasm_mir_memory_type(validation, memory); op.input_count = 1u;
            if (descriptor->kind == TURBOWASM_SIMD_EXEC_MEMORY_LOAD_LANE ||
                descriptor->kind == TURBOWASM_SIMD_EXEC_MEMORY_STORE_LANE) {
                op.inputs[1] = 0x7bu; op.input_count = 2u; has_lane = true;
            }
            if (descriptor->kind == TURBOWASM_SIMD_EXEC_MEMORY_STORE_LANE) op.output = 0u;
            break;
        }
        case TURBOWASM_SIMD_EXEC_LANE_EXTRACT:
        case TURBOWASM_SIMD_EXEC_LANE_REPLACE:
            op.inputs[0] = 0x7bu; op.input_count = 1u; has_lane = true;
            if (descriptor->kind == TURBOWASM_SIMD_EXEC_LANE_EXTRACT)
                op.output = turbowasm_mir_simd_splat_scalar_type(descriptor);
            else {
                op.inputs[1] = turbowasm_mir_simd_splat_scalar_type(descriptor);
                op.input_count = 2u;
            }
            break;
        case TURBOWASM_SIMD_EXEC_SHUFFLE: {
            uint32_t index;
            for (index = 0; index < 16u; ++index)
                if (!turbowasm_reader_u8(&peek, &lane) || lane >= 32u) return false;
            op.inputs[0] = op.inputs[1] = 0x7bu; op.input_count = 2u;
            break;
        }
        default: return false;
    }
    if (has_lane && (!turbowasm_reader_u8(&peek, &lane) ||
            descriptor->vector_desc == NULL || lane >= descriptor->vector_desc->lane_count)) return false;
    op.size = (uint32_t)(peek.cursor - op.code);
    *reader = peek; *out = op;
    return true;
}

static bool turbowasm_mir_simd_kind_unary(
    turbowasm_simd_exec_kind kind) {
    return kind == TURBOWASM_SIMD_EXEC_UNARY ||
           kind == TURBOWASM_SIMD_EXEC_EXTEND_HALF ||
           kind == TURBOWASM_SIMD_EXEC_EXTADD_PAIRWISE ||
           kind == TURBOWASM_SIMD_EXEC_CONVERT;
}

static bool turbowasm_mir_simd_kind_binary(
    turbowasm_simd_exec_kind kind) {
    return kind == TURBOWASM_SIMD_EXEC_BINARY ||
           kind == TURBOWASM_SIMD_EXEC_COMPARE ||
           kind == TURBOWASM_SIMD_EXEC_SATURATING ||
           kind == TURBOWASM_SIMD_EXEC_NARROW ||
           kind == TURBOWASM_SIMD_EXEC_EXTMUL_HALF ||
           kind == TURBOWASM_SIMD_EXEC_Q15MULR ||
           kind == TURBOWASM_SIMD_EXEC_DOT_PAIRWISE ||
           kind == TURBOWASM_SIMD_EXEC_SWIZZLE;
}

static bool turbowasm_mir_simd_stack_pop(
    uint8_t *types,
    uint32_t *size,
    uint8_t expected) {
    if (types == NULL || size == NULL || *size == 0u)
        return false;
    if (types[*size - 1u] != expected)
        return false;
    --*size;
    return true;
}

static bool turbowasm_mir_scan_simd_straightline(
    const turbowasm_validation_context *validation,
    uint32_t function_index,
    const turbowasm_validation_function *function,
    uint32_t *out_register_count,
    uint32_t *out_slot_count,
    uint8_t *out_result_type) {
    const turbowasm_validation_func_type *type;
    turbowasm_reader reader;
    uint8_t *types = NULL;
    uint32_t stack_size = 0u;
    uint32_t register_count = 0u;
    uint32_t slot_count = 0u;
    uint32_t index;
    bool saw_simd = false;
    bool ok = false;

    if (validation == NULL || function == NULL ||
        function->imported || function->code == NULL ||
        function->code_size == 0u)
        return false;

    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (!turbowasm_mir_call_signature_supported(type))
        return false;

    for (index = 0u; index < function->local_count; ++index) {
        if (!turbowasm_mir_scalar_type(function->local_types[index]))
            return false;
    }

    types = (uint8_t *)calloc(
        (size_t)function->code_size + 1u, sizeof(*types));
    if (types == NULL)
        return false;

    turbowasm_reader_init(
        &reader, function->code, function->code_size);

    while (turbowasm_reader_remaining(&reader) != 0u) {
        uint8_t opcode;

        if (!turbowasm_reader_u8(&reader, &opcode))
            goto done;

        if (opcode == 0x20u) { /* local.get */
            uint32_t local_index;
            if (!turbowasm_reader_uleb32(&reader, &local_index) ||
                local_index >= function->local_count)
                goto done;
            types[stack_size++] = function->local_types[local_index];
            ++register_count;
            continue;
        }

        if (opcode == 0x41u) {
            int32_t value;
            if (!turbowasm_reader_sleb32(&reader, &value))
                goto done;
            (void)value;
            types[stack_size++] = 0x7fu;
            ++register_count;
            continue;
        }

        if (opcode == 0x42u) {
            int64_t value;
            if (!turbowasm_reader_sleb64(&reader, &value))
                goto done;
            (void)value;
            types[stack_size++] = 0x7eu;
            ++register_count;
            continue;
        }

        if (opcode == 0x43u) {
            uint32_t bits;
            float value;
            if (!turbowasm_reader_u32le(&reader, &bits))
                goto done;
            memcpy(&value, &bits, sizeof(value));
            if (!isfinite(value))
                goto done;
            types[stack_size++] = 0x7du;
            ++register_count;
            continue;
        }

        if (opcode == 0x44u) {
            turbowasm_reader bytes;
            uint64_t bits = 0u;
            double value;
            if (!turbowasm_reader_slice(&reader, 8u, &bytes))
                goto done;
            for (index = 0u; index < 8u; ++index)
                bits |= (uint64_t)bytes.cursor[index] << (8u * index);
            memcpy(&value, &bits, sizeof(value));
            if (!isfinite(value))
                goto done;
            types[stack_size++] = 0x7cu;
            ++register_count;
            continue;
        }

        if (turbowasm_mir_binary_type(opcode) != 0u) {
            uint8_t expected = turbowasm_mir_binary_type(opcode);
            if (!turbowasm_mir_simd_stack_pop(
                    types, &stack_size, expected) ||
                !turbowasm_mir_simd_stack_pop(
                    types, &stack_size, expected))
                goto done;
            types[stack_size++] = expected;
            ++register_count;
            continue;
        }

        if (opcode == 0xfdu) {
            uint32_t subopcode;
            const turbowasm_simd_exec_descriptor *descriptor;

            if (!turbowasm_reader_uleb32(&reader, &subopcode))
                goto done;

            saw_simd = true;

            if (subopcode == 0x0cu) { /* v128.const */
                turbowasm_reader bytes;
                if (!turbowasm_reader_slice(&reader, 16u, &bytes))
                    goto done;
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (subopcode == 0x00u || subopcode == 0x0bu) {
                uint32_t memory_index;
                uint64_t offset;
                if (!turbowasm_mir_read_indexed_memarg(
                        validation, &reader, &memory_index, &offset))
                    goto done;
                (void)memory_index;
                (void)offset;

                if (subopcode == 0x00u) {
                    if (!turbowasm_mir_simd_stack_pop(
                            types, &stack_size,
                            turbowasm_mir_memory_type(validation, memory_index)))
                        goto done;
                    types[stack_size++] = 0x7bu;
                    ++slot_count;
                } else {
                    if (!turbowasm_mir_simd_stack_pop(
                            types, &stack_size, 0x7bu) ||
                        !turbowasm_mir_simd_stack_pop(
                            types, &stack_size,
                            turbowasm_mir_memory_type(validation, memory_index)))
                        goto done;
                }
                continue;
            }

            descriptor =
                turbowasm_simd_exec_descriptor_find(subopcode);
            if (descriptor == NULL)
                goto done;

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_RELAXED) {
                uint8_t arity =
                    turbowasm_relaxed_simd_arity(subopcode);
                uint8_t operand;

                if (arity == 0u)
                    goto done;
                for (operand = 0u; operand < arity; ++operand) {
                    if (!turbowasm_mir_simd_stack_pop(
                            types, &stack_size, 0x7bu))
                        goto done;
                }
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_SPLAT) {
                uint8_t scalar_type =
                    turbowasm_mir_simd_splat_scalar_type(descriptor);
                if (scalar_type == 0u ||
                    !turbowasm_mir_simd_stack_pop(
                        types, &stack_size, scalar_type))
                    goto done;
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (turbowasm_mir_simd_kind_unary(descriptor->kind)) {
                if (!turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu))
                    goto done;
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (turbowasm_mir_simd_kind_binary(descriptor->kind)) {
                if (!turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu) ||
                    !turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu))
                    goto done;
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_SHIFT) {
                if (!turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7fu) ||
                    !turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu))
                    goto done;
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_SELECT) {
                if (!turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu) ||
                    !turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu) ||
                    !turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu))
                    goto done;
                types[stack_size++] = 0x7bu;
                ++slot_count;
                continue;
            }

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_REDUCE) {
                if (!turbowasm_mir_simd_stack_pop(
                        types, &stack_size, 0x7bu))
                    goto done;
                types[stack_size++] = 0x7fu;
                ++register_count;
                continue;
            }

            goto done;
        }

        if (opcode == 0x0bu) { /* end */
            if (turbowasm_reader_remaining(&reader) != 0u ||
                stack_size != 1u ||
                types[0] != type->results[0] ||
                !saw_simd)
                goto done;
            if (out_register_count != NULL)
                *out_register_count = register_count;
            if (out_slot_count != NULL)
                *out_slot_count = slot_count;
            if (out_result_type != NULL)
                *out_result_type = type->results[0];
            ok = true;
            goto done;
        }

        goto done;
    }

done:
    free(types);
    return ok;
}

typedef struct turbowasm_mir_scan_control {
    const turbowasm_validation_control *annotation;
} turbowasm_mir_scan_control;

static bool turbowasm_mir_structured_control_signature(
    const turbowasm_validation_context *validation,
    const turbowasm_validation_control *annotation,
    const uint8_t **out_start_types,
    uint32_t *out_start_count,
    const uint8_t **out_end_types,
    uint32_t *out_end_count) {
    const uint8_t *start_types = NULL;
    const uint8_t *end_types = NULL;
    uint32_t start_count = 0u;
    uint32_t end_count = 0u;
    uint32_t index;

    if (!turbowasm_validation_control_signature(
            validation, annotation,
            &start_types, &start_count,
            &end_types, &end_count))
        return false;

    for (index = 0u; index < start_count; ++index) {
        if (!turbowasm_mir_value_type(start_types[index]) &&
            start_types[index] != 0x7bu)
            return false;
    }
    for (index = 0u; index < end_count; ++index) {
        if (!turbowasm_mir_value_type(end_types[index]) &&
            end_types[index] != 0x7bu)
            return false;
    }

    if (out_start_types != NULL)
        *out_start_types = start_types;
    if (out_start_count != NULL)
        *out_start_count = start_count;
    if (out_end_types != NULL)
        *out_end_types = end_types;
    if (out_end_count != NULL)
        *out_end_count = end_count;
    return true;
}

static bool turbowasm_mir_scalar_function_shape(
    const turbowasm_validation_context *validation,
    uint32_t function_index,
    const turbowasm_validation_function *function) {
    const turbowasm_validation_func_type *type;
    uint32_t index;

    if (validation == NULL || function == NULL ||
        function->imported || function->code == NULL)
        return false;

    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (!turbowasm_mir_value_signature(type) ||
        function->local_count < type->param_count)
        return false;

    for (index = 0u; index < function->local_count; ++index) {
        if (!turbowasm_mir_value_type(function->local_types[index]) && function->local_types[index] != 0x7bu)
            return false;
    }

    return true;
}

static const turbowasm_validation_func_type *turbowasm_mir_tag_type(
    const turbowasm_validation_context *validation, uint32_t index) {
    const turbowasm_validation_tag *tag = turbowasm_validation_context_tag(validation, index);
    const turbowasm_validation_func_type *type = tag == NULL ? NULL :
        turbowasm_validation_context_type(validation, tag->type_index);
    return turbowasm_mir_value_signature(type) && type->result_count == 0 ? type : NULL;
}

static bool turbowasm_mir_scan_structured_scalar(
    const turbowasm_validation_context *validation,
    uint32_t function_index,
    const turbowasm_validation_function *function,
    turbowasm_mir_call_budget *out_calls) {
    const turbowasm_validation_func_type *type;
    turbowasm_mir_scan_control *controls = NULL;
    turbowasm_reader reader;
    uint32_t control_size = 0u;
    bool ok = false;
    turbowasm_mir_call_budget calls = {0};

    if (!turbowasm_mir_scalar_function_shape(
            validation, function_index, function) ||
        function->code_size == 0u)
        return false;

    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (type == NULL)
        return false;

    {
        uint32_t index;
        for (index = 0u; index < function->local_count; ++index)
            calls.references |= turbowasm_mir_reference_type(function->local_types[index]);
        for (index = 0u; index < type->result_count; ++index)
            calls.references |= turbowasm_mir_reference_type(type->results[index]);
    }

    if (function->control_count != 0u) {
        controls = (turbowasm_mir_scan_control *)calloc(
            (size_t)function->control_count, sizeof(*controls));
        if (controls == NULL)
            return false;
    }

    turbowasm_reader_init(
        &reader, function->code, function->code_size);

    while (turbowasm_reader_remaining(&reader) != 0u) {
        uint8_t opcode;
        uint32_t opcode_offset;

        if (!turbowasm_reader_u8(&reader, &opcode) ||
            reader.cursor <= function->code ||
            (size_t)(reader.cursor - function->code - 1u) > UINT32_MAX)
            goto done;

        opcode_offset =
            (uint32_t)(reader.cursor - function->code - 1u);

        if (opcode == TURBOWASM_JIT_GC_PREFIX) {
            turbowasm_jit_gc_instruction op;
            if (!turbowasm_jit_gc_decode(validation, &reader, &op) ||
                (op.branches && op.label > control_size)) goto done;
            calls.references = true;
            if (calls.results == 0u) calls.results = 1u;
            /* Constructor argument demand is collected only on reachable emission. */
            continue;
        }
        {
            uint32_t numeric;
            turbowasm_numeric_signature signature;
            if (turbowasm_mir_decode_numeric(&reader, opcode, &numeric, &signature)) {
                if (calls.arguments < signature.input_count) calls.arguments = signature.input_count;
                if (calls.results == 0u) calls.results = 1u;
                continue;
            }
        }
        if (opcode == 0xfdu) {
            turbowasm_mir_simd_immediate op;
            if (turbowasm_mir_decode_simd_immediate(validation, &reader, &op)) {
                if (calls.arguments < op.input_count) calls.arguments = op.input_count;
                if (calls.results == 0u) calls.results = 1u;
                continue;
            }
        }
        if (turbowasm_mir_storage_opcode(opcode)) {
            turbowasm_mir_storage_op op;
            uint32_t input;
            if (!turbowasm_mir_decode_storage(validation, &reader, opcode, &op))
                goto done;
            calls.references |= turbowasm_mir_reference_type(op.result);
            for (input = 0u; input < op.input_count; ++input)
                calls.references |= turbowasm_mir_reference_type(op.inputs[input]);
            continue;
        }

        switch (opcode) {
            case TURBOWASM_JIT_UNREACHABLE:
            case 0x01u: /* nop */
                break;

            case 0x02u: /* block */
            case 0x03u: /* loop */
            case TURBOWASM_JIT_TRY_TABLE:
            case 0x04u: { /* if */
                const turbowasm_validation_control *annotation;
                uint32_t current_offset;

                annotation =
                    turbowasm_validation_function_control_at(
                        function, opcode_offset);
                current_offset =
                    (uint32_t)(reader.cursor - function->code);

                if (annotation == NULL ||
                    annotation->end_offset == UINT32_MAX ||
                    control_size >= function->control_count ||
                    annotation->body_offset < current_offset ||
                    annotation->body_offset > function->code_size ||
                    !turbowasm_mir_structured_control_signature(
                        validation, annotation,
                        NULL, NULL, NULL, NULL))
                    goto done;

                if ((opcode == 0x02u &&
                     annotation->kind !=
                         TURBOWASM_VALIDATION_CONTROL_BLOCK) ||
                    (opcode == 0x03u &&
                     annotation->kind !=
                         TURBOWASM_VALIDATION_CONTROL_LOOP) ||
                    (opcode == 0x04u &&
                     annotation->kind !=
                         TURBOWASM_VALIDATION_CONTROL_IF) ||
                    (opcode == TURBOWASM_JIT_TRY_TABLE && annotation->kind != TURBOWASM_VALIDATION_CONTROL_TRY_TABLE))
                    goto done;

                if (opcode == TURBOWASM_JIT_TRY_TABLE) {
                    uint32_t clause;
                    calls.references = true;
                    for (clause = 0; clause < annotation->catch_count; ++clause) {
                        const turbowasm_validation_catch *handler = &annotation->catches[clause];
                        uint64_t count = handler->kind == TURBOWASM_VALIDATION_CATCH_REF ||
                            handler->kind == TURBOWASM_VALIDATION_CATCH_ALL_REF ? 1 : 0;
                        if (handler->kind == TURBOWASM_VALIDATION_CATCH || handler->kind == TURBOWASM_VALIDATION_CATCH_REF) {
                            const turbowasm_validation_func_type *payload = turbowasm_mir_tag_type(validation, handler->tag_index);
                            if (payload == NULL) goto done;
                            count += payload->param_count;
                        }
                        if (count > UINT32_MAX - calls.registers) goto done;
                        calls.registers += (uint32_t)count;
                        if (count > calls.results) calls.results = (uint32_t)count;
                    }
                }

                /*
                 * The validator already parsed and proved the blocktype.
                 * Advance directly to the retained body offset instead of
                 * reconstructing s33/type-index validation here.
                 */
                reader.cursor =
                    function->code + annotation->body_offset;

                controls[control_size++].annotation = annotation;
                break;
            }

            case 0x05u: { /* else */
                const turbowasm_validation_control *annotation;
                if (control_size == 0u)
                    goto done;
                annotation = controls[control_size - 1u].annotation;
                if (annotation == NULL ||
                    annotation->kind !=
                        TURBOWASM_VALIDATION_CONTROL_IF ||
                    annotation->else_offset != opcode_offset)
                    goto done;
                break;
            }

            case 0x0bu: /* end */
                if (control_size == 0u) {
                    if (turbowasm_reader_remaining(&reader) != 0u)
                        goto done;
                    ok = true;
                    goto done;
                } else {
                    const turbowasm_validation_control *annotation =
                        controls[control_size - 1u].annotation;
                    if (annotation == NULL ||
                        annotation->end_offset != opcode_offset)
                        goto done;
                    --control_size;
                }
                break;

            case TURBOWASM_JIT_BR_ON_NULL:
            case TURBOWASM_JIT_BR_ON_NON_NULL:
                calls.references = true;
                /* The validator proves the branch's edge-specific signature. */
                /* fall through */
            case 0x0cu: /* br */
            case 0x0du: { /* br_if */
                uint32_t depth;
                if (!turbowasm_reader_uleb32(&reader, &depth) ||
                    depth > control_size)
                    goto done;
                break;
            }

            case 0x0eu: { /* br_table */
                uint32_t count;
                uint32_t index;
                uint32_t depth;

                if (!turbowasm_reader_uleb32(&reader, &count))
                    goto done;

                for (index = 0u; index < count; ++index) {
                    if (!turbowasm_reader_uleb32(&reader, &depth) ||
                        depth > control_size)
                        goto done;
                }

                if (!turbowasm_reader_uleb32(&reader, &depth) ||
                    depth > control_size)
                    goto done;
                break;
            }

            case 0x0fu: /* return */
                break;

            case TURBOWASM_JIT_THROW: {
                uint32_t tag;
                const turbowasm_validation_func_type *payload;
                if (!turbowasm_reader_uleb32(&reader, &tag) ||
                    (payload = turbowasm_mir_tag_type(validation, tag)) == NULL) goto done;
                if (payload->param_count > calls.arguments) calls.arguments = payload->param_count;
                calls.references = true;
                break;
            }
            case TURBOWASM_JIT_THROW_REF:
                calls.references = true;
                if (calls.arguments == 0) calls.arguments = 1;
                break;

            case 0x10u: { /* call */
                uint32_t callee_index;
                const turbowasm_validation_function *callee;
                const turbowasm_validation_func_type *callee_type;
                if (!turbowasm_reader_uleb32(
                        &reader, &callee_index))
                    goto done;
                callee = turbowasm_validation_context_function(
                    validation, callee_index);
                callee_type =
                    turbowasm_validation_context_function_type(
                        validation, callee_index);
                if (callee == NULL ||
                    !turbowasm_mir_value_signature(callee_type) ||
                    callee_type->result_count > UINT32_MAX - calls.registers)
                    goto done;
                if (callee_type->param_count > calls.arguments)
                    calls.arguments = callee_type->param_count;
                if (callee_type->result_count > calls.results)
                    calls.results = callee_type->result_count;
                calls.registers += callee_type->result_count;
                {
                    uint32_t result;
                    for (result = 0u; result < callee_type->result_count; ++result)
                        calls.references |= turbowasm_mir_reference_type(callee_type->results[result]);
                }
                break;
            }

            case TURBOWASM_JIT_CALL_INDIRECT:
            case TURBOWASM_JIT_RETURN_CALL_INDIRECT:
            case TURBOWASM_JIT_CALL_REF:
            case TURBOWASM_JIT_RETURN_CALL_REF: {
                turbowasm_mir_indirect_op op;
                uint32_t result;
                if (!turbowasm_mir_decode_indirect(validation, &reader, opcode, &op) ||
                    op.type->result_count > UINT32_MAX - calls.registers)
                    goto done;
                if (op.type->param_count + 1u > calls.arguments)
                    calls.arguments = op.type->param_count + 1u;
                if (!op.tail) {
                    if (op.type->result_count > calls.results)
                        calls.results = op.type->result_count;
                    calls.registers += op.type->result_count;
                }
                calls.references |= turbowasm_mir_reference_type(op.selector_type);
                for (result = 0u; result < op.type->result_count; ++result)
                    calls.references |= turbowasm_mir_reference_type(op.type->results[result]);
                break;
            }

            case 0x12u: { /* return_call */
                uint32_t callee_index;

                const turbowasm_validation_func_type *callee_type;
                if (!turbowasm_reader_uleb32(&reader, &callee_index))
                    goto done;
                callee_type = turbowasm_validation_context_function_type(
                    validation, callee_index);
                if (!turbowasm_mir_value_signature(callee_type) ||
                    callee_type->result_count != type->result_count ||
                    (type->result_count != 0u && memcmp(callee_type->results,
                        type->results, type->result_count) != 0))
                    goto done;
                if (callee_index != function_index &&
                    callee_type->param_count > calls.arguments)
                    calls.arguments = callee_type->param_count;
                break;
            }

            case 0xd0u: { /* ref.null */
                turbowasm_validation_value_type reference;
                if (turbowasm_validation_read_heaptype(&reader, validation, &reference) != TURBOWASM_OK ||
                    !turbowasm_mir_reference_type(reference.carrier))
                    goto done;
                calls.references = true;
                break;
            }
            case TURBOWASM_JIT_REF_FUNC: {
                uint32_t callee;
                if (!turbowasm_reader_uleb32(&reader, &callee) || callee >= validation->function_count)
                    goto done;
                calls.references = true;
                break;
            }
            case TURBOWASM_JIT_REF_IS_NULL:
            case TURBOWASM_JIT_REF_EQ:
            case TURBOWASM_JIT_REF_AS_NON_NULL:
                calls.references = true;
                break;
            case 0x1cu: { /* typed select */
                uint32_t count;
                turbowasm_validation_value_type selected;
                bool generalized;
                if (!turbowasm_reader_uleb32(&reader, &count) || count != 1u ||
                    turbowasm_validation_read_valtype(&reader, validation, &selected, &generalized) != TURBOWASM_OK ||
                    (!turbowasm_mir_value_type(selected.carrier) && selected.carrier != 0x7bu))
                    goto done;
                calls.references |= turbowasm_mir_reference_type(selected.carrier);
                break;
            }

            case 0x1au: /* drop */
                break;

            case TURBOWASM_JIT_GLOBAL_GET:
            case TURBOWASM_JIT_GLOBAL_SET: {
                uint32_t global;
                uint8_t value_type;
                if (!turbowasm_reader_uleb32(&reader, &global) || global >= validation->global_count) goto done;
                value_type = validation->globals[global].value_type;
                if (!turbowasm_mir_value_type(value_type) && value_type != 0x7bu) goto done;
                calls.references |= turbowasm_mir_reference_type(value_type);
                if (calls.arguments == 0u) calls.arguments = 1u;
                if (calls.results == 0u) calls.results = 1u;
                break;
            }
            case 0x20u: /* local.get */
            case 0x21u: /* local.set */
            case 0x22u: { /* local.tee */
                uint32_t local_index;
                if (!turbowasm_reader_uleb32(
                        &reader, &local_index) ||
                    local_index >= function->local_count)
                    goto done;
                break;
            }

            case 0x41u: {
                int32_t value;
                if (!turbowasm_reader_sleb32(&reader, &value))
                    goto done;
                (void)value;
                break;
            }

            case 0x42u: {
                int64_t value;
                if (!turbowasm_reader_sleb64(&reader, &value))
                    goto done;
                (void)value;
                break;
            }

            case 0x43u:
            case 0x44u: {
                turbowasm_reader bytes;
                if (!turbowasm_reader_slice(&reader, opcode == 0x43u ? 4u : 8u, &bytes))
                    goto done;
                if (calls.results == 0u) calls.results = 1u;
                break;
            }

            case 0x6au: case 0x6bu: case 0x6cu:
            case 0x7cu: case 0x7du: case 0x7eu:
                break;

            case 0x92u: case 0x93u: case 0x94u: case 0x95u:
                break;

            case 0xa0u: case 0xa1u: case 0xa2u: case 0xa3u:
                break;

            case 0x1bu: /* select */
                break;

            case 0xfdu: { /* SIMD */
                uint32_t subopcode;
                const turbowasm_simd_exec_descriptor *descriptor;

                if (!turbowasm_reader_uleb32(&reader, &subopcode))
                    goto done;

                if (subopcode == 0x0cu) {
                    turbowasm_reader bytes;
                    if (!turbowasm_reader_slice(&reader, 16u, &bytes))
                        goto done;
                    break;
                }

                if (subopcode == 0x00u || subopcode == 0x0bu) {
                    uint32_t memory_index;
                    uint64_t offset;
                    if (!turbowasm_mir_read_indexed_memarg(
                            validation, &reader, &memory_index, &offset))
                        goto done;
                    (void)memory_index;
                    (void)offset;
                    break;
                }

                descriptor =
                    turbowasm_simd_exec_descriptor_find(subopcode);
                if (descriptor == NULL)
                    goto done;

                if (descriptor->kind == TURBOWASM_SIMD_EXEC_SPLAT ||
                    descriptor->kind == TURBOWASM_SIMD_EXEC_REDUCE ||
                    descriptor->kind == TURBOWASM_SIMD_EXEC_SHIFT ||
                    descriptor->kind == TURBOWASM_SIMD_EXEC_SELECT ||
                    descriptor->kind == TURBOWASM_SIMD_EXEC_RELAXED ||
                    turbowasm_mir_simd_kind_unary(descriptor->kind) ||
                    turbowasm_mir_simd_kind_binary(descriptor->kind))
                    break;

                goto done;
            }

            default:
                goto done;
        }
    }

done:
    free(controls);
    if (ok && out_calls != NULL)
        *out_calls = calls;
    return ok;
}

static bool turbowasm_mir_is_function_eligible(
    void *context,
    const struct turbowasm_validation_context *validation,
    uint32_t function_index,
    const struct turbowasm_validation_function *function) {
    (void)context;
    if (validation == NULL)
        return false;

    return turbowasm_mir_scan_scalar_locals(
               validation, function_index, function, NULL, NULL) ||
           turbowasm_mir_scan_structured_scalar(
               validation, function_index, function, NULL) ||
           turbowasm_mir_scan_simd_straightline(
               validation, function_index, function,
               NULL, NULL, NULL);
}

static const char *turbowasm_mir_binary_name(uint8_t opcode) {
    switch (opcode) {
        case 0x6au: return "adds";
        case 0x6bu: return "subs";
        case 0x6cu: return "muls";
        case 0x7cu: return "add";
        case 0x7du: return "sub";
        case 0x7eu: return "mul";
        case 0x92u: return "fadd";
        case 0x93u: return "fsub";
        case 0x94u: return "fmul";
        case 0x95u: return "fdiv";
        case 0xa0u: return "dadd";
        case 0xa1u: return "dsub";
        case 0xa2u: return "dmul";
        case 0xa3u: return "ddiv";
        default: return NULL;
    }
}


typedef enum turbowasm_mir_control_kind {
    TURBOWASM_MIR_CONTROL_FUNCTION = 0,
    TURBOWASM_MIR_CONTROL_BLOCK,
    TURBOWASM_MIR_CONTROL_LOOP,
    TURBOWASM_MIR_CONTROL_IF,
    TURBOWASM_MIR_CONTROL_TRY_TABLE
} turbowasm_mir_control_kind;

typedef struct turbowasm_mir_control_frame {
    turbowasm_mir_control_kind kind;
    const turbowasm_validation_control *annotation;
    uint32_t height;
    bool else_seen;
    bool end_incoming;
    bool end_opcode_incoming;

    const uint8_t *start_types;
    uint32_t start_count;
    const uint8_t *end_types;
    uint32_t end_count;

    uint32_t start_reg_base;
    uint32_t start_slot_base;
    uint32_t end_reg_base;
    uint32_t end_slot_base;
} turbowasm_mir_control_frame;

static uint32_t turbowasm_mir_exception_target(const turbowasm_mir_control_frame *controls, uint32_t count) {
    while (count != 0) {
        const turbowasm_mir_control_frame *frame = &controls[--count];
        if (frame->kind == TURBOWASM_MIR_CONTROL_TRY_TABLE) return frame->annotation->opcode_offset;
    }
    return UINT32_MAX;
}

static bool turbowasm_mir_emit_exception_guard(turbowasm_mir_text *text, uint32_t target) {
    if (target != UINT32_MAX && !turbowasm_mir_text_appendf(text,
            "beq c_%u_exception, jit_status, %u\n", target, TURBOWASM_EXCEPTION)) return false;
    return turbowasm_mir_text_appendf(text, "bne jit_fail, jit_status, 0\n");
}

static bool turbowasm_mir_emit_checkpoint_text(
    turbowasm_mir_text *text) {
    return turbowasm_mir_text_appendf(
        text,
        "call tw_checkpoint_p, tw_jit_checkpoint, "
        "jit_status, jit_ctx\n"
        "bne jit_fail, jit_status, 0\n");
}

static bool turbowasm_mir_emit_control_label(
    turbowasm_mir_text *text,
    uint32_t opcode_offset,
    const char *suffix) {
    return text != NULL && suffix != NULL &&
           turbowasm_mir_text_appendf(
               text, "c_%u_%s:\n", opcode_offset, suffix);
}

static bool turbowasm_mir_emit_control_jump(
    turbowasm_mir_text *text,
    uint32_t opcode_offset,
    const char *suffix) {
    return text != NULL && suffix != NULL &&
           turbowasm_mir_text_appendf(
               text, "jmp c_%u_%s\n", opcode_offset, suffix);
}

static bool turbowasm_mir_emit_control_branch_true(
    turbowasm_mir_text *text,
    uint32_t opcode_offset,
    const char *suffix,
    uint32_t condition_reg) {
    return text != NULL && suffix != NULL &&
           turbowasm_mir_text_appendf(
               text, "bt c_%u_%s, r%u\n",
               opcode_offset, suffix, condition_reg);
}

static bool turbowasm_mir_emit_control_branch_false(
    turbowasm_mir_text *text,
    uint32_t opcode_offset,
    const char *suffix,
    uint32_t condition_reg) {
    return text != NULL && suffix != NULL &&
           turbowasm_mir_text_appendf(
               text, "bf c_%u_%s, r%u\n",
               opcode_offset, suffix, condition_reg);
}

static turbowasm_mir_control_kind turbowasm_mir_control_kind_from_annotation(
    const turbowasm_validation_control *annotation) {
    if (annotation == NULL)
        return TURBOWASM_MIR_CONTROL_FUNCTION;
    switch (annotation->kind) {
        case TURBOWASM_VALIDATION_CONTROL_BLOCK:
            return TURBOWASM_MIR_CONTROL_BLOCK;
        case TURBOWASM_VALIDATION_CONTROL_LOOP:
            return TURBOWASM_MIR_CONTROL_LOOP;
        case TURBOWASM_VALIDATION_CONTROL_IF:
            return TURBOWASM_MIR_CONTROL_IF;
        case TURBOWASM_VALIDATION_CONTROL_TRY_TABLE:
            return TURBOWASM_MIR_CONTROL_TRY_TABLE;
        default:
            return TURBOWASM_MIR_CONTROL_FUNCTION;
    }
}

static bool turbowasm_mir_stack_matches_types(
    const turbowasm_mir_stack_value *stack,
    uint32_t stack_size,
    const uint8_t *types,
    uint32_t count) {
    uint32_t base;
    uint32_t index;

    if (count > stack_size)
        return false;
    base = stack_size - count;

    for (index = 0u; index < count; ++index) {
        if (stack[base + index].type != types[index])
            return false;
    }
    return true;
}

static bool turbowasm_mir_count_location_types(
    const uint8_t *types,
    uint32_t count,
    uint32_t *out_register_count,
    uint32_t *out_slot_count) {
    uint32_t register_count = 0u;
    uint32_t slot_count = 0u;
    uint32_t index;

    if ((count != 0u && types == NULL) ||
        out_register_count == NULL || out_slot_count == NULL)
        return false;

    for (index = 0u; index < count; ++index) {
        if (types[index] == 0x7bu) {
            if (slot_count == UINT32_MAX)
                return false;
            ++slot_count;
        } else if (turbowasm_mir_value_type(types[index])) {
            if (register_count == UINT32_MAX)
                return false;
            ++register_count;
        } else {
            return false;
        }
    }

    *out_register_count = register_count;
    *out_slot_count = slot_count;
    return true;
}

static bool turbowasm_mir_emit_simd_copy(turbowasm_mir_text *text, uint32_t out, uint32_t in) {
    return turbowasm_mir_text_appendf(text,
        "call tw_simd_copy_p, tw_jit_simd_copy, jit_status, jit_ctx, %u, %u\n"
        "bne jit_fail, jit_status, 0\n", out, in);
}

static bool turbowasm_mir_emit_stack_to_locations(
    turbowasm_mir_text *text,
    const turbowasm_mir_stack_value *stack,
    uint32_t stack_size,
    const uint8_t *types,
    uint32_t count,
    uint32_t reg_base,
    uint32_t slot_base) {
    uint32_t base;
    uint32_t reg_index = 0u;
    uint32_t slot_index = 0u;
    uint32_t index;

    if (!turbowasm_mir_stack_matches_types(
            stack, stack_size, types, count))
        return false;

    base = stack_size - count;
    for (index = 0u; index < count; ++index) {
        if (types[index] == 0x7bu) {
            if (slot_base == UINT32_MAX ||
                !turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_copy_p, tw_jit_simd_copy, "
                    "jit_status, jit_ctx, %u, %u\n"
                    "bne jit_fail, jit_status, 0\n",
                    slot_base + slot_index,
                    stack[base + index].reg))
                return false;
            ++slot_index;
        } else if (turbowasm_mir_reference_type(types[index])) {
            if (reg_base == UINT32_MAX || !turbowasm_mir_emit_cell_copy(text,
                    "jit_ref_regs", reg_base + reg_index,
                    "jit_ref_regs", stack[base + index].reg))
                return false;
            ++reg_index;
        } else {
            const char *move_name =
                turbowasm_mir_move_name(types[index]);
            const char *prefix =
                turbowasm_mir_reg_prefix(types[index]);
            if (reg_base == UINT32_MAX ||
                move_name == NULL || prefix == NULL ||
                !turbowasm_mir_text_appendf(
                    text, "%s %s%u, %s%u\n",
                    move_name,
                    prefix, reg_base + reg_index,
                    prefix, stack[base + index].reg))
                return false;
            ++reg_index;
        }
    }
    return true;
}

static bool turbowasm_mir_push_locations(
    turbowasm_mir_stack_value *stack,
    uint32_t *stack_size,
    const uint8_t *types,
    uint32_t count,
    uint32_t reg_base,
    uint32_t slot_base) {
    uint32_t reg_index = 0u;
    uint32_t slot_index = 0u;
    uint32_t index;

    if (stack == NULL || stack_size == NULL)
        return false;

    for (index = 0u; index < count; ++index) {
        if (types[index] == 0x7bu) {
            if (slot_base == UINT32_MAX)
                return false;
            stack[*stack_size].reg = slot_base + slot_index++;
        } else if (turbowasm_mir_value_type(types[index])) {
            if (reg_base == UINT32_MAX)
                return false;
            stack[*stack_size].reg = reg_base + reg_index++;
        } else {
            return false;
        }
        stack[*stack_size].type = types[index];
        ++*stack_size;
    }
    return true;
}

static bool turbowasm_mir_control_location_budget(
    const turbowasm_validation_context *validation,
    const turbowasm_validation_function *function,
    uint32_t *out_register_extra,
    uint32_t *out_slot_extra) {
    uint64_t register_total = 0u;
    uint64_t slot_total = 0u;
    uint32_t index;

    if (validation == NULL || function == NULL ||
        out_register_extra == NULL || out_slot_extra == NULL)
        return false;

    for (index = 0u; index < function->control_count; ++index) {
        const turbowasm_validation_control *control =
            &function->controls[index];
        const uint8_t *start_types = NULL;
        const uint8_t *end_types = NULL;
        uint32_t start_count = 0u;
        uint32_t end_count = 0u;
        uint32_t start_registers = 0u;
        uint32_t start_slots = 0u;
        uint32_t end_registers = 0u;
        uint32_t end_slots = 0u;

        if (!turbowasm_mir_structured_control_signature(
                validation, control,
                &start_types, &start_count,
                &end_types, &end_count) ||
            !turbowasm_mir_count_location_types(
                start_types, start_count,
                &start_registers, &start_slots) ||
            !turbowasm_mir_count_location_types(
                end_types, end_count,
                &end_registers, &end_slots))
            return false;

        register_total +=
            (uint64_t)start_registers + end_registers;
        slot_total +=
            (uint64_t)start_slots + end_slots;
        if (register_total > UINT32_MAX || slot_total > UINT32_MAX)
            return false;
    }

    *out_register_extra = (uint32_t)register_total;
    *out_slot_extra = (uint32_t)slot_total;
    return true;
}

static bool turbowasm_mir_emit_call_results(turbowasm_mir_text *text,
    const turbowasm_validation_func_type *type, turbowasm_mir_stack_value *stack,
    uint32_t *stack_size, uint32_t *next_reg, uint32_t *next_slot, uint32_t slot_limit) {
    uint32_t index;
    for (index = 0u; index < type->result_count; ++index) {
        uint8_t value_type = type->results[index];
        if (value_type == 0x7bu) {
            if (*next_slot >= slot_limit ||
                !turbowasm_mir_emit_cell_address(text, "jit_ref_out", "jit_call_results", index) ||
                !turbowasm_mir_text_appendf(text,
                    "call tw_simd_value_load_p, tw_simd_value_load, jit_status, jit_ctx, %u, jit_ref_out\n"
                    "bne jit_fail, jit_status, 0\n", *next_slot))
                return false;
            stack[*stack_size].type = value_type;
            stack[(*stack_size)++].reg = (*next_slot)++;
            continue;
        }
        if (turbowasm_mir_reference_type(value_type)) {
            if (!turbowasm_mir_emit_cell_copy(text, "jit_ref_regs", *next_reg,
                    "jit_call_results", index))
                return false;
            stack[*stack_size].type = value_type;
            stack[*stack_size].reg = (*next_reg)++;
            ++*stack_size;
            continue;
        }
        const char *memory_type = value_type == 0x7fu
            ? "i32" : turbowasm_mir_type_name(value_type);
        size_t offset;
        if ((size_t)index > (SIZE_MAX - sizeof(turbowasm_value)) /
                sizeof(turbowasm_value))
            return false;
        offset = (size_t)index * sizeof(turbowasm_value) + offsetof(turbowasm_value, as);
        if (!turbowasm_mir_text_appendf(text,
                "%s %s%u, %s:%zu(jit_call_results)\n",
                turbowasm_mir_move_name(value_type),
                turbowasm_mir_reg_prefix(value_type), *next_reg, memory_type, offset))
            return false;
        stack[*stack_size].type = value_type;
        stack[*stack_size].reg = (*next_reg)++;
        ++*stack_size;
    }
    return true;
}

static bool turbowasm_mir_emit_simd_immediate(turbowasm_mir_text *text,
    const turbowasm_mir_simd_immediate *op, turbowasm_mir_stack_value *stack,
    uint32_t *stack_size, uint32_t *next_reg, uint32_t *next_slot, uint32_t slot_limit) {
    uint32_t index, base;
    turbowasm_validation_func_type result_type = {0};
    uint8_t result = op->output;
    if (*stack_size < op->input_count) return false;
    base = *stack_size - op->input_count;
    for (index = 0; index < op->input_count; ++index) {
        turbowasm_mir_stack_value value = stack[base + index];
        if (value.type != op->inputs[index] || !turbowasm_mir_emit_value_store(text,
                "jit_call_args", index, value.type, turbowasm_mir_reg_prefix(value.type), value.reg)) return false;
    }
    if (!turbowasm_mir_text_appendf(text,
            "mov jit_ref_arg, %lld\n"
            "call tw_simd_instruction_p, tw_simd_instruction, jit_status, jit_ctx, "
            "jit_ref_arg, %u, jit_call_args, %u, jit_call_results\n"
            "bne jit_fail, jit_status, 0\n",
            (long long)(intptr_t)op->code, op->size, op->input_count)) return false;
    *stack_size = base;
    if (op->output == 0u) return true;
    result_type.results = &result; result_type.result_count = 1u;
    return turbowasm_mir_emit_call_results(text, &result_type, stack, stack_size,
        next_reg, next_slot, slot_limit);
}

static bool turbowasm_mir_emit_numeric(turbowasm_mir_text *text, uint32_t opcode,
    const turbowasm_numeric_signature *signature, turbowasm_mir_stack_value *stack,
    uint32_t *stack_size, uint32_t *next_reg) {
    uint32_t index, base;
    const char *memory_type = signature->output_type == 0x7fu ? "i32" :
        turbowasm_mir_type_name(signature->output_type);
    if (*stack_size < signature->input_count) return false;
    base = *stack_size - signature->input_count;
    for (index = 0u; index < signature->input_count; ++index) {
        turbowasm_mir_stack_value value = stack[base + index];
        if (value.type != signature->input_type ||
            !turbowasm_mir_emit_value_store(text, "jit_call_args", index,
                value.type, turbowasm_mir_reg_prefix(value.type), value.reg)) return false;
    }
    if (!turbowasm_mir_text_appendf(text,
            "call tw_numeric_p, tw_numeric, jit_status, jit_ctx, %u, jit_call_args, jit_call_results\n"
            "bne jit_fail, jit_status, 0\n"
            "%s %s%u, %s:%zu(jit_call_results)\n", opcode,
            turbowasm_mir_move_name(signature->output_type),
            turbowasm_mir_reg_prefix(signature->output_type), *next_reg,
            memory_type, offsetof(turbowasm_value, as))) return false;
    stack[base].type = signature->output_type; stack[base].reg = (*next_reg)++;
    *stack_size = base + 1u;
    return true;
}

static bool turbowasm_mir_structured_emit_call(
    turbowasm_mir_text *text,
    const turbowasm_validation_context *validation,
    uint32_t callee_index, turbowasm_mir_stack_value *stack,
    uint32_t *stack_size, uint32_t *next_reg, uint32_t register_limit,
    uint32_t *next_slot, uint32_t slot_limit, uint32_t exception_target) {
    const turbowasm_validation_func_type *type =
        turbowasm_validation_context_function_type(validation, callee_index);
    uint32_t index, base;
    if (!turbowasm_mir_value_signature(type) ||
        *stack_size < type->param_count || *next_reg > register_limit ||
        type->result_count > register_limit - *next_reg)
        return false;
    base = *stack_size - type->param_count;
    for (index = 0u; index < type->param_count; ++index) {
        turbowasm_mir_stack_value value = stack[base + index];
        if (value.type != type->params[index] ||
            !turbowasm_mir_emit_value_store(text, "jit_call_args", index,
                value.type, turbowasm_mir_reg_prefix(value.type), value.reg))
            return false;
    }
    if (!turbowasm_mir_text_appendf(text,
            "call tw_call_values_p, tw_jit_call_values, jit_status, jit_ctx, "
            "%u, jit_call_args, jit_call_results\n", callee_index) ||
        !turbowasm_mir_emit_exception_guard(text, exception_target))
        return false;
    *stack_size = base;
    return turbowasm_mir_emit_call_results(text, type, stack, stack_size, next_reg, next_slot, slot_limit);
}

static bool turbowasm_mir_emit_indirect(turbowasm_mir_text *text,
    const turbowasm_mir_indirect_op *op, uint8_t opcode,
    turbowasm_mir_stack_value *stack, uint32_t *stack_size,
    uint32_t *next_reg, uint32_t register_limit, uint32_t *next_slot, uint32_t slot_limit,
    uint32_t exception_target) {
    uint32_t index, base, count = op->type->param_count + 1u;
    if (*stack_size < count || *next_reg > register_limit ||
        (!op->tail && op->type->result_count > register_limit - *next_reg))
        return false;
    base = *stack_size - count;
    for (index = 0u; index < count; ++index) {
        turbowasm_mir_stack_value value = stack[base + index];
        uint8_t expected = index == op->type->param_count ? op->selector_type : op->type->params[index];
        if (value.type != expected || !turbowasm_mir_emit_value_store(text,
                "jit_call_args", index, value.type, turbowasm_mir_reg_prefix(value.type), value.reg))
            return false;
    }
    if (!turbowasm_mir_text_appendf(text,
            "call tw_indirect_p, tw_indirect, jit_status, jit_ctx, %u, %u, %u, jit_call_args, jit_call_results\n",
            opcode, op->type_index, op->table_index))
        return false;
    *stack_size = base;
    if (op->tail)
        return turbowasm_mir_text_appendf(text, "ret\n");
    return turbowasm_mir_emit_exception_guard(text, exception_target) &&
        turbowasm_mir_emit_call_results(text, op->type, stack, stack_size, next_reg, next_slot, slot_limit);
}

static bool turbowasm_mir_materialize_branch_target(
    turbowasm_mir_text *text,
    turbowasm_mir_control_frame *controls,
    uint32_t control_size,
    uint32_t depth,
    const turbowasm_mir_stack_value *stack,
    uint32_t stack_size,
    turbowasm_mir_control_frame **out_target) {
    uint32_t target_index;
    turbowasm_mir_control_frame *target;

    if (text == NULL || controls == NULL ||
        stack == NULL || depth >= control_size)
        return false;

    target_index = control_size - 1u - depth;
    target = &controls[target_index];

    if (target->kind == TURBOWASM_MIR_CONTROL_LOOP) {
        if (target->annotation == NULL ||
            !turbowasm_mir_emit_stack_to_locations(
                text, stack, stack_size,
                target->start_types, target->start_count,
                target->start_reg_base, target->start_slot_base))
            return false;
    } else {
        if (!turbowasm_mir_emit_stack_to_locations(
                text, stack, stack_size,
                target->end_types, target->end_count,
                target->end_reg_base, target->end_slot_base))
            return false;
        target->end_incoming = true;
    }

    if (out_target != NULL)
        *out_target = target;
    return true;
}

static bool turbowasm_mir_emit_target_jump(
    turbowasm_mir_text *text,
    turbowasm_mir_control_frame *target,
    bool conditional,
    uint32_t condition_reg) {
    if (text == NULL || target == NULL)
        return false;

    if (target->kind == TURBOWASM_MIR_CONTROL_FUNCTION) {
        return conditional
            ? turbowasm_mir_text_appendf(
                  text, "bt jit_return, r%u\n", condition_reg)
            : turbowasm_mir_text_appendf(text, "jmp jit_return\n");
    }

    if (target->annotation == NULL)
        return false;

    if (target->kind == TURBOWASM_MIR_CONTROL_LOOP) {
        return conditional
            ? turbowasm_mir_emit_control_branch_true(
                  text, target->annotation->opcode_offset,
                  "body", condition_reg)
            : turbowasm_mir_emit_control_jump(
                  text, target->annotation->opcode_offset, "body");
    }

    return conditional
        ? turbowasm_mir_emit_control_branch_true(
              text, target->annotation->opcode_offset,
              "end", condition_reg)
        : turbowasm_mir_emit_control_jump(
              text, target->annotation->opcode_offset, "end");
}

static bool turbowasm_mir_structured_branch_target(
    turbowasm_mir_text *text,
    turbowasm_mir_control_frame *controls,
    uint32_t control_size,
    uint32_t depth,
    turbowasm_mir_stack_value *stack,
    uint32_t stack_size,
    bool conditional,
    uint32_t condition_reg,
    uint32_t branch_opcode_offset) {
    turbowasm_mir_control_frame *target = NULL;

    if (conditional) {
        /*
         * Materializing a loop branch can overwrite start registers that are
         * still live on the false fallthrough path.  Keep all merge writes on
         * a taken-only path.
         */
        if (!turbowasm_mir_text_appendf(
                text, "bf br_if_%u_fallthrough, r%u\n",
                branch_opcode_offset, condition_reg))
            return false;
    }

    if (!turbowasm_mir_materialize_branch_target(
            text, controls, control_size, depth,
            stack, stack_size,
            &target) ||
        !turbowasm_mir_emit_target_jump(
            text, target, false, 0u))
        return false;

    if (conditional &&
        !turbowasm_mir_text_appendf(
            text, "br_if_%u_fallthrough:\n",
            branch_opcode_offset))
        return false;

    return true;
}

static turbowasm_status turbowasm_mir_emit_storage(
    turbowasm_mir_text *text, const turbowasm_validation_context *validation,
    turbowasm_reader *reader, uint8_t opcode,
    turbowasm_mir_stack_value *stack, uint32_t *stack_size, uint32_t *next_reg) {
    turbowasm_mir_storage_op op;
    uint32_t base, index;
    long long offset;
    if (!turbowasm_mir_decode_storage(validation, reader, opcode, &op) ||
        *stack_size < op.input_count)
        return TURBOWASM_UNSUPPORTED;
    base = *stack_size - op.input_count;
    for (index = 0u; index < op.input_count; ++index) {
        if (stack[base + index].type != op.inputs[index])
            return TURBOWASM_UNSUPPORTED;
    }
    offset = (long long)(int64_t)op.offset;
    if (op.result == 0x7du || op.result == 0x7cu) {
        const char *suffix = op.result == 0x7du ? "f32" : "f64";
        if (!turbowasm_mir_text_appendf(text,
                "call tw_memory_load_%s_p, tw_memory_load_%s, %s%u, "
                "jit_ctx, %u, %lld, r%u\n",
                suffix, suffix, turbowasm_mir_reg_prefix(op.result),
                *next_reg, op.primary, offset, stack[base].reg))
            return TURBOWASM_OUT_OF_MEMORY;
    } else if (op.opcode == 0x38u || op.opcode == 0x39u) {
        const char *suffix = op.opcode == 0x38u ? "f32" : "f64";
        if (!turbowasm_mir_text_appendf(text,
                "call tw_memory_store_%s_p, tw_memory_store_%s, jit_status, "
                "jit_ctx, %u, %lld, r%u, %s%u\n",
                suffix, suffix, op.primary, offset, stack[base].reg,
                turbowasm_mir_reg_prefix(op.inputs[1]), stack[base + 1u].reg))
            return TURBOWASM_OUT_OF_MEMORY;
    } else {
        const char *helper = op.table ? "tw_table" : "tw_memory";
        if (op.table) {
            uint32_t reference_reg = UINT32_MAX;
            if (turbowasm_mir_reference_type(op.result))
                reference_reg = *next_reg;
            for (index = 0u; index < op.input_count; ++index)
                if (turbowasm_mir_reference_type(op.inputs[index]))
                    reference_reg = stack[base + index].reg;
            if (reference_reg != UINT32_MAX) {
                if (!turbowasm_mir_emit_cell_address(text, "jit_ref_arg", "jit_ref_regs", reference_reg))
                    return TURBOWASM_OUT_OF_MEMORY;
            } else if (!turbowasm_mir_text_appendf(text, "mov jit_ref_arg, 0\n"))
                return TURBOWASM_OUT_OF_MEMORY;
        }
        if (!turbowasm_mir_text_appendf(text,
                "call %s_p, %s, r%u, jit_ctx, %u, %u, %u",
                helper, helper, *next_reg, op.opcode, op.primary, op.secondary) ||
            (!op.table && !turbowasm_mir_text_appendf(text, ", %lld", offset)))
            return TURBOWASM_OUT_OF_MEMORY;
        for (index = 0u; index < 3u; ++index) {
            if (index < op.input_count && !turbowasm_mir_reference_type(op.inputs[index])) {
                if (!turbowasm_mir_text_appendf(text, ", r%u", stack[base + index].reg))
                    return TURBOWASM_OUT_OF_MEMORY;
            } else if (!turbowasm_mir_text_appendf(text, ", 0"))
                return TURBOWASM_OUT_OF_MEMORY;
        }
        if ((op.table && !turbowasm_mir_text_appendf(text, ", jit_ref_arg")) ||
            !turbowasm_mir_text_appendf(text, "\n"))
            return TURBOWASM_OUT_OF_MEMORY;
    }
    if (!turbowasm_mir_text_appendf(text,
            "call tw_call_status_p, tw_jit_call_status, jit_status, jit_ctx\n"
            "bne jit_fail, jit_status, 0\n"))
        return TURBOWASM_OUT_OF_MEMORY;
    *stack_size = base;
    if (op.result != 0u) {
        stack[base].type = op.result;
        stack[base].reg = *next_reg;
        ++*stack_size;
    }
    ++*next_reg;
    return TURBOWASM_OK;
}

static turbowasm_status turbowasm_mir_structured_emit_simd(
    const turbowasm_validation_context *validation,
    turbowasm_mir_text *text,
    turbowasm_reader *reader,
    turbowasm_mir_stack_value *stack,
    uint32_t *stack_size,
    uint32_t *next_reg,
    uint32_t register_limit,
    uint32_t *next_slot,
    uint32_t slot_limit) {
    uint32_t subopcode;
    const turbowasm_simd_exec_descriptor *descriptor;

    if (text == NULL || reader == NULL || stack == NULL ||
        stack_size == NULL || next_reg == NULL || next_slot == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    if (!turbowasm_reader_uleb32(reader, &subopcode))
        return TURBOWASM_UNSUPPORTED;

    if (subopcode == 0x0cu) {
        turbowasm_reader bytes;
        uint64_t low = 0u;
        uint64_t high = 0u;
        int64_t low_signed;
        int64_t high_signed;
        uint32_t index;

        if (!turbowasm_reader_slice(reader, 16u, &bytes) ||
            *next_slot >= slot_limit)
            return TURBOWASM_UNSUPPORTED;

        for (index = 0u; index < 8u; ++index) {
            low |= (uint64_t)bytes.cursor[index] << (8u * index);
            high |= (uint64_t)bytes.cursor[8u + index] << (8u * index);
        }
        memcpy(&low_signed, &low, sizeof(low_signed));
        memcpy(&high_signed, &high, sizeof(high_signed));

        if (!turbowasm_mir_text_appendf(
                text,
                "call tw_simd_const_p, tw_jit_simd_const, "
                "jit_status, jit_ctx, %u, %lld, %lld\n"
                "bne jit_fail, jit_status, 0\n",
                *next_slot,
                (long long)low_signed,
                (long long)high_signed))
            return TURBOWASM_OUT_OF_MEMORY;

        stack[*stack_size].reg = (*next_slot)++;
        stack[*stack_size].type = 0x7bu;
        ++*stack_size;
        return TURBOWASM_OK;
    }

    if (subopcode == 0x00u || subopcode == 0x0bu) {
        uint32_t memory_index;
        uint64_t offset;
        turbowasm_mir_stack_value address;
        turbowasm_mir_stack_value vector_value;

        if (!turbowasm_mir_read_indexed_memarg(
                validation, reader, &memory_index, &offset))
            return TURBOWASM_UNSUPPORTED;

        if (subopcode == 0x00u) {
            if (*stack_size < 1u || *next_slot >= slot_limit)
                return TURBOWASM_UNSUPPORTED;
            address = stack[--*stack_size];
            if (address.type != turbowasm_mir_memory_type(validation, memory_index))
                return TURBOWASM_UNSUPPORTED;

            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_memory_p, tw_jit_simd_memory, "
                    "jit_status, jit_ctx, 0, %u, %u, r%u, %lld\n"
                    "bne jit_fail, jit_status, 0\n",
                    memory_index, *next_slot, address.reg,
                    (long long)(int64_t)offset))
                return TURBOWASM_OUT_OF_MEMORY;

            stack[*stack_size].reg = (*next_slot)++;
            stack[*stack_size].type = 0x7bu;
            ++*stack_size;
        } else {
            if (*stack_size < 2u)
                return TURBOWASM_UNSUPPORTED;
            vector_value = stack[--*stack_size];
            address = stack[--*stack_size];
            if (vector_value.type != 0x7bu ||
                address.type != turbowasm_mir_memory_type(validation, memory_index))
                return TURBOWASM_UNSUPPORTED;

            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_memory_p, tw_jit_simd_memory, "
                    "jit_status, jit_ctx, 11, %u, %u, r%u, %lld\n"
                    "bne jit_fail, jit_status, 0\n",
                    memory_index, vector_value.reg, address.reg,
                    (long long)(int64_t)offset))
                return TURBOWASM_OUT_OF_MEMORY;
        }
        return TURBOWASM_OK;
    }

    descriptor = turbowasm_simd_exec_descriptor_find(subopcode);
    if (descriptor == NULL)
        return TURBOWASM_UNSUPPORTED;

    if (descriptor->kind == TURBOWASM_SIMD_EXEC_SPLAT) {
        uint8_t scalar_type =
            turbowasm_mir_simd_splat_scalar_type(descriptor);
        turbowasm_mir_stack_value scalar;

        if (*stack_size < 1u || scalar_type == 0u ||
            *next_slot >= slot_limit)
            return TURBOWASM_UNSUPPORTED;
        scalar = stack[--*stack_size];
        if (scalar.type != scalar_type)
            return TURBOWASM_UNSUPPORTED;

        if (scalar_type == 0x7du) {
            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_splat_f32_p, tw_jit_simd_splat_f32, "
                    "jit_status, jit_ctx, %u, %u, f%u\n",
                    subopcode, *next_slot, scalar.reg))
                return TURBOWASM_OUT_OF_MEMORY;
        } else if (scalar_type == 0x7cu) {
            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_splat_f64_p, tw_jit_simd_splat_f64, "
                    "jit_status, jit_ctx, %u, %u, d%u\n",
                    subopcode, *next_slot, scalar.reg))
                return TURBOWASM_OUT_OF_MEMORY;
        } else {
            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_splat_i64_p, tw_jit_simd_splat_i64, "
                    "jit_status, jit_ctx, %u, %u, r%u\n",
                    subopcode, *next_slot, scalar.reg))
                return TURBOWASM_OUT_OF_MEMORY;
        }

        if (!turbowasm_mir_text_appendf(
                text, "bne jit_fail, jit_status, 0\n"))
            return TURBOWASM_OUT_OF_MEMORY;

        stack[*stack_size].reg = (*next_slot)++;
        stack[*stack_size].type = 0x7bu;
        ++*stack_size;
        return TURBOWASM_OK;
    }

    if (descriptor->kind == TURBOWASM_SIMD_EXEC_REDUCE) {
        turbowasm_mir_stack_value vector_value;

        if (*stack_size < 1u || *next_reg >= register_limit)
            return TURBOWASM_UNSUPPORTED;
        vector_value = stack[--*stack_size];
        if (vector_value.type != 0x7bu)
            return TURBOWASM_UNSUPPORTED;

        if (!turbowasm_mir_text_appendf(
                text,
                "call tw_simd_reduce_p, tw_jit_simd_reduce, r%u, "
                "jit_ctx, %u, %u\n"
                "call tw_call_status_p, tw_jit_call_status, "
                "jit_status, jit_ctx\n"
                "bne jit_fail, jit_status, 0\n",
                *next_reg, subopcode, vector_value.reg))
            return TURBOWASM_OUT_OF_MEMORY;

        stack[*stack_size].reg = (*next_reg)++;
        stack[*stack_size].type = 0x7fu;
        ++*stack_size;
        return TURBOWASM_OK;
    }

    {
        turbowasm_mir_stack_value a = {0};
        turbowasm_mir_stack_value b = {0};
        turbowasm_mir_stack_value c = {0};
        turbowasm_mir_stack_value count = {0};
        int64_t a_slot = -1;
        int64_t b_slot = -1;
        int64_t c_slot = -1;
        uint32_t count_reg = UINT32_MAX;

        if (*next_slot >= slot_limit)
            return TURBOWASM_UNSUPPORTED;

        if (descriptor->kind == TURBOWASM_SIMD_EXEC_RELAXED) {
            uint8_t arity =
                turbowasm_relaxed_simd_arity(descriptor->opcode);
            if (arity == 0u || *stack_size < arity)
                return TURBOWASM_UNSUPPORTED;
            if (arity == 3u) {
                c = stack[--*stack_size];
                if (c.type != 0x7bu)
                    return TURBOWASM_UNSUPPORTED;
                c_slot = (int64_t)c.reg;
            }
            if (arity >= 2u) {
                b = stack[--*stack_size];
                if (b.type != 0x7bu)
                    return TURBOWASM_UNSUPPORTED;
                b_slot = (int64_t)b.reg;
            }
            a = stack[--*stack_size];
            if (a.type != 0x7bu)
                return TURBOWASM_UNSUPPORTED;
            a_slot = (int64_t)a.reg;
        } else if (turbowasm_mir_simd_kind_unary(descriptor->kind)) {
            if (*stack_size < 1u)
                return TURBOWASM_UNSUPPORTED;
            a = stack[--*stack_size];
            if (a.type != 0x7bu)
                return TURBOWASM_UNSUPPORTED;
            a_slot = (int64_t)a.reg;
        } else if (turbowasm_mir_simd_kind_binary(
                       descriptor->kind)) {
            if (*stack_size < 2u)
                return TURBOWASM_UNSUPPORTED;
            b = stack[--*stack_size];
            a = stack[--*stack_size];
            if (a.type != 0x7bu || b.type != 0x7bu)
                return TURBOWASM_UNSUPPORTED;
            a_slot = (int64_t)a.reg;
            b_slot = (int64_t)b.reg;
        } else if (descriptor->kind == TURBOWASM_SIMD_EXEC_SHIFT) {
            if (*stack_size < 2u)
                return TURBOWASM_UNSUPPORTED;
            count = stack[--*stack_size];
            a = stack[--*stack_size];
            if (count.type != 0x7fu || a.type != 0x7bu)
                return TURBOWASM_UNSUPPORTED;
            a_slot = (int64_t)a.reg;
            count_reg = count.reg;
        } else if (descriptor->kind == TURBOWASM_SIMD_EXEC_SELECT) {
            if (*stack_size < 3u)
                return TURBOWASM_UNSUPPORTED;
            c = stack[--*stack_size];
            b = stack[--*stack_size];
            a = stack[--*stack_size];
            if (a.type != 0x7bu || b.type != 0x7bu ||
                c.type != 0x7bu)
                return TURBOWASM_UNSUPPORTED;
            a_slot = (int64_t)a.reg;
            b_slot = (int64_t)b.reg;
            c_slot = (int64_t)c.reg;
        } else {
            return TURBOWASM_UNSUPPORTED;
        }

        if (count_reg != UINT32_MAX) {
            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_op_p, tw_jit_simd_op, "
                    "jit_status, jit_ctx, %u, %u, "
                    "%lld, %lld, %lld, r%u\n",
                    subopcode, *next_slot,
                    (long long)a_slot,
                    (long long)b_slot,
                    (long long)c_slot,
                    count_reg))
                return TURBOWASM_OUT_OF_MEMORY;
        } else {
            if (!turbowasm_mir_text_appendf(
                    text,
                    "call tw_simd_op_p, tw_jit_simd_op, "
                    "jit_status, jit_ctx, %u, %u, "
                    "%lld, %lld, %lld, 0\n",
                    subopcode, *next_slot,
                    (long long)a_slot,
                    (long long)b_slot,
                    (long long)c_slot))
                return TURBOWASM_OUT_OF_MEMORY;
        }

        if (!turbowasm_mir_text_appendf(
                text, "bne jit_fail, jit_status, 0\n"))
            return TURBOWASM_OUT_OF_MEMORY;

        stack[*stack_size].reg = (*next_slot)++;
        stack[*stack_size].type = 0x7bu;
        ++*stack_size;
        return TURBOWASM_OK;
    }
}

static bool turbowasm_mir_emit_handlers(turbowasm_mir_text *text,
    turbowasm_mir_control_frame *controls, uint32_t control_size,
    turbowasm_mir_stack_value *stack, uint32_t stack_size, uint32_t *next_reg,
    uint32_t *next_slot, uint32_t slot_limit) {
    const turbowasm_validation_control *annotation = controls[control_size - 1].annotation;
    uint32_t clause, outer = turbowasm_mir_exception_target(controls, control_size - 1);
    if (!turbowasm_mir_text_appendf(text, "jmp c_%u_body\nc_%u_exception:\n",
            annotation->opcode_offset, annotation->opcode_offset)) return false;
    for (clause = 0; clause < annotation->catch_count; ++clause) {
        const turbowasm_validation_catch *handler = &annotation->catches[clause];
        turbowasm_mir_control_frame *target;
        turbowasm_validation_func_type payload = {0};
        uint32_t handler_stack_size = stack_size;
        if (handler->label_depth >= control_size - 1) return false;
        target = &controls[control_size - 2 - handler->label_depth];
        payload.results = (uint8_t *)(target->kind == TURBOWASM_MIR_CONTROL_LOOP ? target->start_types : target->end_types);
        payload.result_count = target->kind == TURBOWASM_MIR_CONTROL_LOOP ? target->start_count : target->end_count;
        if (!turbowasm_mir_text_appendf(text,
                "mov jit_ref_arg, %lld\n"
                "call tw_catch_p, tw_catch, jit_status, jit_ctx, jit_ref_arg, jit_call_results, %u\n"
                "blt jit_fail, jit_status, 0\n"
                "bf c_%u_catch_%u_next, jit_status\n",
                (long long)(intptr_t)handler, payload.result_count, annotation->opcode_offset, clause) ||
            !turbowasm_mir_emit_call_results(text, &payload, stack, &handler_stack_size,
                next_reg, next_slot, slot_limit) ||
            !turbowasm_mir_structured_branch_target(text, controls, control_size,
                handler->label_depth + 1, stack, handler_stack_size, false, 0, annotation->opcode_offset) ||
            !turbowasm_mir_text_appendf(text, "c_%u_catch_%u_next:\n", annotation->opcode_offset, clause)) return false;
    }
    if (outer == UINT32_MAX) {
        if (!turbowasm_mir_text_appendf(text, "jmp jit_fail\n")) return false;
    } else if (!turbowasm_mir_text_appendf(text, "jmp c_%u_exception\n", outer)) return false;
    return turbowasm_mir_text_appendf(text, "c_%u_body:\n", annotation->opcode_offset);
}

static bool turbowasm_mir_emit_gc(turbowasm_mir_text *text,
    const turbowasm_jit_gc_instruction *op, turbowasm_mir_stack_value *stack,
    uint32_t *stack_size, uint32_t *next_reg, uint32_t register_limit,
    uint32_t *next_slot, uint32_t slot_limit,
    turbowasm_mir_control_frame *controls, uint32_t control_size, uint32_t opcode_offset) {
    uint32_t index, base, condition;
    turbowasm_validation_func_type result_type = {0};
    uint8_t result = op->result_type;
    if (*stack_size < op->input_count || *next_reg >= register_limit ||
        (op->result_type != 0 && register_limit - *next_reg < 2)) return false;
    base = *stack_size - op->input_count;
    for (index = 0; index < op->input_count; ++index) {
        turbowasm_mir_stack_value value = stack[base + index];
        if (value.type != turbowasm_jit_gc_input_type(op, index) ||
            !turbowasm_mir_emit_value_store(text, "jit_call_args", index, value.type,
                turbowasm_mir_reg_prefix(value.type), value.reg)) return false;
    }
    condition = (*next_reg)++;
    if (!turbowasm_mir_text_appendf(text,
            "mov jit_ref_arg, %lld\n"
            "call tw_gc_p, tw_gc, r%u, jit_ctx, jit_ref_arg, %u, jit_call_args, %u, jit_call_results\n"
            "call tw_call_status_p, tw_jit_call_status, jit_status, jit_ctx\n"
            "bne jit_fail, jit_status, 0\n",
            (long long)(intptr_t)op->code, condition, op->size, op->input_count)) return false;
    *stack_size = base;
    if (result != 0) {
        result_type.results = &result; result_type.result_count = 1;
        if (!turbowasm_mir_emit_call_results(text, &result_type, stack, stack_size,
                next_reg, next_slot, slot_limit)) return false;
    }
    return !op->branches || turbowasm_mir_structured_branch_target(text, controls, control_size,
        op->label, stack, *stack_size, true, condition, opcode_offset);
}

static bool turbowasm_mir_emit_global(turbowasm_mir_text *text,
    const turbowasm_validation_context *validation, turbowasm_reader *reader,
    uint8_t opcode, turbowasm_mir_stack_value *stack, uint32_t *stack_size,
    uint32_t *next_reg, uint32_t *next_slot, uint32_t slot_limit) {
    uint32_t index;
    uint8_t value_type;
    turbowasm_validation_func_type result_type = {0};
    if (!turbowasm_reader_uleb32(reader, &index) || index >= validation->global_count) return false;
    value_type = validation->globals[index].value_type;
    if (opcode == TURBOWASM_JIT_GLOBAL_SET) {
        turbowasm_mir_stack_value value;
        if (*stack_size == 0u) return false;
        value = stack[--*stack_size];
        if (value.type != value_type || !turbowasm_mir_emit_value_store(text,
                "jit_call_args", 0u, value.type, turbowasm_mir_reg_prefix(value.type), value.reg)) return false;
    }
    if (!turbowasm_mir_text_appendf(text,
            "call tw_reference_p, tw_reference, jit_status, jit_ctx, %u, %u, jit_call_results, jit_call_args, 0\n"
            "call tw_call_status_p, tw_jit_call_status, jit_status, jit_ctx\n"
            "bne jit_fail, jit_status, 0\n", opcode, index)) return false;
    if (opcode == TURBOWASM_JIT_GLOBAL_SET) return true;
    result_type.result_count = 1u; result_type.results = &value_type;
    return turbowasm_mir_emit_call_results(text, &result_type, stack, stack_size, next_reg, next_slot, slot_limit);
}

static bool turbowasm_mir_emit_reference(turbowasm_mir_text *text,
    const turbowasm_validation_context *validation, turbowasm_reader *reader,
    uint8_t opcode, turbowasm_mir_stack_value *stack, uint32_t *stack_size,
    uint32_t *next_reg) {
    uint32_t callee = 0u, consumed = opcode == TURBOWASM_JIT_REF_FUNC ? 0u :
        opcode == TURBOWASM_JIT_REF_EQ ? 2u : 1u;
    uint8_t result_type = opcode == TURBOWASM_JIT_REF_FUNC ? 0x70u : 0x7fu;
    if (opcode == 0xd0u) {
        turbowasm_validation_value_type reference;
        if (turbowasm_validation_read_heaptype(reader, validation, &reference) != TURBOWASM_OK ||
            !turbowasm_mir_emit_null_cell(text, "jit_ref_regs", *next_reg, reference.carrier))
            return false;
        result_type = reference.carrier;
    } else {
        if (*stack_size < consumed)
            return false;
        if (opcode == TURBOWASM_JIT_REF_FUNC && !turbowasm_reader_uleb32(reader, &callee))
            return false;
        if (!turbowasm_mir_text_appendf(text, "mov jit_ref_a, 0\nmov jit_ref_b, 0\n"))
            return false;
        if (consumed != 0u) {
            turbowasm_mir_stack_value first = stack[*stack_size - consumed];
            if (!turbowasm_mir_reference_type(first.type) ||
                !turbowasm_mir_emit_cell_address(text, "jit_ref_a", "jit_ref_regs", first.reg))
                return false;
            if (opcode == TURBOWASM_JIT_REF_AS_NON_NULL)
                result_type = first.type;
        }
        if (consumed == 2u && (!turbowasm_mir_reference_type(stack[*stack_size - 1u].type) ||
            !turbowasm_mir_emit_cell_address(text, "jit_ref_b", "jit_ref_regs", stack[*stack_size - 1u].reg)))
            return false;
        if (!turbowasm_mir_emit_cell_address(text, "jit_ref_out", "jit_ref_regs", *next_reg) ||
            !turbowasm_mir_text_appendf(text,
                "call tw_reference_p, tw_reference, r%u, jit_ctx, %u, %u, jit_ref_out, jit_ref_a, jit_ref_b\n"
                "call tw_call_status_p, tw_jit_call_status, jit_status, jit_ctx\n"
                "bne jit_fail, jit_status, 0\n", *next_reg, opcode, callee))
            return false;
        *stack_size -= consumed;
    }
    stack[*stack_size].reg = (*next_reg)++;
    stack[*stack_size].type = result_type;
    ++*stack_size;
    return true;
}

static turbowasm_status turbowasm_mir_compile_structured_scalar(
    turbowasm_mir_backend_context *backend,
    const turbowasm_validation_context *validation,
    uint32_t function_index,
    const turbowasm_validation_function *function,
    turbowasm_compiled_function *out) {
    const turbowasm_validation_func_type *type;
    turbowasm_mir_compiled *compiled = NULL;
    turbowasm_mir_stack_value *stack = NULL;
    turbowasm_mir_control_frame *controls = NULL;
    turbowasm_mir_text text = {0};
    turbowasm_mir_call_budget calls = {0};
    turbowasm_reader reader;
    MIR_module_t module;
    MIR_item_t function_item;
    uint32_t register_count;
    uint32_t control_register_count = 0u;
    uint32_t control_slot_count = 0u;
    uint32_t next_reg = 0u;
    uint32_t next_slot = 0u;
    uint32_t slot_limit = 0u;
    uint32_t vector_local_span = 0u, result_registers = 0u, result_slots = 0u;
    uint32_t stack_size = 0u;
    uint32_t control_size = 0u;
    uint32_t index;
    uint32_t module_id;
    char function_name[64];
    bool reachable = true;
    bool finished = false;
    turbowasm_status status = TURBOWASM_UNSUPPORTED;

    if (backend == NULL || backend->mir == NULL ||
        validation == NULL || function == NULL || out == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    out->impl = NULL;

    if (!turbowasm_mir_scan_structured_scalar(
            validation, function_index, function, &calls))
        return TURBOWASM_UNSUPPORTED;

    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (type == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    if (!turbowasm_mir_control_location_budget(
            validation, function,
            &control_register_count, &control_slot_count))
        return TURBOWASM_UNSUPPORTED;

    for (index = 0u; index < function->local_count; ++index)
        if (function->local_types[index] == 0x7bu)
            vector_local_span = function->local_count;
    if (!turbowasm_mir_count_location_types(type->results, type->result_count,
            &result_registers, &result_slots))
        return TURBOWASM_UNSUPPORTED;

    if ((uint64_t)function->code_size + 1u +
            (uint64_t)control_register_count + type->result_count + calls.registers >= UINT32_MAX ||
        (uint64_t)function->code_size + 1u +
            (uint64_t)control_slot_count + vector_local_span + result_slots + calls.registers > UINT32_MAX)
        return TURBOWASM_OUT_OF_MEMORY;

    register_count =
        function->code_size + 1u + control_register_count + type->result_count + calls.registers;
    slot_limit =
        function->code_size + 1u + control_slot_count + vector_local_span + result_slots + calls.registers;
    stack = (turbowasm_mir_stack_value *)calloc(
        (size_t)register_count + 1u, sizeof(*stack));
    controls = (turbowasm_mir_control_frame *)calloc(
        (size_t)function->control_count + 1u, sizeof(*controls));
    if (stack == NULL || controls == NULL) {
        status = TURBOWASM_OUT_OF_MEMORY;
        goto done;
    }

    controls[0].kind = TURBOWASM_MIR_CONTROL_FUNCTION;
    controls[0].height = 0u;
    controls[0].start_reg_base = UINT32_MAX;
    controls[0].start_slot_base = UINT32_MAX;
    controls[0].end_reg_base = 0u;
    controls[0].end_types = type->results;
    controls[0].end_count = type->result_count;
    next_reg = result_registers;
    next_slot = vector_local_span + result_slots;
    controls[0].end_slot_base = vector_local_span;
    control_size = 1u;

    module_id = backend->next_module_id++;
    if (snprintf(
            function_name, sizeof(function_name),
            "tw_jit_f_%u", module_id) <= 0)
        goto done;

    if (!turbowasm_mir_text_appendf(
            &text,
            "tw_jit_m_%u: module\n"
            "tw_call_values_p: proto i64, p:ctx, i64:index, p:args, p:results\n"
            "tw_tail_values_p: proto i64, p:ctx, i64:index, p:args\n"
            "tw_indirect_p: proto i64, p:ctx, i64:op, i64:type, i64:table, p:args, p:results\n"
            "import tw_indirect\n"
            "tw_table_p: proto i64, p:ctx, i64:op, i64:table, i64:secondary, "
                "i64:a, i64:b, i64:c, p:reference\n"
            "tw_reference_p: proto i64, p:ctx, i64:opcode, i64:immediate, p:out, p:a, p:b\n"
            "import tw_table, tw_reference\n"
            "tw_gc_p: proto i64, p:ctx, p:code, i64:size, p:args, i64:count, p:result\n"
            "import tw_gc\n"
            "tw_throw_p: proto i64, p:ctx, i64:opcode, i64:tag, p:args, i64:count\n"
            "tw_catch_p: proto i64, p:ctx, p:clause, p:results, i64:capacity\n"
            "import tw_throw, tw_catch\n"
            "tw_memory_p: proto i64, p:ctx, i64:op, i64:mem, i64:secondary, "
                "i64:offset, i64:a, i64:b, i64:c\n"
            "tw_memory_load_f32_p: proto f, p:ctx, i64:mem, i64:offset, i64:address\n"
            "tw_memory_load_f64_p: proto d, p:ctx, i64:mem, i64:offset, i64:address\n"
            "tw_memory_store_f32_p: proto i64, p:ctx, i64:mem, i64:offset, i64:address, f:value\n"
            "tw_memory_store_f64_p: proto i64, p:ctx, i64:mem, i64:offset, i64:address, d:value\n"
            "import tw_memory, tw_memory_load_f32, tw_memory_load_f64, "
                "tw_memory_store_f32, tw_memory_store_f64\n"
            "tw_call_status_p: proto i64, p:ctx\n"
            "tw_checkpoint_p: proto i64, p:ctx\n"
            "tw_simd_value_load_p: proto i64, p:ctx, i64:slot, p:value\n"
            "tw_numeric_p: proto i64, p:ctx, i64:op, p:args, p:result\n"
            "import tw_numeric\n"
            "tw_simd_instruction_p: proto i64, p:ctx, p:code, i64:size, p:args, i64:count, p:result\n"
            "import tw_simd_instruction\n"
            "tw_simd_value_store_p: proto i64, p:ctx, i64:slot, p:value\n"
            "import tw_simd_value_load, tw_simd_value_store\n"
            "tw_simd_copy_p: proto i64, p:ctx, i64:out_slot, i64:in_slot\n"
            "tw_simd_const_p: proto i64, p:ctx, i64:slot, i64:low, i64:high\n"
            "tw_simd_splat_i64_p: proto i64, p:ctx, i64:opcode, i64:slot, i64:value\n"
            "tw_simd_splat_f32_p: proto i64, p:ctx, i64:opcode, i64:slot, f:value\n"
            "tw_simd_splat_f64_p: proto i64, p:ctx, i64:opcode, i64:slot, d:value\n"
            "tw_simd_op_p: proto i64, p:ctx, i64:opcode, i64:out_slot, "
                "i64:a_slot, i64:b_slot, i64:c_slot, i64:count\n"
            "tw_simd_reduce_p: proto i64, p:ctx, i64:opcode, i64:slot\n"
            "tw_simd_memory_p: proto i64, p:ctx, i64:opcode, i64:memory, "
                "i64:slot, i64:address, i64:offset\n"
            "import tw_jit_call_values, tw_jit_tail_values, tw_jit_call_status, "
            "tw_jit_checkpoint, tw_jit_simd_copy, tw_jit_simd_const, "
            "tw_jit_simd_splat_i64, tw_jit_simd_splat_f32, "
            "tw_jit_simd_splat_f64, tw_jit_simd_op, "
            "tw_jit_simd_reduce, tw_jit_simd_memory\n"
            "export %s\n"
            "%s: func p:jit_ctx",
            module_id, function_name, function_name))
        goto oom;

    if (!turbowasm_mir_emit_argument_locals(&text, function))
        goto oom;
    for (index = 0u; index < register_count; ++index) {
        if (!turbowasm_mir_text_appendf(
                &text,
                "local i64:r%u\n"
                "local f:f%u\n"
                "local d:d%u\n",
                index, index, index))
            goto oom;
    }
    if (!turbowasm_mir_text_appendf(
            &text,
            "local i64:jit_status\n"))
        goto oom;

    /*
     * Self return_call re-enters here after replacing parameter locals.
     * Wasm function locals are freshly zero-initialized for every logical
     * invocation, so non-parameter locals must be reset on each tail loop.
     */
    if (!turbowasm_mir_emit_argument_loads(&text, type))
        goto oom;

    if (!turbowasm_mir_text_appendf(&text, "tail_entry:\n"))
        goto oom;

    for (index = type->param_count;
         index < function->local_count;
         ++index) {
        uint8_t local_type = function->local_types[index];
        if (local_type == 0x7bu) {
            if (!turbowasm_mir_text_appendf(&text,
                    "call tw_simd_const_p, tw_jit_simd_const, jit_status, jit_ctx, %u, 0, 0\n"
                    "bne jit_fail, jit_status, 0\n", index))
                goto oom;
            continue;
        }
        if (turbowasm_mir_reference_type(local_type)) {
            if (!turbowasm_mir_emit_null_cell(&text, "jit_ref_locals", index, local_type))
                goto oom;
            continue;
        }
        const char *move_name =
            turbowasm_mir_move_name(local_type);
        const char *zero =
            turbowasm_mir_zero_literal(local_type);
        if (move_name == NULL || zero == NULL ||
            !turbowasm_mir_text_appendf(
                &text, "%s l%u, %s\n",
                move_name, index, zero))
            goto oom;
    }

    turbowasm_reader_init(
        &reader, function->code, function->code_size);

    while (turbowasm_reader_remaining(&reader) != 0u) {
        uint8_t opcode;
        uint32_t opcode_offset;

        if (!reachable) {
            if (control_size <= 1u) {
                if (function->code_size == 0u)
                    goto done;
                reader.cursor =
                    function->code + function->code_size - 1u;
            } else {
                turbowasm_mir_control_frame *frame =
                    &controls[control_size - 1u];
                uint32_t boundary;
                uint32_t current =
                    (uint32_t)(reader.cursor - function->code);

                if (frame->annotation == NULL ||
                    frame->annotation->end_offset == UINT32_MAX)
                    goto done;

                if (frame->kind == TURBOWASM_MIR_CONTROL_IF &&
                    !frame->else_seen &&
                    frame->annotation->else_offset != UINT32_MAX &&
                    current <= frame->annotation->else_offset) {
                    boundary = frame->annotation->else_offset;
                } else {
                    boundary = frame->annotation->end_offset;
                }

                if (boundary > function->code_size)
                    goto done;
                reader.cursor = function->code + boundary;
            }
        }

        if (!turbowasm_reader_u8(&reader, &opcode) ||
            reader.cursor <= function->code ||
            (size_t)(reader.cursor - function->code - 1u) > UINT32_MAX)
            goto done;

        opcode_offset =
            (uint32_t)(reader.cursor - function->code - 1u);

        if (opcode == 0x05u) { /* else */
            turbowasm_mir_control_frame *frame;

            if (control_size <= 1u)
                goto done;
            frame = &controls[control_size - 1u];
            if (frame->kind != TURBOWASM_MIR_CONTROL_IF ||
                frame->annotation == NULL ||
                frame->annotation->else_offset != opcode_offset)
                goto done;

            if (reachable) {
                /*
                 * The else opcode is executed only on the natural then path.
                 * Pay its checkpoint first, then materialize the then result
                 * into the shared end registers before transferring control.
                 */
                if (!turbowasm_mir_emit_checkpoint_text(&text))
                    goto oom;
                if (!turbowasm_mir_emit_stack_to_locations(
                        &text, stack, stack_size,
                        frame->end_types, frame->end_count,
                        frame->end_reg_base, frame->end_slot_base))
                    goto done;
                if (!turbowasm_mir_emit_control_jump(
                        &text, frame->annotation->opcode_offset,
                        "end_opcode"))
                    goto oom;
                frame->end_opcode_incoming = true;
            }

            if (!turbowasm_mir_emit_control_label(
                    &text, frame->annotation->opcode_offset,
                    "else_body"))
                goto oom;

            stack_size = frame->height;
            if (!turbowasm_mir_push_locations(
                    stack, &stack_size,
                    frame->start_types, frame->start_count,
                    frame->start_reg_base, frame->start_slot_base))
                goto done;

            frame->else_seen = true;
            reachable = true;
            continue;
        }

        if (opcode == 0x0bu) { /* end */
            if (control_size == 1u) {
                if (turbowasm_reader_remaining(&reader) != 0u)
                    goto done;

                if (reachable &&
                    (!turbowasm_mir_emit_checkpoint_text(&text) ||
                     stack_size != type->result_count ||
                     !turbowasm_mir_emit_stack_to_locations(
                         &text, stack, stack_size, type->results,
                         type->result_count, 0u, vector_local_span)))
                    goto done;

                if (!turbowasm_mir_text_appendf(&text, "jit_return:\n"))
                    goto oom;
                {
                    uint32_t result_reg = 0u, result_slot = vector_local_span;
                    for (index = 0u; index < type->result_count; ++index) {
                        uint32_t location = type->results[index] == 0x7bu ? result_slot++ : result_reg++;
                        if (!turbowasm_mir_emit_value_store(&text, "jit_results", index,
                                type->results[index], turbowasm_mir_reg_prefix(type->results[index]), location))
                            goto oom;
                    }
                }
                if (!turbowasm_mir_text_appendf(&text,
                        "ret\njit_fail:\nret\nendfunc\nendmodule\n"))
                    goto oom;

                finished = true;
                break;
            } else {
                turbowasm_mir_control_frame *frame =
                    &controls[control_size - 1u];
                bool end_opcode_reachable;
                bool next_reachable;

                if (frame->annotation == NULL ||
                    frame->annotation->end_offset != opcode_offset)
                    goto done;

                /*
                 * Natural fallthrough materializes before the end label so a
                 * direct br-to-end skips these moves and keeps its own branch
                 * arguments in the same merge registers.
                 */
                if (reachable &&
                    !turbowasm_mir_emit_stack_to_locations(
                        &text, stack, stack_size,
                        frame->end_types, frame->end_count,
                        frame->end_reg_base, frame->end_slot_base))
                    goto done;

                end_opcode_reachable =
                    reachable || frame->end_opcode_incoming;

                if (!turbowasm_mir_emit_control_label(
                        &text, frame->annotation->opcode_offset,
                        "end_opcode"))
                    goto oom;

                if (end_opcode_reachable &&
                    !turbowasm_mir_emit_checkpoint_text(&text))
                    goto oom;

                if (!turbowasm_mir_emit_control_label(
                        &text, frame->annotation->opcode_offset,
                        "end"))
                    goto oom;

                next_reachable =
                    end_opcode_reachable || frame->end_incoming;

                stack_size = frame->height;
                if (next_reachable &&
                    !turbowasm_mir_push_locations(
                        stack, &stack_size,
                        frame->end_types, frame->end_count,
                        frame->end_reg_base, frame->end_slot_base))
                    goto done;

                --control_size;
                reachable = next_reachable;
                continue;
            }
        }

        if (!reachable)
            goto done;

        if (!turbowasm_mir_emit_checkpoint_text(&text))
            goto oom;

        if (opcode == TURBOWASM_JIT_GC_PREFIX) {
            turbowasm_jit_gc_instruction op;
            if (!turbowasm_jit_gc_decode(validation, &reader, &op) ||
                !turbowasm_mir_emit_gc(&text, &op, stack, &stack_size, &next_reg, register_count,
                    &next_slot, slot_limit, controls, control_size, opcode_offset)) goto done;
            if (calls.arguments < op.input_count) calls.arguments = op.input_count;
            continue;
        }
        {
            uint32_t numeric;
            turbowasm_numeric_signature signature;
            if (turbowasm_mir_decode_numeric(&reader, opcode, &numeric, &signature)) {
                if (next_reg >= register_count || !turbowasm_mir_emit_numeric(
                        &text, numeric, &signature, stack, &stack_size, &next_reg)) goto done;
                continue;
            }
        }
        if (opcode == 0xfdu) {
            turbowasm_mir_simd_immediate op;
            if (turbowasm_mir_decode_simd_immediate(validation, &reader, &op)) {
                if (next_reg >= register_count || !turbowasm_mir_emit_simd_immediate(
                        &text, &op, stack, &stack_size, &next_reg, &next_slot, slot_limit)) goto done;
                continue;
            }
        }
        if (turbowasm_mir_storage_opcode(opcode)) {
            turbowasm_status memory_status = turbowasm_mir_emit_storage(
                &text, validation, &reader, opcode, stack, &stack_size, &next_reg);
            if (memory_status == TURBOWASM_OUT_OF_MEMORY)
                goto oom;
            if (memory_status != TURBOWASM_OK)
                goto done;
            continue;
        }

        switch (opcode) {
            case TURBOWASM_JIT_UNREACHABLE:
                if (!turbowasm_mir_text_appendf(&text,
                        "call tw_reference_p, tw_reference, jit_status, jit_ctx, 0, 0, 0, 0, 0\nret\n")) goto oom;
                stack_size = controls[control_size - 1u].height;
                reachable = false;
                break;
            case TURBOWASM_JIT_GLOBAL_GET:
            case TURBOWASM_JIT_GLOBAL_SET:
                if (next_reg >= register_count || !turbowasm_mir_emit_global(&text, validation,
                        &reader, opcode, stack, &stack_size, &next_reg, &next_slot, slot_limit)) goto done;
                break;
            case 0x01u: /* nop */
                break;

            case 0x02u: /* block */
            case 0x03u: /* loop */
            case TURBOWASM_JIT_TRY_TABLE:
            case 0x04u: { /* if */
                const turbowasm_validation_control *annotation;
                turbowasm_mir_control_frame *frame;
                const uint8_t *start_types = NULL;
                const uint8_t *end_types = NULL;
                uint32_t start_count = 0u;
                uint32_t end_count = 0u;
                uint32_t start_registers = 0u;
                uint32_t start_slots = 0u;
                uint32_t end_registers = 0u;
                uint32_t end_slots = 0u;
                uint32_t current_offset;
                uint32_t condition_reg = 0u;

                annotation =
                    turbowasm_validation_function_control_at(
                        function, opcode_offset);
                current_offset =
                    (uint32_t)(reader.cursor - function->code);

                if (annotation == NULL ||
                    annotation->end_offset == UINT32_MAX ||
                    annotation->body_offset < current_offset ||
                    annotation->body_offset > function->code_size ||
                    control_size > function->control_count ||
                    !turbowasm_mir_structured_control_signature(
                        validation, annotation,
                        &start_types, &start_count,
                        &end_types, &end_count) ||
                    !turbowasm_mir_count_location_types(
                        start_types, start_count,
                        &start_registers, &start_slots) ||
                    !turbowasm_mir_count_location_types(
                        end_types, end_count,
                        &end_registers, &end_slots))
                    goto done;

                if (opcode == 0x04u) {
                    if (stack_size == 0u ||
                        stack[stack_size - 1u].type != 0x7fu)
                        goto done;
                    condition_reg = stack[--stack_size].reg;
                }

                if (!turbowasm_mir_stack_matches_types(
                        stack, stack_size,
                        start_types, start_count))
                    goto done;

                frame = &controls[control_size++];
                memset(frame, 0, sizeof(*frame));
                frame->kind =
                    turbowasm_mir_control_kind_from_annotation(
                        annotation);
                frame->annotation = annotation;
                frame->start_types = start_types;
                frame->start_count = start_count;
                frame->end_types = end_types;
                frame->end_count = end_count;
                frame->start_reg_base =
                    start_registers == 0u ? UINT32_MAX : next_reg;
                next_reg += start_registers;
                frame->start_slot_base =
                    start_slots == 0u ? UINT32_MAX : next_slot;
                next_slot += start_slots;
                frame->end_reg_base =
                    end_registers == 0u ? UINT32_MAX : next_reg;
                next_reg += end_registers;
                frame->end_slot_base =
                    end_slots == 0u ? UINT32_MAX : next_slot;
                next_slot += end_slots;

                if (next_reg > register_count ||
                    next_slot > slot_limit)
                    goto done;

                frame->height = stack_size - start_count;

                if (start_count != 0u &&
                    !turbowasm_mir_emit_stack_to_locations(
                        &text, stack, stack_size,
                        start_types, start_count,
                        frame->start_reg_base, frame->start_slot_base))
                    goto done;

                stack_size = frame->height;
                if (!turbowasm_mir_push_locations(
                        stack, &stack_size,
                        start_types, start_count,
                        frame->start_reg_base, frame->start_slot_base))
                    goto done;

                /*
                 * Skip the blocktype bytes using validator-retained metadata.
                 */
                reader.cursor =
                    function->code + annotation->body_offset;

                if (opcode == TURBOWASM_JIT_TRY_TABLE &&
                    !turbowasm_mir_emit_handlers(&text, controls, control_size,
                        stack, stack_size, &next_reg, &next_slot, slot_limit)) goto done;
                if (opcode == 0x03u) {
                    if (!turbowasm_mir_emit_control_label(
                            &text, annotation->opcode_offset,
                            "body"))
                        goto oom;
                } else if (opcode == 0x04u) {
                    if (annotation->else_offset != UINT32_MAX) {
                        if (!turbowasm_mir_emit_control_branch_false(
                                &text, annotation->opcode_offset,
                                "else_body", condition_reg))
                            goto oom;
                    } else {
                        /*
                         * Validator guarantees start/end types are equal for
                         * an if without else. Seed the false-path result before
                         * branching to the shared end-opcode checkpoint.
                         */
                        if (start_count != end_count ||
                            (start_count != 0u &&
                             memcmp(start_types, end_types, start_count) != 0))
                            goto done;
                        if (end_count != 0u &&
                            !turbowasm_mir_emit_stack_to_locations(
                                &text, stack, stack_size,
                                end_types, end_count,
                                frame->end_reg_base, frame->end_slot_base))
                            goto done;
                        if (!turbowasm_mir_emit_control_branch_false(
                                &text, annotation->opcode_offset,
                                "end_opcode", condition_reg))
                            goto oom;
                        frame->end_opcode_incoming = true;
                    }
                }
                break;
            }

            case TURBOWASM_JIT_BR_ON_NULL:
            case TURBOWASM_JIT_BR_ON_NON_NULL: {
                uint32_t depth, condition_reg;
                turbowasm_mir_stack_value reference;
                if (!turbowasm_reader_uleb32(&reader, &depth) || depth >= control_size ||
                    stack_size == 0u || next_reg >= register_count) goto done;
                reference = stack[stack_size - 1u];
                if (!turbowasm_mir_emit_reference(&text, validation, &reader,
                        TURBOWASM_JIT_REF_IS_NULL, stack, &stack_size, &next_reg)) goto done;
                condition_reg = stack[--stack_size].reg;
                if (opcode == TURBOWASM_JIT_BR_ON_NON_NULL) {
                    stack[stack_size++] = reference;
                    if (!turbowasm_mir_text_appendf(&text, "eq r%u, r%u, 0\n", condition_reg, condition_reg)) goto oom;
                }
                if (!turbowasm_mir_structured_branch_target(&text, controls, control_size,
                        depth, stack, stack_size, true, condition_reg, opcode_offset)) goto done;
                if (opcode == TURBOWASM_JIT_BR_ON_NULL) stack[stack_size++] = reference;
                else --stack_size;
                break;
            }
            case 0x0cu: /* br */
            case 0x0du: { /* br_if */
                uint32_t depth;
                uint32_t condition_reg = 0u;
                bool conditional = opcode == 0x0du;

                if (!turbowasm_reader_uleb32(&reader, &depth) ||
                    depth >= control_size)
                    goto done;

                if (conditional) {
                    if (stack_size == 0u ||
                        stack[stack_size - 1u].type != 0x7fu)
                        goto done;
                    condition_reg = stack[--stack_size].reg;
                }

                if (!turbowasm_mir_structured_branch_target(
                        &text, controls, control_size, depth,
                        stack, stack_size,
                        conditional, condition_reg, opcode_offset))
                    goto oom;

                if (!conditional) {
                    stack_size =
                        controls[control_size - 1u].height;
                    reachable = false;
                }
                break;
            }

            case 0x0eu: { /* br_table */
                uint32_t count;
                uint32_t case_index;
                uint32_t selector_reg;
                uint32_t *depths = NULL;
                turbowasm_mir_control_frame *target = NULL;

                if (!turbowasm_reader_uleb32(&reader, &count) ||
                    stack_size == 0u ||
                    stack[stack_size - 1u].type != 0x7fu)
                    goto done;

                if ((uint64_t)count + 1u >
                    (uint64_t)SIZE_MAX / sizeof(*depths))
                    goto oom;

                depths = (uint32_t *)calloc(
                    (size_t)count + 1u, sizeof(*depths));
                if (depths == NULL)
                    goto oom;

                for (case_index = 0u;
                     case_index < count + 1u;
                     ++case_index) {
                    if (!turbowasm_reader_uleb32(
                            &reader, &depths[case_index]) ||
                        depths[case_index] >= control_size) {
                        free(depths);
                        goto done;
                    }
                }

                selector_reg = stack[--stack_size].reg;

                /*
                 * Dispatch first without touching any target merge register.
                 * Each taken-only trampoline performs its own materialization.
                 */
                for (case_index = 0u; case_index < count; ++case_index) {
                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "beq br_table_%u_%u, r%u, %u\n",
                            opcode_offset, case_index,
                            selector_reg, case_index)) {
                        free(depths);
                        goto oom;
                    }
                }

                if (!turbowasm_mir_text_appendf(
                        &text, "jmp br_table_%u_default\n",
                        opcode_offset)) {
                    free(depths);
                    goto oom;
                }

                for (case_index = 0u; case_index < count; ++case_index) {
                    if (!turbowasm_mir_text_appendf(
                            &text, "br_table_%u_%u:\n",
                            opcode_offset, case_index) ||
                        !turbowasm_mir_materialize_branch_target(
                            &text, controls, control_size,
                            depths[case_index],
                            stack, stack_size,
                            &target) ||
                        !turbowasm_mir_emit_target_jump(
                            &text, target, false, 0u)) {
                        free(depths);
                        goto done;
                    }
                }

                if (!turbowasm_mir_text_appendf(
                        &text, "br_table_%u_default:\n",
                        opcode_offset) ||
                    !turbowasm_mir_materialize_branch_target(
                        &text, controls, control_size,
                        depths[count],
                        stack, stack_size,
                        &target) ||
                    !turbowasm_mir_emit_target_jump(
                        &text, target, false, 0u)) {
                    free(depths);
                    goto done;
                }

                free(depths);
                stack_size = controls[control_size - 1u].height;
                reachable = false;
                break;
            }

            case 0x0fu: { /* return */
                if (!turbowasm_mir_structured_branch_target(
                        &text, controls, control_size, control_size - 1u,
                        stack, stack_size, false, 0u, opcode_offset))
                    goto done;
                reachable = false;
                break;
            }

            case TURBOWASM_JIT_THROW:
            case TURBOWASM_JIT_THROW_REF: {
                uint32_t tag = 0, count = 1, base, argument;
                const turbowasm_validation_func_type *payload = NULL;
                if (opcode == TURBOWASM_JIT_THROW) {
                    if (!turbowasm_reader_uleb32(&reader, &tag) ||
                        (payload = turbowasm_mir_tag_type(validation, tag)) == NULL) goto done;
                    count = payload->param_count;
                }
                if (stack_size < count) goto done;
                base = stack_size - count;
                for (argument = 0; argument < count; ++argument) {
                    turbowasm_mir_stack_value value = stack[base + argument];
                    uint8_t expected = payload == NULL ? TURBOWASM_VALUE_EXNREF : payload->params[argument];
                    if (value.type != expected || !turbowasm_mir_emit_value_store(&text, "jit_call_args",
                            argument, value.type, turbowasm_mir_reg_prefix(value.type), value.reg)) goto done;
                }
                if (!turbowasm_mir_text_appendf(&text,
                        "call tw_throw_p, tw_throw, jit_status, jit_ctx, %u, %u, jit_call_args, %u\n",
                        opcode, tag, count) ||
                    !turbowasm_mir_emit_exception_guard(&text, turbowasm_mir_exception_target(controls, control_size))) goto oom;
                stack_size = controls[control_size - 1].height;
                reachable = false;
                break;
            }
            case 0x10u: { /* call */
                uint32_t callee_index;
                if (!turbowasm_reader_uleb32(
                        &reader, &callee_index) ||
                    !turbowasm_mir_structured_emit_call(
                        &text, validation, callee_index,
                        stack, &stack_size, &next_reg, register_count, &next_slot, slot_limit,
                        turbowasm_mir_exception_target(controls, control_size)))
                    goto done;
                break;
            }

            case TURBOWASM_JIT_CALL_INDIRECT:
            case TURBOWASM_JIT_RETURN_CALL_INDIRECT:
            case TURBOWASM_JIT_CALL_REF:
            case TURBOWASM_JIT_RETURN_CALL_REF: {
                turbowasm_mir_indirect_op op;
                if (!turbowasm_mir_decode_indirect(validation, &reader, opcode, &op) ||
                    !turbowasm_mir_emit_indirect(&text, &op, opcode,
                        stack, &stack_size, &next_reg, register_count, &next_slot, slot_limit,
                        turbowasm_mir_exception_target(controls, control_size)))
                    goto done;
                if (op.tail) {
                    stack_size = controls[0].height;
                    reachable = false;
                }
                break;
            }

            case 0x12u: { /* return_call */
                uint32_t callee_index;
                uint32_t base;
                uint32_t arg_index;

                const turbowasm_validation_func_type *callee_type;
                if (!turbowasm_reader_uleb32(&reader, &callee_index))
                    goto done;
                callee_type = turbowasm_validation_context_function_type(
                    validation, callee_index);
                if (!turbowasm_mir_value_signature(callee_type) ||
                    stack_size < callee_type->param_count)
                    goto done;

                if (callee_index != function_index) {
                    base = stack_size - callee_type->param_count;
                    for (arg_index = 0u; arg_index < callee_type->param_count;
                         ++arg_index) {
                        turbowasm_mir_stack_value value = stack[base + arg_index];
                        if (value.type != callee_type->params[arg_index] ||
                            !turbowasm_mir_emit_value_store(&text, "jit_call_args",
                                arg_index, value.type,
                                turbowasm_mir_reg_prefix(value.type), value.reg))
                            goto done;
                    }
                    if (!turbowasm_mir_text_appendf(&text,
                            "call tw_tail_values_p, tw_jit_tail_values, jit_status, "
                            "jit_ctx, %u, jit_call_args\nret\n", callee_index))
                        goto oom;
                    stack_size = controls[0].height;
                    reachable = false;
                    break;
                }

                base = stack_size - type->param_count;
                for (arg_index = 0u;
                     arg_index < type->param_count;
                     ++arg_index) {
                    turbowasm_mir_stack_value value =
                        stack[base + arg_index];
                    if (value.type == 0x7bu) {
                        if (type->params[arg_index] != value.type ||
                            !turbowasm_mir_emit_simd_copy(&text, arg_index, value.reg))
                            goto done;
                        continue;
                    }
                    if (turbowasm_mir_reference_type(value.type)) {
                        if (value.type != type->params[arg_index] ||
                            !turbowasm_mir_emit_cell_copy(&text, "jit_ref_locals", arg_index,
                                "jit_ref_regs", value.reg))
                            goto done;
                        continue;
                    }
                    const char *move_name =
                        turbowasm_mir_move_name(type->params[arg_index]);
                    const char *prefix =
                        turbowasm_mir_reg_prefix(type->params[arg_index]);

                    if (value.type != type->params[arg_index] ||
                        move_name == NULL || prefix == NULL ||
                        !turbowasm_mir_text_appendf(
                            &text,
                            "%s l%u, %s%u\n",
                            move_name, arg_index,
                            prefix, value.reg))
                        goto done;
                }

                if (!turbowasm_mir_text_appendf(
                        &text, "jmp tail_entry\n"))
                    goto oom;

                stack_size = controls[0].height;
                reachable = false;
                break;
            }

            case 0xd0u:
            case TURBOWASM_JIT_REF_IS_NULL:
            case TURBOWASM_JIT_REF_FUNC:
            case TURBOWASM_JIT_REF_EQ:
            case TURBOWASM_JIT_REF_AS_NON_NULL:
                if (!turbowasm_mir_emit_reference(&text, validation, &reader, opcode,
                        stack, &stack_size, &next_reg))
                    goto done;
                break;

            case 0x1au: /* drop */
                if (stack_size == 0u)
                    goto done;
                --stack_size;
                break;

            case 0x20u: { /* local.get */
                uint32_t local_index;
                uint8_t local_type;
                if (!turbowasm_reader_uleb32(
                        &reader, &local_index) ||
                    local_index >= function->local_count)
                    goto done;
                local_type = function->local_types[local_index];
                if (local_type == 0x7bu) {
                    if (next_slot >= slot_limit ||
                        !turbowasm_mir_emit_simd_copy(&text, next_slot, local_index))
                        goto done;
                    stack[stack_size].reg = next_slot++;
                    stack[stack_size++].type = local_type;
                    break;
                }
                if (turbowasm_mir_reference_type(local_type)) {
                    if (!turbowasm_mir_emit_cell_copy(&text, "jit_ref_regs", next_reg,
                            "jit_ref_locals", local_index))
                        goto oom;
                } else {
                    const char *move_name =
                        turbowasm_mir_move_name(local_type);
                    const char *prefix =
                        turbowasm_mir_reg_prefix(local_type);
                    if (move_name == NULL || prefix == NULL ||
                        !turbowasm_mir_text_appendf(
                            &text, "%s %s%u, l%u\n",
                            move_name, prefix,
                            next_reg, local_index))
                        goto oom;
                }
                stack[stack_size].reg = next_reg++;
                stack[stack_size].type = local_type;
                ++stack_size;
                break;
            }

            case 0x21u: /* local.set */
            case 0x22u: { /* local.tee */
                uint32_t local_index;
                turbowasm_mir_stack_value value;
                if (!turbowasm_reader_uleb32(
                        &reader, &local_index) ||
                    local_index >= function->local_count ||
                    stack_size == 0u)
                    goto done;
                value = stack[stack_size - 1u];
                if (value.type == 0x7bu) {
                    if (function->local_types[local_index] != value.type ||
                        !turbowasm_mir_emit_simd_copy(&text, local_index, value.reg))
                        goto done;
                } else if (turbowasm_mir_reference_type(value.type)) {
                    if (value.type != function->local_types[local_index] ||
                        !turbowasm_mir_emit_cell_copy(&text, "jit_ref_locals", local_index,
                            "jit_ref_regs", value.reg))
                        goto done;
                } else {
                    const char *move_name =
                        turbowasm_mir_move_name(value.type);
                    const char *prefix =
                        turbowasm_mir_reg_prefix(value.type);
                    if (value.type != function->local_types[local_index] ||
                        move_name == NULL || prefix == NULL ||
                        !turbowasm_mir_text_appendf(
                            &text, "%s l%u, %s%u\n",
                            move_name, local_index,
                            prefix, value.reg))
                        goto done;
                }
                if (opcode == 0x21u)
                    --stack_size;
                break;
            }

            case 0x1bu: /* select */
            case 0x1cu: { /* typed select */
                turbowasm_mir_stack_value condition;
                turbowasm_mir_stack_value false_value;
                turbowasm_mir_stack_value true_value;

                if (opcode == 0x1cu) {
                    uint32_t count;
                    turbowasm_validation_value_type selected;
                    bool generalized;
                    if (!turbowasm_reader_uleb32(&reader, &count) || count != 1u ||
                        turbowasm_validation_read_valtype(&reader, validation, &selected, &generalized) != TURBOWASM_OK)
                        goto done;
                }
                if (stack_size < 3u)
                    goto done;

                condition = stack[--stack_size];
                false_value = stack[--stack_size];
                true_value = stack[--stack_size];
                if (condition.type != 0x7fu ||
                    true_value.type != false_value.type)
                    goto done;

                if (turbowasm_mir_reference_type(true_value.type)) {
                    uint32_t out_reg = next_reg++;
                    if (!turbowasm_mir_text_appendf(&text, "bf select_%u_false, r%u\n", opcode_offset, condition.reg) ||
                        !turbowasm_mir_emit_cell_copy(&text, "jit_ref_regs", out_reg, "jit_ref_regs", true_value.reg) ||
                        !turbowasm_mir_text_appendf(&text, "jmp select_%u_end\nselect_%u_false:\n", opcode_offset, opcode_offset) ||
                        !turbowasm_mir_emit_cell_copy(&text, "jit_ref_regs", out_reg, "jit_ref_regs", false_value.reg) ||
                        !turbowasm_mir_text_appendf(&text, "select_%u_end:\n", opcode_offset))
                        goto oom;
                    stack[stack_size].reg = out_reg;
                    stack[stack_size].type = true_value.type;
                    ++stack_size;
                } else if (true_value.type == 0x7bu) {
                    uint32_t out_slot;
                    if (next_slot >= slot_limit)
                        goto done;
                    out_slot = next_slot++;

                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "bf select_%u_false, r%u\n"
                            "call tw_simd_copy_p, tw_jit_simd_copy, "
                            "jit_status, jit_ctx, %u, %u\n"
                            "bne jit_fail, jit_status, 0\n"
                            "jmp select_%u_end\n"
                            "select_%u_false:\n"
                            "call tw_simd_copy_p, tw_jit_simd_copy, "
                            "jit_status, jit_ctx, %u, %u\n"
                            "bne jit_fail, jit_status, 0\n"
                            "select_%u_end:\n",
                            opcode_offset, condition.reg,
                            out_slot, true_value.reg,
                            opcode_offset, opcode_offset,
                            out_slot, false_value.reg,
                            opcode_offset))
                        goto oom;

                    stack[stack_size].reg = out_slot;
                    stack[stack_size].type = 0x7bu;
                    ++stack_size;
                } else {
                    const char *move_name =
                        turbowasm_mir_move_name(true_value.type);
                    const char *prefix =
                        turbowasm_mir_reg_prefix(true_value.type);
                    uint32_t out_reg;

                    if (move_name == NULL || prefix == NULL ||
                        next_reg >= register_count)
                        goto done;
                    out_reg = next_reg++;

                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "bf select_%u_false, r%u\n"
                            "%s %s%u, %s%u\n"
                            "jmp select_%u_end\n"
                            "select_%u_false:\n"
                            "%s %s%u, %s%u\n"
                            "select_%u_end:\n",
                            opcode_offset, condition.reg,
                            move_name, prefix, out_reg,
                            prefix, true_value.reg,
                            opcode_offset, opcode_offset,
                            move_name, prefix, out_reg,
                            prefix, false_value.reg,
                            opcode_offset))
                        goto oom;

                    stack[stack_size].reg = out_reg;
                    stack[stack_size].type = true_value.type;
                    ++stack_size;
                }
                break;
            }

            case 0xfdu: {
                turbowasm_status simd_status =
                    turbowasm_mir_structured_emit_simd(
                        validation, &text, &reader, stack, &stack_size,
                        &next_reg, register_count,
                        &next_slot, slot_limit);
                if (simd_status == TURBOWASM_OUT_OF_MEMORY)
                    goto oom;
                if (simd_status != TURBOWASM_OK)
                    goto done;
                break;
            }

            case 0x41u: {
                int32_t value;
                if (!turbowasm_reader_sleb32(&reader, &value) ||
                    !turbowasm_mir_text_appendf(
                        &text, "mov r%u, %lld\n",
                        next_reg, (long long)value))
                    goto done;
                stack[stack_size].reg = next_reg++;
                stack[stack_size].type = 0x7fu;
                ++stack_size;
                break;
            }

            case 0x42u: {
                int64_t value;
                if (!turbowasm_reader_sleb64(&reader, &value) ||
                    !turbowasm_mir_text_appendf(
                        &text, "mov r%u, %lld\n",
                        next_reg, (long long)value))
                    goto done;
                stack[stack_size].reg = next_reg++;
                stack[stack_size].type = 0x7eu;
                ++stack_size;
                break;
            }

            case 0x43u:
            case 0x44u: {
                turbowasm_reader bytes;
                uint64_t bits = 0u;
                uint8_t value_type = opcode == 0x43u ? 0x7du : 0x7cu;
                uint32_t width = opcode == 0x43u ? 4u : 8u;
                if (!turbowasm_reader_slice(&reader, width, &bytes)) goto done;
                for (index = 0u; index < width; ++index)
                    bits |= (uint64_t)bytes.cursor[index] << (8u * index);
                if (!turbowasm_mir_text_appendf(&text,
                        "mov i32:%zu(jit_call_results), %u\n"
                        "mov jit_value_word, %lld\n"
                        "mov %s:%zu(jit_call_results), jit_value_word\n"
                        "%s %s%u, %s:%zu(jit_call_results)\n",
                        offsetof(turbowasm_value, kind),
                        opcode == 0x43u ? TURBOWASM_VALUE_F32 : TURBOWASM_VALUE_F64,
                        (long long)(int64_t)bits, width == 4u ? "i32" : "i64",
                        offsetof(turbowasm_value, as), turbowasm_mir_move_name(value_type),
                        turbowasm_mir_reg_prefix(value_type), next_reg,
                        turbowasm_mir_type_name(value_type), offsetof(turbowasm_value, as))) goto oom;
                stack[stack_size].reg = next_reg++;
                stack[stack_size++].type = value_type;
                break;
            }

            case 0x6au: case 0x6bu: case 0x6cu:
            case 0x7cu: case 0x7du: case 0x7eu:
            case 0x92u: case 0x93u: case 0x94u: case 0x95u:
            case 0xa0u: case 0xa1u: case 0xa2u: case 0xa3u: {
                const char *name = turbowasm_mir_binary_name(opcode);
                uint8_t expected = turbowasm_mir_binary_type(opcode);
                const char *prefix;
                turbowasm_mir_stack_value right;
                turbowasm_mir_stack_value left;

                if (name == NULL || expected == 0u ||
                    stack_size < 2u)
                    goto done;
                right = stack[--stack_size];
                left = stack[--stack_size];
                if (left.type != expected || right.type != expected)
                    goto done;

                prefix = turbowasm_mir_reg_prefix(expected);
                if (prefix == NULL ||
                    !turbowasm_mir_text_appendf(
                        &text, "%s %s%u, %s%u, %s%u\n",
                        name,
                        prefix, next_reg,
                        prefix, left.reg,
                        prefix, right.reg))
                    goto oom;
                stack[stack_size].reg = next_reg++;
                stack[stack_size].type = expected;
                ++stack_size;
                break;
            }

            default:
                goto done;
        }
    }

    if (!finished || text.data == NULL)
        goto done;

    MIR_scan_string(backend->mir, text.data);

    module = DLIST_TAIL(
        MIR_module_t, *MIR_get_module_list(backend->mir));
    if (module == NULL)
        goto done;

    function_item = DLIST_TAIL(MIR_item_t, module->items);
    if (function_item == NULL ||
        strcmp(
            MIR_item_name(backend->mir, function_item),
            function_name) != 0)
        goto done;

    MIR_load_module(backend->mir, module);
    MIR_link(backend->mir, MIR_set_gen_interface, NULL);

    compiled = (turbowasm_mir_compiled *)calloc(
        1u, sizeof(*compiled));
    if (compiled == NULL)
        goto oom;

    compiled->generated = MIR_gen(backend->mir, function_item);
    if (compiled->generated == NULL)
        goto done;

    compiled->result_count = type->result_count;
    compiled->calls = calls;
    compiled->simd_slot_count = next_slot;
    compiled->param_count = type->param_count;
    compiled->type = type;
    if (calls.references) {
        compiled->reference_local_count = function->local_count;
        compiled->reference_register_count = register_count;
    }

    out->impl = compiled;
    compiled = NULL;
    status = TURBOWASM_OK;
    goto done;

oom:
    status = TURBOWASM_OUT_OF_MEMORY;

done:
    free(compiled);
    free(controls);
    free(stack);
    free(text.data);
    return status;
}


static bool turbowasm_mir_simd_emit_status_guard(
    turbowasm_mir_text *text) {
    return turbowasm_mir_text_appendf(
        text, "bne jit_fail, jit_status, 0\n");
}

static bool turbowasm_mir_simd_emit_helper_header(
    turbowasm_mir_text *text,
    uint32_t module_id,
    const char *function_name) {
    return turbowasm_mir_text_appendf(
        text,
        "tw_jit_simd_m_%u: module\n"
        "tw_simd_const_p: proto i64, p:ctx, i64:slot, "
            "i64:low, i64:high\n"
        "tw_simd_splat_i64_p: proto i64, p:ctx, i64:opcode, "
            "i64:slot, i64:value\n"
        "tw_simd_splat_f32_p: proto i64, p:ctx, i64:opcode, "
            "i64:slot, f:value\n"
        "tw_simd_splat_f64_p: proto i64, p:ctx, i64:opcode, "
            "i64:slot, d:value\n"
        "tw_simd_op_p: proto i64, p:ctx, i64:opcode, "
            "i64:out_slot, i64:a_slot, i64:b_slot, "
            "i64:c_slot, i64:count\n"
        "tw_simd_reduce_p: proto i64, p:ctx, i64:opcode, "
            "i64:slot\n"
        "tw_simd_memory_p: proto i64, p:ctx, i64:opcode, i64:memory, "
            "i64:slot, i64:address, i64:offset\n"
        "tw_call_status_p: proto i64, p:ctx\n"
        "tw_checkpoint_p: proto i64, p:ctx\n"
        "import tw_jit_simd_const, tw_jit_simd_splat_i64, "
            "tw_jit_simd_splat_f32, tw_jit_simd_splat_f64, "
            "tw_jit_simd_op, tw_jit_simd_reduce, "
            "tw_jit_simd_memory, tw_jit_call_status, "
            "tw_jit_checkpoint\n"
        "export %s\n"
        "%s: func p:jit_ctx",
        module_id, function_name, function_name);
}

static turbowasm_status turbowasm_mir_compile_simd_straightline(
    turbowasm_mir_backend_context *backend,
    const turbowasm_validation_context *validation,
    uint32_t function_index,
    const turbowasm_validation_function *function,
    turbowasm_compiled_function *out) {
    const turbowasm_validation_func_type *type;
    turbowasm_mir_compiled *compiled = NULL;
    turbowasm_mir_stack_value *stack = NULL;
    turbowasm_mir_text text = {0};
    turbowasm_reader reader;
    MIR_module_t module;
    MIR_item_t function_item;
    uint32_t register_count = 0u;
    uint32_t slot_count = 0u;
    uint32_t next_reg = 0u;
    uint32_t next_slot = 0u;
    uint32_t stack_size = 0u;
    uint32_t index;
    uint8_t result_type = 0u;
    uint32_t module_id;
    char function_name[64];
    bool finished = false;
    turbowasm_status status = TURBOWASM_UNSUPPORTED;
    const char *result_name;

    if (backend == NULL || backend->mir == NULL ||
        validation == NULL || function == NULL || out == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    if (!turbowasm_mir_scan_simd_straightline(
            validation, function_index, function,
            &register_count, &slot_count, &result_type))
        return TURBOWASM_UNSUPPORTED;

    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (type == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    result_name = turbowasm_mir_type_name(result_type);
    if (result_name == NULL)
        return TURBOWASM_UNSUPPORTED;

    out->impl = NULL;
    stack = (turbowasm_mir_stack_value *)calloc(
        (size_t)function->code_size + 1u, sizeof(*stack));
    if (stack == NULL)
        return TURBOWASM_OUT_OF_MEMORY;

    module_id = backend->next_module_id++;
    if (snprintf(
            function_name, sizeof(function_name),
            "tw_jit_simd_f_%u", module_id) <= 0)
        goto done;

    if (!turbowasm_mir_simd_emit_helper_header(
            &text, module_id, function_name))
        goto oom;

    if (!turbowasm_mir_emit_argument_locals(&text, function))
        goto oom;

    /*
     * A scalar temporary may be i64/f32/f64 depending on the Wasm
     * instruction.  Declare all three MIR register views for each logical
     * scalar register index, matching the structured scalar compiler.
     */
    for (index = 0u; index < register_count + 1u; ++index) {
        if (!turbowasm_mir_text_appendf(
                &text,
                "local i64:r%u\n"
                "local f:f%u\n"
                "local d:d%u\n",
                index, index, index))
            goto oom;
    }

    if (!turbowasm_mir_text_appendf(
            &text,
            "local i64:jit_status\n"))
        goto oom;

    if (!turbowasm_mir_emit_argument_loads(&text, type))
        goto oom;

    for (index = type->param_count;
         index < function->local_count;
         ++index) {
        uint8_t local_type = function->local_types[index];
        const char *move_name =
            turbowasm_mir_move_name(local_type);
        const char *zero =
            turbowasm_mir_zero_literal(local_type);
        if (move_name == NULL || zero == NULL ||
            !turbowasm_mir_text_appendf(
                &text, "%s l%u, %s\n",
                move_name, index, zero))
            goto oom;
    }

    turbowasm_reader_init(
        &reader, function->code, function->code_size);

    while (turbowasm_reader_remaining(&reader) != 0u) {
        uint8_t opcode;

        if (!turbowasm_reader_u8(&reader, &opcode))
            goto done;

        if (!turbowasm_mir_emit_checkpoint_text(&text))
            goto oom;

        if (opcode == 0x20u) { /* local.get */
            uint32_t local_index;
            uint8_t local_type;
            const char *move_name;
            const char *prefix;

            if (!turbowasm_reader_uleb32(
                    &reader, &local_index) ||
                local_index >= function->local_count ||
                next_reg > register_count)
                goto done;

            local_type = function->local_types[local_index];
            move_name = turbowasm_mir_move_name(local_type);
            prefix = turbowasm_mir_reg_prefix(local_type);
            if (move_name == NULL || prefix == NULL ||
                !turbowasm_mir_text_appendf(
                    &text, "%s %s%u, l%u\n",
                    move_name, prefix, next_reg, local_index))
                goto oom;

            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = local_type;
            ++stack_size;
            continue;
        }

        if (opcode == 0x41u) {
            int32_t value;
            if (!turbowasm_reader_sleb32(&reader, &value) ||
                next_reg > register_count)
                goto done;
            if (!turbowasm_mir_text_appendf(
                    &text, "mov r%u, %lld\n",
                    next_reg, (long long)value))
                goto oom;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7fu;
            ++stack_size;
            continue;
        }

        if (opcode == 0x42u) {
            int64_t value;
            if (!turbowasm_reader_sleb64(&reader, &value) ||
                next_reg > register_count)
                goto done;
            if (!turbowasm_mir_text_appendf(
                    &text, "mov r%u, %lld\n",
                    next_reg, (long long)value))
                goto oom;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7eu;
            ++stack_size;
            continue;
        }

        if (opcode == 0x43u) {
            uint32_t bits;
            float value;
            if (!turbowasm_reader_u32le(&reader, &bits) ||
                next_reg > register_count)
                goto done;
            memcpy(&value, &bits, sizeof(value));
            if (!isfinite(value) ||
                !turbowasm_mir_text_appendf(
                    &text, "fmov f%u, %.*ef\n",
                    next_reg,
                    FLT_DECIMAL_DIG - 1,
                    (double)value))
                goto done;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7du;
            ++stack_size;
            continue;
        }

        if (opcode == 0x44u) {
            turbowasm_reader bytes;
            uint64_t bits = 0u;
            double value;
            if (!turbowasm_reader_slice(&reader, 8u, &bytes) ||
                next_reg > register_count)
                goto done;
            for (index = 0u; index < 8u; ++index)
                bits |= (uint64_t)bytes.cursor[index] << (8u * index);
            memcpy(&value, &bits, sizeof(value));
            if (!isfinite(value) ||
                !turbowasm_mir_text_appendf(
                    &text, "dmov d%u, %.*e\n",
                    next_reg,
                    DBL_DECIMAL_DIG - 1,
                    value))
                goto done;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7cu;
            ++stack_size;
            continue;
        }

        if (turbowasm_mir_binary_type(opcode) != 0u) {
            uint8_t expected = turbowasm_mir_binary_type(opcode);
            const char *name = turbowasm_mir_binary_name(opcode);
            const char *prefix = turbowasm_mir_reg_prefix(expected);
            turbowasm_mir_stack_value right;
            turbowasm_mir_stack_value left;

            if (name == NULL || prefix == NULL ||
                stack_size < 2u ||
                next_reg > register_count)
                goto done;

            right = stack[--stack_size];
            left = stack[--stack_size];
            if (left.type != expected || right.type != expected)
                goto done;

            if (!turbowasm_mir_text_appendf(
                    &text, "%s %s%u, %s%u, %s%u\n",
                    name,
                    prefix, next_reg,
                    prefix, left.reg,
                    prefix, right.reg))
                goto oom;

            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = expected;
            ++stack_size;
            continue;
        }

        if (opcode == 0xfdu) {
            uint32_t subopcode;
            const turbowasm_simd_exec_descriptor *descriptor;

            if (!turbowasm_reader_uleb32(&reader, &subopcode))
                goto done;

            if (subopcode == 0x0cu) { /* v128.const */
                turbowasm_reader bytes;
                uint64_t low = 0u;
                uint64_t high = 0u;
                int64_t low_signed;
                int64_t high_signed;

                if (!turbowasm_reader_slice(
                        &reader, 16u, &bytes) ||
                    next_slot >= slot_count)
                    goto done;

                for (index = 0u; index < 8u; ++index) {
                    low |= (uint64_t)bytes.cursor[index] <<
                           (8u * index);
                    high |= (uint64_t)bytes.cursor[8u + index] <<
                            (8u * index);
                }
                memcpy(&low_signed, &low, sizeof(low_signed));
                memcpy(&high_signed, &high, sizeof(high_signed));

                if (!turbowasm_mir_text_appendf(
                        &text,
                        "call tw_simd_const_p, tw_jit_simd_const, "
                        "jit_status, jit_ctx, %u, %lld, %lld\n",
                        next_slot,
                        (long long)low_signed,
                        (long long)high_signed) ||
                    !turbowasm_mir_simd_emit_status_guard(&text))
                    goto oom;

                stack[stack_size].reg = next_slot++;
                stack[stack_size].type = 0x7bu;
                ++stack_size;
                continue;
            }

            if (subopcode == 0x00u || subopcode == 0x0bu) {
                uint32_t memory_index;
                uint64_t offset;
                turbowasm_mir_stack_value address;
                turbowasm_mir_stack_value vector_value;

                if (!turbowasm_mir_read_indexed_memarg(
                        validation, &reader, &memory_index, &offset))
                    goto done;

                if (subopcode == 0x00u) {
                    if (stack_size < 1u || next_slot >= slot_count)
                        goto done;
                    address = stack[--stack_size];
                    if (address.type != turbowasm_mir_memory_type(validation, memory_index))
                        goto done;

                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_memory_p, "
                            "tw_jit_simd_memory, jit_status, "
                            "jit_ctx, 0, %u, %u, r%u, %lld\n",
                            memory_index, next_slot, address.reg,
                    (long long)(int64_t)offset) ||
                        !turbowasm_mir_simd_emit_status_guard(&text))
                        goto oom;

                    stack[stack_size].reg = next_slot++;
                    stack[stack_size].type = 0x7bu;
                    ++stack_size;
                } else {
                    if (stack_size < 2u)
                        goto done;
                    vector_value = stack[--stack_size];
                    address = stack[--stack_size];
                    if (vector_value.type != 0x7bu ||
                        address.type != turbowasm_mir_memory_type(validation, memory_index))
                        goto done;

                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_memory_p, "
                            "tw_jit_simd_memory, jit_status, "
                            "jit_ctx, 11, %u, %u, r%u, %lld\n",
                            memory_index, vector_value.reg, address.reg,
                    (long long)(int64_t)offset) ||
                        !turbowasm_mir_simd_emit_status_guard(&text))
                        goto oom;
                }
                continue;
            }

            descriptor =
                turbowasm_simd_exec_descriptor_find(subopcode);
            if (descriptor == NULL)
                goto done;

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_SPLAT) {
                uint8_t scalar_type =
                    turbowasm_mir_simd_splat_scalar_type(descriptor);
                turbowasm_mir_stack_value scalar;
                const char *prefix;

                if (stack_size < 1u || scalar_type == 0u ||
                    next_slot >= slot_count)
                    goto done;
                scalar = stack[--stack_size];
                if (scalar.type != scalar_type)
                    goto done;
                prefix = turbowasm_mir_reg_prefix(scalar_type);
                if (prefix == NULL)
                    goto done;

                if (scalar_type == 0x7du) {
                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_splat_f32_p, "
                            "tw_jit_simd_splat_f32, jit_status, "
                            "jit_ctx, %u, %u, f%u\n",
                            subopcode, next_slot, scalar.reg))
                        goto oom;
                } else if (scalar_type == 0x7cu) {
                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_splat_f64_p, "
                            "tw_jit_simd_splat_f64, jit_status, "
                            "jit_ctx, %u, %u, d%u\n",
                            subopcode, next_slot, scalar.reg))
                        goto oom;
                } else {
                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_splat_i64_p, "
                            "tw_jit_simd_splat_i64, jit_status, "
                            "jit_ctx, %u, %u, r%u\n",
                            subopcode, next_slot, scalar.reg))
                        goto oom;
                }

                if (!turbowasm_mir_simd_emit_status_guard(&text))
                    goto oom;

                stack[stack_size].reg = next_slot++;
                stack[stack_size].type = 0x7bu;
                ++stack_size;
                continue;
            }

            if (descriptor->kind == TURBOWASM_SIMD_EXEC_REDUCE) {
                turbowasm_mir_stack_value vector_value;

                if (stack_size < 1u ||
                    next_reg > register_count)
                    goto done;
                vector_value = stack[--stack_size];
                if (vector_value.type != 0x7bu)
                    goto done;

                if (!turbowasm_mir_text_appendf(
                        &text,
                        "call tw_simd_reduce_p, "
                        "tw_jit_simd_reduce, r%u, "
                        "jit_ctx, %u, %u\n"
                        "call tw_call_status_p, "
                        "tw_jit_call_status, jit_status, jit_ctx\n",
                        next_reg, subopcode, vector_value.reg) ||
                    !turbowasm_mir_simd_emit_status_guard(&text))
                    goto oom;

                stack[stack_size].reg = next_reg++;
                stack[stack_size].type = 0x7fu;
                ++stack_size;
                continue;
            }

            {
                turbowasm_mir_stack_value a = {0};
                turbowasm_mir_stack_value b = {0};
                turbowasm_mir_stack_value c = {0};
                turbowasm_mir_stack_value count = {0};
                int64_t a_slot = -1;
                int64_t b_slot = -1;
                int64_t c_slot = -1;
                uint32_t count_reg = UINT32_MAX;

                if (next_slot >= slot_count)
                    goto done;

                if (descriptor->kind ==
                        TURBOWASM_SIMD_EXEC_RELAXED) {
                    uint8_t arity =
                        turbowasm_relaxed_simd_arity(
                            descriptor->opcode);
                    if (arity == 0u || stack_size < arity)
                        goto done;
                    if (arity == 3u) {
                        c = stack[--stack_size];
                        if (c.type != 0x7bu)
                            goto done;
                        c_slot = (int64_t)c.reg;
                    }
                    if (arity >= 2u) {
                        b = stack[--stack_size];
                        if (b.type != 0x7bu)
                            goto done;
                        b_slot = (int64_t)b.reg;
                    }
                    a = stack[--stack_size];
                    if (a.type != 0x7bu)
                        goto done;
                    a_slot = (int64_t)a.reg;
                } else if (turbowasm_mir_simd_kind_unary(
                        descriptor->kind)) {
                    if (stack_size < 1u)
                        goto done;
                    a = stack[--stack_size];
                    if (a.type != 0x7bu)
                        goto done;
                    a_slot = (int64_t)a.reg;
                } else if (turbowasm_mir_simd_kind_binary(
                               descriptor->kind)) {
                    if (stack_size < 2u)
                        goto done;
                    b = stack[--stack_size];
                    a = stack[--stack_size];
                    if (a.type != 0x7bu || b.type != 0x7bu)
                        goto done;
                    a_slot = (int64_t)a.reg;
                    b_slot = (int64_t)b.reg;
                } else if (
                    descriptor->kind == TURBOWASM_SIMD_EXEC_SHIFT) {
                    if (stack_size < 2u)
                        goto done;
                    count = stack[--stack_size];
                    a = stack[--stack_size];
                    if (count.type != 0x7fu || a.type != 0x7bu)
                        goto done;
                    a_slot = (int64_t)a.reg;
                    count_reg = count.reg;
                } else if (
                    descriptor->kind == TURBOWASM_SIMD_EXEC_SELECT) {
                    if (stack_size < 3u)
                        goto done;
                    c = stack[--stack_size];
                    b = stack[--stack_size];
                    a = stack[--stack_size];
                    if (a.type != 0x7bu ||
                        b.type != 0x7bu ||
                        c.type != 0x7bu)
                        goto done;
                    a_slot = (int64_t)a.reg;
                    b_slot = (int64_t)b.reg;
                    c_slot = (int64_t)c.reg;
                } else {
                    goto done;
                }

                if (count_reg != UINT32_MAX) {
                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_op_p, tw_jit_simd_op, "
                            "jit_status, jit_ctx, %u, %u, "
                            "%lld, %lld, %lld, r%u\n",
                            subopcode, next_slot,
                            (long long)a_slot,
                            (long long)b_slot,
                            (long long)c_slot,
                            count_reg))
                        goto oom;
                } else {
                    if (!turbowasm_mir_text_appendf(
                            &text,
                            "call tw_simd_op_p, tw_jit_simd_op, "
                            "jit_status, jit_ctx, %u, %u, "
                            "%lld, %lld, %lld, 0\n",
                            subopcode, next_slot,
                            (long long)a_slot,
                            (long long)b_slot,
                            (long long)c_slot))
                        goto oom;
                }

                if (!turbowasm_mir_simd_emit_status_guard(&text))
                    goto oom;

                stack[stack_size].reg = next_slot++;
                stack[stack_size].type = 0x7bu;
                ++stack_size;
                continue;
            }
        }

        if (opcode == 0x0bu) {
            if (turbowasm_reader_remaining(&reader) != 0u ||
                stack_size != 1u || stack[0].type != result_type)
                goto done;
            if (!turbowasm_mir_emit_value_store(&text, "jit_results", 0u, result_type,
                    turbowasm_mir_reg_prefix(result_type), stack[0].reg) ||
                !turbowasm_mir_text_appendf(&text,
                    "ret\njit_fail:\nret\nendfunc\nendmodule\n"))
                goto oom;

            finished = true;
            break;
        }

        goto done;
    }

    if (!finished || text.data == NULL)
        goto done;

    MIR_scan_string(backend->mir, text.data);

    module = DLIST_TAIL(
        MIR_module_t, *MIR_get_module_list(backend->mir));
    if (module == NULL)
        goto done;

    function_item = DLIST_TAIL(MIR_item_t, module->items);
    if (function_item == NULL ||
        strcmp(
            MIR_item_name(backend->mir, function_item),
            function_name) != 0)
        goto done;

    MIR_load_module(backend->mir, module);
    MIR_link(backend->mir, MIR_set_gen_interface, NULL);

    compiled = (turbowasm_mir_compiled *)calloc(
        1u, sizeof(*compiled));
    if (compiled == NULL)
        goto oom;

    compiled->generated = MIR_gen(backend->mir, function_item);
    if (compiled->generated == NULL)
        goto done;

    compiled->result_count = type->result_count;
    compiled->param_count = type->param_count;
    compiled->simd_slot_count = slot_count;
    compiled->type = type;

    out->impl = compiled;
    compiled = NULL;
    status = TURBOWASM_OK;
    goto done;

oom:
    status = TURBOWASM_OUT_OF_MEMORY;

done:
    free(compiled);
    free(stack);
    free(text.data);
    return status;
}

static turbowasm_status turbowasm_mir_compile_function(
    void *context,
    const struct turbowasm_validation_context *validation,
    uint32_t function_index,
    const struct turbowasm_validation_function *function,
    turbowasm_compiled_function *out) {
    turbowasm_mir_backend_context *backend =
        (turbowasm_mir_backend_context *)context;
    const turbowasm_validation_func_type *type;
    turbowasm_mir_compiled *compiled = NULL;
    turbowasm_mir_stack_value *stack = NULL;
    turbowasm_mir_text text = {0};
    turbowasm_reader reader;
    MIR_module_t module;
    MIR_item_t function_item;
    uint32_t register_count = 0u;
    uint32_t next_reg = 0u;
    uint32_t stack_size = 0u;
    uint32_t index;
    uint8_t result_type = 0u;
    uint32_t module_id;
    char function_name[64];
    bool finished = false;
    turbowasm_status status = TURBOWASM_UNSUPPORTED;
    const char *result_name;

    if (backend == NULL || backend->mir == NULL ||
        validation == NULL || function == NULL || out == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    out->impl = NULL;
    type = turbowasm_validation_context_function_type(
        validation, function_index);
    if (type == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    if (!turbowasm_mir_scan_scalar_locals(
            validation, function_index, function,
            &register_count, &result_type)) {
        turbowasm_status simd_status =
            turbowasm_mir_compile_simd_straightline(
                backend, validation, function_index, function, out);
        if (simd_status != TURBOWASM_UNSUPPORTED)
            return simd_status;
        return turbowasm_mir_compile_structured_scalar(
            backend, validation, function_index, function, out);
    }

    result_name = turbowasm_mir_type_name(result_type);
    if (result_name == NULL)
        return TURBOWASM_UNSUPPORTED;

    stack = (turbowasm_mir_stack_value *)calloc(
        (size_t)function->code_size + 1u,
        sizeof(*stack));
    if (stack == NULL)
        return TURBOWASM_OUT_OF_MEMORY;

    module_id = backend->next_module_id++;
    if (snprintf(
            function_name, sizeof(function_name),
            "tw_jit_f_%u", module_id) <= 0)
        goto done;

    if (!turbowasm_mir_text_appendf(
            &text,
            "tw_jit_m_%u: module\n"
            "tw_call_i64_0_p: proto i64, p:ctx, i64:index\n"
            "tw_call_i64_1_p: proto i64, p:ctx, i64:index, i64:a0\n"
            "tw_call_i64_2_p: proto i64, p:ctx, i64:index, i64:a0, i64:a1\n"
            "tw_call_f32_0_p: proto f, p:ctx, i64:index\n"
            "tw_call_f32_1_p: proto f, p:ctx, i64:index, f:a0\n"
            "tw_call_f64_0_p: proto d, p:ctx, i64:index\n"
            "tw_call_f64_1_p: proto d, p:ctx, i64:index, d:a0\n"
            "tw_tail_0_p: proto i64, p:ctx, i64:index\n"
            "tw_tail_i64_1_p: proto i64, p:ctx, i64:index, i64:a0\n"
            "tw_tail_i64_2_p: proto i64, p:ctx, i64:index, i64:a0, i64:a1\n"
            "tw_tail_f32_1_p: proto i64, p:ctx, i64:index, f:a0\n"
            "tw_tail_f64_1_p: proto i64, p:ctx, i64:index, d:a0\n"
            "tw_call_status_p: proto i64, p:ctx\n"
            "tw_checkpoint_p: proto i64, p:ctx\n"
            "import tw_jit_call_i64_0, tw_jit_call_i64_1, "
            "tw_jit_call_i64_2, tw_jit_call_f32_0, "
            "tw_jit_call_f32_1, tw_jit_call_f64_0, "
            "tw_jit_call_f64_1, tw_jit_tail_0, "
            "tw_jit_tail_i64_1, tw_jit_tail_i64_2, "
            "tw_jit_tail_f32_1, tw_jit_tail_f64_1, "
            "tw_jit_call_status, tw_jit_checkpoint\n"
            "export %s\n"
            "%s: func p:jit_ctx",
            module_id, function_name, function_name))
        goto oom;

    if (!turbowasm_mir_emit_argument_locals(&text, function))
        goto oom;

    for (index = 0u; index < register_count; ++index) {
        if (!turbowasm_mir_text_appendf(
                &text, "local %s:r%u\n",
                result_name, index))
            goto oom;
    }

    if (!turbowasm_mir_text_appendf(
            &text,
            "local i64:jit_status\n"))
        goto oom;

    if (!turbowasm_mir_emit_argument_loads(&text, type))
        goto oom;

    for (index = type->param_count;
         index < function->local_count;
         ++index) {
        uint8_t local_type = function->local_types[index];
        const char *move_name =
            turbowasm_mir_move_name(local_type);
        const char *zero =
            local_type == 0x7du ? "0.0f" :
            local_type == 0x7cu ? "0.0" : "0";
        if (move_name == NULL ||
            !turbowasm_mir_text_appendf(
                &text, "%s l%u, %s\n",
                move_name, index, zero))
            goto oom;
    }

    turbowasm_reader_init(
        &reader, function->code, function->code_size);

    while (turbowasm_reader_remaining(&reader) != 0u) {
        uint8_t opcode;

        if (!turbowasm_reader_u8(&reader, &opcode))
            goto done;

        /*
         * Match the interpreter's #60 accounting exactly: one checkpoint
         * before every executed Wasm instruction, including the final end.
         */
        if (!turbowasm_mir_text_appendf(
                &text,
                "call tw_checkpoint_p, tw_jit_checkpoint, "
                "jit_status, jit_ctx\n"
                "bne jit_fail, jit_status, 0\n"))
            goto oom;

        if (opcode == 0x10u) {
            uint32_t callee_index;
            const turbowasm_validation_function *callee;
            const turbowasm_validation_func_type *callee_type;
            const char *proto_name = NULL;
            const char *external_name = NULL;
            uint32_t arg_index;
            uint32_t base;

            if (!turbowasm_reader_uleb32(
                    &reader, &callee_index))
                goto done;

            callee = turbowasm_validation_context_function(
                validation, callee_index);
            callee_type =
                turbowasm_validation_context_function_type(
                    validation, callee_index);
            if (callee == NULL || callee->imported ||
                !turbowasm_mir_call_signature_supported(
                    callee_type) ||
                stack_size < callee_type->param_count)
                goto done;

            base = stack_size - callee_type->param_count;
            for (arg_index = 0u;
                 arg_index < callee_type->param_count;
                 ++arg_index) {
                if (stack[base + arg_index].type !=
                    callee_type->params[arg_index])
                    goto done;
            }

            if (turbowasm_mir_integer_type(
                    callee_type->results[0])) {
                if (callee_type->param_count == 0u) {
                    proto_name = "tw_call_i64_0_p";
                    external_name = "tw_jit_call_i64_0";
                } else if (callee_type->param_count == 1u) {
                    proto_name = "tw_call_i64_1_p";
                    external_name = "tw_jit_call_i64_1";
                } else if (callee_type->param_count == 2u) {
                    proto_name = "tw_call_i64_2_p";
                    external_name = "tw_jit_call_i64_2";
                }
            } else if (callee_type->results[0] == 0x7du) {
                if (callee_type->param_count == 0u) {
                    proto_name = "tw_call_f32_0_p";
                    external_name = "tw_jit_call_f32_0";
                } else if (callee_type->param_count == 1u) {
                    proto_name = "tw_call_f32_1_p";
                    external_name = "tw_jit_call_f32_1";
                }
            } else if (callee_type->results[0] == 0x7cu) {
                if (callee_type->param_count == 0u) {
                    proto_name = "tw_call_f64_0_p";
                    external_name = "tw_jit_call_f64_0";
                } else if (callee_type->param_count == 1u) {
                    proto_name = "tw_call_f64_1_p";
                    external_name = "tw_jit_call_f64_1";
                }
            }

            if (proto_name == NULL || external_name == NULL)
                goto done;

            if (!turbowasm_mir_text_appendf(
                    &text,
                    "call %s, %s, r%u, jit_ctx, %u",
                    proto_name,
                    external_name,
                    next_reg,
                    callee_index))
                goto oom;

            for (arg_index = 0u;
                 arg_index < callee_type->param_count;
                 ++arg_index) {
                if (!turbowasm_mir_text_appendf(
                        &text, ", r%u",
                        stack[base + arg_index].reg))
                    goto oom;
            }

            if (!turbowasm_mir_text_appendf(
                    &text,
                    "\n"
                    "call tw_call_status_p, tw_jit_call_status, "
                    "jit_status, jit_ctx\n"
                    "bne jit_fail, jit_status, 0\n"))
                goto oom;

            stack_size = base;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type =
                callee_type->results[0];
            ++stack_size;
            continue;
        }

        if (opcode == 0x12u) { /* return_call */
            uint32_t callee_index;
            const turbowasm_validation_function *callee;
            const turbowasm_validation_func_type *callee_type;
            const char *proto_name = NULL;
            const char *external_name = NULL;
            uint32_t arg_index;
            uint32_t base;

            if (!turbowasm_reader_uleb32(
                    &reader, &callee_index))
                goto done;

            callee = turbowasm_validation_context_function(
                validation, callee_index);
            callee_type =
                turbowasm_validation_context_function_type(
                    validation, callee_index);
            if (callee == NULL || callee->imported ||
                !turbowasm_mir_call_signature_supported(
                    callee_type) ||
                callee_type->results[0] != result_type ||
                stack_size < callee_type->param_count ||
                turbowasm_reader_remaining(&reader) != 1u ||
                reader.cursor[0] != 0x0bu)
                goto done;

            base = stack_size - callee_type->param_count;
            for (arg_index = 0u;
                 arg_index < callee_type->param_count;
                 ++arg_index) {
                if (stack[base + arg_index].type !=
                    callee_type->params[arg_index])
                    goto done;
            }

            if (callee_type->param_count == 0u) {
                proto_name = "tw_tail_0_p";
                external_name = "tw_jit_tail_0";
            } else if (callee_type->param_count == 1u) {
                if (turbowasm_mir_integer_type(
                        callee_type->params[0])) {
                    proto_name = "tw_tail_i64_1_p";
                    external_name = "tw_jit_tail_i64_1";
                } else if (callee_type->params[0] == 0x7du) {
                    proto_name = "tw_tail_f32_1_p";
                    external_name = "tw_jit_tail_f32_1";
                } else if (callee_type->params[0] == 0x7cu) {
                    proto_name = "tw_tail_f64_1_p";
                    external_name = "tw_jit_tail_f64_1";
                }
            } else if (callee_type->param_count == 2u &&
                       turbowasm_mir_integer_type(
                           callee_type->params[0]) &&
                       turbowasm_mir_integer_type(
                           callee_type->params[1])) {
                proto_name = "tw_tail_i64_2_p";
                external_name = "tw_jit_tail_i64_2";
            }

            if (proto_name == NULL || external_name == NULL)
                goto done;

            if (!turbowasm_mir_text_appendf(
                    &text,
                    "call %s, %s, jit_status, jit_ctx, %u",
                    proto_name, external_name, callee_index))
                goto oom;

            for (arg_index = 0u;
                 arg_index < callee_type->param_count;
                 ++arg_index) {
                if (!turbowasm_mir_text_appendf(
                        &text, ", r%u",
                        stack[base + arg_index].reg))
                    goto oom;
            }

            if (!turbowasm_mir_text_appendf(
                    &text,
                    "\n"
                    "bne jit_fail, jit_status, 0\n"
                    "ret\n"
                    "jit_fail:\n"
                    "ret\n"
                    "endfunc\n"
                    "endmodule\n"))
                goto oom;

            finished = true;
            break;
        }

        if (opcode == 0x20u) {
            uint32_t local_index;
            uint8_t local_type;
            const char *move_name;
            if (!turbowasm_reader_uleb32(
                    &reader, &local_index) ||
                local_index >= function->local_count)
                goto done;
            local_type = function->local_types[local_index];
            move_name = turbowasm_mir_move_name(local_type);
            if (move_name == NULL ||
                !turbowasm_mir_text_appendf(
                    &text, "%s r%u, l%u\n",
                    move_name, next_reg, local_index))
                goto oom;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = local_type;
            ++stack_size;
            continue;
        }

        if (opcode == 0x21u || opcode == 0x22u) {
            uint32_t local_index;
            turbowasm_mir_stack_value value;
            const char *move_name;
            if (!turbowasm_reader_uleb32(
                    &reader, &local_index) ||
                local_index >= function->local_count ||
                stack_size == 0u)
                goto done;
            value = stack[stack_size - 1u];
            if (value.type != function->local_types[local_index])
                goto done;
            move_name = turbowasm_mir_move_name(value.type);
            if (move_name == NULL ||
                !turbowasm_mir_text_appendf(
                    &text, "%s l%u, r%u\n",
                    move_name, local_index, value.reg))
                goto oom;
            if (opcode == 0x21u)
                --stack_size;
            continue;
        }

        if (opcode == 0x41u) {
            int32_t value;
            if (!turbowasm_reader_sleb32(&reader, &value))
                goto done;
            if (!turbowasm_mir_text_appendf(
                    &text, "mov r%u, %lld\n",
                    next_reg, (long long)value))
                goto oom;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7fu;
            ++stack_size;
            continue;
        }

        if (opcode == 0x42u) {
            int64_t value;
            if (!turbowasm_reader_sleb64(&reader, &value))
                goto done;
            if (!turbowasm_mir_text_appendf(
                    &text, "mov r%u, %lld\n",
                    next_reg, (long long)value))
                goto oom;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7eu;
            ++stack_size;
            continue;
        }

        if (opcode == 0x43u) {
            uint32_t bits;
            float value;
            if (!turbowasm_reader_u32le(&reader, &bits))
                goto done;
            memcpy(&value, &bits, sizeof(value));
            if (!isfinite(value) ||
                !turbowasm_mir_text_appendf(
                    &text, "fmov r%u, %.*ef\n",
                    next_reg,
                    FLT_DECIMAL_DIG - 1,
                    (double)value))
                goto done;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7du;
            ++stack_size;
            continue;
        }

        if (opcode == 0x44u) {
            turbowasm_reader bytes;
            uint64_t bits = 0u;
            double value;
            if (!turbowasm_reader_slice(&reader, 8u, &bytes))
                goto done;
            for (index = 0u; index < 8u; ++index)
                bits |= (uint64_t)bytes.cursor[index] << (8u * index);
            memcpy(&value, &bits, sizeof(value));
            if (!isfinite(value) ||
                !turbowasm_mir_text_appendf(
                    &text, "dmov r%u, %.*e\n",
                    next_reg,
                    DBL_DECIMAL_DIG - 1,
                    value))
                goto done;
            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = 0x7cu;
            ++stack_size;
            continue;
        }

        if (turbowasm_mir_binary_type(opcode) != 0u) {
            const char *name = turbowasm_mir_binary_name(opcode);
            turbowasm_mir_stack_value right;
            turbowasm_mir_stack_value left;
            uint8_t expected =
                turbowasm_mir_binary_type(opcode);

            if (name == NULL || stack_size < 2u)
                goto done;

            right = stack[--stack_size];
            left = stack[--stack_size];
            if (left.type != expected || right.type != expected)
                goto done;

            if (!turbowasm_mir_text_appendf(
                    &text, "%s r%u, r%u, r%u\n",
                    name, next_reg, left.reg, right.reg))
                goto oom;

            stack[stack_size].reg = next_reg++;
            stack[stack_size].type = expected;
            ++stack_size;
            continue;
        }

        if (opcode == 0x0bu) {
            if (turbowasm_reader_remaining(&reader) != 0u ||
                stack_size != 1u ||
                stack[0].type != result_type)
                goto done;
            if (!turbowasm_mir_emit_value_store(
                    &text, "jit_results", 0u, result_type, "r", stack[0].reg) ||
                !turbowasm_mir_text_appendf(&text,
                    "ret\njit_fail:\nret\nendfunc\nendmodule\n"))
                goto oom;
            finished = true;
            break;
        }

        goto done;
    }

    if (!finished || text.data == NULL)
        goto done;

    MIR_scan_string(backend->mir, text.data);

    module = DLIST_TAIL(
        MIR_module_t, *MIR_get_module_list(backend->mir));
    if (module == NULL)
        goto done;

    function_item = DLIST_TAIL(MIR_item_t, module->items);
    if (function_item == NULL ||
        strcmp(
            MIR_item_name(backend->mir, function_item),
            function_name) != 0)
        goto done;

    MIR_load_module(backend->mir, module);
    MIR_link(backend->mir, MIR_set_gen_interface, NULL);

    compiled = (turbowasm_mir_compiled *)calloc(
        1u, sizeof(*compiled));
    if (compiled == NULL)
        goto oom;

    compiled->generated = MIR_gen(backend->mir, function_item);
    if (compiled->generated == NULL)
        goto done;

    compiled->result_count = type->result_count;
    compiled->param_count = type->param_count;
    compiled->type = type;

    out->impl = compiled;
    compiled = NULL;
    status = TURBOWASM_OK;
    goto done;

oom:
    status = TURBOWASM_OUT_OF_MEMORY;

done:
    free(compiled);
    free(stack);
    free(text.data);
    return status;
}

/* MIR_gen returns machine code, not a Clang-instrumented C function.
 * UBSan's function check reads metadata at entry[-8], which may be
 * outside the JIT code mapping. Keep ASan and all other UBSan checks. */
#if defined(__clang__)
__attribute__((no_sanitize("function")))
#endif
static turbowasm_status turbowasm_mir_invoke_compiled_inner(
    const turbowasm_compiled_function *compiled,
    turbowasm_jit_invocation_context *context,
    const turbowasm_value *arguments,
    size_t argument_count,
    turbowasm_value *results,
    size_t result_capacity,
    size_t *result_count,
    turbowasm_trap *trap) {
    const turbowasm_mir_compiled *function;
    void *generated;
    uint32_t index;
    uint64_t scratch_count;
    turbowasm_value *scratch = NULL, *call_results = NULL;
    turbowasm_value *reference_locals = NULL, *reference_registers = NULL;

    if (compiled == NULL || compiled->impl == NULL ||
        context == NULL || context->instance == NULL ||
        result_count == NULL || trap == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    *result_count = 0u;
    *trap = TURBOWASM_TRAP_NONE;
    context->call_status = TURBOWASM_OK;
    context->call_trap = TURBOWASM_TRAP_NONE;
    context->tail_call_pending = false;
    context->tail_argument_count = 0u;

    function = (const turbowasm_mir_compiled *)compiled->impl;
    if (result_capacity < function->result_count ||
        (function->result_count != 0u && results == NULL))
        return TURBOWASM_INVALID_ARGUMENT;
    if (argument_count != function->param_count ||
        (argument_count != 0u && arguments == NULL))
        return TURBOWASM_INVALID_ARGUMENT;

    for (index = 0u; index < function->param_count; ++index) {
        if (!turbowasm_value_matches_semantic(context->instance,
                &arguments[index], &function->type->param_semantics[index]))
            return TURBOWASM_TYPE_MISMATCH;
    }

    generated = function->generated;
    if (generated == NULL)
        return TURBOWASM_UNSUPPORTED;

    scratch_count = (uint64_t)function->calls.arguments + function->calls.results +
        function->reference_local_count + function->reference_register_count;
    if (scratch_count != 0u) {
        if (scratch_count > SIZE_MAX / sizeof(*scratch))
            return TURBOWASM_OUT_OF_MEMORY;
        scratch = (turbowasm_value *)turbowasm_rt_calloc((size_t)scratch_count, sizeof(*scratch));
        if (scratch == NULL)
            return TURBOWASM_OUT_OF_MEMORY;
        call_results = scratch + function->calls.arguments;
        reference_locals = call_results + function->calls.results;
        reference_registers = reference_locals + function->reference_local_count;
    }
    for (index = 0u; index < function->param_count; ++index) {
        if (function->type->params[index] == 0x7bu)
            context->simd_slots[index] = arguments[index].as.v128;
        if (turbowasm_mir_reference_type(function->type->params[index])) {
            reference_locals[index] = arguments[index];
            if (reference_locals[index].kind == TURBOWASM_VALUE_FUNCREF &&
                !reference_locals[index].as.funcref.is_null &&
                reference_locals[index].as.funcref.owner == NULL) {
                const turbowasm_module_impl *module = turbowasm_module_impl_get(context->instance->module);
                if (reference_locals[index].as.funcref.function_index >= module->validation.function_count) {
                    turbowasm_rt_free(scratch);
                    return TURBOWASM_INVALID_ARGUMENT;
                }
                reference_locals[index].as.funcref.owner = context->instance;
            }
        }
    }
    context->native_values = scratch;
    context->native_value_count = (size_t)scratch_count;
    {
        void (*entry)(turbowasm_jit_invocation_context *,
                      const turbowasm_value *, turbowasm_value *,
                      turbowasm_value *, turbowasm_value *,
                      turbowasm_value *, turbowasm_value *);
        _Static_assert(sizeof(entry) == sizeof(generated),
                       "MIR generated entry pointer size mismatch");
        memcpy(&entry, &generated, sizeof(entry));
        entry(context, arguments, results, scratch, call_results,
            reference_locals, reference_registers);
    }
    if (context->call_status == TURBOWASM_OK && !context->tail_call_pending)
        context->result_count = function->result_count;
    context->native_values = NULL;
    context->native_value_count = 0u;
    turbowasm_rt_free(scratch);
    if (context->call_status != TURBOWASM_OK) {
        *trap = context->call_trap;
        return context->call_status;
    }
    if (!context->tail_call_pending)
        *result_count = function->result_count;
    return TURBOWASM_OK;
}


static turbowasm_status turbowasm_mir_invoke_compiled(
    const turbowasm_compiled_function *compiled,
    turbowasm_jit_invocation_context *context,
    const turbowasm_value *arguments,
    size_t argument_count,
    turbowasm_value *results,
    size_t result_capacity,
    size_t *result_count,
    turbowasm_trap *trap) {
    const turbowasm_mir_compiled *function;
    turbowasm_v128 *saved_slots;
    uint32_t saved_count;
    turbowasm_v128 *slots = NULL;
    turbowasm_status status;

    if (compiled == NULL || compiled->impl == NULL ||
        context == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    function = (const turbowasm_mir_compiled *)compiled->impl;
    saved_slots = context->simd_slots;
    saved_count = context->simd_slot_count;

    if (function->simd_slot_count != 0u) {
        if ((uint64_t)function->simd_slot_count *
                sizeof(*slots) > (uint64_t)SIZE_MAX)
            return TURBOWASM_OUT_OF_MEMORY;
        slots = (turbowasm_v128 *)turbowasm_rt_calloc(
            (size_t)function->simd_slot_count,
            sizeof(*slots));
        if (slots == NULL)
            return TURBOWASM_OUT_OF_MEMORY;
    }

    context->simd_slots = slots;
    context->simd_slot_count = function->simd_slot_count;

    status = turbowasm_mir_invoke_compiled_inner(
        compiled, context,
        arguments, argument_count,
        results, result_capacity,
        result_count, trap);

    context->simd_slots = saved_slots;
    context->simd_slot_count = saved_count;
    turbowasm_rt_free(slots);
    return status;
}

static void turbowasm_mir_destroy_function(
    void *context,
    turbowasm_compiled_function *compiled) {
    (void)context;
    if (compiled == NULL)
        return;
    free(compiled->impl);
    compiled->impl = NULL;
}


static bool turbowasm_mir_register_call_externals(
    turbowasm_mir_backend_context *backend) {
    void *address = NULL;

    if (backend == NULL || backend->mir == NULL)
        return false;

    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, const uint8_t *, int64_t,
            const turbowasm_value *, int64_t, turbowasm_value *) = turbowasm_jit_simd_instruction;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_simd_instruction", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t,
            const turbowasm_value *, turbowasm_value *) = turbowasm_jit_numeric;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_numeric", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t,
            const turbowasm_value *) = turbowasm_jit_simd_value_load;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_simd_value_load", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t,
            turbowasm_value *) = turbowasm_jit_simd_value_store;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_simd_value_store", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t, int64_t,
            const turbowasm_value *, turbowasm_value *) = turbowasm_jit_indirect_call;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_indirect", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t,
            const turbowasm_value *) = turbowasm_mir_tail_values;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_jit_tail_values", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t,
            const turbowasm_value *, turbowasm_value *) = turbowasm_mir_call_values;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_jit_call_values", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t) = turbowasm_mir_call_i64_0;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_i64_0", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t,
            int64_t) = turbowasm_mir_call_i64_1;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_i64_1", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t,
            int64_t,
            int64_t) = turbowasm_mir_call_i64_2;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_i64_2", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t,
            turbowasm_value *, const turbowasm_value *, const turbowasm_value *) = turbowasm_jit_reference;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_reference", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, const uint8_t *, int64_t,
            const turbowasm_value *, int64_t, turbowasm_value *) = turbowasm_jit_gc;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_gc", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t,
            turbowasm_value *, int64_t) = turbowasm_jit_throw;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_throw", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, const turbowasm_validation_catch *,
            turbowasm_value *, int64_t) = turbowasm_jit_catch;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_catch", address);
    }
    {
        float (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t) = turbowasm_mir_call_f32_0;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_f32_0", address);
    }
    {
        float (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t,
            float) = turbowasm_mir_call_f32_1;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_f32_1", address);
    }
    {
        double (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t) = turbowasm_mir_call_f64_0;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_f64_0", address);
    }
    {
        double (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t,
            double) = turbowasm_mir_call_f64_1;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_f64_1", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *) =
                turbowasm_mir_call_status;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_call_status", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *) =
                turbowasm_mir_checkpoint;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_checkpoint", address);
    }

    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t) = turbowasm_mir_tail_0;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_tail_0", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t) =
                turbowasm_mir_tail_i64_1;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_tail_i64_1", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t) =
                turbowasm_mir_tail_i64_2;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_tail_i64_2", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, float) =
                turbowasm_mir_tail_f32_1;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_tail_f32_1", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, double) =
                turbowasm_mir_tail_f64_1;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_tail_f64_1", address);
    }

    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t) =
                turbowasm_jit_simd_const;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_const", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t) =
                turbowasm_jit_simd_copy;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_copy", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t) =
                turbowasm_jit_simd_splat_i64;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_splat_i64", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, float) =
                turbowasm_jit_simd_splat_f32;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_splat_f32", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, double) =
                turbowasm_jit_simd_splat_f64;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_splat_f64", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t, int64_t,
            int64_t, int64_t) =
                turbowasm_jit_simd_op;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_op", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t) =
                turbowasm_jit_simd_reduce;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_reduce", address);
    }
    {
        int64_t (*fn)(
            turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t, int64_t, int64_t) =
                turbowasm_jit_simd_memory;
        _Static_assert(sizeof(fn) == sizeof(address),
                       "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(
            backend->mir, "tw_jit_simd_memory", address);
    }
    {
        int64_t (*fn)(turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t) =
            turbowasm_jit_memory;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_memory", address);
    }

    {
        int64_t (*fn)(turbowasm_jit_invocation_context *,
            int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, turbowasm_value *) = turbowasm_jit_table;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_table", address);
    }

    {
        float (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t, int64_t) =
            turbowasm_jit_memory_load_f32;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_memory_load_f32", address);
    }

    {
        double (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t, int64_t) =
            turbowasm_jit_memory_load_f64;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_memory_load_f64", address);
    }

    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t, int64_t, float) =
            turbowasm_jit_memory_store_f32;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_memory_store_f32", address);
    }

    {
        int64_t (*fn)(turbowasm_jit_invocation_context *, int64_t, int64_t, int64_t, double) =
            turbowasm_jit_memory_store_f64;
        _Static_assert(sizeof(fn) == sizeof(address), "MIR external pointer size mismatch");
        memcpy(&address, &fn, sizeof(address));
        MIR_load_external(backend->mir, "tw_memory_store_f64", address);
    }


    return true;
}

static void turbowasm_mir_destroy_backend(void *context) {
    turbowasm_mir_backend_context *backend =
        (turbowasm_mir_backend_context *)context;

    if (backend == NULL)
        return;

    if (backend->mir != NULL) {
        MIR_gen_finish(backend->mir);
        MIR_finish(backend->mir);
    }

    free(backend);
}

turbowasm_status turbowasm_mir_backend_create(
    turbowasm_jit_backend *out_backend) {
    turbowasm_mir_backend_context *context;

    if (out_backend == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    memset(out_backend, 0, sizeof(*out_backend));

    context = (turbowasm_mir_backend_context *)calloc(
        1u, sizeof(*context));
    if (context == NULL)
        return TURBOWASM_OUT_OF_MEMORY;

    context->mir = MIR_init();
    if (context->mir == NULL) {
        free(context);
        return TURBOWASM_OUT_OF_MEMORY;
    }

    MIR_gen_init(context->mir);
    MIR_gen_set_optimize_level(context->mir, 0u);
    MIR_set_code_limit(
        context->mir,
        (size_t)TURBOWASM_MIR_CODE_MEMORY_LIMIT);

    if (!turbowasm_mir_register_call_externals(context)) {
        MIR_gen_finish(context->mir);
        MIR_finish(context->mir);
        free(context);
        return TURBOWASM_UNSUPPORTED;
    }

    out_backend->context = context;
    out_backend->supports_execution_control = true;
    out_backend->supports_resumable_execution = true;
    out_backend->is_function_eligible =
        turbowasm_mir_is_function_eligible;
    out_backend->compile_function =
        turbowasm_mir_compile_function;
    out_backend->invoke =
        turbowasm_mir_invoke_compiled;
    out_backend->destroy_function =
        turbowasm_mir_destroy_function;
    out_backend->destroy_backend =
        turbowasm_mir_destroy_backend;

    return TURBOWASM_OK;
}

size_t turbowasm_mir_backend_code_memory_limit(
    const turbowasm_jit_backend *backend) {
    return backend == NULL || backend->context == NULL
        ? 0u
        : (size_t)TURBOWASM_MIR_CODE_MEMORY_LIMIT;
}

size_t turbowasm_mir_backend_code_memory_used(
    const turbowasm_jit_backend *backend) {
    const turbowasm_mir_backend_context *context;

    if (backend == NULL || backend->context == NULL)
        return 0u;

    context =
        (const turbowasm_mir_backend_context *)backend->context;
    if (context->mir == NULL)
        return 0u;

    return MIR_get_code_mapped_size(context->mir);
}

/* The constant smoke entry has the same generated-code ABI boundary. */
#if defined(__clang__)
__attribute__((no_sanitize("function")))
#endif
turbowasm_status turbowasm_mir_backend_smoke_constant(
    turbowasm_jit_backend *backend,
    int64_t expected) {
    turbowasm_mir_backend_context *context;
    MIR_module_t module;
    MIR_item_t function;
    void *generated;
    int64_t (*entry)(void);
    int64_t result;
    char program[256];

    if (backend == NULL || backend->context == NULL)
        return TURBOWASM_INVALID_ARGUMENT;

    context = (turbowasm_mir_backend_context *)backend->context;

    if (snprintf(
            program, sizeof(program),
            "m_smoke: module\n"
            "export smoke\n"
            "smoke: func i64\n"
            "local i64:r\n"
            "mov r, %lld\n"
            "ret r\n"
            "endfunc\n"
            "endmodule\n",
            (long long)expected) <= 0)
        return TURBOWASM_INVALID_ARGUMENT;

    MIR_scan_string(context->mir, program);

    module = DLIST_TAIL(
        MIR_module_t, *MIR_get_module_list(context->mir));
    if (module == NULL)
        return TURBOWASM_UNSUPPORTED;

    function = DLIST_TAIL(MIR_item_t, module->items);
    if (function == NULL ||
        strcmp(MIR_item_name(context->mir, function), "smoke") != 0)
        return TURBOWASM_UNSUPPORTED;

    MIR_load_module(context->mir, module);
    MIR_link(context->mir, MIR_set_gen_interface, NULL);

    generated = MIR_gen(context->mir, function);
    if (generated == NULL)
        return TURBOWASM_UNSUPPORTED;

    _Static_assert(
        sizeof(entry) == sizeof(generated),
        "MIR generated entry pointer size mismatch");
    memcpy(&entry, &generated, sizeof(entry));
    result = entry();

    return result == expected
        ? TURBOWASM_OK
        : TURBOWASM_UNSUPPORTED;
}
