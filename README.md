***sym***

sym is a math-oriented programming language written in c. i'm working on it with the idea of having a small language where mathematical expressions and symbolic computation are the main focus. i want sym to stay simple, readable and reasonably lightweight. i'm not interested in adding features just for the sake of making the language bigger.
the main focus of sym is symbolic and numerical mathematics. things like expression evaluation, simplification, differentiation and mathematical functions are what i want to work on. i'd also like to have a simple syntax for writing mathematical expressions without making the language feel like a completely different tool from a normal programming language.
i want to keep the implementation in c, avoid a large runtime and unnecessary dependencies. the language should have its own lexer, parser and expression representation, with the mathematical operations built around that. for now, i'm focusing on getting the core parts right before adding more language features.
***syntax***
the syntax is still being developed. this is an example of the direction i'm exploring:
```c
fn square(x: Real) -> Real = x * x;
fn main() -> Int {
    let x: Real = 12.0;
    print(square(x));
    return 0;
}
```
***current state***
the lexer and initial test infrastructure are implemented. the parser, ast and mathematical engine are still being developed. expect things to change as the language takes shape.
***building***
```
cc -o nob nob.c
./nob

```
***running tests***
```
make -C tests test
```
***contributing***
sym is open source and contributions are welcome. i'm interested in working with people who enjoy c, programming languages, compilers and mathematics. ideas, code reviews, bug reports and improvements are appreciated.
***license***
bsd 2-clause.
