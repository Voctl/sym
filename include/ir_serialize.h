/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef IR_SERIALIZE_H
#define IR_SERIALIZE_H
#include <stddef.h>
#include "ir.h"
/*
 * Deterministic binary serialization (format version 1, little-endian).
 * ir_serialize validates the module first and returns an owned buffer
 * (release with ir_serialize_free). ir_deserialize validates the
 * decoded module with ir_validate before returning it; the caller owns
 * the result and releases it with ir_module_free.
 */
typedef enum {
    IR_SER_OK,
    IR_SER_INVALID_MODULE,
    IR_SER_INVALID_BUFFER,
    IR_SER_UNSUPPORTED_VERSION,
    IR_SER_INVALID_DATA,
    IR_SER_OUT_OF_MEMORY
} IrSerializeStatus;
IrSerializeStatus ir_serialize(const IrModule *module, unsigned char **out_data, size_t *out_size);
void ir_serialize_free(unsigned char *data);
IrSerializeStatus ir_deserialize(const unsigned char *data, size_t size, IrModule **out_module);
const char *ir_serialize_status_string(IrSerializeStatus status);
#endif
