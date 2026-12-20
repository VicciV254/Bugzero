# Bugzero: language and compiler

Bugzero is a compact language for numeric exercises and byte-string programs with variables, expressions, decisions, and loops. Its compiler has six distinct stages: Flex scans source into tokens; a parser builds an abstract syntax tree (AST); semantic analysis resolves names, variable slots, and string/scalar types; intermediate code generation (ICG) translates the validated AST into a target-independent three-address IR with a string pool; optimization transforms that IR; and target code generation lowers optimized IR to Bugzero VM bytecode with a string constant pool, which the virtual machine executes.

The implementation uses C11 and Flex. The generated `scanner.c` is checked in beside the `.l` source so the generated output can be inspected. Regenerate it with `flex -o scanner.c lexer.l`.

## Project files

| File | Purpose |
| --- | --- |
| `language.md` | Language goals, syntax, rules, and worked examples |
| `grammar.ebnf` | Formal grammar; start symbol is `program` |
| `declaration-activity.bnf`, `declaration-activity.md` | CFG exercise for typed declarations, tokens, reserved words, regexes, and derivation |
| `declaration_activity.l` | Standalone Flex lexer for the declaration grammar exercise |
| `declaration_activity.c` | Generated C scanner for the declaration activity lexer |
| `declaration_activity.exe` | Windows token-dump demonstration build |
| `implementation.md` | Stage-by-stage compiler walkthrough and design decisions |
| `lexer.l` | Flex rules and C actions for token recognition |
| `scanner.c` | C scanner generated from `lexer.l` by Flex |
| `lang.h` | Shared token kinds and token record |
| `ast.h`, `ast.c` | Syntax tree node types, constructors, cleanup, and `--dump-ast` printing |
| `compiler.c` | Parser, semantic analysis and type checks, CLI, bytecode disassembler, and VM |
| `value.c`, `value.h` | Tagged runtime values, reference-counted immutable heap strings, and VM string constant pool |
| `icg.c`, `icg.h` | AST-to-IR intermediate code generation |
| `ir.c`, `ir.h` | Three-address IR, operands, string pool, labels, validation, printing, and ownership |
| `opt.c`, `opt.h` | IR constant folding and temporary simplification |
| `codegen.c`, `codegen.h`, `vm.h` | IR-to-VM-bytecode target code generation, VM opcode and constant-pool types |
| `eval.c`, `eval.h` | Checked arithmetic shared by the optimizer and VM |
| `bugzero.exe` | Windows command-line demo build |
| `examples/` | Valid programs and deliberate error examples |
| `tests/` | Smoke checks and exact golden tests for stdout, stderr, and exit codes |
| `build.ps1`, `Makefile` | Windows and Unix-like build entry points |

## Build

Install Flex (or `win_flex`) and a C11 compiler such as GCC or Clang, then run one of:

**Windows PowerShell (unverified/untested)**

```powershell
./build.ps1
```

**Linux, macOS, or a Unix-like shell**

```sh
make
```

The build regenerates `scanner.c` from `lexer.l`, then compiles the compiler, IR, optimizer, backend, and scanner into `bugzero` (or `bugzero.exe`). If you already have the generated scanner, compile directly with:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic compiler.c ast.c eval.c value.c ir.c icg.c opt.c codegen.c scanner.c -o bugzero
```

The PowerShell script `build.ps1` and the PowerShell test runner `tests/run-tests.ps1` (with its helper `tests/run-golden.ps1`) retain their updated source lists, including `value.c`, but they are **unverified/untested** in this environment because PowerShell was unavailable. No Windows build or test run was performed.

## Run the compiler

```sh
./bugzero examples/counter.bg
./bugzero --tokens examples/tokens.bg
./bugzero --dump-ast examples/demo.bg
./bugzero --dump-ir examples/demo.bg
./bugzero --dump-optimized-ir examples/demo.bg
./bugzero --dump-unoptimized-bytecode examples/demo.bg
./bugzero --dump-bytecode examples/demo.bg
```

The first command compiles and executes the program. `--tokens` prints tokens. `--dump-ast` prints the semantically validated syntax tree. `--dump-ir` prints unoptimized IR, and `--dump-optimized-ir` prints optimized IR. `--dump-unoptimized-bytecode` lowers the unoptimized IR to VM instructions; `--dump-bytecode` continues to lower optimized IR. Both bytecode inspection options display instructions without executing them.

String literals appear in `--tokens`, AST, IR, and bytecode inspection output in a quoted display form using `\"`, `\\`, `\n`, `\t`, `\r`, and `\xHH` for other non-printable or non-ASCII bytes. Runtime `print` instead writes the decoded raw bytes followed by a newline, with no quotes or escaping. Output uses text-mode `stdout`, so Windows newline translation applies to string output just as it does to integer output.

In Windows PowerShell, use the same commands with `.\bugzero.exe` in place of `./bugzero`; `tests/run-tests.ps1` is unverified/untested as noted above.

For `examples/counter.bg`, output is:

```text
55
```

For `examples/tokens.bg`, the beginning of the token stream is:

