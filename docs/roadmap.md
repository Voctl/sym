<!--
  Copyright (c) 2026, Voctl
  SPDX-License-Identifier: BSD-2-Clause
-->
# sym transformation roadmap

This roadmap records the order in which the transformation from
the 1.0 mathematical language to a statically typed systems
language proceeds, and what "done" means at each boundary. Work is
sequenced so that every increment is independently testable,
leaves the full test suite green (`./nob -t` and
`make -C tests test`), updates the documents it touches, and lands
as its own commit. Nothing is pushed unless asked. A feature
without a semantics section in `docs/language-design.md` (or the
topic document it belongs to) does not get implemented; the
documents lead, the code follows.

## Done: design phase and the type-system foundation

The audit, this document set (`language-design.md`,
`type-system.md`, `memory-model.md`, `modules.md`, `c-interop.md`,
`compiler-architecture.md`, `migration.md`, `roadmap.md`), and the
first implementation increment are in place. The increment
delivers the built-in type vocabulary (`include/sym_types.h`, all
widths recognized), annotation syntax for variables, parameters,
and returns, the type checker (`src/typecheck.c`) integrated as a
driver stage after name resolution, and native `i64` lowering:
IR gained a per-instruction integer kind with explicit cast
instructions, MIR lowering derives slot/parameter/return kinds
from it, the IR interpreter executes 64-bit wrapping arithmetic,
and the AST evaluator gained typed `i64` execution for annotated
code while legacy programs evaluate exactly as before. The IR
binary format moved to version 2 to carry the kind flags.
Acceptance: `tests/test_typed.c` (checker cases and
three-interpreter agreement), typed native programs in the driver
tests, and an `examples/typed_calculator.sym` program checked by
execution. Known limits, stated plainly: only `i64` and `f64`
annotations lower (others are a located checker error); comparison
results are still legacy numeric `1.0`/`0.0`; conversions are the
`to_i64`/`to_f64` builtins; the evaluator's `i64` storage is
double-backed and therefore exact only below 2^53, where the
interpreters and native code are exact at full width.

## Next: syntax hardening and `bool`

Make statements in the new dialect require semicolons, introduce
the `fn main(...) -> i32` entry form alongside the legacy program
form, and give comparisons the type `bool` with conditions
required to be `bool` in annotated functions (legacy functions
keep numeric conditions during the transition). This increment
decides the `bool` representation in MIR (a dedicated kind or a
defined `i8`-style representation with its own ABI rules) and
updates the branch fusion and the checker together. Acceptance:
typed examples written end-to-end (a calculator that parses its
own input and returns an exit status), differential tests over
boolean programs in all interpreters, and the migration document
updated with the exact compatibility rules.

## Then: pointers, arrays, and the memory interface

Add pointer types (`*T`), address-of, dereference, fixed-size
arrays with subscripting (unchecked, per `docs/memory-model.md`),
and the allocation interface in the runtime (`alloc`/`free` over
the C allocator, null on failure). MIR slots and the frame layout
learn pointer kinds; the checker learns pointer arithmetic within
a single array object. Acceptance: a file-copy program built from
these pieces (open/read/write/close through extern declarations —
see the next item), pointer-arithmetic tests against C-compiled
equivalents, and native/interpreter agreement on every defined
case. The extern declaration syntax (`extern "C" fn ...`) lands
with this increment or the one before it, whichever makes the
file-copy example writable first; the scalar classification it
needs already exists and is tested through the runtime wrappers.

## Then: aggregates and C interoperability proper

Structs with the C layout rule, enums as tagged `i32`s, unions,
aggregate passing/returning by the System V eightbyte
classification, and function pointers. Acceptance: a sym program
calling libc `puts`/`strlen` through extern declarations, a C
program calling a sym function from a `-c` object, struct offset
tests against a C-compiled reference layout, and one example that
links a real C library function with a struct argument. This is
the increment at which "C-compatible" stops being a design claim
and becomes a tested property.

## Then: modules, separate compilation, and the library

Module declarations, imports with visibility, `-c` object output
through the existing ELF writer, interface-derived rebuilds, and
`std.io`, `std.string`, `std.memory`, and `std.file` written in
sym on top of the runtime primitives. The `print`/`input` builtins
are redesigned into typed library functions here, with the old
spellings kept as deprecated aliases until the migration document
says otherwise. Acceptance: the example applications from the
design brief in `examples/` — argument parser, file reader, file
copier, string utility, grep-like tool — each compiled from
multiple files and run against the system utilities they mirror.

## Performance work, interleaved

Performance is measured, not asserted: `benchmarks/` holds the
harness and the recorded baseline (see `benchmarks/RESULTS.md`
for the call-overhead work already done: per-call-site register
preservation, direct float argument moves, and branch fusion,
worth 22-42% on call-heavy programs). Integer benchmarks join the
suite with the `i32` increment, since native integer arithmetic is
the feature those programs need. The known next costs are the
`movsd` copy chains in straight-line floating code (copy-aware
coalescing in the allocator) and, after aggregates, aggregate
passing costs. A full SSA reconstruction with phi nodes and a
proper mem2reg is scheduled only after the typed IR and memory
model are stable, because building SSA over moving type and
pointer rules would freeze the wrong invariants into the most
expensive pass to change.

## Explicitly deferred decisions

Nested functions and captures work today through a static link
and are cheap when unused. Whether they survive into the final
language, or are replaced by function pointers plus explicit
context parameters, is decided when function pointers land and
their interaction can be measured; the captures example is the
test case either way. Cast syntax (`x as i64`) replaces or
coexists with `to_i64`/`to_f64` at the `bool` increment. `for`
loops, `break`/`continue`, slices, and string literals each need
a semantics section before code; string literals in particular
interact with the memory model (static read-only storage) and are
expected with the first real standard-library modules, not
before. Generics, traits, classes, exceptions, and garbage
collection are out of scope for this roadmap altogether, per the
language-design document's closing section.
