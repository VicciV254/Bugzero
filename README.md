# Bugzero: language and compiler

Bugzero is a small C-style language for numeric, byte-string, and array programs with variables, arrays, expressions, decisions, loops, top-level functions with prototypes and mutual recursion, `print` output, and built-in input and conversion operations. It supports signed 64-bit integers, booleans represented as `1` and `0`, top-level functions with typed parameters and `int`/`bool`/`string`/`void` annotations, function prototypes with earlier-declaration visibility, immutable byte strings, and fixed-length homogeneous `int`, `bool`, or `string` arrays with checked indexing, `length(name)`, and by-reference array parameters. Built-ins provide line input (`input()`), end-of-input probing (`eof()`), checked decimal conversion (`to_int`, `to_string`), and `length` for arrays and strings. It also supports file modules with top-level `import "path.bg" as alias;` declarations, file-local aliases, and qualified `alias.function(...)` calls to exported module functions, while module top-level variables and arrays remain private.

The compiler is written in C11 and uses Flex for scanning. It has six stages: lexical analysis produces tokens; syntax analysis builds an abstract syntax tree (AST); semantic analysis resolves functions, module imports, built-ins, names, variable slots, array types, and scalar/string types; intermediate code generation produces a target-independent three-address intermediate form (IR) with a string pool and one instruction stream per function; optimization transforms the IR without inlining calls or folding array or built-in operations; and target code generation lowers IR to Bugzero virtual-machine bytecode with function metadata, array instructions, and dedicated built-in opcodes. The virtual machine executes the bytecode with a bounded call-frame stack, reference-counted heap strings and arrays, and standard-input support for `input()` and `eof()`.

## Language specification

- [`language.md`](language.md) is the complete language specification, including behaviour, limits, error categories, arrays, built-ins, and a comparison with C.
- [`grammar.ebnf`](grammar.ebnf) is the formal grammar with start symbol `program`.
- [`implementation.md`](implementation.md) explains the compiler design and shows how to inspect every stage.

## Project files

| File | Purpose |
| --- | --- |
| `language.md` | Complete language specification, limits, errors, and C comparison |
| `grammar.ebnf` | Formal grammar; start symbol is `program` |
| `implementation.md` | Compiler architecture, stage walkthrough, and inspection commands |
| `lexer.l` | Flex rules and actions for token recognition |
| `scanner.c` | C scanner generated from `lexer.l` by Flex and checked in |
| `lang.h` | Token kinds, token record, and shared lexical limits |
| `ast.h`, `ast.c` | Syntax tree node types, constructors, cleanup, and AST printing |
| `compiler.c` | Parser, module loader, semantic analysis and type checks, command-line handling, bytecode disassembly, and virtual machine |
| `value.c`, `value.h` | Tagged runtime values, reference-counted immutable heap strings and fixed-length heap arrays, and the VM string constant pool |
| `icg.c`, `icg.h` | AST-to-IR intermediate code generation |
| `ir.c`, `ir.h` | Three-address IR, operands, string pool, labels, validation, printing, and ownership |
| `opt.c`, `opt.h` | IR constant folding and temporary simplification |
| `codegen.c`, `codegen.h`, `vm.h` | IR-to-VM bytecode generation, VM opcode definitions, and constant-pool types |
| `eval.c`, `eval.h` | Checked arithmetic shared by the optimizer and virtual machine |
| `Makefile`, `build.ps1` | Unix-like Make build and Windows PowerShell build entry point |
| `examples/` | Valid programs and deliberate error examples |
| `tests/` | Smoke checks, IR validation tests, and exact golden tests under `tests/golden/` |
| `bugzero`, `bugzero.exe` | Build products on Unix-like systems and Windows; ignored by Git |

## Build

Install Flex (or `win_flex`) and a C11 compiler such as GCC or Clang.

On Linux, macOS, or another Unix-like system:

```sh
make
```

The Makefile regenerates `scanner.c` from `lexer.l` when needed and compiles the C sources into `bugzero`. To remove build products:

```sh
make clean
```

