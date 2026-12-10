/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef SYM_DRIVER_H
#define SYM_DRIVER_H
/*
 * Native compiler driver: a thin orchestration layer over the
 * existing frontend, IR, MIR, allocation, selection, ABI, emitter,
 * ELF writer and runtime stages. Each stage reports structured
 * errors through SymDriverDiagnostic; nothing is printed by the
 * library. The CLI entry point is sym_driver_main.
 */
typedef enum {
    SYM_STAGE_NONE,
    SYM_STAGE_LOAD,
    SYM_STAGE_PARSE,
    SYM_STAGE_SEMANTIC,
    SYM_STAGE_TYPECHECK,
    SYM_STAGE_IR_LOWER,
    SYM_STAGE_IR_VALIDATE,
    SYM_STAGE_IR_OPTIMIZE,
    SYM_STAGE_MIR_LOWER,
    SYM_STAGE_MIR_VALIDATE,
    SYM_STAGE_ALLOCATE,
    SYM_STAGE_REWRITE,
    SYM_STAGE_SELECT,
    SYM_STAGE_FRAME,
    SYM_STAGE_ABI,
    SYM_STAGE_MACHINE_VALIDATE,
    SYM_STAGE_EMIT,
    SYM_STAGE_ELF,
    SYM_STAGE_LINK,
    SYM_STAGE_USAGE
} SymStage;
typedef enum {
    SYM_DRIVER_OK,
    SYM_DRIVER_INVALID_OPTIONS,
    SYM_DRIVER_IO_ERROR,
    SYM_DRIVER_PARSE_ERROR,
    SYM_DRIVER_SEMANTIC_ERROR,
    SYM_DRIVER_TYPECHECK_ERROR,
    SYM_DRIVER_IR_LOWER_FAILED,
    SYM_DRIVER_IR_VALIDATE_FAILED,
    SYM_DRIVER_IR_OPTIMIZE_FAILED,
    SYM_DRIVER_MIR_LOWER_FAILED,
    SYM_DRIVER_MIR_VALIDATE_FAILED,
    SYM_DRIVER_ALLOCATE_FAILED,
    SYM_DRIVER_REWRITE_FAILED,
    SYM_DRIVER_SELECT_FAILED,
    SYM_DRIVER_FRAME_FAILED,
    SYM_DRIVER_ABI_FAILED,
    SYM_DRIVER_MACHINE_VALIDATE_FAILED,
    SYM_DRIVER_EMIT_FAILED,
    SYM_DRIVER_ELF_FAILED,
    SYM_DRIVER_LINK_FAILED,
    SYM_DRIVER_OUT_OF_MEMORY
} SymDriverStatus;
typedef struct {
    int optimize;
    int object_only;
    const char *input_path;
    const char *output_path;
    const char *executable_path;
    const char *runtime_lib;
    const char *dump_mir_path;
    const char *dump_machine_path;
    const char *dump_code_path;
    const char *extern_args;
} SymDriverOptions;
typedef struct {
    SymStage stage;
    SymDriverStatus status;
    const char *message;
    size_t line;
    size_t column;
} SymDriverDiagnostic;
SymDriverStatus sym_driver_compile(const SymDriverOptions *options, SymDriverDiagnostic *diagnostic);
int sym_driver_should_handle(int argc, char **argv);
int sym_driver_main(int argc, char **argv);
const char *sym_driver_stage_string(SymStage stage);
const char *sym_driver_status_string(SymDriverStatus status);
#endif
