<!--
  Copyright (c) 2026, Voctl
  SPDX-License-Identifier: BSD-2-Clause
-->
# sym type system

This document defines the static type system: the built-in types,
the typing rules the checker enforces, and the runtime arithmetic
semantics that both the interpreters and the native backend
implement. It describes the target rules and, where the current
increment is narrower, says exactly where the boundary is. The
checker is `src/typecheck.c`; the type definitions are in
`include/sym_types.h`.

## Built-in types

The language has one void type, one boolean type, a character type,
four signed integer widths (`i8`, `i16`, `i32`, `i64`), four unsigned
widths (`u8`, `u16`, `u32`, `u64`), and two floating-point widths
(`f32`, `f64`). Sizes and alignments are the natural ones: a type's
size equals its width in bytes (with `bool` and `char` occupying one
byte), and its alignment equals its size. `void` has size zero and
appears only as a return type. These are C-compatible shapes:
`i32` has the size and register classification of a C `int32_t`,
which is what lets a sym function and a C function call each other
through the System V AMD64 ABI without conversion shims.

In the current increment only `i64` and `f64` annotations are
lowered. Every other built-in type name is accepted by the parser
and understood by the type checker, and then rejected with a
diagnostic that names the type and states the limitation. Widening
the lowered set is a backend increment (each width needs its
sign-extension and truncation rules in selection), not a checker
change, because the checker already implements the target rules
for the widths it currently rejects at the lowering boundary; the
rejection happens in the checker so that no program can reach
lowering with semantics the backend does not implement.

## Annotations and inference

A variable declaration may carry a type annotation: `let x: i64 = 5;`.
Without an annotation, the declared type is inferred from the
initializer, with one deliberate legacy rule: an unannotated
declaration in a legacy (unannotated) context has type `f64`,
because that is what the original language evaluated to. Inference
is therefore local and predictable — it never looks past the
initializer — and once sym programs are written in the annotated
style, inference is simply "the type of the initializer expression"
with the literal rules below.

Function parameters follow the same rule: an annotated parameter
has the annotated type, an unannotated parameter has type `f64` in
the legacy style. A function with a return annotation must return
values of that type on every `return` path and, if its body is a
block whose last statement is an expression, that value must also
have the return type. A bare `return;` is legal only when the
function has no return annotation (the eventual `void` case).

## Literals

An integer literal (decimal digits, no point, no exponent) has the
type `i64` for checking purposes, but it is *adaptable*: it is
compatible with an `i64` expectation and with an `f64` expectation.
A floating-point literal (with a point or an exponent) has type
`f64` and is compatible only with `f64`. An expression built
entirely from integer literals and integer operators keeps the
literal adaptability, so `abs(0 - 5)` is usable where an `f64` is
expected, while a variable of type `i64` is not adaptable to `f64`
at all. This is the one implicit conversion in the language, and
it exists so that integer literals do not need a suffix in the
common case. There are no literal suffixes in the current syntax;
if widths below `i64` are lowered later, the literal typing rule
will be revisited in this document before it changes in code.

Integer literals that do not fit in `i64` are a compile-time error
in an integer context. In a floating context the same lexeme is
read as a C double, which is the legacy behavior; the checker
accepts it because the literal is adaptable, and the value is the
nearest double. No octal or hexadecimal literal syntax exists yet.

## Operators

Arithmetic operators (`+`, `-`, `*`, `/`) require both operands to
have the same type, with the literal rule above as the only
adaptation. The result has the operand type. Mixing `i64` with
`f64`, signed with unsigned, or different widths is a type error.
Exponentiation (`^`) is a floating-point operation: both operands
must be `f64`-compatible (an integer literal is acceptable, an
`i64` variable is not), and the result is `f64`.