```text
   1  LET
   1  IDENTIFIER      answer
   1  ASSIGN
   1  INTEGER         6
   1  STAR
   1  INTEGER         7
   1  SEMICOLON
```

For `examples/demo.bg`, `let result = 4 + 2; print result;`, ICG emits `t1 = 4 + 2`, `result = t1`, `print result`; optimization folds this to `result = 6`, `print result`. `--dump-unoptimized-bytecode` shows `PUSH 4`, `PUSH 2`, and `ADD` before storing and printing the result. `--dump-bytecode` shows the optimized sequence starting with `PUSH 6`. Both commands display bytecode without running the VM; normal execution prints `6`.

## Run the checks

```sh
make test
```

On Windows, after building, run:

```powershell
./tests/run-tests.ps1
```

The smoke checks cover arithmetic precedence, boolean values, a branch, a loop, token output, folded/unfolded equivalence, and lexical, syntax, and runtime errors. Both test scripts also run the exact golden suite in `tests/golden/`: each case records expected stdout, stderr, and exit code, including mixed lexical/syntax/semantic errors, self-referential declarations, runtime errors that must not be folded, and string literals, escapes, concatenation, equality, inspection dumps, type errors, and decoded/runtime size limits.

An ASan/UBSan run uses the same suite:

```sh
make clean
make CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=address,undefined"
make test CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=address,undefined"
```

On Windows, after building, the unverified/untested test script is:

```powershell
./tests/run-tests.ps1
```

## Compiler stages

1. **Lexical analysis:** Flex applies the rules in `lexer.l` (`yylex()` in generated `scanner.c`). It recognizes keywords before the identifier rule, parses decimal integers, decodes string literals with their escapes up to 4096 decoded bytes, handles comments and whitespace, and records a line number for each token. String bytes use a dedicated token buffer rather than the 63-character identifier buffer.
2. **Syntax analysis:** `compiler.c` (`parse_program()`, `parse_statement()`, `parse_expression()`) builds an AST defined in `ast.h`/`ast.c`. A precedence-climbing expression parser implements the EBNF's operator tiers, and string literals become AST nodes owning a heap copy of the decoded bytes. Syntax errors keep their existing messages and lines, and parsing stops at the first lexical or syntax error.
3. **Semantic analysis:** `compiler.c` (`analyze_program()`, `analyze_stmt()`, `analyze_expr()`) walks the AST with a global symbol table. It rejects duplicate declarations, undeclared names, and more than 256 variables, assigns variable slots, and records each variable's scalar or string type. It rejects string/scalar mixing in arithmetic, assignment, `==`, and `!=`; strings in `if`/`while` conditions, unary `-`, unary `!`, and ordering comparisons; while `+` on two strings concatenates and `==`/`!=` compare string content. A declaration enters the symbol table after its initializer is analyzed, so `let x = x + 1;` still reports an undeclared `x`. Parsing completes before semantic analysis, so syntax errors take priority over semantic errors in mixed-error files; this change is documented in `implementation.md`.
4. **Intermediate code generation:** `icg.c` (`icg_generate()`) consumes the semantically validated AST and creates independent three-address instructions stored in `IRProgram` (`ir.h`). Operands are constants, named variables carrying their semantic slot, numbered temporaries, or string operands indexing the IR string pool. Labels and conditional/unconditional jumps represent branches and loops, and string concatenation and comparisons use distinct IR binary operations. The IR has no VM opcodes and carries source lines for later diagnostics.
5. **Code optimization:** `opt.c` (`ir_optimize()`) operates on the IR, folding constant numeric unary and binary operations and simplifying temporary copies. It never folds string concatenation or string comparisons. It calls checked arithmetic from `eval.c`, the same helpers used by the VM. Division/remainder by zero and overflow are not folded, so the original runtime operation and diagnostic remain. Runtime-dependent values are not treated as constants.
6. **Target code generation:** `codegen.c` (`codegen_generate()`) consumes optimized IR and emits Bugzero's stack VM bytecode. It copies the IR string pool into a VM constant pool of reference-counted immutable strings, resolves IR labels to bytecode addresses, maps semantic variable slots to VM loads/stores, and maintains stack-based expression results across numeric and string opcodes. The `disassemble()` routine in `compiler.c` displays bytecode; `execute()` runs it. VM values own string references, release them on stack/variable overwrite and cleanup paths, and enforce the 65,536-byte runtime concatenation limit. `print` writes string bytes raw plus a newline. This is VM bytecode generation, not native machine-code generation.

For `let result = 4 + 2; print result;`, inspect the stages with `--tokens`, `--dump-ast`, `--dump-ir`, `--dump-optimized-ir`, `--dump-unoptimized-bytecode`, and `--dump-bytecode`. `--dump-ir` stops after ICG; `--dump-optimized-ir` stops after optimization. The two bytecode options both run target code generation, but the unoptimized option skips the optimizer. All inspection options require successful semantic analysis and do not execute the program.

The formal rules and language behavior are described in [language.md](language.md) and [grammar.ebnf](grammar.ebnf). The test programs are examples of expected valid and invalid inputs; the error examples are intentionally not valid Bugzero programs.
