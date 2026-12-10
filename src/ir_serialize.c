/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ir_serialize.h"
#include "ir_validate.h"
#define IR_FORMAT_VERSION 1u
#define IR_FORMAT_NULL_STRING UINT32_MAX
typedef struct {
    unsigned char *data;
    size_t length;
    size_t capacity;
    IrSerializeStatus status;
} Writer;
static void writer_bytes(Writer *writer, const void *bytes, size_t count){
    if (writer->status != IR_SER_OK)
        return;
    if (count > SIZE_MAX - writer->length - 1){
        writer->status = IR_SER_OUT_OF_MEMORY;
        return;
    }
    if (writer->length + count + 1 > writer->capacity){
        size_t capacity = writer->capacity ? writer->capacity : 256;
        while (capacity < writer->length + count + 1){
            if (capacity > SIZE_MAX / 2){
                capacity = writer->length + count + 1;
                break;
            }
            capacity *= 2;
        }
        unsigned char *next = realloc(writer->data, capacity);
        if (!next){
            writer->status = IR_SER_OUT_OF_MEMORY;
            return;
        }
        writer->data = next;
        writer->capacity = capacity;
    }
    memcpy(writer->data + writer->length, bytes, count);
    writer->length += count;
}
static void writer_u8(Writer *writer, unsigned char value){
    writer_bytes(writer, &value, 1);
}
static void writer_u32(Writer *writer, uint32_t value){
    unsigned char bytes[4];
    bytes[0] = (unsigned char)(value & 0xFFu);
    bytes[1] = (unsigned char)((value >> 8) & 0xFFu);
    bytes[2] = (unsigned char)((value >> 16) & 0xFFu);
    bytes[3] = (unsigned char)((value >> 24) & 0xFFu);
    writer_bytes(writer, bytes, sizeof(bytes));
}
static void writer_i32(Writer *writer, int32_t value){
    writer_u32(writer, (uint32_t)value);
}
static void writer_u64(Writer *writer, uint64_t value){
    unsigned char bytes[8];
    for (int i = 0; i < 8; i++)
        bytes[i] = (unsigned char)((value >> (8 * i)) & 0xFFu);
    writer_bytes(writer, bytes, sizeof(bytes));
}
static void writer_double(Writer *writer, double value){
    uint64_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    writer_u64(writer, bits);
}
static void writer_count(Writer *writer, size_t count){
    if (count > UINT32_MAX){
        writer->status = IR_SER_INVALID_MODULE;
        return;
    }
    writer_u32(writer, (uint32_t)count);
}
static void writer_location(Writer *writer, size_t value){
    if (value > UINT32_MAX){
        writer->status = IR_SER_INVALID_MODULE;
        return;
    }
    writer_u32(writer, (uint32_t)value);
}
static void writer_string(Writer *writer, const char *text){
    if (!text){
        writer_u32(writer, IR_FORMAT_NULL_STRING);
        return;
    }
    size_t length = strlen(text);
    if (length >= IR_FORMAT_NULL_STRING){
        writer->status = IR_SER_INVALID_MODULE;
        return;
    }
    writer_u32(writer, (uint32_t)length);
    writer_bytes(writer, text, length);
}
static void writer_instruction(Writer *writer, const IrInstruction *instruction){
    writer_u8(writer, (unsigned char)instruction->op);
    writer_location(writer, instruction->line);
    writer_location(writer, instruction->column);
    writer_i32(writer, instruction->destination);
    writer_i32(writer, instruction->source1);
    writer_i32(writer, instruction->source2);
    writer_i32(writer, instruction->label);
    writer_i32(writer, instruction->variable_id);
    writer_i32(writer, instruction->function_id);
    writer_double(writer, instruction->constant_value);
    writer_i32(writer, instruction->unary_op);
    writer_i32(writer, instruction->binary_op);
    writer_string(writer, instruction->name);
    writer_count(writer, instruction->argument_count);
    if (writer->status != IR_SER_OK)
        return;
    for (size_t i = 0; i < instruction->argument_count; i++)
        writer_i32(writer, instruction->arguments[i]);
}
static void writer_function(Writer *writer, const IrFunction *function){
    writer_i32(writer, function->id);
    writer_i32(writer, function->lexical_parent_id);
    writer_string(writer, function->name);
    writer_count(writer, function->parameter_count);
    if (writer->status != IR_SER_OK)
        return;
    for (size_t i = 0; i < function->parameter_count; i++){
        writer_string(writer, function->parameters[i]);
        writer_i32(writer, function->parameter_ids[i]);
    }
    writer_count(writer, function->capture_count);
    if (writer->status != IR_SER_OK)
        return;
    for (size_t i = 0; i < function->capture_count; i++){
        writer_i32(writer, function->captures[i].local_id);
        writer_i32(writer, function->captures[i].function_id);
        writer_i32(writer, function->captures[i].variable_id);
    }
    writer_count(writer, function->instruction_count);
    if (writer->status != IR_SER_OK)
        return;
    for (size_t i = 0; i < function->instruction_count; i++)
        writer_instruction(writer, &function->instructions[i]);
}
IrSerializeStatus ir_serialize(const IrModule *module, unsigned char **out_data, size_t *out_size){
    if (out_data)
        *out_data = NULL;
    if (out_size)
        *out_size = 0;
    if (!module || !out_data || !out_size)
        return IR_SER_INVALID_MODULE;
    IrValidateStatus validated = ir_validate(module);
    if (validated == IR_VALID_OUT_OF_MEMORY)
        return IR_SER_OUT_OF_MEMORY;
    if (validated != IR_VALID_OK)
        return IR_SER_INVALID_MODULE;
    Writer writer;
    memset(&writer, 0, sizeof(writer));
    writer.status = IR_SER_OK;
    writer_bytes(&writer, "SYMI", 4);
    writer_u32(&writer, IR_FORMAT_VERSION);
    writer_count(&writer, module->function_count);
    for (size_t i = 0; writer.status == IR_SER_OK && i < module->function_count; i++)
        writer_function(&writer, &module->functions[i]);
    if (writer.status != IR_SER_OK){
        free(writer.data);
        return writer.status;
    }
    *out_data = writer.data;
    *out_size = writer.length;
    return IR_SER_OK;
}
void ir_serialize_free(unsigned char *data){
    free(data);
}
IrSerializeStatus ir_deserialize(const unsigned char *data, size_t size, IrModule **out_module){
    (void)data;
    (void)size;
    if (out_module)
        *out_module = NULL;
    return IR_SER_INVALID_DATA;
}
const char *ir_serialize_status_string(IrSerializeStatus status){
    switch (status){
    case IR_SER_OK: return "ok";
    case IR_SER_INVALID_MODULE: return "invalid module";
    case IR_SER_INVALID_BUFFER: return "invalid buffer";
    case IR_SER_UNSUPPORTED_VERSION: return "unsupported version";
    case IR_SER_INVALID_DATA: return "invalid data";
    case IR_SER_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