Comparison operators (`==`, `!=`, `<`, `<=`, `>`, `>=`) apply to two
operands of the same type (again with literal adaptation) and, in
the target language, produce `bool`. During the transition they
produce the legacy numeric result `1`/`0` typed as `f64`, which is
what every existing program already observes; the migration
document records the exact compatibility rules, and no typed
program may store a comparison result into an `i64` variable
because the checker's rule for that already matches the target
language's spirit (comparison results are not integers).

Integer comparisons are signed for signed types and unsigned for
unsigned types. The current backend implements the signed rules
for `i64`; unsigned comparisons of `u64` values will use the
unsigned condition codes when that width is lowered, and the
checker already refuses to mix signedness so no program can depend
on the wrong interpretation in the meantime.

Logical `&&` and `||` short-circuit and produce a boolean result
(legacy-numeric during the transition). `!` is logical negation.
Unary `-` preserves the operand type; unary `+` is a no-op. There
is no `%` operator yet. Integer modulo is planned with the
unsigned-arithmetic increment, defined as the remainder of
truncating division so that `a == (a / b) * b + a % b` holds for
every `b != 0`, including negative operands.

## Overflow, division, and floating point

Integer overflow wraps. Addition, subtraction, and multiplication
are computed modulo 2^width, which is two's-complement wrap for
signed types; the native backend gets this for free from the
hardware instructions, and the interpreters implement it with
unsigned arithmetic internally so that no signed-overflow undefined
behavior exists in the compiler's own C code. Integer division
truncates toward zero. Division by zero is defined behavior, not
undefined behavior: the interpreters report a runtime error, and
native code executes the dividing instruction, which traps; both
outcomes are part of the language definition, and the known
divergence between them is pinned by tests rather than hidden.
The single overflowing division, the most negative value divided
by −1, follows the same rule (error in interpreters, trap natively)
because the hardware cannot produce a result for it.

Floating-point arithmetic is IEEE 754 binary64 for `f64` (and
binary32 for `f32` when lowered). Three divergences between the
interpreters and native code are part of the definition and are
tested, not accidental: the interpreters reject non-finite results
and domain errors (such as square root of a negative number) as
runtime errors, while native code propagates the IEEE result
(infinity, NaN). Signed zero is observable in both: negating `0.0`
produces `-0.0`, and the simplification passes are forbidden from
rewriting expressions in ways that would erase that distinction.
`f32` values are stored in eight-byte slots during the transition
and rounded to binary32 at every operation that defines one, when
that width is lowered; until then `f32` annotations are rejected.

## Conversions

There are no implicit conversions between `i64` and `f64` values.
The current syntax for conversion is two builtins: `to_i64(x)`
truncates its argument toward zero (for a floating argument), or is
the identity (for an integer argument), and yields `i64`; `to_f64(x)`
yields the floating value of an integer argument, or is the
identity for a floating argument. Both are lowered to explicit
convert instructions in MIR (`FTOI`/`ITOF`), never to a silent
reinterpretation, and both are available in every interpreter.
A cast syntax (`x as i64`) is the planned long-term spelling; the
builtins remain correct in the meantime and their semantics will
not change under cast syntax, which is why the type checker treats
them as ordinary checked builtins rather than parser magic.

Conversion of a floating value that does not fit in `i64` follows
the hardware conversion instruction in native code and truncation
in the interpreters; values outside the `i64` range are therefore
not portable results and must not be relied on. NaN converts to
the platform's indefinite integer value natively and to 0 in the
interpreters; again, a defined divergence, pinned by tests when
the relevant cases are added.

## Legacy typing

Programs written before annotations existed type-check under one
additional rule: an unannotated function, variable, or parameter
has type `f64`, and comparison results are `f64`. Everything else
— the operator rules, the no-implicit-conversion rule, the literal
rule — already applies to annotated code inside such programs. A
legacy program that calls an annotated function must pass `i64`
arguments (variables, calls, or integer literals) and receives
whatever the annotation declares; using the result where `f64` is
expected requires an explicit `to_f64`. This is the whole
compatibility story for the type system; the migration document
covers syntax.
