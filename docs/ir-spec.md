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

## 4. Instruction set

| Opcode | Operands (fields) | Defines temp | Can fail at runtime |
|---|---|---|---|
| `IR_CONST` | `destination`, `constant_value` | yes | no |
| `IR_MOV` | `destination`, `source1` | yes | no |
| `IR_LOAD` | `destination`, `variable_id`, `name` | yes | undefined binding (see §9) |
| `IR_STORE` | `variable_id`, `source1`, `name` | no | undefined binding |
| `IR_DECLARE` | `variable_id`, `source1`, `name` | no | no (creates binding) |
| `IR_UNARY` | `destination`, `source1`, `unary_op` | yes | no |
| `IR_BINARY` | `destination`, `source1`, `source2`, `binary_op` | yes | yes (see §4.7) |
| `IR_CALL` | `destination`, `function_id`, `name`, `arguments[]` | yes | yes |
| `IR_LABEL` | `label` | no | no |
| `IR_JUMP` | `label` | no | no |
| `IR_BRANCH` | `source1`, `label` | no | no |
| `IR_RETURN` | `source1` | no | no |

Unused operand fields for an opcode must be ignored by consumers; the
lowerer writes `-1` into them. `name` is debug metadata on every opcode
that carries it and is required to be non-empty by the validator.

Elimination/reordering safety is per-opcode below. Unless stated, an
instruction may be moved only within straight-line code where the
operands it reads are not redefined in between.

### 4.1 `CONST` — `%d = const C`

Sets temp `destination` to the double `constant_value`. No side
effects; never fails. Freely eliminable if its result is unused (it is
pure), subject to the result-slot rule in §10.

### 4.2 `MOV` — `%d = mov %s`

Copies temp `source1` into `destination`. No side effects; never fails.
Eliminable when the destination is unused — except `MOV` into `%0`,
which the optimizer conservatively preserves (see §10).

### 4.3 `LOAD` — `%d = load name#vid`

Reads variable binding `variable_id` (the `name` is debug only) into
`destination`. Fails the whole interpretation with
`UNDEFINED_VARIABLE` if the binding is not defined on the executed path
(the validator normally rejects such IR earlier). No side effects.
Eliminable only under the same definedness guarantee.

### 4.4 `STORE` — `store name#vid, %s`

Writes temp `source1` into the **existing** binding `variable_id`;
fails with `UNDEFINED_VARIABLE` if it is not defined on this path.
This is an observable side effect: `STORE` must never be eliminated,
and value-producing statements that store must not be reordered across
other stores to the same binding.

### 4.5 `DECLARE` — `declare name#vid, %s`

Creates (or, only in hand-built IR, re-initializes) binding
`variable_id` with the value of temp `source1`; marks it defined.
Observable for later loads/stores and for captures: never eliminate.
Duplicate `DECLARE`s of one id in a function are rejected by the
validator, so a binding is created at most once statically even though
a loop may execute the same `DECLARE` repeatedly (re-initializing the
same slot each iteration).

### 4.6 `UNARY` — `%d = op %s`

`+x` is identity (the lowerer emits no instruction for unary plus),
`-x` negates, `!x` yields `1.0` if `x == 0.0` else `0.0` (`-0.0`
compares equal to `0.0`). No side effects; cannot fail for finite
inputs, and all runtime values are finite (§8). Eliminable if unused.

### 4.7 `BINARY` — `%d = op %a, %b`

Arithmetic (`+ - * / ^`): IEEE double arithmetic. Division by zero
(including `-0.0` divisors) is a runtime error, as is any non-finite
result (overflow, `pow` domain/range errors). Comparisons yield
`1.0`/`0.0` and cannot fail. Logical `&&`/`||` yield normalized
`1.0`/`0.0`. The lowerer nevertheless implements `&&`/`||` with
branches (§5); a direct `IR_BINARY` logical instruction is only
produced on the evaluated-right path and by hand-built IR.

Elimination: only comparison/logical ops and operations on known
constants whose folded result is finite are treated as removable by
the optimizer; arithmetic that could overflow or divide by zero is
kept (§10).

### 4.8 `CALL` — `%d = call target(args...)`

Operand evaluation order is the order of `arguments[]` (temps already
computed by preceding instructions). Two disjoint call kinds exist:

