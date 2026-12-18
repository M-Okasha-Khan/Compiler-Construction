# citu — the Citu compiler

`citu` compiles programs written in the **Citu** language into standalone native Linux
executables. It is written in C++17 with no third-party libraries, behaves like `gcc` on the
command line, and checks programs thoroughly (lexing, parsing, scoping, types, control flow)
before it generates any code. Everything is deterministic — no LLM or heuristics are involved.

```
source.citu -> Lexer -> Parser (AST) -> Semantic analyzer -> C code generator -> gcc -> native binary
```

## Build and install (Ubuntu)

```bash
sudo apt update
sudo apt install -y build-essential          # g++, gcc, make

unzip citu.zip && cd citu
make                                         # builds ./citu   (or: g++ -std=c++17 -O2 src/*.cpp -o citu)
make test                                    # runs the test suite (optional, ~1 second)

sudo cp citu /usr/local/bin/citu             # install  (or: sudo make install)
citu --version
```

`citu` uses `gcc` as its backend, so `gcc` must be installed (it is, with `build-essential`).

## Usage

```
citu <input.citu> [-o <output>] [-c] [-Wall] [-v] [--emit-c]
```

| Option | Meaning |
|---|---|
| *(none)* | Compile and link to `a.out` (executable permissions set) |
| `-o <file>` | Write the executable (or the object file with `-c`) to `<file>` |
| `-c` | Compile to an object file (`<input-name>.o` by default) without linking |
| `-Wall` | Enable warnings: unused variables, variables set but never used, unreachable code, statements with no effect |
| `-v` | Verbose: show each stage and the exact backend `gcc` command |
| `--emit-c` | Keep the generated C as `<input-name>.c` in the current directory |
| `-h`, `--help`, `--version` | Help / version |

Exit code is `0` only on success. It is `1` for CLI errors, missing input file, lexer / parser /
semantic errors, or a failed backend `gcc`. The output file is built under a temporary name and
renamed only on success, so a failed compile never leaves a broken executable; the temporary C
file is always deleted (unless you asked for `--emit-c`).

```bash
citu examples/hello.citu -o hello && ./hello
citu examples/valid.citu -Wall -o valid && ./valid
citu examples/invalid.citu -o bad        # prints errors, exits 1, creates nothing
citu examples/hello.citu -c              # hello.o
citu examples/hello.citu -v --emit-c     # stages + gcc command, keeps hello.c
```

Errors look like gcc's, with the source line and a caret:

```
examples/invalid.citu:7:20: error: cannot convert 'float64' to 'int32' in the initializer of 'a' (narrowing needs an explicit cast, e.g. int32(expr))
    7 |     int32 a medalo 3.5;
      |                    ^
```

## The Citu language

| Construct | Citu syntax |
|---|---|
| Variable declaration | `int32 x;` or `int32 x medalo 5;` (several: `int32 a medalo 1, b;`) |
| Assignment | `x medalo 10;` |
| Arithmetic | `x medalo a + 5 * b;` (`+ - * / %`, unary `-`, parentheses) |
| Comparison | `x > 10` (`< <= > >= == !=`) |
| Logic | `&&`, `\|\|`, `!` on `bool` values; literals `sach` (true) and `jhoot` (false) |
| If | `agar (x > 10) shuro ... khatam` |
| If / else | `agar (x > 10) shuro ... khatam magar shuro ... khatam` |
| Else-if | `agar (...) shuro ... khatam magar agar (...) shuro ... khatam magar shuro ... khatam` |
| While | `jabtak (x > 10) shuro ... khatam` |
| Print | `likho(x);` — several values: `likho("x =", x);` (space separated, newline at the end) |
| Break / continue | `roko;` / `jari;` |
| Function | `kaam int32 add(int32 a, int32 b) shuro wapas a + b; khatam` |
| Return | `wapas expr;` (`wapas;` in `void` functions) |
| Cast | `int32(x)`, `int64(x)`, `float64(x)` |
| Comments | `// line` and `/* block */` |

`shuro` ... `khatam` play the role of `{` ... `}`.

### Types
`int32`, `int64`, `float64`, `bool`, and `void` (function results only). String literals such as
`"hello\n"` exist only as arguments of `likho` (escapes: `\n \t \r \\ \"`).