If the checked-in `scanner.c` is current, compile directly without Make:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic compiler.c ast.c eval.c value.c ir.c icg.c opt.c codegen.c scanner.c -o bugzero
```

On Windows, `build.ps1` is the PowerShell build entry point and produces `bugzero.exe`. The PowerShell build file `build.ps1`, the PowerShell test runner `tests/run-tests.ps1`, and its helper `tests/run-golden.ps1` are provided but **untested** in this environment because PowerShell was unavailable. No Windows build or test run has been performed.

## Run the compiler

Run the compiler on a source file to compile, optimize, generate bytecode, and execute the program:

```sh
./bugzero examples/counter.bg
```

Output:

```text
55
```

To inspect the token stream without compiling further:

```sh
./bugzero --tokens examples/tokens.bg
```

Output:

```text
   1  LET             
   1  IDENTIFIER      answer
   1  ASSIGN          
   1  INTEGER         6
   1  STAR            
   1  INTEGER         7
   1  SEMICOLON       
   2  PRINT           
   2  IDENTIFIER      answer
   2  SEMICOLON       
   3  EOF             
```

The program in `tests/golden/programs/arithmetic_fold.bg` runs and prints `6`:

```sh
./bugzero tests/golden/programs/arithmetic_fold.bg
```

Output:

```text
6
```

Inspection options stop before execution and write the requested form to standard output:

| Option | Output |
| --- | --- |
| `--tokens` | Token kinds, line numbers, and literal/identifier text |
| `--dump-ast` | Semantically validated syntax tree with variable slots |
| `--dump-ir` | Unoptimized three-address IR |
| `--dump-optimized-ir` | IR after constant folding and simplification |
| `--dump-bytecode` | VM bytecode lowered from optimized IR |
| `--dump-unoptimized-bytecode` | VM bytecode lowered from unoptimized IR |

For example:

```sh
./bugzero --dump-ir tests/golden/programs/arithmetic_fold.bg
```

Output:

```text
  t1 = 4 + 2
  result = t1
  print result
```

Inspection options display string literals in quoted, escaped form using `\"`, `\\`, `\n`, `\t`, `\r`, and `\xHH` for bytes outside printable ASCII. Runtime `print` instead writes raw decoded bytes followed by a newline, with no quotes or escaping. Output uses text-mode `stdout`, so Windows newline translation applies to string output as it does to scalar output. Inspection options still reject lexical, syntax, and semantic errors, but they do not execute the program and therefore do not trigger runtime errors. Built-ins appear in IR dumps as `t = input()`, `t = eof()`, `t = to_int(t)`, `t = to_string(t)`, and string `t = length(t)` (array `length` keeps `t = length(a (slot N))`), and in bytecode dumps as operand-free `BUILTIN_INPUT`, `BUILTIN_EOF`, `BUILTIN_TO_INT`, `BUILTIN_TO_STRING`, and `BUILTIN_LENGTH` instructions (array `length` keeps `ARRAY_LEN a (slot N)`). Built-in calls produce no `CALL` lines or function headings. See [`implementation.md`](implementation.md) for the full stage-by-stage walkthrough.

## Run the checks

```sh
make test
```

The checks cover arithmetic precedence, boolean values, branches, loops, `for`/`while` control flow, `break` and `continue`, logical short-circuiting, functions, function prototypes and mutual recursion, module imports and qualified calls (path resolution, file-local aliases, exports and private state, visibility, cycles, missing files, duplicate and unknown names), `bool` normalisation, recursion limits, arrays, array bounds, `length`, array parameters, array lifetime, built-ins (`input`, `eof`, `to_int`, `to_string`, and string `length`), built-in typing and arity diagnostics, standard-input fixtures, built-in lifecycle cleanup and dumps, token output, IR validation, optimizer behavior, folded versus unfolded program output, lexical/syntax/semantic/runtime errors, and the exact golden suite in `tests/golden/` (529 cases). The golden suite records expected standard output, standard error, and exit status for every case, including string literals, escapes, concatenation, equality, function, prototype, module, array, built-in, and inspection dumps, control flow, type errors, runtime errors, and size limits. The run prints one `PASS` line per check, prints 573 `PASS` lines in total, ends with `All Bugzero checks passed.`, and reports no failures.

To run the same checks under AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
make clean
make CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=address,undefined"
make test CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=address,undefined"
```

This also prints 573 `PASS` lines and no sanitizer diagnostics.
