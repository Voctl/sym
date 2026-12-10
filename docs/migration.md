<!--
  Copyright (c) 2026, Voctl
  SPDX-License-Identifier: BSD-2-Clause
-->
# Migrating from sym 1.0 to the typed language

sym 1.0 is a mathematical language with one numeric type. The
transformed language is a statically typed systems language, and
the two are not source-compatible in general. This document is the
complete list of what changes, what keeps working during the
transition, and what is removed when. It is written for someone
with a working 1.0 program who wants to know what to do with it.
At the time of writing, the first typed increment has landed
(`i64`/`f64` annotations, the type checker, native integer
lowering); the later rows of the table are sequenced work, and
each one lands with its own migration note appended here.

## What keeps working, unchanged

Every valid 1.0 program that does not use the features listed
below compiles and behaves exactly as it did, including its
result. The examples in `examples/` are the regression set for
this claim, and the full test suite and the differential tests run
them through every layer. Concretely, unannotated variables and
parameters are `f64`, comparisons produce the numeric values
`1.0`/`0.0`, blocks evaluate to their last statement's value,
functions return their body's block value when they do not return
explicitly, and the program result is printed by the driver shim.
Math builtins, `print(x)` returning its argument, `input()`,
captures, recursion, and the symbolic `simplify`/`diff` REPL forms
all keep their 1.0 meanings. The checker enforces the new rules
only where an annotation (or a call to an annotated function)
creates a typed boundary; legacy code that never crosses one is
checked under the legacy rules and accepted exactly as before.

## What changes now

Annotations are new syntax, so no 1.0 program can contain them,
but they change the meaning of programs that use them in three
ways worth knowing before writing any. An annotated `i64` variable
holds a true 64-bit integer: `7 / 2` assigned to an `i64` is `3`,
where the same text assigned to an unannotated variable is `3.5`.
Values do not convert implicitly across the `i64`/`f64` boundary —
passing an `f64` variable to an `i64` parameter, or returning an
`f64` from an `i64` function, is a compile-time type error with a
located diagnostic — so crossing the boundary is written
`to_i64(x)` or `to_f64(x)`. And integer overflow wraps rather than
promoting to a double: a loop counting in `i64` wraps at the width
of the type, while the same loop unannotated counts in doubles and
stops being exact past 2^53. These are the semantics the
interpreter, the MIR interpreter, and the native backend all
implement for annotated code, and `tests/test_typed.c` pins them.

One boundary is worth spelling out because it surprises everyone:
an integer *literal* is adaptable to both types, so `add(40, 2)`
calls an `i64` function fine, and `1.5 + 2` promotes the literal.
But a variable is not a literal. `let x: i64 = 40; f64_fn(x)` is an
error, and the fix is `f64_fn(to_f64(x))`, not a literal rewrite.

## What changes later (sequenced, not yet landed)

The rest of the transformation arrives in increments, each of which
will amend this document at its landing. The planned breaking
changes, in the order they are expected to matter to existing
programs, are these. Comparison results are now `bool` everywhere (with legacy
contexts reading them as the numbers 1.0/0.0 at legacy boundaries,
so no 1.0 program changes meaning), and conditions inside typed
functions must be `bool`. The typed entry point `fn main() -> i32`
now exists alongside the legacy program form: a program with a
top-level typed `main` exits with its return value instead of
printing its result, so a 1.0 program that becomes a typed program
wraps its computation in `main` and returns `to_i32(...)` of the
result, or prints it itself with `print`. Function bodies stop
implicitly returning their block value once a return type is
declared (today the checker enforces the declared type for the
implicit value too, which is the first step of that change).
Statement-terminating semicolons become required in the new syntax
areas (declarations, externs, struct fields already use them in
the design), while the legacy optional-semicolon style remains
accepted in legacy contexts during the transition. Nested functions
and captures are under review for the final language (see the
roadmap); if they are removed, the replacement is function pointers
plus explicit context parameters, and `examples/captures.sym` is
the program that will be rewritten to show the migration.

## Keeping the mathematics

The numerical and symbolic features that defined sym 1.0 do not
disappear; they move. `sin`, `cos`, `sqrt`, `pow`, and the other
math builtins become ordinary `std.math` functions over `f64`
(and `f32` when lowered), callable through the same extern/runtime
mechanism everything else uses, with the same IEEE behavior.
Symbolic simplification and differentiation stay where they belong
by nature: in the REPL and in tooling built on the AST, as
compile-time/source-transformation facilities, not as runtime
operations a systems program performs on its own code. A 1.0
program that differentiates an expression in the REPL keeps doing
exactly that. A program that relied on the evaluator's
double-everywhere arithmetic for exact integer work should move
that work to `i64` annotations, which is both faster and exact
past the double53 boundary.
