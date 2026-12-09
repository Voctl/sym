thanks for your interest in sym!
sym is a small math-oriented programming language written in C, focused on symbolic and numerical mathematics. the project is still in its early stages, and contributions, ideas and discussions are welcome.

```\ngetting started\n```
clone the repository:
``` 
git clone https://github.com/Voctl/sym.git
cd sym 
```
```\nbuilding\n```
build sym using make:```make```
```\nrunning tests\n```
sym has a simple test setup that automatically discovers test_*.c files.
run all tests: ```make -C tests test```
clean test binaries: ```make -C tests clean```
```\nwhere to contribute\n```
there are several areas where contributions are welcome, including lexer development, parsing, AST design, numerical evaluation, expression simplification, symbolic differentiation, testing and documentation.
feel free to explore the codebase and open an issue to discuss an idea or report a problem.
code guidelines
sym is written in C. please keep the code simple, readable and consistent with the existing project structure.
avoid unnecessary dependencies and complicated abstractions. prefer small functions with clear responsibilities.
add tests when introducing new functionality or fixing bugs.
pull requests
for larger changes, please open an issue first so we can discuss the approach.
keep pull requests focused on a specific change and include a short description of what was changed and how it was tested.
make sure existing tests pass before submitting a pull request.
communication
questions, suggestions, bug reports and discussions are welcome through GitHub Issues and Discussions.
```\nlicense\n```
by contributing to sym, you agree that your contributions will be distributed under the BSD 2-Clause License, the same license used by the project.
thanks for helping make sym better!