- **User call** (`function_id >= 0`): the `name` field is debug
  metadata only. The interpreter executes exactly the function with
  that id, binding `parameter_ids[i]` to argument `i`. Argument count
  must equal the parameter count, else `INVALID_ARGUMENT_COUNT`.
- **Builtin call** (`function_id == -1`): dispatched by `name` through
  the shared builtin table (`pow` takes 2 arguments, every other
  builtin takes 1). The lowerer chooses this form by name at lowering
  time (builtin names shadow user functions, matching the evaluator).

Side effects: arbitrary (callee may store to captured bindings, call
builtins, fail). `CALL` must never be eliminated or reordered by
consumers that cannot prove purity; the optimizer never removes calls.
A missing user target is a validation error, not a runtime one (§9).

### 4.9 `LABEL` — `L<id>:`

A no-op marker and potential jump target. Label ids are unique per
function. Execution falls through.

### 4.10 `JUMP` — `jump L<id>`

Transfers control to the instruction carrying that label, which begins
a new basic block. No fall-through.

### 4.11 `BRANCH` — `branch %t, L<id>`

Transfers to the label if temp `source1` is nonzero (`-0.0` is false),
otherwise falls through to the next instruction. There is no
branch-if-false opcode; the lowerer swaps targets instead.

### 4.12 `RETURN` — `return %t`

Ends the current invocation with temp `source1` as its value. No
instruction after a `RETURN` on the same path executes. A `RETURN`
in the middle of a function is legal; the implicit final
`return %0` emitted by the lowerer is then unreachable (see §5).

## 5. Control flow and basic blocks

Basic-block leaders are: the first instruction, every `LABEL`, and the
instruction after a `JUMP`/`BRANCH`/`RETURN`. A block ends at its
terminator or just before the next leader. Edges:

- `RETURN` — no successors.
- `JUMP` — the block beginning at its label.
- `BRANCH` — its label's block **and** the fall-through block.
- Anything else — the next block (fall-through).

The last instruction of a valid function must be `RETURN` or `JUMP`;
falling off the end is rejected by the validator. Every function must
have a reachable `RETURN`. Unreachable blocks are legal IR (the
lowerer emits them after explicit returns) and are tolerated by the
validator and CFG builder.

Lowering patterns (label allocation order is then/else/end for `if`,
condition/body/exit for `while`, each allocated before the branches
that use them):

- **`if` without else:** condition → `branch` then → `jump` false-label;
  then-block; `jump` end; false-label: `%0 = const 0`; end. The
  explicit zero assignment on the false path is what makes the
  no-else result `0` even when a previous statement left a value in `%0`.
- **`if`/`else`:** as above, with the else block at the false label.
  Each branch block begins by resetting `%0` to `0` (§3), so a branch
  ending in `let` yields `0`.
- **`while`:** `%0 = const 0` once before the loop; condition label;
  condition; `branch` body; `jump` exit; body label; body (its block
  entry resets `%0` again each iteration); `jump` condition; exit.
  Zero iterations therefore leave `0`, otherwise the last iteration's
  block result survives.
- **Short-circuit `&&`:** if the left operand is false, jump to the
  label that writes `const 0` into the logical result temp; otherwise
  evaluate the right operand and combine with `BINARY &&`. `||` is
  dual (true jumps to the `const 1` label).
- **`return` inside any nesting** propagates as an ordinary
  `RETURN` instruction deep in the stream; the interpreter's
  instruction-level return exits the invocation directly, so no
  extra unwinding convention exists in the IR itself.

## 6. Functions, calls, and builtins

- A **declaration** creates a module-level `IrFunction`; it is not an
  instruction. Both `fn f(x) = expr` and `fn f(x) { ... }` lower to a
  function whose body is the (wrapped) statement.
- **Parameters** are bindings: `parameter_ids[i]` is initialized from
  argument `i` at call entry, in the callee's own variable namespace.
- **Recursion** is an ordinary user `CALL` to the function's own id;
  the declaration is registered before its body is lowered. Mutual
  recursion works for functions in the same block because the lowerer
  (like the semantic analyzer and — since the hoisting alignment —
  the AST evaluator) predeclares direct-child function declarations
  for the whole block before lowering/executing any of them.
