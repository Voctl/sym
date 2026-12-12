# sym

A small statically typed systems language, implemented in C11.
sym compiles to native x86-64 code through its own backend (IR,
MIR, register allocation, a machine-code encoder and an ELF
writer), and the same programs also run in three interpreters.
There is no LLVM and no external code generator; the system
linker and `ar` are the only external tools used.

It started out as a tiny mathematical language. That dialect
still works exactly as it did — unannotated code is all `f64` —
but the language now has integer types, `bool`, `char` and
string literals, pointers, arrays, structs/unions/enums
(including payload enums and `match`), function pointers,
heap allocation, imports and a small standard library written
in sym itself. C interoperability goes through `extern "C"`
declarations, including struct arguments and returns under the
System V AMD64 classification, and C callbacks in both
directions.

```sym
fn is_even(n: i64) -> bool {
    return n % 2 == 0;
}

fn main() -> i32 {
    if is_even(42) {
        return 0;
    }
    return 1;
}
```

Save that as `main.sym` and run `./build/symc main.sym -o main &&
./main; echo $?` — it exits with status 0. A top-level
`fn main() -> i32` is the entry point; its return value becomes
the process exit status.

The old way still works too:

```sh
printf '{ let x = 10; let y = 20; x + y * 2 }\n' > example.sym
./build/symc example.sym -o example
./example
# 50
```

A program without a typed `main` prints the value of its
top-level block when it exits.

## Building

```sh
cc -o nob nob.c
./nob -t
```

To install into a prefix (`/usr/local` by default):

```sh
make install            # may need sudo
make install PREFIX=$HOME/.local
```

The third form puts `sym`/`symc` in `$HOME/.local/bin` and
`libsymruntime.a` in `$HOME/.local/lib`; the driver finds the
runtime next to the executable or in the sibling `lib/`
directory, and `SYM_RUNTIME_LIB` overrides the location.
Without installing, `./build/symc` works from the repo root.

You need a C11 compiler and `ar`; linking executables uses the
system `cc`. Some ELF tests also use `readelf`/`objdump` if
they are available.

## Running symc

With no arguments `sym` starts the REPL. With arguments it is
the compiler driver:

```
Usage: symc [options] input.sym [-o output]
       symc -c input.sym [-o output.o]
       symc --version
       symc --help
```

`-c` writes a relocatable object instead of linking. Compile
errors look like `symc: error: <stage>: <message> at line X,
column Y` and name the pipeline stage that failed. Useful
flags: `--no-optimize`, `--dump-mir`, `--dump-machine`,
`--dump-code`, and `--extern-object`/`--extern-lib` for linking
C objects and libraries. Examples live in `examples/` — each
one compiles and runs; `interactive_calculator.sym` reads two
numbers from stdin.

The REPL evaluates statements as you type them and keeps one
environment across lines. It also has `simplify(expr)` and
`diff(expr, x)` for symbolic simplification and differentiation:

```
$ ./build/sym
diff(x^2 + 3*x, x)
2 * x + 3
exit
```

## The language, briefly

Types: `i8`–`i64`, `u8`–`u64`, `f64`, `bool`, `char`, pointers
(`*T`, `*const T`), fixed-size arrays (`[T; N]`), structs,
unions, enums (payloads allowed), and function types
(`fn(i64, i64) -> i64`, `extern "C" fn(...)` for C).

```sym
struct Point { x: i64, y: i64 }

enum Shape: i32 { Circle(f64), Unit }

fn area(s: Shape) -> f64 {
    return match s {
        Shape.Circle(r) => r * r * 3.0,
        Shape.Unit => 0.0,
    };
}
```

Things worth knowing:

- No implicit int/float conversions. `to_i64(x)`, `to_f64(x)`,
  `to_char(x)` and friends are explicit, and integer literals
  adapt to the expected integer type.
- String literals are immutable `*const char` values in
  `.rodata`, NUL-terminated, with escapes `\n \r \t \\ \"
  \' \0 \xNN`. `char` is one signed byte.
- `alloc(size) -> *u8` and `free(p)` are the heap interface;
  `*u8` converts freely with other pointer types. `std/memory.sym`
  has an arena allocator on top, `std/vec.sym` has `IntVec` and
  `StrBuf`, `std/string.sym` has length/equality/copy helpers.
  Import them with e.g. `import "std/memory.sym";`.
- `for (init; cond; step) { ... }`, `while`, `break`,
  `continue`, `if`/`else`, blocks as scopes whose value is the
  last statement's value, and `let`/`=` assignment as usual.
- Functions can be nested and capture enclosing variables
  (shared cells, resolved at compile time). Top-level functions
  can also be used as values: `let f = add; f(1, 2)`. Capturing
  functions cannot be stored — there are no closures, by design.
- A tagged enum with one-payload `Ok`/`Err` variants works as a
  result type: `expr?` unwraps `Ok` or returns `Err` from the
  enclosing function. See `examples/result.sym`.
- In unannotated code everything is `f64`, comparisons yield
  `1`/`0`, and conditions can be numeric. The migration notes
  in `docs/migration.md` spell out the differences.

```sym
enum Res: i32 { Ok(i64), Err(i64) }

fn div2(a: i64) -> Res {
    if (a == 0) { return Res.Err(1); }
    return Res.Ok(84 / a);
}

fn compute(a: i64) -> Res {
    let v: i64 = div2(a)?;
    return Res.Ok(v + 1);
}
```

## Tests

```sh
./nob -t
make -C tests test
```

Both run the same suite: unit tests per stage, differential
tests that run identical programs through the AST evaluator,
IR interpreter, MIR interpreter and native code and compare
results, and driver tests that compile and run real programs
(including C fixtures compiled with the system compiler).

## Limitations

Some of these are deliberate, some are just not done yet:

- Linux x86-64 only. No Windows/macOS/ARM, no variadic calls
  (so no `printf`), no `f32`.
- No generics and no closures. Collections intended for reuse
  are concrete (`IntVec`, `StrBuf`); write your own variants.
- Imports splice files into one scope: no namespaces or
  visibility yet, so library names can collide. Prefix them.
- Indexing is unchecked and dangling pointers are undefined
  behavior natively (the interpreters report some of these as
  runtime errors instead).
- `bool` fields are word-sized in sym storage (one byte in
  C), so a struct containing `bool` fields should not be
  passed to C yet. `[char; N]` arrays are word-strided inside
  sym; string *pointers* are byte-exact.
- Native code propagates IEEE results (`1/0` is `inf`, integer
  division by zero traps) where the interpreters return
  errors. This divergence is deliberate and tested.

## Documentation

Start with `docs/roadmap.md` for what exists and what is
planned, then `docs/language-design.md`,
`docs/type-system.md`, `docs/memory-model.md`,
`docs/c-interop.md`, `docs/compiler-architecture.md`,
`docs/migration.md`, and `docs/modules.md`. The backend pieces
are in `docs/ir-spec.md`, `docs/ir-format.md`, `docs/mir.md`,
and `docs/x86-backend.md`. Build details are in
`CONTRIBUTING.md`.

## License

BSD 2-Clause. See `LICENSE`.