Implicit conversions are widening only: `int32 -> int64 -> float64`. Anything narrowing
(`float64 -> int32`) or between `bool` and numbers is an error — use a cast for numbers.
Conditions of `agar` / `jabtak` must be `bool`; `x > 10` is `bool`, a bare `x` is not.

### Program structure
A program is a list of functions. Execution starts at `kaam int32 main() shuro ... khatam`
(`main` takes no parameters and returns `int32` — the process exit code — or `void`).
Functions may be called before they are defined. Recursion works.

### Decisions on points the brief left open
These are defined once and enforced identically by the lexer, parser, analyzer and code generator.

* **Assignment is `name medalo expression;`.** The brief's `medalo 10;` is read as shorthand for
  this; the variable name is always required. A plain `=` is rejected with a hint to use `medalo`.
* **`agar` and `jabtak` bodies need `shuro ... khatam`; conditions need parentheses.**
* **`magar` may be followed by a `shuro ... khatam` block, by another `agar` (else-if), or by one
  single statement** (this covers the brief's `magar ''code''` with no block markers).
* **`likho(...)`: the trailing `;` is optional** (the brief shows it without one). Every other
  simple statement requires `;`.
* **Expression statements are allowed**, so `x > 10;` is valid (with `-Wall` it warns
  "statement has no effect"). Calls as statements are fine.
* **Scoping:** every `shuro ... khatam` block is its own scope; inner blocks may shadow outer
  names; declaring the same name twice in one scope (parameters count) is an error. A variable may
  not be used inside its own initializer.
* **Missing `return`:** a non-void function must return on every path (`agar`/`magar` where both
  branches return counts). This is an error, not a warning.
* **Variables are zero-initialized** (`0`, `0.0`, `jhoot`) if declared without a value.
* **Runtime behaviour:** `int32`/`int64` arithmetic wraps on overflow; integer `/` and `%` by zero
  stop the program with `citu: runtime error: division by zero` and exit status 1 (a literal
  `x / 0` is a compile-time error); float division follows IEEE. Operands and call arguments are
  evaluated left to right. `float64` prints with up to 15 significant digits; `bool` prints as
  `sach` / `jhoot`.
* **Not included** (by design, to keep the language small): global variables, arrays, strings as
  values, user input, and `.5` / `5.` style float literals (write `0.5`, `5.0`).

## Semantic checks performed

Undeclared variables and functions · duplicate declarations (variables, parameters, functions) ·
block scoping and shadowing · variable used in its own initializer · types of initializers,
assignments, arithmetic, comparisons, logic operators, casts · `agar`/`jabtak` conditions must be
`bool` · call argument count and types · void function used as a value · `return` type and
presence · missing `return` on a path · `roko`/`jari` outside a loop · missing or malformed `main`
· literal division by zero.

`-Wall` adds: unused variable, variable set but never used, unreachable code (after `wapas`,
`roko`, `jari`), statement with no effect.

The parser recovers after a syntax error (synchronising at `;` and statement keywords), so one run
reports several problems. Semantic analysis only runs once the syntax is clean.

## Example programs

`examples/hello.citu`
```
kaam int32 main() shuro
    int32 x medalo 5;
    likho("Hello from Citu!");
    likho("x =", x);
    wapas 0;
khatam
```

`examples/valid.citu` — arithmetic, `agar`/`magar`, `jabtak`, functions, recursion (compiles and runs).

`examples/invalid.citu` — nine deliberate type / scope / call errors; `citu` exits 1 and writes no executable.

## Project layout

```
src/common.*    types, diagnostics (gcc-style messages with source line and caret)
src/lexer.*     tokens with line:column, comments, literals, lexical errors
src/ast.h       AST definitions
src/parser.*    recursive-descent parser with error recovery
src/sema.*      scopes, type checker, flow analysis, -Wall warnings
src/codegen.*   AST -> C (runtime helpers for safe division, ordered evaluation)
src/main.cpp    command-line driver, temp files, gcc invocation (fork/execvp)
tests/          valid / invalid / runtime programs + run_tests.sh   (make test)
examples/       hello, valid, invalid
```

Set `CITU_CC=<compiler>` to use a backend other than `gcc`.