- **Call depth** is limited by the interpreter to 256 nested user
  calls; exceeding it is `RECURSION_LIMIT`, not a crash.
- **Builtins** keep evaluator semantics: math domain/range errors
  (errno `EDOM`/`ERANGE` or a non-finite result) are runtime errors.
  `pow` is the only two-argument builtin. A user function that shares
  a builtin's name is shadowed by the builtin in lowered code (the
  lowerer emits `function_id == -1` by name).
- The entry point for interpretation is the function **named** `main`.

There is no function-value type in the IR: functions cannot be passed,
returned, or stored. `CALL` targets are statically resolved ids (or
builtin names), never computed values.

## 7. Closures, captures, and frame lifetime

A nested function may reference variables owned by enclosing
functions. The lowerer records each such reference as a **capture
descriptor** on the nested function:

```c
{ int local_id;        // variable id used inside the nested function
  int function_id;     // owning (ancestor) function
  int variable_id; }   // variable id in the owning function
```

Rules:

- The owner in a descriptor is the *outermost* function that declares
  the binding (captures are flattened at lowering time), so a
  three-level nest captures directly from the grandparent.
- Capture local ids share the capturing function's variable-id counter
  with parameters and locals, so they never collide.
- `lexical_parent_id` records the immediately enclosing function
  (`-1` only for `main`). It is descriptive metadata: the interpreter
  does not use it to find captured slots.

Execution model: frames form a dynamic stack. Loading/storing a
capture local id searches the stack from the current frame upward for
the nearest frame whose function id equals the descriptor's
`function_id`, then resolves there recursively (the slot may itself be
a capture in that frame). The binding is therefore **shared, not
copied**: assignments through any capturing function are visible to
all others and to the owner while its frame is active; two closures
created by one outer invocation share one slot, while separate outer
invocations get separate slots.

Lifetime limit (a consequence of functions not being values): a
closure can only be invoked while its defining frame is on the stack.
A hand-written module that calls a nested function after the defining
call has returned fails at runtime with `UNDEFINED_VARIABLE` when the
capture is resolved. The lowerer rejects free variables that have no
lexical owner at all (`IR_LOWER_INVALID_AST`).

## 8. Floating-point semantics

All values are C `double`. Constants come from decimal source literals
parsed with `strtod` and must be finite. The interpreter maintains the
invariant that every stored temp/variable value is finite: arithmetic
that produces a non-finite result (overflow, `pow` domain/range) is a
runtime error, not a value. Signed zero follows IEEE-754 through the
host operations (e.g. `-0.0 + 0.0` is `0.0`, `-0.0 * 1` is `-0.0`);
truthiness treats `-0.0` as false. Comparisons are exact `double`
comparisons. The optimizer must not apply identities that would
change signed-zero or error outcomes (§10).

## 9. Errors

Lowering, validation, and interpretation are separate phases with
separate status enums; no phase prints diagnostics itself.

**Lowering** (`IrLowerStatus`): `OK`, `INVALID_AST` (unresolvable
variable/function, malformed node, invalid number literal),
`UNSUPPORTED` (unknown node kind), `OUT_OF_MEMORY`. On failure the
partial module is freed and the output pointer is `NULL`.

**Validation** (`IrValidateStatus`): `OK`, `INVALID_MODULE`,
`INVALID_FUNCTION`, `INVALID_INSTRUCTION`, `UNDEFINED_TEMPORARY`,
`DUPLICATE_LABEL`, `UNDEFINED_LABEL`, `INVALID_CALL`,
`INVALID_RESULT_SLOT`, `INVALID_RETURN`, `UNDEFINED_VARIABLE`,
`OUT_OF_MEMORY`. Validation is side-effect free and includes the
must-defined (definite-assignment) analyses for temps and variables
over the CFG — a use is valid only if a definition dominates it on
every path. Unreachable instructions are checked for operand and
label structure but their uses are not definite-assignment checked.

