
Sym is a small math-oriented programming language written in C. I started this project because I wanted to build my own language and experiment with symbolic and numerical mathematics.

The main idea behind Sym is simplicity. I want to keep the language small, understandable, and focused on mathematics. No virtual machine, no large runtime, just a compiler written in C.

The language is still evolving, and its syntax is being worked on. I want to explore symbolic differentiation, expression simplification, numerical operations, and eventually make Sym a useful environment for mathematical computation.

A small example of the current syntax:

```c
fn square(x: Real) -> Real = x * x;

fn main() -> Int {
    let x: Real = 12.0;
    print(square(x));
    return 0;
}
```

Sym is a work in progress. The goal is not to build another enormous language, but to understand the process of designing and implementing one.

Build with `make`.

Licensed under BSD 2-Clause.
