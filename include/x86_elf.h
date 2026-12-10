/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef X86_ELF_H
#define X86_ELF_H
#include <stddef.h>
#include <stdint.h>
#include "x86_emit.h"
#include "x86_mir.h"
/*
 * ELF64 ET_REL writer for emitted x86-64 machine code (little-endian,
 * System V). Sections are emitted in a fixed order (.text, .rodata,
 * .rela.text, .symtab, .strtab, .shstrtab, .note.GNU-stack) with
 * explicit little-endian serialization and overflow-checked layout.
 * The writer never invokes an external assembler; the input emitted
 * module and machine module are only read.
 */
typedef enum {
    X86_ELF_OK,
    X86_ELF_INVALID_MODULE,
    X86_ELF_INVALID_RELOCATION,
    X86_ELF_INVALID_OBJECT,
    X86_ELF_OVERFLOW,
    X86_ELF_OUT_OF_MEMORY
} X86ElfStatus;
X86ElfStatus x86_elf_write(const X86EmittedModule *emitted, const X86MachineModule *machine, uint8_t **out_data, size_t *out_size);
/* As x86_elf_write, but the machine function named "main" is exported
 * under entry_name instead (used when linking a C shim main). */
X86ElfStatus x86_elf_write_as(const X86EmittedModule *emitted, const X86MachineModule *machine, const char *entry_name, uint8_t **out_data, size_t *out_size);
X86ElfStatus x86_elf_validate(const uint8_t *data, size_t size);
void x86_elf_free(uint8_t *data);
const char *x86_elf_status_string(X86ElfStatus status);
#endif