**Interpretation** (`IrInterpreterStatus`): `OK`, `INVALID_MODULE`,
`INVALID_IR` (any validation failure other than OOM),
`UNDEFINED_VARIABLE`, `UNDEFINED_FUNCTION`,
`INVALID_ARGUMENT_COUNT`, `RUNTIME_ERROR` (division by zero, math
domain/range, non-finite results), `LOOP_LIMIT` (1 000 000 executed
instructions per `ir_interpret` call, across all frames),
`RECURSION_LIMIT` (256 nested user calls), `OUT_OF_MEMORY`.
Errors propagate out of nested calls unchanged; all frame storage is
freed on every path.

## 10. Source locations

Tokens carry line/column from the lexer (1-based). The parser copies
them onto AST expressions (operator token for binary/unary nodes, name
token for primaries/calls) and statements (keyword/name/`{` token).
The lowerer copies the current node's location onto each emitted
instruction (`line`/`column`, `0` when the AST node had none, e.g.
hand-built ASTs). Diagnostics are structured, not printed by library
code:

- Parser errors expose `error_message`, `error_line`,
  `error_column` on the `Parser`; the REPL renders them.
- Semantic diagnostics (`SemanticDiagnostic`) carry the offending
  node, its location, and the innermost enclosing function name.
- Validator diagnostics carry function/instruction indices plus the
  instruction's location; interpreter diagnostics carry the same for
  the faulting instruction (snapshot at execution of each instruction,
  so a failing nested call reports the innermost site).

Location fidelity through lowering is best-effort: an instruction
emitted after lowering sub-expressions may carry the most recent
 node's location rather than its own statement's.

## 11. Optimizer assumptions and guarantees

The optimizer (`ir_opt.c`) deep-clones its input, runs passes on the
clone, validates the result, and never mutates the original. Passes
run in the order: unreachable elimination, constant folding,
constant propagation, copy propagation, algebraic simplification,
dead-code elimination. Options can disable each pass independently
(`NULL` options means all on).

Guarantees and limits:

- Only **within-basic-block** knowledge is used for folding,
  propagation, copy propagation, and algebraic identities; state
  resets at every block leader. Cross-block constants are not tracked.
- Folding never evaluates an operation whose result would be a
  runtime error (division by zero, `pow` domain/range, non-finite) —
  the instruction is left in place so the error still occurs.
- Algebraic simplification applies only identities that are exact
  for all finite doubles including signed zero: `x - 0 → x`,
  `x * 1 → x`, `1 * x → x`, `x / 1 → x`. `x + 0` and `x * 0` are
  deliberately **not** applied to unknown operands.
- `CALL` instructions are never removed. `STORE`/`DECLARE` are never
  removed. Definitions of the result slot `%0` are never removed.
  Dead-code elimination removes only `CONST`/`MOV`/`UNARY` and
  comparison/logical `BINARY` instructions whose destination is not
  live and is not `%0`; arithmetic that could error stays.
- Unreachable elimination removes whole unreachable instruction
  ranges; function ids, variable ids, label ids, and parameter ids of
  surviving code are preserved verbatim.
- The optimized module is re-validated before being returned; on any
  failure the partial clone is freed and no output is produced.

## 12. Examples

All examples are verbatim printer output of the current lowerer.
Temps `%0`, `%1`, … are per-function; `%0` is the result slot.

### 12.1 Arithmetic and declarations

```sym
{ let x = 10; let y = 20; let z = x + y * 2; z }
```

```text
function main#0():
    %0 = const 0
    %0 = const 0
    %1 = const 10
    declare x#0, %1
    %2 = const 20
    declare y#1, %2
    %3 = load x#0
    %4 = load y#1
    %5 = const 2
    %6 = * %4, %5
    %7 = + %3, %6
    declare z#2, %7
    %8 = load z#2
    %0 = mov %8
    return %0
```

### 12.2 Conditional

```sym
{ let x = 5; if (x > 3) { x + 1 } else { x - 1 } }
```

```text
function main#0():
    %0 = const 0
    %0 = const 0
    %1 = const 5
    declare x#0, %1
    %2 = load x#0
    %3 = const 3
    %4 = > %2, %3
    branch %4, L0
    jump L1
L0:
    %0 = const 0
    %5 = load x#0
    %6 = const 1
    %7 = + %5, %6
    %0 = mov %7
    jump L2
L1:
    %0 = const 0
    %8 = load x#0
    %9 = const 1
    %10 = - %8, %9
    %0 = mov %10
L2:
    return %0
```

### 12.3 Loop

