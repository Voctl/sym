# sym IR Specification

This document describes the intermediate representation (IR) as implemented
by the current `sym` code base (`include/ir.h`, `src/ir.c`,
`src/ir_lower.c`, `src/ir_validate.c`, `src/ir_interpreter.c`,
`src/ir_cfg.c`, `src/ir_opt.c`). Where the implementation is ambiguous,
the ambiguity is stated explicitly instead of resolved by fiat.

The key words **must**, **must not**, and **undefined** are normative for
producers (the lowerer) and consumers (validator, interpreter, optimizer,
CFG builder) of IR modules.

## 1. Module and function structure

An `IrModule` is an ordered list of `IrFunction` records. There is no
separate entry-point field: the interpreter starts at the function whose
name is `main`. The lowerer always emits `main` first (function id 0).

Each `IrFunction` contains:

| Field | Meaning |
|---|---|
| `id` | Unique function id within the module (see §2). |
| `lexical_parent_id` | Id of the lexically enclosing function, or `-1` for `main`. Descriptive metadata; see §7. |
| `name` | Debug name. Not used for runtime resolution of user calls. |
| `parameters[]` / `parameter_count` | Parameter names (debug metadata). |
| `parameter_ids[]` | Variable id bound to each parameter, in order. |
| `captures[]` / `capture_count` | Capture descriptors (see §7). |
| `instructions[]` / `instruction_count` | The flat instruction array. |

Function declarations are **not** instructions in the enclosing function:
the lowerer lifts every declaration — including nested ones — into its own
module-level `IrFunction` and emits nothing at the declaration site.
Calling a function is therefore possible (in the IR) before its
declaration statement in program order; see the hoisting note in §12.

## 2. Identity namespaces

Four independent id spaces exist, all scoped **per function** unless
stated otherwise:

- **Function ids** are unique within the module. They are allocated by
  the lowerer from a shared counter starting at 0 for `main`.
  Duplicate ids are rejected by the validator; duplicate *names* are
  legal.
- **Variable ids** identify bindings within one function. Parameters
  allocate the first ids (in declaration order); locals allocate in
  lowering-encounter order; captures allocate from the same counter in
  the capturing function. The same numeric id in two functions denotes
  unrelated bindings.
- **Temporary ids** (`%N`) are per-function computation slots. Apart
  from the result slot (§3), lowerer-emitted ids are written once per
  definition on any given path; the validator nevertheless permits a
  temp to be defined on multiple paths (e.g. both arms of a branch).
- **Label ids** are per-function jump targets, allocated sequentially.

Ids may be sparse in hand-built IR. Consumers must not assume density;
the validator and interpreter compress ids before allocating storage.

## 3. Temporaries and the result slot `%0`

Every function produced by the lowerer begins with `%0 = const 0`, and
`%0` is a **mutable result slot** (the single deliberate exception to
single-definition temps):

- Entering any block re-initializes it with `%0 = const 0`, mirroring
  the evaluator's block-result rule.
- Expression and assignment statements copy their value into it
  (`%0 = mov %t`); `let` and function declarations do not.
- An `if` without `else` writes `%0 = const 0` on its false path.
- A `while` writes `%0 = const 0` before its condition label, so the
  zero-iteration result is 0.
- The implicit return at the end of a function returns `%0`.
- Explicit `return` instructions return their own source temp and do
  not read `%0`.

Consumers must therefore treat `%0` as an ordinary mutable local slot,
not as an SSA value.
