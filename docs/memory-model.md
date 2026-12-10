<!--
  Copyright (c) 2026, Voctl
  SPDX-License-Identifier: BSD-2-Clause
-->
# sym memory model

sym programs manage memory explicitly. The compiler allocates
nothing on the user's behalf, there is no garbage collector, and
there is no hidden heap traffic: every byte of storage a program
uses is either part of a stack frame the program's own calls
created, part of a static object, or obtained by the program
through the allocation interface described here. This document
defines where storage lives, how pointers behave, and which
accesses are outside the defined semantics. Most of it describes
the target model; the parts that are already implemented (stack
slots for scalars, frame layout, alignment for the scalar types)
say so, and the rest is sequenced in the roadmap so that no rule
here is implemented before it is defined.

## Storage classes

A local variable lives in its function's stack frame for the
duration of the activation. Parameters arrive in registers or on
the stack per the System V classification and are stored to frame
slots by the entry moves; from the program's point of view a
parameter is an ordinary local. A nested function's captured
variable lives in the defining activation's frame and is reached
through the static-link chain for exactly as long as that
activation is alive; because functions are not values, a capture
can never outlive the frame it points into, and the compiler
rejects nothing here — the situation is simply unreachable in a
valid program.

Heap storage is obtained from the standard library's allocation
functions, which wrap the C allocator exposed by the runtime
library. The planned interface is deliberately small:
`alloc(size) -> *u8` (or a typed variant), `free(ptr)`, and a
typed allocation helper for arrays. Allocation returns null on
failure. Freeing a null pointer is a no-op. Freeing a pointer
twice, freeing a pointer that did not come from the allocator, or
using a pointer after freeing it are outside the defined
semantics; the language provides the rope and defines the
consequences carelessly-free (the native code does what the
underlying allocator does), because a defined-but-expensive check
on every free would cost more than the programs this language is
for can afford. Ownership stays a convention between programmer
and library, documented at each allocation point.

Static storage (module-level mutable state) is part of the module
design and not yet implemented; when it arrives, its lifetime is
the whole program and its initialization order is declaration
order within a file, before `main` runs.

## Pointers and arithmetic

Pointers are typed by their pointee. `*T` is a mutable pointer to
`T`; `*const T` appears in extern declarations and in library
signatures where the callee promises not to write through it (the
constness is documentation the checker enforces at the boundary,
exactly as in C — it is not a proof). Address-of (`&x`) and
dereference (`*p`) are the primitive operations. Pointer
arithmetic, when it lands, is defined only within a single array
object (plus the one-past-the-end position that may be formed but
not dereferenced), scaled by the pointee's size, following the C
rule because the ABI and every library sym interoperates with
already follow it. Forming a pointer further out of bounds is
outside the defined semantics. Null pointers are representable and
comparable; dereferencing null is outside the defined semantics
and faults natively.

Pointer-to-integer and integer-to-pointer conversions go through
explicit conversion builtins with the same "no silent conversion"
rule as the numeric types. The checker refuses to confuse a
pointer with an integer anywhere else.

## Arrays

A fixed-size array type `[T; N]` is a contiguous block of `N`
elements of `T`, with size `N * sizeof(T)` and the alignment of
`T`. Indexing `a[i]` is defined for `0 <= i < N`; the language
does not bounds-check, deliberately: a check on every access is
exactly the kind of hidden cost this language refuses to impose,
and the standard library provides checked accessors for the cases
that want them. Out-of-bounds indexing is outside the defined
semantics. Array assignment copies element-wise. An array decays
to a pointer to its first element only where the signature asks
for a pointer — there is no implicit decay in expressions, so an
array value is never silently confused with a pointer. Slice types
(a pointer plus a length) are a library-level convention built from
those primitives, not a language feature, in the first version.

## Structs, enums, and unions

A struct's fields are laid out in declaration order. Each field
starts at the next offset that satisfies its alignment; the
struct's alignment is the maximum of its fields' alignments, and
its size is rounded up to a multiple of its alignment. This is the
C layout rule, chosen so that a struct declared in sym and the
same struct declared in a C header have identical offsets, which
is what makes C interoperability of aggregates possible at all.
Field access is `value.field` for values and `ptr.field` (which
means `(*ptr).field`) for pointers; there is no arrow operator.

An enum is a tagged integer: variants carry explicit or sequential
discriminants starting at zero, the representation is the smallest
signed integer type that holds all discriminants (at least
`i32`), and variant access is by name through the type. An enum
value is the discriminant together with the tag; there are no
payloads in the first version, so enums behave exactly like their
C counterparts. A union overlays its members at offset zero with
the size and alignment of its largest member; reading a member
other than the one last written is outside the defined semantics.

Aggregate arguments and results follow the System V AMD64
classification of aggregates into eightbytes of integer or float
class, with memory-class aggregates passed on the stack. The
backend already implements this classification for scalars; the
aggregate increment extends it to struct shapes and is gated on
the struct implementation, per the roadmap. Until then, aggregate
annotations are rejected by the checker rather than lowered
incorrectly, in keeping with the project's rule that an
unsupported feature is an error, never an approximation.

## Alignment and initialization

Every object is aligned to its type's alignment. Stack slots are
assigned by the frame layout code so that a slot's offset from the
frame pointer satisfies its alignment, and the frame preserves
the System V invariant that `rsp` is 16-byte aligned immediately
before every `call`. The entry moves that store a parameter into
its slot are part of that contract, not an implementation detail a
program can observe beyond the values themselves.

Local variables are uninitialized until assigned. Reading a
variable before any assignment along a path is outside the defined
semantics for scalars as well: the current pipeline's definite
assignment analysis already rejects the statically obvious cases
for the legacy language, and the typed pipeline inherits that
analysis. Aggregate values are not zero-initialized by the
language; a library function that promises zeroed memory says so
in its contract and implements it with an explicit store loop or
a runtime memset wrapper.
