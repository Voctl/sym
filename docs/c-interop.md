<!--
  Copyright (c) 2026, Voctl
  SPDX-License-Identifier: BSD-2-Clause
-->
# sym and C interoperability

sym is compiled to native code that follows the System V AMD64
ABI, which is also the C ABI on the target platform. Interoperability
is therefore not a translation layer: a sym function and a C
function with corresponding signatures call each other directly,
register for register, and a sym program links against libc and
any other C library with the ordinary system linker. This document
defines the explicit declaration syntax, the type mapping, and the
limits of the supported surface. It describes the design target;
the parts that work today (scalar argument classification, return
registers, the runtime wrappers, linking) are identified as such,
and the missing pieces are sequenced in the roadmap rather than
implied.

## Declaring external functions

An external function is declared, not defined:

```sym
extern "C" fn puts(s: *const char) -> i32;
extern "C" fn strlen(s: *const char) -> u64;
```

The declaration carries no body. Calling it is an ordinary call;
the compiler classifies its arguments and result exactly as it
classifies a sym function's, because there is only one calling
convention. Variadic C functions are not supported and declaring
one is an error — the System V variadic register save area is a
known, bounded piece of work, but it buys little until real
programs need `printf` from sym, at which point it will be designed
in this document first. Unknown or undeclared external symbols
are link errors reported by the system linker, as they are for C.

The `"C"` in the declaration is the only linkage specifier in the
first version. There is no name mangling anywhere in sym, so
exported sym functions are callable from C by their plain names,
and a sym declaration of a C function needs no decoration beyond
the keyword.

## Type mapping

The scalar mapping is by size, signedness, and class. `i8` through
`i64` map to the corresponding C fixed-width integers and are
passed in general-purpose registers, sign-extended by the caller;
the callee may rely on the extension, following the ABI. The
unsigned widths map likewise, zero-extended. `f32` and `f64` map
to `float` and `double` and travel in XMM registers. `bool` maps
to `_Bool` (one byte, values 0 and 1) and `char` to a signed or
implementation-defined plain `char` byte — sym treats `char` as an
integer type for arithmetic, with text processing left to the
library. `void` appears only in return position. Pointers map to
pointers, with pointee constness tracked by the checker but erased
at the ABI level, exactly as in C.

Struct layout follows the C rules stated in the memory-model
document, so a struct declared in sym with field types `f64, f64`
is layout-identical to the C struct with two doubles, and the
System V aggregate classification (eightbytes of GP or SSE class,
memory class for large aggregates) decides how it is passed. Enum
discriminants are `i32` values in the first version, matching the
C `enum` representation on this platform for the discriminant
ranges sym enums can express. These aggregate rules are designed
here and implemented with the struct increment; until then the
checker rejects aggregate types in extern declarations with an
explicit diagnostic, so no program can accidentally depend on an
unimplemented classification. Scalar extern declarations are the
supported surface today in everything but syntax: the declaration
parser is part of the extern increment, while the classification,
the runtime wrappers (`sym_pow` and friends, exported with plain
C names), and the linking path they exercise already work.

## Exporting sym functions to C

A `pub` function in a module that is compiled with `-c` becomes a
global symbol in the object file; a C program links the object and
calls it by name. There is no wrapper generation and no name
mangling to undo. Functions intended for export should avoid
captures (a nested function has a static-link argument the C
caller does not know to pass) — the compiler's rule, when nested
functions and exports coexist, will be that an exported function
must not be nested and must not capture, diagnosed at the
declaration. Today the compiler emits plain global symbols for
every function it compiles (`main` is renamed to `sym_main_entry`
only for the legacy executable shim), so the export mechanism
itself already exists underneath the syntax.

## Linking

An executable is produced by compiling every module in the import
graph to an object, then invoking the system linker with those
objects, the sym runtime archive (`libsymruntime.a`, built from
`runtime/sym_runtime.c`), and the C libraries named by the build.
The runtime archive is located next to the compiler
(`../lib` relative to the executable), in `build/` during
development, in the installation prefix after `make install`, or
at the path given by `SYM_RUNTIME_LIB`. A sym program that calls
into libc needs no special flags: `-lm` for the math wrappers is
already part of the link line the driver constructs, and the
program's own C dependencies are linked the same way.

## Limits

The supported surface today is scalar functions with fixed
signatures, called in both directions, plus the runtime's math and
I/O wrappers. Pointers, arrays, structs, and enums in extern
signatures are designed above and gated on their language
increments. Variadic functions, `long double`, `_Complex`, C++
symbols, and threads are out of scope. A sym program must not call
a C function through a signature that lies about the argument
types: the ABI will happily pass the wrong thing, and the fault
will be the program's, at the instruction that reads it. The
checker trusts the extern declaration the programmer wrote, which
is the same trust C places in a header.