```sym
{ let i = 0; while (i < 3) { i = i + 1 } i }
```

```text
function main#0():
    %0 = const 0
    %0 = const 0
    %1 = const 0
    declare i#0, %1
    %0 = const 0
L0:
    %2 = load i#0
    %3 = const 3
    %4 = < %2, %3
    branch %4, L1
    jump L2
L1:
    %0 = const 0
    %5 = load i#0
    %6 = const 1
    %7 = + %5, %6
    store i#0, %7
    %0 = mov %7
    jump L0
L2:
    %8 = load i#0
    %0 = mov %8
    return %0
```

### 12.4 Recursion

```sym
fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) }
```

```text
function main#0():
    %0 = const 0
    return %0
function fact#1(n):
    %0 = const 0
    %0 = const 0
    %1 = load n#0
    %2 = const 1
    %3 = <= %1, %2
    branch %3, L0
    jump L1
L0:
    %0 = const 0
    %4 = const 1
    return %4
    jump L2
L1:
    %0 = const 0
L2:
    %5 = load n#0
    %6 = load n#0
    %7 = const 1
    %8 = - %6, %7
    %9 = call fact#1(%8)
    %10 = * %5, %9
    return %10
    return %0
```

Note the unreachable `jump L2`/`return %0` after the explicit return:
the lowerer always appends the implicit return.

### 12.5 Nested function with capture

```sym
{ let c = 0; fn inc() { c = c + 1; return c } inc() }
```

```text
function main#0():
    %0 = const 0
    %0 = const 0
    %1 = const 0
    declare c#0, %1
    %2 = call inc#1()
    %0 = mov %2
    return %0
function inc#1():
    %0 = const 0
    %0 = const 0
    %1 = load c#0
    %2 = const 1
    %3 = + %1, %2
    store c#0, %3
    %0 = mov %3
    %4 = load c#0
    return %4
    return %0
```

In `inc`, `c#0` is a **capture local id**: `inc`'s capture descriptor
maps local `0` to `(function_id = 0, variable_id = 0)` — `main`'s `c`.
The identical printed ids in `main` are a different namespace.

## 13. Ambiguities and known inconsistencies

The following are properties of the current implementation that a
reader might otherwise misread as guarantees:

- **Hoisting:** function declarations are resolved for the whole
  block (predeclared), including calls before the declaration and,
  for repeated declarations in one scope, calls between them (which
  resolve to the later declaration). This is the unified semantic /
  lowering / evaluator behavior; it is not sequential declaration
  visibility.
- **Debug names are advisory.** `LOAD`/`STORE`/`DECLARE` and user
  `CALL` require a non-empty `name` for validation, but matching is
  by numeric id only; mismatched debug names for the same id are
  accepted and ignored at runtime.
- **Hand-built IR defaults:** zero-initialized instruction fields
  (e.g. `variable_id == 0`, `function_id == 0`) are *meaningful*
  values, not absence markers. Producers must initialize unused
  fields to `-1` as the lowerer does.
- **Top-level `main` result:** a single top-level `let` statement
  returns `0` through the IR implicit return (block rules), whereas
  the AST evaluator's statement API reports the initializer value.
  REPL output is unaffected (it does not print `let` results).
- **Unreachable code** is legal and common in lowered output
  (implicit return after an explicit one). Its operands and labels
  are still structurally validated; its temp/variable uses are not
  definite-assignment checked.
- **Location fidelity** through lowering is best-effort (§10);
  `0` locations mean “no source node” for hand-built AST/IR.
- **Empty modules validate** (`function_count == 0` is structurally
  OK) but cannot be interpreted (no `main`).

## 14. Conformance checklist

A module conforms to this specification when:

1. Every function id is unique and non-negative; lexical parents
   resolve to existing functions (or `-1`).
2. Every function starts with `%0 = const 0` and ends in a
   `RETURN`/`JUMP`, with at least one reachable `RETURN`.
3. Every instruction's required operands are present and in range;
   user `CALL` targets exist; builtin calls name a real builtin.
4. No duplicate `DECLARE` ids; every `LOAD`/`STORE` variable is
   defined on all reachable paths (parameters and captures count as
   defined at entry); every temp use is must-defined.
5. Label ids are unique per function and every jump/branch target
   exists.

