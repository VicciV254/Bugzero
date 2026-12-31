# The Bugzero language

## Language model

Bugzero is a C-style imperative language. A program is a sequence of top-level statements, function prototypes, and function definitions; top-level statements execute in source order. It has variables, arrays, expressions, decisions, loops, functions with prototypes and mutual recursion, and `print` output. It has no pointers, no manual memory operations, and no user-defined types. The Phase 7 specification adds function values, closures, and nested functions as **Planned** features under [Phase 7](#phase-7--first-class-and-nested-functions-); the current compiler still implements only the language described as Implemented.

The current language has three static value types; the **Planned** Phase 7 specification adds structural function types:

- **Int**: a signed 64-bit integer.
- **Bool**: a boolean value, `true` or `false`, represented at runtime as `1` or `0`.
- **String**: an immutable sequence of bytes built from double-quoted literals.

`int` and `bool` are the scalar value types; `string` is the string type. Array variables additionally hold fixed-length, homogeneous, heap-owned sequences of `int`, `bool`, or `string` elements; arrays are not values and cannot be copied, printed, compared, used in arithmetic, or returned. See [Arrays](#arrays).

A variable's static type is fixed when it is declared and cannot change. Int and bool convert in both directions as specified under [Types and values](#types-and-values), but there are no implicit conversions between strings and int or bool values. Every error is defined: lexical, syntax, semantic, and runtime errors stop compilation or execution with a diagnostic and a failing exit status; successful runs exit with status zero.

Everything described below as **Implemented** is present in the current compiler, including the Phase 5 built-ins under [Built-ins](#built-ins), the Phase 6 single-file function prototypes and earlier-declaration visibility for mutual recursion under [Functions](#functions), and the Stage 2b-1 module imports, path resolution, file-local aliases, qualified calls, exports, visibility, cycle detection, missing-file diagnostics, duplicate/unknown-name diagnostics, and Stage 2b-2 compile order, module initialization, path-aware runtime diagnostics, path-identity dumps, and whole-program module limits under the Phase 6 section of [Planned phases after Phase 5](#planned-phases-after-phase-5). Phase 7 function types, function values, closures, and nested functions are specified there as **Planned** and are not implemented; Phases 8 through 13 remain feature plans under [Planned phases after Phase 5](#planned-phases-after-phase-5) until their own specification stages.

## Lexical structure

Source is a sequence of bytes. Whitespace separates tokens and has no other effect: space, tab, carriage return, form feed, vertical tab, and newline.

| Element | Rule | Examples |
| --- | --- | --- |
| Identifier | ASCII letter or `_`, followed by letters, digits, or `_`; at most 63 characters; case-sensitive | `total`, `_limit2` |
| Integer literal | One or more decimal digits with a value from `0` through `9223372036854775807` | `0`, `922`, `007` |
| String literal | Double-quoted bytes with the escapes below; at most 4096 decoded bytes; cannot span lines | `"bugzero"`, `""`, `"line\nbreak"` |
| Keywords | Implemented: `let`, `print`, `if`, `else`, `while`, `for`, `break`, `continue`, `true`, `false`, `fn`, `return`, `int`, `bool`, `string`, `void`, `import`, `as` | `while` |
| Arithmetic operators | `+`, `-`, `*`, `/`, `%` | `total + i` |
| Comparison operators | `==`, `!=`, `<`, `<=`, `>`, `>=` | `i <= 10` |
| Logical operators | `&&`, `\|\|` | `ready && count > 0` |
| Unary operators | `-`, `!` | `-4`, `!done` |
| Delimiters and separators | `(`, `)`, `{`, `}`, `[`, `]`, `;`, `,`, `->`, `.` | `print (2 + 3);`, `values[0]`, `math.add(2, 3)` |
| Update operator | `=` | `i = i + 1;` |

All keywords are reserved and cannot be identifiers. A single `&` or `|` is not an operator and is a lexical error. An identifier longer than 63 characters is a lexical error. An integer literal outside the signed 64-bit range is a lexical error; the magnitude `9223372036854775808` is rejected even after unary `-`, so the minimum signed 64-bit value is formed as `-9223372036854775807 - 1`. The Phase 6 keywords `import` and `as` and the punctuation token `.` are implemented; `.` is valid only as the separator in a qualified call `alias.function(...)`, and a stray `.` is a syntax error. Under the **Planned** Phase 7 specification, `fn` is also reused in function types and function references and `.` is also valid in the qualified function reference `fn alias.function`; no new keyword or token is added. `from` is not a keyword and remains an ordinary identifier.

Comments are whitespace:

- `//` starts a line comment that continues to the end of the line.
- `/*` starts a block comment that continues through the first `*/`. Block comments may span lines and do not nest. Reaching end of file before `*/` is a lexical error reported at the line where the comment opened.

Comment delimiters have no special meaning inside string literals.

String literals decode these escapes to one byte each: `\"` (double quote), `\\` (backslash), `\n` (newline, byte `0x0A`), `\t` (tab, byte `0x09`), and `\r` (carriage return, byte `0x0D`). Any other backslash sequence, a raw newline before the closing quote, a backslash immediately before a newline, or end of file before the closing quote is a lexical error. A literal whose decoded length exceeds 4096 bytes is a lexical error. String errors are reported at the line where the literal starts. Raw source bytes other than `"`, `\`, and newline are kept unchanged.

Bugzero has no floating-point values, Unicode escapes, string interpolation, or implicit number-to-string conversion.

## Types and values

`int` is a signed 64-bit integer. `bool` is a distinct static boolean type with the two values `true` and `false`, represented at runtime as `1` and `0`. `true` and `false` are keywords of type `bool`. Every `bool` value stored in a variable, array element, parameter, or return value is canonical `0` or `1`; converting an `int` into a `bool` context stores `true` (`1`) for every nonzero value, including negative values, and `false` (`0`) for zero.

A string value is an immutable byte sequence. String literals are the only string constants. Concatenation creates a new string; existing strings never change.

Each expression has one static type: `int`, `bool`, or `string`; `void` marks a call with no value. `int` and `bool` are the scalar types when a rule accepts either. Operations that require a scalar accept `int` or `bool` and convert or test them as follows:

- **Bool-to-int promotion:** where an `int` is expected, a `bool` operand or value converts to `1` for `true` and `0` for `false` without error. This applies to arithmetic operands, unary `-`, ordering and equality comparison operands, assignments to `int` variables, explicit `int` declaration initializers, `int` array initializer elements and writes, arguments to `int` parameters, and values returned from `int` functions.
- **Int-to-bool conversion:** where a `bool` is expected, an `int` operand or value converts to `true` (`1`) when nonzero, including negative values, and to `false` (`0`) when zero. This applies to explicit `bool` declaration initializers, assignments to `bool` variables, `bool` array initializer elements and writes, arguments to `bool` parameters, and values returned from `bool` functions. The conversion changes only the stored or returned value, never the source variable or expression.
- **Truth conditions and bool results:** `if`, `while`, and `for` conditions accept `int` or `bool`; `false` and zero are false, while `true` and every nonzero integer are true. `!`, `&&`, and `||` accept `int` or `bool` operands and produce `bool`; ordering and equality comparisons produce `bool`; and `true`/`false` literals and `eof()` have type `bool`. Their runtime values are `1` for `true` and `0` for `false`.
- There are no implicit conversions between strings and int or bool values. Mixing a string with an `int` or `bool` value where one side requires the other is a semantic error. `int[]` and `bool[]` remain distinct array types and do not convert to each other.

A variable's static type is fixed at declaration: an optional leading `value_type` selects `int`, `bool`, or `string`, and without one the initializer's static type is used (`let flag = true;` and `let isLess = 1 < 2;` declare `bool` variables, while `let n = true + 1;` declares an `int` variable). Assignment converts between int and bool as above but never changes the variable's type. Assigning a string to an int or bool variable, or an int or bool value to a string variable, is a semantic error. Type diagnostics name the precise static types `int`, `bool`, and `string`: rules accepting either scalar type say `int or bool`, and mismatch messages report the actual type found. Examples are `argument 1 of function 'f' must be bool, got string`, `argument 1 of function 'f' must be string, got int`, `function 'f' must return int, got string`, `cannot assign a string to bool variable 'flag'`, `cannot assign a string to int variable 'n'`, `cannot assign a bool to string variable 's'`, `cannot assign an int to string variable 's'`, `cannot initialize bool variable 'flag' with string`, `cannot initialize int variable 'n' with string`, `cannot initialize string variable 's' with bool`, `cannot initialize string variable 's' with int`, `array 'a' expects bool elements, got string`, `array 'a' is declared bool[] but element 1 has type string`, `array 'a' is declared string[] but element 1 has type int`, `operator '+' cannot mix strings with int or bool`, `if condition must be int or bool, not string`, and `array index must be int or bool, not string`. Int and bool never produce a type-mismatch diagnostic in scalar positions because their conversions are defined, except when the required type is `string`.

**Planned Phase 7 function types and values.** A function type is written `fn(T1, T2, ...) -> R`, with parameter types and a return type. Each parameter type is `int`, `bool`, `string`, an array parameter type (`int[]`, `bool[]`, or `string[]`), or another function type; `R` is `int`, `bool`, `string`, `void`, or another function type. Function types are structural: two function types are identical only when their parameter lists and return types are identical in order, with `int` and `bool` distinct and no conversions between function types. Arrays remain non-values and cannot be returned or hold function values, so there are no function-array or array-return function types. A function declaration's function type is its declared parameter and return signature, and `fn name` (or `fn alias.name` for an exported module function) produces a function value of that type. A function value is a callable closure handle; copying it or storing it in a variable, parameter, or return value shares the same closure, and calling it follows its function type's signature. Function values cannot be printed, compared, used in arithmetic or conditions, or converted to any other type, and a `void`-returning function value produces no value. A function-typed variable, parameter, or return value requires an exactly matching function type; an initializer without an explicit annotation infers the function type of its expression. Function types print in diagnostics using the same `fn(T1, T2) -> R` notation, with `fn() -> void` for an empty parameter list returning `void`. Call-site scalar conversions and array exactness still apply to a function value's arguments according to its function type.

## Statements

```bugzero
let [type] name = expression;
let [value_type] name[] = {expression, ...};
let [value_type] name[N] = {expression, ...};
name = expression;
name[index] = expression;
print expression;
if (expression) statement else statement
while (expression) statement
for (init; condition; update) statement
break;
continue;
return;
return expression;
name(arguments);
{ statement ... }
```

- **Declaration:** `let [type] name = expression;` evaluates the initializer and introduces `name` in the innermost enclosing scope. Currently `type` is an optional `value_type`; the **Planned** Phase 7 specification also accepts a function type as the annotation on a scalar declaration and as the inferred type of its initializer, as described under [Types and values](#types-and-values). When `value_type` is omitted, the variable's static type is the initializer's static type (`int`, `bool`, or `string`; a function type under Phase 7). When an explicit `int`, `bool`, or `string` is present, the initializer must be a type accepted by that annotation: `int` accepts `int` or `bool` (promoting `bool`), `bool` accepts `bool` or `int` (normalising to canonical `bool`), and `string` accepts only `string`. Thus `let bool flag = 1;` stores `true` and `let int count = true;` stores `1`, while `let bool flag = "x";`, `let int n = "x";`, and `let string s = true;` are semantic errors (`cannot initialize bool variable 'flag' with string`, `cannot initialize int variable 'n' with string`, and `cannot initialize string variable 's' with bool`). The name becomes visible after its declaration and remains visible to the end of that scope. A declaration's initializer is checked before its name is added, so `let x = x + 1;` reports `x` as undeclared. A name may be redeclared in a nested scope, but not twice in the same scope. Array declarations use the forms and rules under [Arrays](#arrays) and accept the same optional leading value type for their element type.
- **Variable update:** `name = expression;` evaluates the expression and stores it in an existing variable. The variable's static type does not change: an `int` target accepts `int` or `bool` (promoting `true` to `1`), a `bool` target accepts `bool` or `int` (converting nonzero to `true` and zero to `false`), and a `string` target accepts only a string. Assignment to an int or bool variable from a string, or to a string variable from an int or bool, is a semantic error: `cannot assign a string to int variable 'n'`, `cannot assign a string to bool variable 'flag'`, `cannot assign an int to string variable 's'`, and `cannot assign a bool to string variable 's'`. It does not declare a name; an undeclared name is a semantic error. An array element update `name[index] = expression;` is described under [Arrays](#arrays); assigning to a bare array name is a semantic error.
- **Print:** `print expression;` writes its value to standard output followed by a newline (described under [Print and output](#print-and-output)).
- **If:** `if (condition) statement` runs the statement when the condition is true. The optional `else` branch runs when it is false. A condition must be an `int` or `bool`, never a string; zero is false and every nonzero value is true. A dangling `else` binds to the nearest unmatched `if`. Each branch is a single statement, usually a block; a declaration (`let`) cannot be the direct body of `if` or `else` and must be wrapped in braces. A string condition is a semantic error `if condition must be int or bool, not string`.
- **While:** `while (condition) statement` evaluates the `int` or `bool` condition before every iteration. Zero skips or ends the loop; nonzero runs the body and repeats. A string condition is a semantic error `while condition must be int or bool, not string`. A declaration (`let`) cannot be the direct body of `while` and must be wrapped in braces.
- **For:** `for (init; condition; update) statement` runs `init` once before the first check, evaluates the `int` or `bool` `condition` before every iteration, and runs `update` after the body and after a `continue`. Empty `condition` means true. `init` is a declaration without its trailing semicolon (`let [value_type] name = expression` or an array declaration), a variable update without its trailing semicolon (`name = expression`), or empty. `update` is a variable update without its trailing semicolon, or empty; indexed array updates are statements, not for-update syntax. The header uses `;` separators exactly as in C, and the body is one statement. A string condition is a semantic error `for condition must be int or bool, not string`. The for statement has its own scope covering the initializer, condition, update, and body. A declaration in `init` is unavailable after the loop, and separate loops may each declare the same name.
- **Break:** `break;` exits the innermost enclosing `for` or `while` loop. Outside a loop it is a semantic error, `break outside loop`.
- **Continue:** `continue;` skips the rest of the innermost enclosing loop body and continues that loop: a `for` runs its `update` and then rechecks its `condition`; a `while` rechecks its `condition` immediately. Outside a loop it is a semantic error, `continue outside loop`.
- **Return and call statements:** `return;`, `return expression;`, and `name(arguments);` are described under [Functions](#functions). Function prototypes and definitions themselves are currently valid only at top level; the **Planned** Phase 7 specification also permits them as block items inside a function body, with the lexical rules in [Phase 7](#planned-phases-after-phase-5).
- **Block:** `{ ... }` contains zero or more statements, executed in order, and introduces a lexical scope. Declarations belong to that block, may shadow names from enclosing scopes, and are unavailable after the block ends. Top-level declarations belong to the program scope. Under the **Planned** Phase 7 specification, blocks inside a function body may also contain nested function prototypes and definitions as block items; a nested function declaration cannot be the direct body of `if`, `else`, `while`, or `for` without a block, and nested declarations are not accepted in a block at top level.

A declaration executes when control reaches it. Because Bugzero has structured control flow (no `goto`), block scoping, and forbids bare declarations as the direct body of `if`, `else`, or `while`, a variable can only be read in its scope after its declaration has executed; see [Uninitialized variables](#uninitialized-variables).

## Expressions and precedence

Primary expressions are integer literals, `true`, `false`, string literals, identifiers, indexed array element reads (`name[index]`), function calls, qualified calls (`alias.function(arguments)`), and parenthesized expressions. A qualified call is another primary call expression and call statement with the same precedence and argument rules; see the Phase 6 section under [Planned phases after Phase 5](#planned-phases-after-phase-5). Under the **Planned** Phase 7 specification, primary expressions also include function references `fn name` and `fn alias.function` and value calls `(expression)(arguments)`; function types appear in declarations and signatures, not as expression operators. A direct call `name(...)` or `alias.name(...)` keeps its existing resolution and arguments-only evaluation order, while a value call evaluates its parenthesized callee expression first and then its arguments from left to right. Function values remain primary values only and do not add operators or precedence levels. Operators, from highest to lowest precedence:

| Level | Operators | Associativity | Example |
| --- | --- | --- | --- |
| 1 | unary `-`, `!` | right to left | `-(1 + 2)`, `!false` |
| 2 | `*`, `/`, `%` | left to right | `6 * 7 % 5` |
| 3 | `+`, `-` | left to right | `1 + 2 * 3` is `7` |
| 4 | `<`, `<=`, `>`, `>=` | left to right | `score >= 70` |
| 5 | `==`, `!=` | left to right | `answer != 0` |
| 6 | `&&` | left to right | `ready && count > 0` |
| 7 | `\|\|` | left to right | `done \|\| retry` |

Parentheses specify evaluation order explicitly. Int and bool binary operands evaluate from left to right; `&&` and `||` evaluate their right operand only when needed, as described below. Execution stops at the first runtime error that actually occurs. Unary operators accept `int` or `bool` operands; strings are rejected statically.

- **Unary `-`:** negates an `int`; a `bool` operand converts to `int` (`true` to `1`, `false` to `0`) before negation, and the result has type `int`. Negating the minimum signed 64-bit value is a runtime error (`integer overflow in unary negation`). A string operand is a semantic error `unary '-' is not supported for strings`.
- **Unary `!`:** takes an `int` or `bool` operand and produces a `bool`: `true` for false or zero and `false` for true or nonzero, with runtime value `1` or `0`. A string operand is a semantic error `unary '!' is not supported for strings`.
- **`+`:** adds two `int` or `bool` operands with checked signed 64-bit arithmetic, promoting a `bool` operand to `int`, and produces an `int`; or concatenates two strings into a new string. Mixing a string with an `int` or `bool` is a semantic error `operator '+' cannot mix strings with int or bool`.
- **`-`, `*`, `/`, `%`:** `int` and `bool` operands only, with a `bool` operand promoted to `int`; the result has type `int`. A string operand is a semantic error `operator '%s' cannot be used with strings`. Signed overflow is a runtime error. Division truncates toward zero, and remainder has the sign of the dividend, so `-7 / 2` is `-3`, `-7 % 2` is `-1`, and `7 % -2` is `1`. Division or remainder by zero is a runtime error. `INT64_MIN / -1` is a runtime overflow error; `INT64_MIN % -1` is defined as `0`.
- **Ordering `<`, `<=`, `>`, `>=`:** compare two `int` or `bool` operands, promoting a `bool` operand to `int`, and produce a `bool` (`true`/`false`, runtime `1` or `0`). Strings are rejected statically with `operator '%s' is not supported for strings`.
- **Equality `==`, `!=`:** compare two `int` or `bool` operands, promoting a `bool` operand to `int`, or two strings, and produce a `bool` (`true`/`false`, runtime `1` or `0`). String equality compares bytes exactly. Comparing a string with an `int` or `bool` is a semantic error `operator '%s' cannot compare strings with int or bool`.
- **Logical `&&`, `||`:** require two `int` or `bool` operands and produce a `bool` (`true`/`false`, runtime `1` or `0`); string operands are semantic errors such as `operator '&&' is not supported for strings`. `&&` evaluates its right operand only when the left operand is true or nonzero; `||` evaluates its right operand only when the left operand is false or zero. Both associate left to right, and `&&` binds tighter than `||`; both bind less tightly than `==` and `!=`. A skipped right operand has no effect and cannot raise a runtime error, so `0 && (1 / 0)` produces `false` (`0`) and `1 || (1 / 0)` produces `true` (`1`) without error.

## Strings

String literals are immutable byte strings of at most 4096 decoded bytes. The empty string `""` is valid. `+` concatenates two strings. `==` and `!=` compare two strings by exact byte content and produce a `bool` (`true`/`false`, runtime `1` or `0`), so a string comparison may be used as an `if` or `while` condition or with `!`.

In the current language, strings do not support ordering comparisons, unary `-`, unary `!`, arithmetic other than `+`, logical `&&` or `||`, or use as an `if`, `while`, or `for` condition. Mixing strings and `int` or `bool` values in `+`, `-`, `*`, `/`, `%`, `==`, `!=`, ordering comparisons, `&&`, or `||` is a semantic error. A variable update must preserve the variable's static type; assigning between a string and an `int` or `bool` is a semantic error. String indexing and character access, substrings, and string ordering are planned for Phase 11 under [Planned phases after Phase 5](#planned-phases-after-phase-5); `s[i]` is a semantic error in the current language.

At runtime, concatenation may produce a string of at most 65,536 bytes. A concatenation whose result would exceed that limit is a runtime error and stops the program.

String inspection options such as `--tokens`, `--dump-ast`, `--dump-ir`, `--dump-optimized-ir`, `--dump-bytecode`, and `--dump-unoptimized-bytecode` display strings quoted with `\"`, `\\`, `\n`, `\t`, `\r`, and `\xHH` for other bytes outside printable ASCII. This display form is only for inspection; `print` writes raw bytes. In `--dump-ir` and `--dump-optimized-ir`, every variable operand prints with its slot as `name (slot N)`, including shadowed declarations, parameters, array variables, and internal scratch variables printed as `$tmpN (slot N)`; numbered temporaries `tN` print without slots. Bytecode `LOAD`, `STORE`, and array instructions always print variable slots in the same `name (slot N)` form, including scratch variables. Entry-file function names print verbatim, while module function headings and call instructions use the normalized entry-relative `<module-identity>.<function>` identity; neither function names nor module identities receive slots; see [Functions](#functions) and Modules.

## Print and output

`print` writes one value to standard output and appends a newline:

- An `int` prints as a decimal signed integer; a `bool` prints as `1` for `true` and `0` for `false`.
- A string prints its raw decoded bytes with no surrounding quotes and no escaping, followed by the newline.

Output uses text-mode `stdout`, so on Windows newline translation applies to string output as it does to `int` and `bool` output. There are no format specifiers, separators, or conversions between strings and `int` or `bool` values.

## Uninitialized variables

A variable can only be read in its scope after its declaration has executed, and a declaration cannot be skipped by source-level control flow: Bugzero has no `goto`, blocks and `for` loops confine their declarations to their own scopes, and bare declarations are rejected as the direct body of `if`, `else`, or `while`. A reference before a declaration or outside its scope is a semantic error. Reading a variable whose declaration has executed yields its latest stored value. With functions, a top-level variable declared before a function definition is a global visible in that function body, and top-level source order guarantees its initializer has run before any call to that function; globals declared after the definition are not visible, and parameters or body variables may shadow earlier globals. The virtual machine keeps a runtime check against reading an uninitialized slot as a defensive invariant, not a reachable error from source programs, so uninitialized reads can never produce undefined behavior.

## Limits

| Item | Limit | Violation |
| --- | --- | --- |
| Identifier length | 63 characters | Lexical error |
| Integer literal magnitude | `0` through `9223372036854775807` | Lexical error outside the signed 64-bit range |
| String literal | 4096 decoded bytes | Lexical error |
| Concatenation result | 65,536 bytes | Runtime error |
| Array length | 1 through 65,536 elements | Semantic error |
| Input line | 65,536 bytes of returned line content | Runtime error `input line exceeds 65536 bytes` |
| Input line NUL byte | No NUL byte (`0x00`) in the line | Runtime error `input line contains a NUL byte` |
| Declared variables | 256 source variable declarations across the whole program (the entry file and every imported module compiled once), including definition parameters, array declarations, and variables declared in function bodies; import declarations and prototype parameter names do not count | Semantic error |
| Compiled program instructions | 65,536 per program, including top-level code and all function bodies across the entry file and each imported module compiled once | Semantic error |
| Runtime evaluation stack | 4,096 values | Runtime error |
| Call depth | 256 active user function frames | Runtime error |

These limits apply to the whole program. Imports and prototype parameter names are documentation only and do not occupy slots or count toward the 256-declaration limit; parameters of function definitions do count. A shared module reached through more than one importer is counted once for both limits. A declaration-limit diagnostic is reported at the offending declaration's module source path and line, and an instruction-limit diagnostic is reported at the source path and line of the instruction that would exceed 65,536; see [Planned phases after Phase 5](#planned-phases-after-phase-5).

## Errors and diagnostics

Every error writes a diagnostic to standard error in the form:

```text
<path>:<line>: <category>: <message>
```

The process exits with a failure status. The categories are:

- **`lexical error`**: an invalid source token, including unexpected characters, an identifier longer than 63 characters, an integer literal outside the signed 64-bit range, an invalid string escape, an unterminated string, a string literal longer than 4096 decoded bytes, or an unterminated block comment.
- **`syntax error`**: the token sequence does not match the grammar, such as a missing `;`, `)`, `}`, or expression.
- **`semantic error`**: a statically invalid program, including a duplicate declaration, undeclared name, type mismatch between a string and an `int` or `bool` in an initializer, assignment, argument, return, array element, operator, or condition, invalid array length or initializer, array element or index type mismatch, mismatch between `int[]` and `bool[]`, misuse of an array name or built-in call, invalid array parameter or argument, more than 256 declared variables, or a program exceeding 65,536 compiled instructions. It also covers duplicate or undeclared functions, wrong argument count or type, using a void call as a value, `return` outside a function or with the wrong form or type, and the 256-variable limit counting every definition parameter, array declaration, and body declaration. The built-ins add semantic errors for user function definitions and prototypes using a reserved built-in name and wrong built-in argument counts or types. Function prototypes add semantic errors for duplicate prototype parameter names, prototype/definition and declaration signature conflicts, duplicate definitions, unresolved prototypes, and reserved built-in prototype names. String indexing such as `s[i]` is a semantic error in the current language; string indexing is planned for Phase 11. Module imports add semantic errors for invalid module paths, import cycles, duplicate imports and aliases, unknown aliases and exported names, and missing or unreadable module files; the whole-program declaration and instruction limits are reported at the offending module's source path and line. These are specified under [Planned phases after Phase 5](#planned-phases-after-phase-5).
- **`runtime error`**: a defined failure while executing a successfully compiled program, including division or remainder by zero, signed integer overflow or invalid negation, exceeding the 65,536-byte concatenation limit, an out-of-bounds array index, exceeding the 4,096-value evaluation stack, or (as a defensive invariant) reading an uninitialized slot. It also covers exceeding 256 active call frames and a non-void function reaching its closing brace without returning a value. The built-ins add runtime errors for calling `input()` at end of input, an input line exceeding 65,536 bytes, an input line containing a NUL byte, and invalid or out-of-range `to_int` arguments. Runtime errors raised while executing module code report that module's source path and the failing expression or statement line; non-void fallthrough reports the function's closing-brace line and names the function with its entry-relative module path identity, and entry-file runtime diagnostics keep the entry path and bare function name.

Parsing completes before semantic analysis, so any lexical or syntax error found while parsing takes priority over semantic errors later in the program; the first such error reached stops compilation. Parsing covers the entry file and every loaded module before semantic analysis, and errors in a loaded module are reported at that module's source path and line. Otherwise the first semantic error in analysis order is reported, and at runtime the first error in execution order stops the program. No category covers undefined behavior because none is allowed.

## C comparison

The table compares each feature with C; features marked **Implemented** are present in Bugzero. Extensions assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5). The reason column explains deliberate differences.

| Feature | C behaviour | Bugzero behaviour | Reason for any difference |
| --- | --- | --- | --- |
| Int width and overflow (Implemented) | Signed integer width is at least 16 bits and implementation-defined (commonly 32 or 64); signed overflow is undefined behaviour. | Signed 64-bit integers; literals are checked against the signed 64-bit range; arithmetic overflow is a defined runtime error. | Fixed width and checked arithmetic give portable, deterministic diagnostics instead of undefined behaviour. |
| Division and remainder (Implemented) | Integer division truncates toward zero; division or remainder by zero is undefined behaviour; `INT_MIN / -1` can overflow. | Division truncates toward zero; remainder has the dividend's sign; division or remainder by zero is a runtime error; `INT64_MIN / -1` is a runtime overflow error and `INT64_MIN % -1` is `0`. | Eliminates undefined cases while keeping C's quotient and remainder signs. |
| Comparisons (Implemented) | Relational and equality operators return `int` `0` or `1`; operands follow C's conversions; pointers can be compared. | Ordering and equality operators on `int` and `bool` operands promote `bool` to `int` and produce `bool`; strings compare equal or unequal by exact bytes with `==` and `!=` and produce `bool`; ordering comparisons on strings and string/`int` or `bool` comparisons are semantic errors in the current language (string ordering is planned for Phase 11). | `bool` results make comparison expressions type-precise, and explicit string equality prevents accidental numeric-style use of strings without nullable or pointer comparisons. |
| Truthiness (Implemented) | Conditions accept scalar values and pointers; zero and null are false, everything else is true; many expressions implicitly convert to truth values. | Conditions accept `int` or `bool` values; `false` and zero are false, while `true` and nonzero are true. Strings are rejected statically as conditions. | Accepting both scalar types while rejecting strings gives clear truthiness without ambiguous string conversion; strings have no null value. |
| Boolean values (Implemented) | `_Bool` / `bool` is a distinct type from integer types, with `true` and `false` as values/macros and integer conversions. | `bool` is a distinct static type with `true` and `false` values and runtime `1` and `0`. `bool` and `int` convert in both directions in the defined contexts: bool-to-int promotion yields `1`/`0`, and int-to-bool conversion yields `true`/`false` from nonzero/zero. | A distinct `bool` type makes boolean intent and result types explicit in every diagnostic and conversion, while defined bidirectional conversions retain C-style numeric use where it is unambiguous. |
| Bool conversion and normalisation (Implemented) | Converting an integer value to `_Bool` produces `0` when the value is zero and `1` for any nonzero value. | An explicit `bool` declaration, assignment, array element, parameter, or return value converts an `int` or `bool` to canonical `true`/`false` (runtime `1` or `0`); `true` is `1` and `false` is `0`. A `bool` function's result prints as `1` or `0`. | Matches C's `_Bool` conversion in every bool context while preserving `bool` as a distinct static type so storage, parameters, and return diagnostics stay precise. |
| Short-circuit operators (Implemented) | `&&` and `\|\|` evaluate left to right, short-circuit the right operand, accept scalar operands, and return `0` or `1`; `!` returns `0` or `1`. | `&&` and `\|\|` take `int` or `bool` operands, evaluate left to right with short-circuiting, reject strings statically, and produce `bool`; `!` also produces `bool`. `\|\|` has lower precedence than `&&`, which has lower precedence than equality. A skipped right operand cannot raise a runtime error. | Matches C's short-circuit control flow and canonical `1`/`0` values while making boolean results type-safe and rejecting strings statically. |
| For loops (Implemented) | `for (init; condition; update) statement` runs `init` once, checks `condition` before each iteration, and runs `update` after each body execution; any clause can be empty and an empty condition is always true. | Same C-style three-clause loop with a single statement body. `init` is `let [value_type] name = expression`, an array declaration, a variable update, or empty; `condition` is an `int` or `bool` expression or empty; `update` is a variable update or empty. Clauses omit their own trailing semicolons inside the header. An initializer declaration belongs to the `for` statement's own scope and is unavailable after the loop; separate loops may reuse its name. | Keeps familiar C loop evaluation and scoping while accepting explicit initializer types and independent loop declarations. |
| Break and continue (Implemented) | `break;` exits the innermost enclosing loop; `continue;` starts the next iteration of the innermost enclosing loop, skipping the rest of its body. | `break;` exits the innermost `for` or `while`; `continue;` skips the rest of the body, running a `for` update before rechecking its condition or rechecking a `while` condition immediately. Using either outside a loop is a semantic error. | Matches C loop control with explicit static diagnostics for misuse outside a loop. |
| Scope (Implemented) | Each block introduces a lexical scope; inner declarations may shadow outer names; `for` initializer declarations belong to the for statement. | Top-level declarations belong to the program scope. Names become visible after declaration through the end of the scope; lookup and assignment use the nearest visible declaration. Same-scope duplicates, use before declaration, and access after scope exit are semantic errors. Each `for` has its own scope. | Lexical visibility prevents accidental sharing while allowing deliberate shadowing. |
| Functions (Implemented) | Functions have return types and typed parameters; calls pass arguments; recursion is allowed; unmatched returns and stack exhaustion can be undefined or implementation-dependent. | Top-level `fn name(type parameter, ...) -> return_type { ... }` definitions and `fn name(type parameter, ...) -> return_type;` prototypes with arrow return types; `int`, `bool`, and `string` are distinct parameter and return types, and `void` is a return type with no value. A call may name a function whose prototype or definition appears earlier, or the function currently being defined; direct self-recursion needs no prototype, and mutual recursion requires each target's prototype or definition in scope before the call. Nested functions and function values are planned for Phase 7; module imports, qualified calls, compile order, path-identity dumps, and whole-program module limits are implemented for Phase 6. Parameters and body variables are block-scoped; earlier top-level globals are visible and may be shadowed, while later globals are not visible. Arguments evaluate left to right and are checked statically for count and static type, with `int`/`bool` conversions allowed. A non-void function returns via `return expression;` matching its declared type; falling off the end is a defined runtime error, and exceeding 256 active frames is a defined runtime error with full cleanup. | Explicit signatures and checked returns fit the typed value model; declaration-before-use, prototypes, and bounded frames turn undefined fallthrough and unbounded recursion into defined diagnostics. |
| Prototypes and mutual recursion (Implemented) | C allows prototypes that declare a function signature before its definition, permits compatible repeated declarations, diagnoses conflicting declarations, and allows mutually recursive functions when their signatures are visible. | **Implemented:** top-level `fn name(type param, ...) -> return_type;` prototypes declare a signature before the body; a definition must match name, parameter types (including array element types), parameter count, and return type; matching repeated prototypes are allowed, conflicting declarations and duplicate definitions are semantic errors, and every prototype requires a definition. A call may name any function whose prototype or definition appears earlier in the file, or the function currently being defined, so mutual recursion requires each target's signature in scope before the call; a later-only declaration is still undeclared at the call. Prototypes emit no instructions or headings, and their parameter names are documentation only and do not occupy slots or count toward the 256-declaration limit. | Explicit C-style signatures give the clearest call-site count and type checks and definition-mismatch diagnostics, while earlier-declaration visibility makes mutual recursion explicit and deterministic. |
| Modules (Implemented for Phase 6 Stage 2b-2) | C uses headers, source files, and external linkage; declarations are textually included, external names share one linker namespace, and missing or duplicate symbols are diagnosed at compile or link time. | **Implemented:** each file is a module identified by its resolved source path; `import "path.bg" as alias;` declares an alias valid only in that file for qualified calls, with the path resolved relative to the importing file and `.` and `..` normalized. All top-level functions are exported automatically; top-level variables and arrays remain private. Calls use `alias.fn(...)`; `import` and `as` are keywords and `.` is a token valid only in qualified calls. Import cycles, duplicate aliases, duplicate imports of one resolved path in one file, unknown aliases, unknown exported names, invalid paths, and missing or unreadable files are semantic errors. Different files may use different aliases for the same module, and an alias may equal a local variable, array, or function name because dotted calls resolve aliases and bare names resolve as before. Compile order, module initialization, path-aware runtime diagnostics, path-identity dumps, and whole-program module limits are also implemented as specified below. | File-local aliases let each importer choose clear qualified call names without global name coordination, while resolved-path identity keeps module compilation independent of those aliases; functions-only exports and private top-level state prevent callers from directly mutating another module's variables or arrays. |
| Compile order, module initialization, path-aware runtime diagnostics, path-identity dumps, and whole-program module limits (Implemented for Phase 6) | C compilers receive translation units separately, rely on textual header inclusion and linking order, and impose implementation-dependent size limits. | **Implemented:** compilation follows the entry file's imports depth-first in source order and dependency-first post-order by first encounter, with the entry file last and each module compiled once. Each module's top-level statements execute once in source order before its importer's top-level statements; a function-only module adds no initialization output, and a diamond's shared module initializes once. The 256-declaration and 65,536-instruction limits apply to the whole program across the entry file and each imported module compiled once; imports and prototype parameter names do not count, and diagnostics identify the offending module's source path and line. IR and bytecode dumps print entry function names unchanged and module function headings and call targets with normalized entry-relative path identities using `/` separators, never absolute paths or aliases; variables and scratch slots keep the always-slot form without module prefixes. Runtime errors in module code report the module's source path and failing expression line, while entry-file diagnostics keep the entry path. | One entry file makes the module graph and compile order deterministic from source, while whole-program declaration and instruction limits preserve the existing bounded storage and code-size guarantees without double-counting shared modules, and path-identity dumps and runtime diagnostics stay readable and independent of the checkout location. |
| Array fixed size (Implemented) | Arrays have a fixed declared element count or are sized by an initializer; C99 adds variable-length arrays. | Fixed length set at declaration in the current language; no growth or variable-length arrays. Resizing and slicing are planned for Phase 9. | Bounded fixed storage keeps every failure defined and avoids variable-length allocation rules; planned Phase 9 defines dynamic sizing. |
| Array element types (Implemented) | Elements may have any complete type; arrays of arrays and multidimensional arrays are allowed. | Homogeneous `int`, `bool`, or `string` elements only in the current language; arrays of arrays and multidimensional arrays are planned for Phase 8. | One fixed element type per array gives every element, default, bounds check, and type diagnostic uniform behavior while covering the language's `int`, `bool`, and `string` value kinds; planned Phase 8 defines nested array types. |
| Array declarations and initializers (Implemented) | C declarations use `type name[N]` and leave omitted elements uninitialized for automatic storage; `let` is not C syntax. | `let name[] = {e1, ..., ek};` infers length `k`; `let name[N] = {e1, ..., ek};` has length `N` with `1 <= k <= N` and fills elements `k+1..N` with `0`, `false`, or `""`; `let name[N];` and uninitialized elements are not accepted. An optional leading element type (`int`, `bool`, or `string`) sets the element type for array declarations; without it, an all-`bool` initializer gives `bool`, an all-string initializer gives `string`, and an initializer mixing `int` and `bool` gives `int` with `bool` elements promoted. | Every array has an initializer and defined defaults, so no element is ever uninitialized, and explicit or inferred element types make every element's storage and conversion predictable. |
| Array indexing (Implemented) | `a[i]` reads and writes an element with two's-complement pointer arithmetic; the index may be any integer expression. | `name[index]` reads and `name[index] = expression;` writes one element; the index must be `int` or `bool` (a `bool` promotes to `1` or `0`), so a string index is a semantic error in the current language (string indexing is planned for Phase 11). | Restricts indexing to defined array operations without pointers or implicit string conversion. |
| Array bounds (Implemented) | Out-of-range indexing is undefined behaviour and is not required to be diagnosed. | Every index is checked at runtime; index `< 0` or `>= length` is a runtime error `index N is out of bounds for array 'name' of length L` at the indexing line. | Replaces undefined memory access with a deterministic, testable diagnostic. |
| Array length (Implemented) | Length is obtained from `sizeof`, a separate variable, or library conventions; `sizeof` is compile-time and pointer-sensitive. | `length(name)` is a built-in returning the array's length as an `int`; `length` is reserved as a built-in function name but may be used as a variable name. | A built-in length is needed to drive loops and avoids pointer decay and duplicated length variables. |
| Arrays as values (Implemented) | Array expressions decay to pointers and can be assigned, compared, printed as addresses, and returned. | In the current language, arrays are not values: they cannot be printed, assigned, used in arithmetic or comparisons, or returned; using an array name outside `length(name)` or an array function argument is a semantic error. Array values and array literals outside declarations are planned for Phase 8. | Current non-value arrays prevent unsafe decay, accidental element-wise aliasing, and ambiguous value semantics; planned Phase 8 defines explicit array-value behavior. |
| Array parameters (Implemented) | `type name[]` and `type name[N]` parameters adjust to pointers and alias the caller's elements; element writes are visible to the caller. | `int a[]`, `bool a[]`, and `string a[]` are function parameters; they receive the caller's array by reference, writes are visible to the caller, and element types must match. | Keeps C-style pass-by-reference without exposing pointers and bounds loss. |
| Bool array elements (Implemented) | Assigning an integer to a `_Bool` element converts zero to `0` and nonzero to `1`; `int` elements preserve the value. | Assigning an `int` or `bool` to a `bool` element stores `true` (`1`) for nonzero and `false` (`0`) for zero, including initializers and writes through parameters; an `int` element promotes a `bool` to `1` or `0` and preserves an `int`. | Matches C `_Bool` normalisation while preserving `bool` as a distinct static type with canonical `1` and `0` values. |
| Array storage and lifetime (Implemented) | C arrays have automatic, static, or manual storage; returning or freeing them risks dangling pointers and undefined behaviour. | Arrays are heap objects with the same reference-counted ownership as strings; copying a reference does not copy elements; the array and its string elements are released when the last reference is released, including on every return and error path and frame cleanup. | Provides deterministic memory safety without a garbage collector or manual pointers. |
| Array limits (Implemented) | C array lengths are limited by object size, `size_t`, and implementation resources; no language-wide 65,536-element cap exists. | Maximum length is 65,536 elements; each array declaration counts as one of the 256 variable declarations regardless of length; existing instruction and stack limits still apply. | Matches the existing 65,536-byte string and 65,536-instruction ceilings and keeps length and worst-case storage bounded and representable as `int`. |
| Array globals and scope (Implemented) | Global arrays have static storage; block and function declarations introduce scopes with shadowing rules similar to C. | Array declarations and array parameters follow the same scope and global rules as variables; a top-level array declared before a function is visible in its body, later globals are not, and parameters or body declarations may shadow it. | Reuses the existing lexical scope and global visibility model without a separate array namespace. |
| Array scope decisions (Implemented current limits; planned Phases 8–10) | C supports multidimensional arrays, initializer lists, pointer arithmetic, slicing idioms, and library sort/search operations. | Current arrays are fixed-length, one-dimensional, and named values. Multidimensional arrays, arrays of arrays, and array values and literals outside declarations are planned for Phase 8; resizing and slicing for Phase 9; and iteration constructs such as for-each plus library sorting and searching for Phase 10. `sizeof`, pointers and pointer arithmetic, empty initializers and initializer-free declarations, and non-empty array parameter brackets are kept out; see [Arrays](#arrays) and [Planned phases after Phase 5](#planned-phases-after-phase-5). | Planned phases add those array capabilities with explicit element types, bounds, and value rules; keep-outs avoid storage layout exposure, unchecked addresses, uninitialized elements, and unverified parameter lengths. |
| Array dumps (Implemented) | C compilers do not define a portable intermediate-code or bytecode dump format. | IR forms are `array_new type[N] {args}`, `t = a (slot N)[i]`, `a (slot N)[i] = t`, and `t = length(a (slot N))`; bytecode forms are `ARRAY_NEW type[N] k`, `ARRAY_GET a (slot N)`, `ARRAY_SET a (slot N)`, and `ARRAY_LEN a (slot N)`; every variable operand uses the same `name (slot N)` form as `int`, `bool`, and string variables, and no-array programs emit no new instructions. | Makes array operations inspectable with the same operand naming in every dump so operations, variables, and slots stay unambiguous. |
| Strings (Implemented) | No built-in string type; strings are usually byte arrays or pointers with library conventions, lengths, and manual or reference-managed storage; modifying a literal is undefined. | Immutable byte strings from double-quoted literals of at most 4096 decoded bytes; `+` concatenates up to 65,536 bytes; `==` and `!=` compare exact bytes and produce `bool`; strings cannot be ordered, negated, or used as conditions in the current language (string ordering is planned for Phase 11); invalid escapes and overlong literals are lexical errors. | Value semantics, explicit limits, and byte-exact comparison remove pointer and NUL-terminator hazards while keeping raw byte output. |
| Print (Implemented) | C has no built-in print statement; output uses library functions such as `printf`, `puts`, or `fwrite`, with format strings and control over newlines. | Built-in `print expression;` writes one `int` as decimal, one `bool` as `1` or `0`, or one string as raw bytes, always followed by a newline. | A single statement covers the language's `int`, `bool`, and `string` values without libraries or format-string interpretation. |
| `input` built-in (Implemented) | C line input uses `fgets` or `getline` and a buffer; newline retention varies, and end of input, errors, and empty input need return-value checks. | `input()` takes no arguments and returns the next standard-input line as a string without the trailing newline; a trailing carriage return before the newline is also removed. Calling it at end of input is a runtime error `input called at end of input` at the call line; a line above 65,536 bytes is a runtime error `input line exceeds 65536 bytes` at the call line, and a line containing a NUL byte is a runtime error `input line contains a NUL byte` at the call line. | Returns a value in the string type with defined errors and no buffer, pointer, or sentinel ambiguity. |
| `eof` built-in (Implemented) | C `feof` reports a flag only after a read attempts to pass end of input; programs combine read return values and `feof` to detect the end. | `eof()` takes no arguments, consumes no input, and returns a `bool`: `true` (runtime `1`) when standard input has no more data and `false` (`0`) otherwise. It distinguishes an empty line from end of input when used with `input()`. | Provides a direct end-of-input check with a typed boolean result without relying on a sentinel string or partial read result. |
| `length` built-in on strings (Implemented) | C string length uses `strlen`, which scans for a terminating NUL byte and fails to measure bytes after an embedded NUL; array length uses `sizeof` or separate conventions. | `length` accepts an array or string: arrays return their element count and strings return their decoded byte count, both as `int`. String indexing is planned for Phase 11. | Keeps length as one `int`-returning built-in over arrays and strings without NUL terminators or pointer decay. |
| `to_int` built-in (Implemented) | C conversion uses `atoi` or `strtol`; results vary with whitespace, base prefixes, partial parses, and overflow, and are reported through `errno` or sentinel values. | `to_int(string)` accepts an optional leading `-` followed by one or more decimal digits and nothing else; spaces, `+`, hexadecimal, other bases, and trailing characters are rejected. Invalid text is a runtime error `cannot convert 'TEXT' to int`; out-of-range values are a runtime error `integer out of range in to_int`. The argument must be a string statically and the result is `int`. | Uses one exact decimal grammar and checked 64-bit range with defined diagnostics instead of C conversion ambiguity. |
| `to_string` built-in (Implemented) | C conversion uses `printf`/`sprintf` formats or `itoa` with caller-supplied buffers, format strings, and implementation-specific behavior; boolean formatting is not built in. | `to_string(int or bool)` returns the decimal text with a leading minus for negative values; `true` and `false` print as `1` and `0`, so `to_string(true)` is `"1"` and `to_string(false)` is `"0"`. A string argument is a semantic error. | Provides one deterministic decimal conversion over both scalar types with no format strings, buffers, or locale dependence. |
| Uninitialized variables (Implemented) | Reading an uninitialized automatic variable is undefined behaviour; static/global objects are zero-initialized. | Under block scope, structured control flow (no `goto`), and the syntax ban on bare `let` bodies for `if`/`else`/`while`, a variable cannot be read before its declaration runs. The VM retains an uninitialized-slot runtime check as a defensive invariant (not reachable from source programs). | Replaces undefined values with static scoping plus a defensive runtime invariant. |
| Undefined behaviour (none allowed) (Implemented) | Signed overflow, division/remainder by zero, out-of-bounds access, uninitialized reads, invalid returns, and similar cases can be undefined. | Every failure is defined: lexical, syntax, semantic, or runtime diagnostics; arithmetic overflow, division/remainder by zero, invalid negation, uninitialized reads, array bounds failures, and size/stack/limit violations stop with runtime or semantic errors. | Bugzero is designed so programs never invoke undefined behaviour; failures are predictable and testable. |

## Functions

Functions are **Implemented**. The Phase 7 **Planned** specification adds function types, function values, closures, and nested functions; those additions are detailed under [Phase 7](#planned-phases-after-phase-5) and marked as planned in the summaries below. A function definition has this form:

```bugzero
fn name(parameter_type parameter, ...) -> return_type {
    statement ...
}
```

A function prototype declares a signature before its definition:

```bugzero
fn name(parameter_type parameter, ...) -> return_type;
```

- **Definitions and syntax:** `fn` and `return` are keywords, and `int`, `bool`, `string`, and `void` are reserved type keywords. Definitions and prototypes are accepted only at top level in the current language, alongside top-level statements; the **Planned** Phase 7 specification permits definitions and prototypes as block-scoped items inside function bodies and adds function-typed parameters and return types. The parameter list may be empty; parameters are comma-separated with the type before the name, as in `int count` or `string name`, with an optional empty `[]` array suffix after the name. Parameter types are currently `int`, `bool`, or `string`; Phase 7 also accepts a function type, while `void` is allowed only as a return type. Phase 7 also allows a function type as a return type. The arrow form `-> type` is the required return syntax. A definition has a block body; a prototype has the same header terminated by `;` and no body. Function names follow the identifier rules and must be unique among definitions in their scope. Every function definition is checked statically and contributes bytecode instructions even if never called; a prototype emits no function heading, instructions, or variable declarations.
- **Type annotations:** Bugzero has the three static types `int`, `bool`, and `string` described under [Types and values](#types-and-values); `int` and `bool` are the scalar types. `int` annotations accept `int` or `bool`, promoting a `bool` argument or return value to `1` or `0`; `bool` annotations accept `int` or `bool`, converting a nonzero value (including negative values) to `true` (`1`) and zero to `false` (`0`); `string` annotations accept only strings. A `bool` parameter always stores canonical `true`/`false` (`1`/`0`), including on later assignments, and a `bool` function always returns canonical `1` or `0`, which `print` displays as `1` or `0`. An `int` parameter or return value stores the `int` value, promoting a `bool` argument or result without changing static type compatibility. Conversions affect only the stored parameter or returned value, not the caller's expression or variable. `void` marks a function that returns no value and is not a value type. Under **Planned** Phase 7, a parameter or return type may also be a structural function type `fn(T1, ...) -> R`, which matches only the identical function type and does not convert to or from scalars, strings, or other function types; a `void`-returning function type is a valid value type only as a function type's return component, and a function value of that type produces no value when called.
- **Namespaces:** Functions and variables use separate namespaces. A function name may equal a variable name, including a top-level variable, parameter, or block-scoped variable. A call `name(...)` always resolves in the function namespace, even when a variable named `name` is visible; an identifier used as a value always resolves in the variable namespace. Function names never occupy variable slots. Under **Planned** Phase 7, nested functions join the lexical function namespace in their block while variables keep their own namespace; a function reference `fn name` resolves in that function namespace, and a parenthesized value call `(name)(...)` evaluates `name` in the variable namespace before calling its function value. Thus a function-typed variable named `name` is called as `(name)(...)`, while `name(...)` remains a direct function or built-in call.
- **Declaration before use:** A call may name any function whose prototype or definition appears earlier in the source file, or the function currently being defined (direct recursion). A prototype makes its function's signature visible from its declaration line onward, so a call can appear before the definition. A definition's signature is visible inside its own body, so direct self-recursion needs no prototype. A call to a function whose first prototype or definition appears later is a semantic error (`function 'name' is not declared`), even if a declaration appears later in the file. Mutual recursion works when each target's prototype or definition is in scope before the call: prototypes for both functions before either definition is one valid arrangement, and a prototype for the later-defined function before the first definition is another. A call resolved through a prototype uses the same argument checking, conversions, return behavior, frames, call depth, and cleanup as a call to a definition. Qualified calls into imported modules resolve exported definitions through file-local aliases as described under the Phase 6 section of [Planned phases after Phase 5](#planned-phases-after-phase-5). Function definitions and prototypes do not execute or produce output; top-level statements execute in source order around them. Under **Planned** Phase 7, the same earlier-declaration rule applies within each lexical function scope for nested functions, direct self-recursion, and nested prototypes; a function reference `fn name` also requires a visible prototype or definition. A nested function's visible enclosing bindings are fixed at its first prototype or definition, so a reference through a prototype can never capture a later local declaration.
- **Prototypes and signatures:** A function signature consists of the function name, its ordered parameter types including array element types (`int`, `bool`, `string`, `int[]`, `bool[]`, or `string[]`) and, under **Planned** Phase 7, function types, its parameter count, and its return type (`int`, `bool`, `string`, `void`, or, under Phase 7, a function type). `int` and `bool` are distinct signature types; the call-site scalar conversions do not make one match the other. Function types are compared structurally and exactly, including parameter order, array suffixes, nested function types, and return type. A definition must match its earlier prototype in name, parameter count, parameter types including array element types and function types, and return type; parameter names need not match. A definition mismatch is a semantic error at the definition line with one of these diagnostics:
  - `function 'name' definition does not match prototype: expected N parameter(s), got M`
  - `function 'name' definition does not match prototype: parameter K must be TYPE, got TYPE`, with one-based `K` and types that include any `[]` array suffix
  - `function 'name' definition does not match prototype: must return TYPE, got TYPE`
- **Prototype declarations, repetition, and definitions:** A later prototype that conflicts with an earlier prototype or definition is a semantic error at the later prototype line: `prototype for function 'name' does not match earlier declaration: <detail>`, using the same parameter-count, parameter-type, or return-type detail as above. Repeated prototypes with the same name and matching signature are accepted before or after the definition and add no duplicate function, heading, instruction, or variable. A prototype is a declaration, not a definition, so the first matching definition after a prototype is valid. A function has at most one definition; a second definition is the semantic error `function 'name' is already declared` at the second definition line, whether or not a prototype preceded it. If a prototype has no matching definition by the end of its scope, the semantic error `function 'name' is declared but not defined` is reported at its first prototype line; the scope is the file for a top-level prototype and the enclosing block under **Planned** Phase 7 for a nested prototype. Prototype parameter names are documentation only: they are not bound as variables, need not match the definition's parameter names, occupy no slots, and do not count toward the 256-declaration limit. Duplicate parameter names within a prototype are still a semantic error `variable 'name' is already declared`. A prototype using a reserved built-in name `input`, `eof`, `to_int`, `to_string`, or `length` is the semantic error `function 'name' is reserved as a built-in function name`. Under Phase 7, a nested prototype and its matching definition must be declared in the same block, nested prototypes emit no heading, instructions, or variables like top-level prototypes, and a nested function's first prototype or definition fixes its visible enclosing bindings and capture set.
- **Function scope:** The function body's outermost block is the function scope. Parameters are declared in that scope before body statements, so a parameter and a top-level body declaration cannot share a name (`variable 'name' is already declared`); duplicate parameter names are also errors. Nested blocks and `for` statements inside the body introduce child scopes under the Phase 2 rules, including shadowing and `for` initializer scope. Parameters and variables declared in the body exist only during that function call and are fresh for each call, so recursive calls do not share them. `break` and `continue` still apply only to loops lexically inside the same function; `return` is a semantic error outside a function (`return outside function`). Under **Planned** Phase 7, nested functions are lexical block items in these same scopes: their names are visible from their first declaration to the end of their block in the function namespace, can shadow outer function names by nearest-visible lookup, and are separate from variables. A nested function has its own parameter and body scope and sees enclosing function locals and parameters only as captured bindings, as specified under Phase 7.
- **Globals:** A top-level `let` declaration directly in program scope is a global variable. A function body sees each global declared before that function's definition in source order and no globals declared after it; a top-level declaration inside a block or `for` is block-scoped and is not visible in any function. Parameters and body variables shadow visible globals by the Phase 2 nearest-visible-declaration rule. Assignments to a visible global persist across calls, and its static type rules are unchanged. Any global visible to a function has already been initialized before the function can be called, because the global's top-level declaration precedes the definition and top-level statements execute in source order. The virtual machine still checks slots defensively: reading an uninitialized slot reports the existing runtime error `variable 'name' is read before its declaration runs`; under these rules that error is not reachable from a valid source program. Under **Planned** Phase 7, a nested function sees the globals visible to its enclosing top-level function definition and references them directly; globals are not captured cells and never outlive or depend on closure lifetime. A local in a top-level block remains invisible to functions, including nested functions.
- **Calls:** A call expression is `name(argument, ...)`. Argument expressions are evaluated from left to right and completely before the called body starts; all arguments are evaluated before the call is entered, and an error in an argument stops execution before the body runs. Argument count and static types are checked statically against the target's visible prototype or definition, including for calls in never-executed code. `int` and `bool` parameters both accept `int` or `bool` arguments: a `bool` argument passed to an `int` parameter is promoted to `1` or `0`, and an `int` or `bool` argument passed to a `bool` parameter is normalised before the callee body starts so the parameter stores `true` (`1`) for nonzero and `false` (`0`) for zero. `string` parameters accept only string arguments, function parameters accept only exactly matching function types with no conversion, and array parameters require the exact matching array element type (`int[]`, `bool[]`, or `string[]`) with no array-type conversion. A wrong count is a semantic error `function 'name' expects N argument(s) with types (type1, ...), got M`; a wrong scalar type is `argument K of function 'name' must be type, got int|bool|string`, naming the expected type and the actual static type, such as `argument 1 of function 'f' must be bool, got string` or `argument 1 of function 'f' must be string, got int`; a wrong function type reports the expected and actual `fn(...) -> ...` type in the same positions. A call to a value-returning function yields its declared static type and may be used in expressions; a call to a `bool` function yields a `bool` whose runtime value is `1` or `0`. A call to a `void` function has no value: it is valid only as a call statement `name(...);` and using it as an expression, initializer, condition, argument, `print` operand, or return value is a semantic error (`void function 'name' does not return a value`). A call statement may also call a value-returning function, in which case its result is evaluated and discarded; every call statement must end with `;`. Under **Planned** Phase 7, a value call `(expression)(argument, ...)` evaluates its callee expression first, then its arguments left to right, before the call; the callee must have a static function type, and its parameter conversions, arity checks, return value, `void` rule, call depth, and cleanup follow that function type. A wrong count is `function value of type fn(...) -> R expects N argument(s), got M`; a wrong argument is `argument K of function value of type fn(...) -> R must be TYPE, got ACTUAL`; calling a value whose type is not a function is `value of type TYPE is not callable`; using a `void` function value as a value is `void function value does not return a value`. The parenthesized callee is required for value calls, so `name(...)` remains a direct function or built-in call and does not consult function-typed variables.
- **Return:** In a non-void function, `return expression;` evaluates the expression and immediately returns its value. An `int` function accepts an `int` or `bool` expression, promoting `bool` to `1` or `0`; a `bool` function accepts an `int` or `bool` expression, converting nonzero values to `true` (`1`) and zero to `false` (`0`), so every `bool` function result is canonical `1` or `0` and prints as `1` or `0`; a `string` function accepts only a string expression. Under **Planned** Phase 7, a function-type return accepts only an expression of the exactly matching function type and returns its closure handle. A bare `return;` in a non-void function is a semantic error (`non-void function 'name' must return a value`). In a `void` function, `return;` returns immediately and a value in `return expression;` is a semantic error (`void function 'name' cannot return a value`). A mismatched return expression is a semantic error `function 'name' must return type, got int|bool|string`, naming the expected type and actual static type, such as `function 'f' must return int, got string` or `function 'f' must return string, got bool`; for function types the expected and actual written function types take those positions. `return` exits the function from any nested block or loop and skips the remaining statements. A non-void function is not required to prove statically that all paths return: if execution reaches its closing brace without returning, the program stops with runtime error `non-void function 'name' reached the end without returning a value`, where `name` is the bare function name for an entry-file top-level function and `<module-identity>.<function>` for a function in an imported module (for example `non-void function 'lib/math.bg.fall' reached the end without returning a value`), reported at the line of that closing brace; all active frames and owned values are then released before exit; a `void` function that reaches its closing brace returns normally. Under Phase 7, a nested function's diagnostic name is its nested identity defined under Phase 7, with the entry-relative module path prefix when it is in an imported module, and a function value that reaches a non-void target's closing brace uses that target's diagnostic name regardless of the call form.
- **Call depth:** At most 256 user-function frames may be active at once; the top-level program is not counted as a function frame, so a call from top-level creates frame 1 and a chain of 256 active frames is allowed. Attempting to enter a 257th frame is a runtime error `call depth limit (256 frames) exceeded` reported at the call line. Arguments are evaluated left to right before the depth check and callee entry; the callee body does not run. The error stops execution, produces no further output, and performs full cleanup of all active frames, parameters and body variables, pending expression values, strings, function values, and captured cells. Under **Planned** Phase 7, direct calls to nested functions and value calls all create one user-function frame each and share the same 256-frame limit; creating a closure is not a call and adds no frame. The 4,096-value evaluation stack limit remains separate, and function values, callee values, and call temporaries count as evaluation-stack values. Expression operands and temporaries still count against that same ceiling and report its existing runtime error, so neither call depth nor stack exhaustion is undefined.
- **Variable limit:** The existing limit of 256 source variable declarations applies to the whole program. It counts top-level variables and every parameter and body variable of every function definition, including declarations that shadow another name; each declaration receives a unique slot. Prototype parameter names are documentation only and never become variables, occupy slots, or count toward the limit. Function names and prototype declarations do not count. Exceeding the limit is the existing semantic error `program declares more than 256 variables`. The limit remains 256 because the 256-declaration and 256-frame ceilings together bound per-call storage at 65,536 slots, giving deterministic diagnostics and fixed worst-case frame storage; parameters and body variables are declared once per function, not once per call, so calls do not multiply their symbol-table entries. Raising or removing the bound would change that storage guarantee and is not part of this specification. Under **Planned** Phase 7, function-typed variables and parameters, nested-function parameters, and nested-function body variables all count as source variable declarations once; nested function names, nested prototypes, closures created at runtime, and shared captured cells do not add declaration counts. A captured declaration still counts once even though its binding uses a lifetime-extended cell.
- **Per-call storage:** Each active call owns a separate storage frame holding that call's instances of its function's parameter and body-variable slots; recursive and nested calls never share those slots, and each call's values are independent of caller storage and globals. The frame is created when the call starts, after left-to-right argument evaluation and the call-depth check pass, with parameters stored in their slots (applying `bool` conversion to canonical `1` or `0`) and body declarations occupying their slots once their declarations execute. It is released when the call returns, including explicit `return;`, `return expression;`, a `void` function reaching its closing brace, and unwind on any runtime error such as a non-void function reaching its closing brace; releasing a frame releases every string reference held by its slots. Given the 256-frame and 256-variable limits, per-call storage has a fixed worst-case bound of 65,536 variable slots: at most 256 source declarations can belong to one function, and at most 256 calls can be active (256 × 256 = 65,536). This is enforced as a fixed bound, not as an additional runtime error: the 256-declaration semantic check bounds each function's frame, the 256-frame runtime check prevents entering a 257th frame, and the VM's fixed 65,536-slot per-call store therefore cannot be exceeded. Program globals occupy their own at-most-256 slots, and the 4,096-value evaluation stack remains separate. Under **Planned** Phase 7, slots holding function values own closure handles; a captured source declaration uses a shared heap cell whose lifetime is extended while any closure or active scope reaches it. Captured cells and closure environments are managed separately from the fixed frame slot store, are created per execution of the declaration, and are released by the closure/cell lifetime rules in Phase 7; frame return still releases the frame's own references, so the 65,536-slot per-call bound is unchanged.
- **Print and inspection:** `print` continues to accept any `int`, `bool`, or string value; it may print the result of a value-returning call but not a `void` call. Function values are not printable; printing one is a semantic error reporting its function type. In `--dump-ir` and `--dump-optimized-ir`, each function is introduced by a `function name` heading, calls name the target as `call name`, and returns appear as `return` or `return value`. Every variable operand prints as `name (slot N)` across the whole program, including parameters, globals, body variables, arrays, function-typed variables, captured variables, and internal scratch variables (`$tmpN (slot N)`); numbered temporaries (`tN`) print without slots. In `--dump-bytecode` and `--dump-unoptimized-bytecode`, each function has a `function name` heading before its first instruction, calls print `CALL name`, and `LOAD`/`STORE` and array instructions print every variable and scratch slot as `name (slot N)`, matching the IR naming. Entry-file function names print verbatim and never receive slots, while module function headings and call targets use their normalized entry-relative `<module-identity>.<function>` identity; when a function and variable share a name, `call name`/`CALL name`/`function name` is distinct from the variable operand `name (slot N)`. Prototype declarations appear as `Prototype name` nodes in `--dump-ast` (with parameter slots left at `-1`) but emit no function headings, instructions, or variables in IR or bytecode dumps. Under **Planned** Phase 7, nested functions and closure creation/value calls use the nested identities, capture lists, `closure` IR form, and `CLOSURE`/`CALL_VALUE` bytecode forms specified under Phase 7; variables remain always-slot and function identities never receive slots.
- **Out of scope:** The following function features are deliberate **keep out** decisions; function features assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).
  - **Default arguments** — keep out: programs lose omitted trailing arguments; every call states its full argument list, so arity, types, and left-to-right evaluation are visible and checked at the call site.
  - **Variadic arguments** — keep out: programs lose variable-arity calls; fixed signatures give every argument an exact declared type and count, so no call can pass unchecked extra values.
  - **Overloading** — keep out: programs lose type-selected same-name functions; unique function names make every call's target readable from the name alone and keep diagnostics unambiguous.
Functions are top-level only in the current language. Calls use direct names for functions visible in the current module and qualified `alias.function(...)` calls for exported functions of imported modules; the **Planned** Phase 7 specification adds nested functions in function-body blocks and function values, while later planned phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).

Function example:

```bugzero
fn add(int a, int b) -> int {
    return a + b;
}

fn greet(string name) -> void {
    print name;
}

print add(2, 3);
greet("Bug");
```

This prints `5`, then `Bug`.

Prototype and mutual recursion example:

```bugzero
fn is_even(int n) -> bool;
fn is_odd(int n) -> bool;

print is_even(4);
print is_odd(4);

fn is_even(int number) -> bool {
    if (number == 0) {
        return true;
    }
    return is_odd(number - 1);
}

fn is_odd(int number) -> bool {
    if (number == 0) {
        return false;
    }
    return is_even(number - 1);
}
```

This prints `1`, then `0`. The prototypes allow the calls before either definition and allow the two definitions to call each other; the prototype parameter names differ from the definition parameter names, which is allowed.

## Arrays

Arrays are **Implemented**. An array is a fixed-length, homogeneous, heap-owned sequence with zero-based indexing. Element types are `int`, `bool`, and `string`; one array holds elements of one type only, function values cannot be array elements, and arrays of arrays and multidimensional arrays do not exist in the current language (they are planned for Phase 8). Array declarations share the variable namespace with `int`, `bool`, and `string` variables and follow the same scope and global rules. Array syntax uses the `[` and `]` delimiter tokens together with the existing `{`, `}`, `,`, and `=` tokens. Under **Planned** Phase 7, arrays can still be captured by reference through a captured array variable cell and can be function parameters represented by `int[]`, `bool[]`, or `string[]` in function types; arrays themselves remain non-value objects and cannot hold or return function values.

**Array element-type annotation.** An optional value type before the name sets the element type in array declarations, for example `let bool flags[] = {1, 0};` and `let bool flags[4] = {1, 0};`; `int` and `string` annotations use the same form. When omitted, an all-`bool` initializer gives a `bool` array, an all-string initializer gives a `string` array, and an initializer mixing `int` and `bool` elements gives an `int` array with `bool` elements promoted to `1` or `0`. Mixing strings with `int` or `bool` elements is a semantic error `array 'a' initializer cannot mix strings with int or bool`. Explicit annotations accept the same conversions as scalar contexts: `int[]` accepts `int` or `bool` elements (promoting `bool`), `bool[]` accepts `int` or `bool` elements (normalising to canonical `bool`), and `string[]` accepts only string elements. The same optional leading `value_type` is accepted on scalar `let` and `for` declarations as described under [Types and values](#types-and-values).

- **Declaration:** The accepted forms are `let [value_type] name[] = {e1, ..., ek};` and `let [value_type] name[N] = {e1, ..., ek};`. `k` must be at least one, so `{}` is rejected by the grammar. With empty brackets, length is inferred as `k`. With `[N]`, `N` must be a positive integer literal of at most 65,536 and `k` must be at most `N`. Elements `k+1` through `N` take the default: `0` for `int`, `false` for `bool`, and `""` for `string`. `let name[N];` is not accepted; every array has an initializer and no element is ever uninitialized. An annotated array accepts only elements convertible to its element type, and an unannotated array's element type follows the inference rules above. Mismatches report the array, expected type, and actual element type: `array 'a' is declared bool[] but element 1 has type string`, `array 'a' is declared int[] but element 1 has type string`, `array 'a' is declared string[] but element 1 has type int`, and `array 'a' is declared string[] but element 1 has type bool`. An explicit `bool` annotation normalises `int` or `bool` elements to canonical `bool` and defaults omitted elements to `false`, an explicit `int` annotation promotes `bool` elements and defaults omitted elements to `0`, and an explicit `string` annotation requires string elements and defaults omitted elements to `""`. A non-positive `N`, a length above 65,536, or more initializer elements than `N` is a semantic error. Each array declaration, including an array parameter, is one declaration for the 256-declaration limit regardless of length. An array declaration is also accepted in a `for` initializer without its trailing semicolon and uses the same `for` scope rules as other initializer declarations.
- **Indexing and assignment:** `name[index]` reads one element, and `name[index] = expression;` assigns one. `name` must be a visible array, and `index` must be an `int` or `bool` expression; a `bool` index promotes to `1` for `true` and `0` for `false`, and a string index is a semantic error `array index must be int or bool, not string`. Indexing is zero-based. For a read, the index is evaluated and then bounds-checked before the element value is produced. For an update, the index is evaluated first, then the right-hand expression, then the bounds check and store. An `int` or `bool` assigned to a `bool` element stores canonical `true`/`false` (`1`/`0`), an `int` element promotes a `bool` and preserves an `int`, and strings are accepted only by `string` elements. A mismatch is a semantic error using the array's actual expected type and the value's actual static type: `array 'a' expects int elements, got string`, `array 'a' expects bool elements, got string`, `array 'a' expects string elements, got int`, and `array 'a' expects string elements, got bool`. An array element may be used anywhere a value of its element type is accepted, including expressions, declarations, conditions, arguments, `print`, and returns.
- **Bounds:** Every index is checked at runtime. An index below `0` or at least the array's length is a runtime error with the message `index N is out of bounds for array 'name' of length L`, reported at the line of the indexing expression. `N` is the runtime index value, `name` is the array variable or parameter used in that expression, and `L` is the array's length. Evaluation of the index expression and, for an update, the right-hand expression happens before the bounds check; an error in either operand stops before the bounds check. An out-of-bounds error stops execution and releases all owned values.
- **Length:** `length(name)` on an array is a built-in returning the array's length as an `int`. It lets a loop use the array length without duplicating it in a separate variable. The array argument must be a visible array variable or array parameter. `length` takes exactly one argument, and misuse is a semantic error; `length(expr)` also accepts any string expression and returns its decoded byte count as an `int`, as described under [Built-ins](#built-ins). The existing call syntax matches `length(name)`; `length` is reserved as a built-in function name so a user function definition or prototype of `length` is a semantic error, while a variable named `length` remains allowed because functions and variables use separate namespaces.
- **Arrays are not values:** Arrays cannot be printed, assigned to another array, used in arithmetic or comparisons, or returned. Using an array name without an index is a semantic error except in `length(name)` or as an argument whose parameter has a matching array type. In particular, `let b = a;`, `a = b;`, `a == b`, `print a`, and `return a;` are rejected when `a` is an array. Reading `a[i]` and assigning to `a[i]` are element operations, not array-value operations. There is no array literal outside a declaration in the current language (array values and array literals outside declarations are planned for Phase 8).
- **Array parameters:** An array parameter is written `int a[]`, `bool a[]`, or `string a[]`: an element `value_type`, a parameter name, and empty brackets. This extends the existing type-first `parameter = value_type , identifier ;` production to `parameter = value_type , identifier , [ "[" , "]" ] ;`; the optional suffix comes after the name, as in C array parameter notation, and does not conflict with comma-separated parameters or the closing `)` of the parameter list. Non-empty parameter brackets such as `int a[3]` are not accepted. An array parameter receives the caller's array by reference; it does not copy elements, writes through the parameter are visible to the caller, and the argument's element type must match the parameter's element type. Passing an array to an `int`, `bool`, or `string` parameter, passing a non-array to an array parameter, or passing an array with a different element type (such as `bool[]` to `int[]`) is a semantic error; the existing array argument diagnostics name the exact expected and actual types, such as `argument 1 of function 'f' must be int[], got bool[]`. Array parameters follow the existing declaration, scope, recursion, and frame rules, and count as one declaration each.
- **Bool element normalisation and storage:** A `bool` array stores only canonical `true`/`false` (`1`/`0`) in every element after initialization and after every assignment to an `int` or `bool` value, including writes through array parameters. An `int` array stores `int` values and promotes `bool` elements and assignments to `1` or `0`; a `string` array stores only strings. Arrays are heap objects with the same reference-counted ownership as strings: creation allocates the array and initialises its elements, copying a reference increments the reference count without copying elements, and the array storage is released when the last reference is released. Releasing an array releases its string elements; overwriting a string element releases its previous value. The storage is released on every normal return, void fallthrough, non-void fallthrough error, and runtime error path, including frame cleanup of array parameters and body arrays.
- **Limits:** Maximum array length is 65,536 elements. This matches the existing 65,536-byte string and 65,536-instruction ceilings, keeps the length representable as an `int`, and bounds worst-case array storage. A `let name[70000] = ...` declaration or an inferred length above 65,536 is a semantic error. Each array declaration counts once toward the 256-declaration limit regardless of its length, including shadowed declarations and array parameters; existing name-counting rules are unchanged. Existing limits on compiled instructions, evaluation stack, and call depth still apply, so a huge literal initializer can still exceed the instruction limit even when its length is at most 65,536.
- **Globals and scope:** Array declarations follow the same scope and global rules as variables. A top-level array declared before a function definition is a global visible in that function body; arrays declared after the function are not visible in it; a top-level declaration inside a block or `for` is block-scoped and not visible in any function. Parameters and body declarations may shadow visible arrays or variables, and nearest-visible-declaration lookup applies. Global array element writes persist across calls. A function-body array declaration executes each time control reaches it and creates a fresh heap array for that call; recursive calls do not share their body arrays unless an array parameter explicitly aliases one.
- **Out of scope:** The following array features are deliberate **keep out** decisions; array features assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).
  - **`sizeof`** — keep out: no program loses a defined operation; `length` reports an array's element count or a string's decoded byte count, while a byte-size query would expose storage layout rather than a language value.
  - **Pointers and pointer arithmetic** — keep out: programs lose raw addresses and pointer arithmetic; keeping addresses out guarantees every element access is bounds-checked and defined instead of allowing arbitrary memory reads, writes, or aliasing.
  - **Empty initializer `{}` and declarations without an initializer** — keep out: programs lose initializer-free declarations; requiring a non-empty initializer keeps every array non-empty and every element defined, while `[N]` with an initializer still supplies defaults for omitted elements.
  - **Non-empty array parameter brackets (`int a[3]`)** — keep out: programs lose a written fixed length in an array parameter; empty brackets avoid promising a length that may differ from the caller's array, and `length` reports the actual length.

**IR and bytecode dump forms.** Arrays use the same source slots, variable-name namespace, and always-slot operand naming as scalar and string variables. In IR dumps, every variable operand prints as `name (slot N)`, including array variables, array parameters, globals, shadowed declarations, and scratch variables (`$tmpN (slot N)`); numbered temporaries (`tN`) print without slots, entry-file function names remain verbatim, and module function headings and call targets use their normalized entry-relative `<module-identity>.<function>` identity; names and identities never receive slots. IR forms are:

```text
  a (slot 0) = array_new int[4] {t1, t2}  // create array; omitted slots default; resolved length and type shown
  t3 = a (slot 0)[t4]                     // element read; t4 is the index temporary
  a (slot 0)[t4] = t5                     // element write; t4 is index, t5 is value
  t6 = length(a (slot 0))                 // length as an int temporary
  call f(a (slot 0), t1)                  // arrays pass by reference with existing call syntax
```

For `let a[] = {1, 2};` the resolved `array_new` shows `int[2]`, and for `let flags[] = {true, false};` it shows `bool[2]`. Initializer operands are evaluated into temporaries in source order before `array_new`. When a call has an array argument, scalar and string arguments are materialised into internal scratch variables when needed so the existing IR rule that call arguments are uniformly temporaries or uniformly non-temporaries still holds; array arguments are non-temporary `name (slot N)` operands. In bytecode dumps, every variable operand prints `name (slot N)`, including scratch variables, matching the IR. Bytecode forms are:

```text
  PUSH 1
  PUSH 2
  ARRAY_NEW int[4] 2                // allocates 4 defaults, pops 2 initializers, pushes the array
  STORE a (slot 0)
  PUSH 0
  ARRAY_GET a (slot 0)              // pops index, checks bounds, pushes element
  PUSH 5
  ARRAY_SET a (slot 0)              // pops value then index, checks bounds, stores with bool normalisation
  ARRAY_LEN a (slot 0)              // pushes length as an int
```

`ARRAY_NEW` shows the resolved element type, length, and number of initializer values; bool arrays normalise initializer elements and `ARRAY_SET` normalises writes according to the array's element type. `ARRAY_GET` and `ARRAY_SET` use the array variable's name and slot in diagnostics. Programs without arrays emit no new array instructions; their IR dumps follow the same always-slot variable naming and their bytecode dumps remain unchanged.

## Built-ins

The built-in operations `input`, `eof`, `to_int`, `to_string`, and `length` are **Implemented**. Built-in calls use the existing call expression syntax; no new keyword or token is added.

### Names and calls

- **Reserved names:** `input`, `eof`, `to_int`, `to_string`, and `length` are reserved as built-in names. A user function definition or prototype with any of these names is a semantic error `function 'name' is reserved as a built-in function name` (for example, `function 'input' is reserved as a built-in function name`). This preserves and extends the existing `length` reservation.
- **Variables remain allowed:** Variables may still be named `input`, `eof`, `to_int`, `to_string`, or `length`, because functions, built-ins, and variables use separate namespaces. A bare identifier resolves to a variable; a call `name(...)` always resolves to the built-in, even when a variable of that name is visible. A bare built-in name with no matching variable is an undeclared-variable semantic error.
- **Not functions:** Built-ins are not functions, are not first-class values, cannot be passed as arguments, cannot be declared by source code, and have no source definition. They are not given function frames, function headings, or variable slots. Under **Planned** Phase 7 these boundaries are unchanged: `fn input`, `fn eof`, `fn to_int`, `fn to_string`, and `fn length` are semantic errors (`built-in 'name' is not a function value`), built-ins cannot be stored in function-typed variables or returned, and nested function definitions or prototypes using a reserved built-in name use the existing reserved-name semantic error. A variable may still be named after a built-in; if it has a function type it is called as `(input)(...)` through a value call, while `input(...)` remains the built-in call.
- **Expressions:** Every built-in call is an expression producing a static type, usable wherever that type is accepted. `input()` and `to_int(...)` can also be used as call statements with their result discarded, as described under [Static checks and evaluation](#static-checks-and-evaluation).
- **Results:** `input()` returns a string; `eof()` returns a `bool` (runtime `1` for `true` and `0` for `false`); `length` returns an `int`; `to_int` returns an `int`; `to_string` returns a string.

### Operations

- **`input()`:** Takes no arguments and returns the next standard-input line as a string without the trailing newline. A trailing carriage return immediately before the newline is also removed, so a CRLF line ending is removed entirely. An empty line returns `""`; a final line without a terminating newline is returned as its content. Calling `input()` when standard input has no more data is a runtime error `input called at end of input` at the call line. A NUL byte (`0x00`) anywhere in the line is a runtime error `input line contains a NUL byte` at the call line. The returned line content may be at most 65,536 bytes; a longer line is a runtime error `input line exceeds 65536 bytes` at the call line.
- **`eof()`:** Takes no arguments, consumes no input, and returns a `bool`: `true` (runtime `1`) when standard input has no more data and `false` (`0`) otherwise. Empty standard input has `eof()` equal to `true` (`1`); an available empty line has `eof()` equal to `false` (`0`), and `input()` then returns `""`, so `eof()` distinguishes an empty line from end of input.
- **`length`:** Takes one argument and accepts an array or a string. For an array, the existing rule is unchanged: the argument must be a visible array variable or array parameter, and the result is its element count as an `int`. For a string, the argument may be any string expression (such as a literal, variable, parameter, concatenation, string array element, or string-returning call), which is evaluated before the built-in runs, and the result is its decoded byte count as an `int` (`length("Bug")` is `3` and `length("")` is `0`). Other argument types are semantic errors whose diagnostics name both accepted types: an identifier that is neither an array nor a string reports `length expects an array or string, but 'x' is not an array or string`, and a rejected expression such as an `int`/`bool` array element or other non-string value reports `length expects an array variable, array parameter, or string value`. A wrong argument count uses the built-in count diagnostic below.
- **`to_int(string)`:** Takes one string argument. The accepted text is an optional leading `-` followed by one or more decimal digits `0` through `9`, with nothing else: no spaces, no leading `+`, no hexadecimal or other bases, no underscores or decimal point, and no trailing characters. Leading zeros are accepted and `-0` is `0`; the valid range is `-9223372036854775808` through `9223372036854775807`. Invalid text is a runtime error `cannot convert 'TEXT' to int` at the call line, where `TEXT` is the argument text. A value outside the signed 64-bit range is a runtime error `integer out of range in to_int` at the call line. An `int` or `bool` argument is a semantic error because the argument must be a string; the mismatch diagnostic reports the actual type.
- **`to_string(int or bool)`:** Takes one argument of type `int` or `bool`. It returns the decimal text with a leading `-` for negative values and no leading `+` or extra zeros; `true` and `false` are bool values printed as `1` and `0`, so `to_string(true)` returns `"1"` and `to_string(false)` returns `"0"`. A string argument is a semantic error because the argument must be `int` or `bool`.

### Static checks and evaluation

Argument count and static types are checked for every call, including calls in unreachable code. Arguments are checked as follows:

- A wrong argument count is a semantic error `built-in 'name' expects N argument(s), got M`. Here `N` is the required count (`0` for `input` and `eof`, `1` for `length`, `to_int`, and `to_string`) and `M` is the supplied count.
- For `to_int`, a non-string argument is a semantic error `argument 1 of built-in 'to_int' must be string, got T`, where `T` is the actual static type `int` or `bool` (for example `argument 1 of built-in 'to_int' must be string, got int`).
- For `to_string`, a non-`int`/`bool` argument is a semantic error `argument 1 of built-in 'to_string' must be int or bool, got string`.
- For `length`, wrong-type arguments use the diagnostics in [Operations](#operations), and a wrong argument count uses the `built-in 'length' expects 1 argument(s), got M` form above.

Arguments are evaluated before the built-in runs, from left to right where more than one existed (currently every built-in takes zero or one). For `to_int`, `to_string`, and string `length`, the argument expression is fully evaluated before the built-in operation executes; a runtime error in an argument stops execution before the built-in runs and before later statements execute. Array `length(name)` keeps its existing behavior with the array name operand. Results are ordinary values of their static type: string results may be printed, compared, concatenated, returned, stored, or passed where strings are accepted; `bool` results may be printed, assigned to `int` or `bool` variables (with the defined conversions), used in conditions, logical and comparison expressions, and returned or passed where `int` or `bool` is accepted; `int` results may be used wherever `int` is accepted.

### Standard input and output

`print` continues to write to standard output as before. `input()` and `eof()` read standard input only; they take no file path, print no prompt, and read one line per `input()` call. Tests that exercise input supply standard input through a file or pipe.

### Out of scope

The following built-in feature is a deliberate **keep out** decision; built-in features assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).

- **User-defined built-ins** — keep out: no program loses a defined capability, because user-defined operations are already ordinary functions with declared parameter and return types; reserved fixed built-ins keep every built-in call's meaning, arity, and types uniform.

### Limits and ownership

There is no new declared-variable limit: built-ins do not count toward the 256-declaration limit. Built-in calls and results are ordinary instructions and values that follow the existing ownership and reference-counting rules for strings, arrays, and the value stack, the 65,536-byte runtime string limit, the 65,536-instruction limit, and the 4,096-value evaluation stack limit; no new runtime resource limit is added beyond the input line limit above.

### IR and bytecode dump forms

Built-ins are not functions in dumps: they produce no function headings, no `CALL` lines, no function entries, and no slots of their own. Built-in names print verbatim and never receive slots. Every variable operand uses the always-slot form `name (slot N)`, including variables passed as built-in arguments and scratch destinations (`$tmpN (slot N)`); numbered temporaries (`tN`) print without slots. `int`, `bool`, and string arguments are evaluated in source order into temporaries like call arguments.

IR dump forms are:

```text
  t1 = input()
  t2 = eof()
  t3 = to_int(t4)
  t5 = to_string(t6)
  t7 = length(t8)        // string argument; array length remains t = length(a (slot N))
```

The existing array form remains `t = length(a (slot N))`. When a built-in call is used as a call statement with its result discarded, the IR assigns it to an internal scratch destination printed `$tmpN (slot N)` (for example `$tmp1 (slot 1) = input()`), matching the existing result-discarding scratch convention, and no `CALL` line is emitted; its bytecode stores the result in that scratch slot so existing release rules discard it.

Bytecode uses dedicated opcodes, with no operands:

```text
  BUILTIN_INPUT          // pushes the next input line as a string
  BUILTIN_EOF            // pushes a bool, true (1) or false (0)
  BUILTIN_TO_INT         // pops a string, pushes an int
  BUILTIN_TO_STRING      // pops an int or bool, pushes a string
  BUILTIN_LENGTH         // pushes an int decoded byte count
```

The dedicated-opcode design is chosen over a single `BUILTIN` opcode with an identifier operand because each built-in has a fixed operand count, stack effect, and result type, which matches the existing one-opcode-per-operation VM design, avoids encoding identifier names and runtime dispatch in bytecode, and keeps dumps unambiguous and verifiable. Existing array `length(name)` continues to emit `ARRAY_LEN a (slot N)` in bytecode and `t = length(a (slot N))` in IR under the same always-slot naming rule as other variables. Programs with no built-in calls emit no new instructions; their bytecode dumps are byte-identical and their IR dumps use always-slot naming without new opcodes.

### Tests

**Names and reservation**

- Defining a user function named `input` is a semantic error `function 'input' is reserved as a built-in function name`.
- Defining a user function named `eof` is a semantic error `function 'eof' is reserved as a built-in function name`.
- Defining a user function named `to_int` is a semantic error `function 'to_int' is reserved as a built-in function name`.
- Defining a user function named `to_string` is a semantic error `function 'to_string' is reserved as a built-in function name`.
- Defining a user function named `length` is a semantic error `function 'length' is reserved as a built-in function name`.
- Variables named `input`, `eof`, `to_int`, `to_string`, and `length` are allowed, and a visible variable does not shadow the built-in in call position.
- Bare use of a built-in name with no matching variable is an undeclared-variable semantic error, and built-ins cannot be passed as values or arguments.

**Input**

- `input()` reads the next standard-input line supplied by a file or pipe and returns it without the trailing newline.
- `input()` removes a trailing carriage return immediately before a newline in CRLF input.
- `input()` returns `""` for an empty line without treating it as end of input.
- `input()` returns the final line without a terminating newline when input ends without one.
- Repeated `input()` calls return successive lines in order and do not print prompts.
- `input()` at end of input fails with runtime error `input called at end of input` at the call line.
- An input line longer than 65,536 bytes fails with runtime error `input line exceeds 65536 bytes` at the call line.
- An input line containing a NUL byte fails with runtime error `input line contains a NUL byte` at the call line, and a following `input()` is not reached.
- `input();` as a call statement discards the returned string and advances standard input.

**EOF**

- `eof()` returns `true` (runtime `1`) for empty standard input before any input call.
- `eof()` returns `false` (`0`) while data remains and `true` (`1`) after all lines have been consumed.
- `eof()` consumes no input: repeated calls give the same result and a following `input()` still reads the available line.
- An available empty line has `eof()` equal to `false` (`0`), then `input()` returns `""`, distinguishing it from end of input.
- A final line without a newline is returned by `input()`, and `eof()` then returns `true` (`1`).
- `eof()` has static type `bool`, works directly as an `if`/`while`/`for` condition, and converts to `int` (`1`/`0`) or stores in an `int` or `bool` variable.

**Length**

- `length` on `int`, `bool`, and `string` arrays returns `int` element counts as before, including declared lengths, defaults, and array parameters.
- `length` on string literals, variables, parameters, escapes, empty strings, concatenations, string array elements, and string-returning calls returns decoded byte counts as `int`.
- `length` on an `int` or `bool` variable reports `length expects an array or string, but 'x' is not an array or string`.
- `length` on a rejected expression such as an `int` or `bool` array element reports `length expects an array variable, array parameter, or string value`.
- `length` with zero or two arguments reports `built-in 'length' expects 1 argument(s), got M`.
- `length` on an undeclared identifier still reports the existing undeclared-variable semantic error.

**to_int**

- `to_int` converts `"0"`, `"42"`, `"-7"`, leading-zero forms, `"-0"`, and the minimum and maximum signed 64-bit decimal strings to `int`.
- `to_int` rejects `""`, `"-"`, `"+1"`, whitespace-padded text, `"0x10"`, `"1.0"`, `"12a"`, and embedded newlines with runtime error `cannot convert 'TEXT' to int` at the call line.
- `to_int` rejects decimal values below the minimum or above the maximum with runtime error `integer out of range in to_int` at the call line.
- `to_int(...)` as a call statement discards the `int` result.

**to_string**

- `to_string` converts zero, positive values, negative values, and the minimum and maximum signed 64-bit values to decimal text.
- `to_string(true)` returns `"1"` and `to_string(false)` returns `"0"`.
- `to_string` accepts both `int` and `bool` arguments and returns a string that can be printed, concatenated, compared, returned, and passed to string-accepting built-ins and user functions.

**Typing**

- Wrong argument counts for `input`, `eof`, `to_int`, `to_string`, and `length` report `built-in 'name' expects N argument(s), got M`, including in unreachable code.
- An `int` or `bool` argument to `to_int` reports `argument 1 of built-in 'to_int' must be string, got int` or `got bool`.
- A string argument to `to_string` reports `argument 1 of built-in 'to_string' must be int or bool, got string`.
- Built-in result types are enforced statically: `input` and `to_string` yield `string`; `eof` yields `bool`; `length` and `to_int` yield `int`; these rules apply in expressions, declarations, conditions, arguments, print operands, and returns with the defined `int`/`bool` conversions.
- Built-ins are not first-class: a bare built-in name cannot be assigned, passed as an argument, returned, or used as a function definition or prototype.

**Evaluation order**

- Argument expressions are evaluated before the built-in runs: `to_string(side_effect())` runs the side effect first and converts the returned `int` or `bool` once.
- A runtime error in an argument stops before the built-in runs, so `to_string(1 / 0)` reports division by zero and produces no later output.
- Argument runtime errors such as failed concatenation for `to_int` or string `length` stop before the built-in executes.

**Dumps (Implemented and covered)**

- `--dump-ir` and `--dump-optimized-ir` show `t = input()`, `t = eof()`, `t = to_int(t)`, `t = to_string(t)`, and string `t = length(t)` with no built-in function headings, `CALL` lines, function entries, or built-in slots; numbered result temporaries print bare while variable operands use `name (slot N)` and scratch destinations use `$tmpN (slot N)`.
- `--dump-bytecode` and `--dump-unoptimized-bytecode` show `BUILTIN_INPUT`, `BUILTIN_EOF`, `BUILTIN_TO_INT`, `BUILTIN_TO_STRING`, and `BUILTIN_LENGTH` with no operands, function headings, or `CALL` lines; surrounding variable operands use `name (slot N)`.
- Existing array dumps remain `t = length(a (slot N))` and `ARRAY_LEN a (slot N)`, and every variable operand in built-in calls uses always-slot naming.
- Programs with no built-in calls emit no new instructions and keep byte-identical bytecode dumps; their IR dumps use always-slot naming with no new opcodes, and discarded-result built-in statements emit no `CALL` line.

**Limits**

- An input line of exactly 65,536 bytes succeeds, while 65,537 bytes fails with runtime error `input line exceeds 65536 bytes` at the call line.
- A program with 256 declared variables plus built-in calls compiles because built-ins do not count toward the 256-declaration limit; a 257th declaration still fails as before.
- Built-in calls count toward the existing 65,536-instruction and 4,096-value stack limits with their existing diagnostics.
- Built-in string results and temporaries follow existing reference-counted ownership and release rules on normal exit, returns, and runtime errors without leaks.

## Planned phases after Phase 5

The phases below are feature areas in order. Phase 6 Stage 2a (single-file function prototypes and earlier-declaration visibility for mutual recursion), Stage 2b-1 (module imports, path resolution, file-local aliases, qualified calls, exports and private state, visibility, cycle detection, and missing-file and duplicate/unknown-name diagnostics), and Stage 2b-2 (compile order, module initialization, path-aware runtime diagnostics, path-identity dumps, and whole-program module limits) are implemented and specified under [Functions](#functions) and below. Phases 7 through 13 remain **Planned** feature plans only and do not specify detailed syntax and semantics until their own specification stages. Each feature moved out of a keep-out list appears only under its planned phase; kept-out features remain only in the section out-of-scope lists.

### Phase 6 — Whole-program function visibility and modules (**prototypes, Stage 2b-1 imports, and Stage 2b-2 whole-program modules Implemented**)

**Status: Stage 2a, Stage 2b-1, and Stage 2b-2 Implemented.** Single-file prototypes, signature matching, earlier-declaration visibility, and mutual recursion are implemented and specified under [Functions](#functions); existing single-file programs and dumps keep the behavior specified above. Stage 2b-1 implements import declarations, recursive file loading, path resolution and normalization, file-local aliases, qualified calls, exported functions and private module state, module visibility, cycle detection, missing/unreadable-file diagnostics, and duplicate/unknown-name diagnostics as specified under Modules below. Stage 2b-2 implements dependency-first compile order and per-module initialization, whole-program module limits, path-identity IR and bytecode dump headings and call targets, and path-aware runtime diagnostics for module code. These sections define the implemented Phase 6 contracts; later phases remain feature plans under [Planned phases after Phase 5](#planned-phases-after-phase-5).

#### Decisions and quality reasons

1. **Prototypes (Implemented in Stage 2a):** The options are **(a) C-style prototypes** `fn name(type param, ...) -> return_type;`, **(b) an inferred signature with no prototype keyword**, and **(c) a separate declaration block**. Option (b) gives weaker call-site checks and diagnostics because a forward call has no written signature to validate against and would depend on later source. Option (c) gives explicit signatures like (a) but adds block syntax and gives no diagnostic advantage for calls or definition mismatches. Choose **(a)**: it gives the clearest call-site arity and type checks and the clearest definition-mismatch diagnostics because the complete signature appears before every call and is checked against the definition.
2. **Mutual recursion visibility (Implemented in Stage 2a):** Choose **earlier prototype or definition in the same file** over implicit whole-file visibility. A call can be checked against a signature that is already written, so an undeclared call is diagnosed at the call instead of waiting for or guessing a later declaration. Mutual recursion is then explicit: both functions need a prototype or definition in scope before they call each other. The function currently being defined keeps the existing direct-recursion visibility.
3. **Modules:** The options are **(a) textual inclusion**, **(b) a module with its own namespace and qualified imported names**, and **(c) a single flat namespace with clash errors**. Option (a) gives weaker diagnostics and safety: pasted declarations merge into one scope, include order can change meaning, and another file's globals become directly mutable. Option (c) catches clashes but forces unrelated files to avoid common names and hides the origin of a call at the call site. Choose **(b)**: qualified `alias.fn(...)` calls prevent accidental collisions, show the imported module at every cross-module call, and keep top-level variables and arrays private. Each file imports with `import "path" as alias;`: the alias is a file-local qualifier, while module identity is the resolved source path, so different importers may use different aliases for one module without program-wide name conflicts. This adds qualified-call syntax plus the implemented `import` and `as` keywords and `.` token. `from` is not kept: with the path first and alias last, `as` alone expresses the binding, while `from` would reserve an extra keyword without adding syntax clarity.
4. **Compile units:** Choose **one entry file whose imports are followed recursively** over requiring every file as a separate command-line argument. The single entry path makes the module graph, dependency order, and compile-once rule unambiguous from source; a separate file list could disagree with imports or leave ordering unspecified. The command-line source path remains the entry point, and imported files are not positional arguments.
5. **Reserved words:** The options are explicit keywords for the chosen import and qualified-call syntax, extra keywords such as `export`, `module`, or `from`, or contextual recognition. Choose the keywords **`import`** and **`as`** plus the punctuation token **`.`** for qualified calls: `as` is required by the path-first alias syntax, and explicit tokens give unambiguous parsing and diagnostics without context-sensitive recognition. `from` is not chosen because the chosen syntax has no role for it and reserving it would add an identifier restriction without improving imports. `export` is unnecessary because all top-level functions are exported automatically, and `module` is unnecessary because imports bind file-local aliases. Reserving `as` changes the current language, where it was a valid identifier; the golden fixture that used `as` as an array name is renamed to `sizes`, a neutral readable array name that keeps the fixture's output unchanged, so the implemented keyword set has no existing identifier conflict. After that rename, checks across `examples/` and `tests/golden/programs/` find no identifier use of `import`, `as`, `export`, `module`, or `from`; `from` otherwise appears only in a comment in `examples/counter.bg`. No existing source uses `.` as syntax.
6. **Module function identity (Implemented in Stage 2b-2):** The options are **(a) store a source index and bare function name and derive path-qualified dump and diagnostic text from a source table** and **(b) store a flattened qualified name on each function**. Option (b) risks truncating long path-plus-name text in fixed buffers and loses the bare source name needed for entry-file runtime messages. Choose **(a)**: it preserves verbatim bare names for entry-file functions and prints normalized path-qualified headings, call targets, and module fallthrough diagnostics from the source identity without duplicating or truncating paths.
7. **Runtime source mapping (Implemented in Stage 2b-2):** The options are **(a) map each IR instruction to a source-table index** and **(b) map only each function or each top-level stream to a source**. Option (b) misattributes runtime errors in the shared top-level stream, which mixes modules, and cannot identify per-instruction module lines in compiled code. Choose **(a)**: per-instruction source indexes cover module top-level code and function bodies, so every module runtime diagnostic names the failing expression's source path and line.
8. **Instruction-limit offending location (Implemented in Stage 2b-2):** The options are **(a) report the attempted 65,537th instruction at its own source path and line** and **(b) always report the entry file or current traversal module**. Option (b) hides the module that actually crossed the whole-program limit. Choose **(a)**: attributing the attempted instruction to its source gives the offending module path and line.
9. **Out of scope:** Closures, function values, and nested functions remain **Planned** for Phase 7. Dynamic arrays and their related resizing, slicing, and zero-length work remain **Planned** for Phase 9. They stay in those phases unchanged and are not part of Phase 6.

#### Prototypes and signatures (Implemented)

A prototype declares a function before its definition:

```bugzero
fn name(type param, ...) -> return_type;
```

- **Syntax and placement:** A prototype is a top-level declaration using the existing `fn`, parameter-list, arrow, and return-type syntax, terminated by `;` instead of a body block. It has no body and emits no function heading, instructions, or variable declarations. The grammar production is `prototype_declaration` in `grammar.ebnf`.
- **Signature:** A function signature consists of the function name, the ordered parameter types including array element types (`int`, `bool`, `string`, `int[]`, `bool[]`, or `string[]`), and the return type (`int`, `bool`, `string`, or `void`). `int` and `bool` are distinct signature types; no scalar conversion makes one match the other. Parameter count is part of the signature.
- **Parameter names:** Prototype parameter names are documentation only. They are not bound as variables, need not match the definition's parameter names, do not occupy slots, and do not count toward the 256-declaration limit. Duplicate parameter names in a prototype are still a semantic error using the existing `variable 'name' is already declared` diagnostic.
- **Matching:** The definition for a prototype must have the same name, parameter count, parameter types (including array element types), and return type. A definition with a different name does not satisfy the prototype; it is a separate function and leaves the prototype undefined. Parameter names may differ.
- **Mismatch diagnostics:** A definition that does not match its earlier prototype is a semantic error at the definition line, using `function 'name' definition does not match prototype: ` followed by one of `expected N parameter(s), got M`, `parameter K must be TYPE, got TYPE` (with one-based `K`), or `must return TYPE, got TYPE`. A later prototype that conflicts with an earlier prototype or definition is a semantic error at the later prototype line, using `prototype for function 'name' does not match earlier declaration: ` with the same parameter-count, parameter-type, or return-type detail. A second definition for an already defined function reports `function 'name' is already declared` at the second definition line, even if its signature differs.
- **Repeated prototypes and definitions:** A second or later prototype with the same name and signature is allowed, before or after the definition, and adds no new definition, instructions, or cost. A prototype is a declaration, not a definition, so the first matching definition after a prototype is valid and is not a redefinition. A function has at most one definition. A prototype that never receives a matching definition in its module is a semantic error `function 'name' is declared but not defined` at the first prototype line.
- **Reserved names:** Prototypes use the existing reserved-name check: a prototype for `input`, `eof`, `to_int`, `to_string`, or `length` is a semantic error `function 'name' is reserved as a built-in function name`.

#### Visibility and mutual recursion (Implemented)

- **Visibility rule:** In the implemented single-file language, a call may name any function whose prototype or definition appears earlier in the same file or the function currently being defined (direct recursion). Implicit whole-file visibility and mutual recursion without an earlier prototype or definition are not part of this design. A prototype or definition makes the function visible only after its own position in the file. A call to a function whose first prototype or definition appears later remains the semantic error `function 'name' is not declared`, even if a definition appears later in the file. Exported functions of imported modules are called through file-local import aliases in qualified calls, as specified under Modules below.
- **Mutual recursion:** Two functions may call each other once each target has a prototype or definition in scope before the call. Prototypes for both before either definition is one valid arrangement; a prototype for the later-defined function before the first definition is another. Calls are checked statically against the visible signature, including argument count, argument types with existing `int`/`bool` conversions, and return type, even in unreachable code. Direct self-recursion needs no extra prototype.
- **Call behavior:** Arguments evaluate left to right before the call starts, and runtime call depth, value-stack, cleanup, and failure behavior are unchanged. Calls resolved through a prototype use the same call, conversion, frame, depth, and cleanup path as calls to the definition; an unmatched prototype fails compilation and emits no executable function of its own.

#### Modules (Implemented for Phase 6 Stage 2b-2)

**Syntax, module identity, path, and aliases (Implemented):**

```bugzero
import "lib/math.bg" as math;

let answer = math.add(2, 3);
```

- **Import declaration:** An import is top level and has the form `import "path.bg" as alias;`. `"path"` is a string literal naming the imported file, and `alias` is a valid identifier that is not a keyword. All import declarations in a file must precede every other top-level item in that file (comments and whitespace may surround them). Imports are file-scoped and are not allowed inside blocks or function bodies. `from` is not part of the syntax and is not a keyword; it remains an ordinary identifier.
- **Module identity and per-file aliases:** A module is identified by its resolved source path, not by any name. The alias is only a qualifier for calls in the file that declares the import; the same resolved module imported by different files may use different aliases. There is no program-wide module name, and two different resolved files may be imported under the same alias in different files. The alias does not have to match the file name.
- **Alias rules within one file:** An alias is unique among the imports of its file. A second import in the same file using an alias already used there is the semantic error `module alias 'NAME' is already used in this file` at the later import, with `NAME` replaced by the repeated alias. Importing the same resolved source path twice in one file is the semantic error `module '<path>' is imported more than once` at the later import, whatever aliases are used; the later import's path literal is used for `<path>` as defined under **Module diagnostics** below. Because the path rule applies regardless of alias, a second import that repeats both the path and the alias reports the duplicate-path error; the duplicate-alias diagnostic applies when the path is new to that file.
- **Alias scope and resolution rule:** An alias is visible only in the file that declares it. It is not exported to importers, not visible to imported modules, and not visible to other files. Aliases occupy a separate namespace from variables, arrays, functions, built-ins, and private top-level names: an alias may equal a variable, array, or function name in the same file without clashing. Resolution is unambiguous by syntactic position: the identifier immediately before `.` in a qualified call resolves only in the current file's import-alias namespace, while any identifier not followed by `.` (a bare name) resolves only by the existing variable, array, function, and built-in rules and never as an alias. Thus `math.add(...)` always resolves through the file's `math` import alias, while a bare `math` is an ordinary name and, if unbound, reports the existing undeclared-name diagnostic rather than being interpreted as an alias.
- **Path resolution:** `"path"` is a non-empty decoded string literal naming a file relative to the directory containing the importing file, not the process working directory. Resolve the literal against the importing file's directory, normalize `.` and `..` components, and identify the module by the resulting canonical path with symbolic links resolved where the platform provides them. The exact filename is used with no automatic `.bg` extension. Relative paths keep a program relocatable across working directories. An empty, absolute, or otherwise invalid path is a semantic error `invalid module path '<path>'`. Modules in subdirectories are reached with relative paths such as `"../shared/util.bg"`.

**Exports and module state (Implemented):**

- **Functions only:** All top-level function definitions in a module are exported automatically. There is no `export` keyword and prototypes alone do not export a usable function; the module must also contain the matching definition. Built-in names remain reserved and cannot be exported as user functions.
- **Private top-level state:** Top-level variables and arrays declared in a module are private to that module. They are visible to that module's own top-level statements and function bodies under the existing declaration-before-use and earlier-globals rules, but they are not visible to the importing file or any other module, and there is no qualified variable or array syntax. A caller therefore cannot directly read or mutate another module's state, while a module's own functions can still mutate its private state through ordinary assignments and array updates. Entry-file top-level variables and arrays are private to the entry file; imported modules cannot see them.
- **Module initialization:** Every file remains a module with top-level statements, prototypes, definitions, and private declarations. Compilation follows imports depth-first in source order and dependency-first (post-order) by first encounter; each imported module is compiled and initialized before its importer and the entry file is last, and a shared module reached by multiple importers is compiled and initialized once. Each module's top-level statements and declaration initializers execute once in source order before its importing file's top-level statements. A module containing only function definitions emits no initialization output. Imports are not re-exported, so a module sees only its own functions and private state plus its own imports' qualified functions through its own aliases. A cycle is diagnosed before compilation completes, so cyclic programs have no initialization order.

**Qualified calls and lexer effect (Implemented):**

- **Qualified call syntax:** A qualified call is `alias.function(arguments)`, where `alias` is an import alias declared in the current file and `function` is an exported top-level definition in the module resolved through that alias. It may be used as a call expression or call statement wherever a normal function call is accepted, including conditions, initializers, arguments, `print`, and returns when the return type permits it. Arguments evaluate left to right; arity, argument types, scalar conversions, `void` use, return types, and runtime behavior follow the existing function rules. Qualified call diagnostics use the alias-qualified target name written at the call site, for example `function 'math.add' expects 2 argument(s) with types (int, int), got 1`, `argument 2 of function 'math.add' must be string, got int`, or `void function 'math.add' does not return a value` (the existing `void function` wording applies with the qualified target name). Changing the file's alias changes the name shown in that file's call diagnostics but does not change the resolved module or function.
- **No qualified state or general dotted names:** `.` is valid only in the qualified call form `identifier . identifier (`; there is no qualified variable access, array access, type name, built-in call, or first-class function value. Imports are not re-exported, and an unqualified call resolves only to the current module's visible functions (or a built-in).
- **Lexer changes:** The lexer adds `import` and `as` as reserved keywords (`TOK_IMPORT`, `TOK_AS`) and `.` as a single punctuation token (`TOK_DOT`) used to separate the file-local alias and function identifiers in a qualified call. No new token merges the two identifiers; the parser reads two existing identifier tokens plus `.`, so function names remain verbatim identifiers and aliases use ordinary identifier tokens in alias position. `from`, `export`, and `module` are not added as keywords; `from` remains an ordinary identifier. Reserving `as` changed the language, where it had been a valid identifier; the golden fixture that used `as` as an array name is renamed to `sizes`. After that rename no existing source uses `import` or `as` as an identifier, and `.` occurs in current source only inside comments and strings. A stray `.` that is not part of a valid qualified call was a lexical error before `.` became a token and is now a syntax error.

**Module diagnostics (Implemented):**

In import diagnostics, `<path>` is the decoded path literal written in the reported import declaration.

- **Diagnostic order:** For each import declaration in source order, module loading validates the path, resolves it against the importing file, checks for an import cycle against the active module stack, checks whether the same resolved path is already imported in that file, checks whether the alias is already used in that file, checks that the module file exists and is readable, parses the module, and then follows its imports recursively. The first failure reports its diagnostic at that import declaration. A cycle is diagnosed before duplicate-path or duplicate-alias checks for a closing import, and a duplicate resolved path is reported before a duplicate alias when one import repeats both. Lexical or syntax errors in a module are reported at that module's source path and line when the file is parsed and take priority over semantic analysis, which runs only after all imports load; because loading is recursive in source order, an earlier import-resolution error can stop loading before a later file is parsed. After module loading succeeds, semantic analysis follows the loader's dependency-first module order and reports the first semantic error reached.
- **Import cycles:** If following imports reaches a file already being loaded, compilation stops with the semantic error `import cycle: a.bg -> b.bg -> a.bg` at the import declaration that closes the cycle. The diagnostic lists the cyclic portion of the active load stack in traversal order, repeating the starting module at the end. Each cycle entry is labelled by that file's entry-relative source-path identity, the same path identity defined under **Dumps** below, including the file name; the entry file uses its own entry-relative identity. Cycles are rejected before any code executes. A closing import is diagnosed as a cycle before it is treated as another import of the repeated file, so no duplicate-path or duplicate-alias diagnostic replaces the cycle.
- **Duplicate imports and aliases:** Within one importing file, importing the same resolved path twice under any combination of aliases is the semantic error `module '<path>' is imported more than once` at the later import. A second import in the same file that uses an alias already used by an earlier import with a different resolved path is the semantic error `module alias 'NAME' is already used in this file` at the later import. Across different files, a shared module reached through more than one importer is not a duplicate import, even when the importing files use different aliases: it is compiled and initialized once by its resolved path (the diamond case). The same alias may be used in different files because aliases are file-scoped. The former canonical-name diagnostics `module '<path>' is imported under conflicting names` and `module name 'name' is used by more than one module` are removed: module identity is its resolved source path and aliases are file-scoped, so no program-wide name conflict case remains.
- **Unknown module or exported name:** A qualified call `name.function(...)` where no import alias `name` is declared in the current file is the semantic error `module 'name' is not imported`. If `name` is an imported alias but its resolved module has no top-level function definition named `function`, including a private variable or array with that name, the call is the semantic error `module 'name' does not export function 'function'`. In qualified-call diagnostics, `name` denotes the alias written at the call site.
- **Missing or unreadable import file:** An import whose relative path does not exist, is a directory, or cannot be read is the semantic error `cannot read module '<path>'` at the import declaration, in the importing file's source path. It is a compile-time semantic error rather than a runtime error because module source must be available before parsing and semantic analysis can finish, and failing before execution gives a deterministic diagnostic with no partially initialized program or runtime input/output side effects. A missing file inside an imported module is reported in that module's source path at its import line.

**Compile units, order, dumps, and limits:**

- **Compile units (Implemented):** The compiler command line accepts one source path, which is the entry file/root module. Imported files are not separate positional arguments; the compiler discovers them recursively from `import` declarations. A module is identified by its resolved path and compiled once per program when reached by more than one importer or path; duplicate imports within one file are rejected as specified above.
- **Compile order (Implemented):** The loader resolves imports depth-first in source order and appends each module in dependency-first post-order by first encounter, with the entry file last; each module is compiled once. Within each module, top-level statements execute in source order; across modules, the shared top-level stream places each imported module's top-level statements and declaration initializers before its importer's and the entry file last, once per module. A cycle is diagnosed before compilation completes, so no runtime order exists for a cyclic program.
- **Dumps (Implemented):** IR and bytecode dumps show all compiled modules in compile order, each module's top-level initialization code once without a function heading and each function once. A module's dump identity is a stable identifier derived from its resolved source path: the normalized path relative to the entry file's directory, using `/` separators, with the file name and any extension retained (for example `lib/math.bg` or `../shared/util.bg`). It never includes the checkout-dependent absolute path prefix. An alias is not used because the same module can have different aliases in different files, and a bare base name is not used because files in different directories can share one; the entry-relative path is unique, readable, and independent of the checkout location. A module function definition has the qualified heading `function <module-identity>.<function>`, for example `function lib/math.bg.add`; entry-file functions keep the unqualified `function function` form. A call to a module function prints its resolved target as `call <module-identity>.<function>(...)` in IR and `CALL <module-identity>.<function>` in bytecode, including unqualified source calls made inside the same module; the final `.` separates the module path identity from the verbatim function name. Because the identity is path-based, a function reached through two different aliases in different files prints the same heading and the same call target in both places, and the module appears once in compile order. Function names print verbatim with no mangling and never receive slots; module path identities are derived from resolved paths and never use aliases. Variables still obey the always-slot rule in every module: operands print `name (slot N)`, including private module globals, parameters, body variables, and shadowed names, and internal scratch destinations print `$tmpN (slot N)`; module qualification is never attached to a variable operand. Prototypes emit no IR/bytecode headings or instructions, imported modules compiled once appear once, and single-file programs without imports keep byte-identical dumps to the current format.
- **Path-aware runtime diagnostics (Implemented):** Runtime errors raised while executing code in an imported module report that module's source path and the failing expression or statement line, covering division and remainder by zero, signed integer overflow and invalid negation, out-of-bounds array reads and writes, the string concatenation limit, input errors, `to_int` errors, call-depth and evaluation-stack limits, and non-void function fallthrough (reported at the closing-brace line with the module-qualified function identity). Entry-file runtime diagnostics keep the entry path and bare function name.
- **Limits (Implemented):** The 256-declaration and 65,536-instruction limits apply to the **whole program**, not separately to each module. The declaration count sums the entry file and every imported module compiled once, including private module top-level variables/arrays and every function parameter and body declaration; import declarations and prototype parameter names do not count. The instruction count sums all top-level code and every function body across the entry file and every imported module compiled once, including definitions that are never called. The diagnostics `program declares more than 256 variables` and `program is too large (maximum 65,536 instructions)` are reported at the offending source file path and line: the declaration-limit error at the declaration that would exceed 256, and the instruction-limit error at the source of the instruction that would exceed 65,536, including when that instruction is in an imported module or its function body. The 4,096-value stack and 256-frame call-depth limits remain program-wide runtime limits across module calls. A shared module compiled once is counted once, so it cannot consume either limit twice.

#### Tests

The prototype, mutual recursion, import syntax, qualified-call, visibility, cycle, missing-file, duplicate/unknown-name, compile order, dump, path-aware runtime diagnostic, and limit bullets below are implemented and covered by the `tests/golden/programs/prototypes_*.bg` and `modules_*.bg` cases, with imported module fixtures under `tests/golden/programs/modules/`.

**Prototypes (Implemented and covered)**

- A prototype before a definition allows a call before the definition to compile and use the declared signature.
- Prototypes with empty parameter lists and with scalar, string, array, and `void` types match definitions with identical signatures.
- A repeated matching prototype is accepted and emits no duplicate function or instruction.
- A prototype with parameter names different from its definition matches successfully.
- A definition with a different parameter count reports `function 'f' definition does not match prototype: expected N parameter(s), got M`.
- A definition with a different parameter type reports `function 'f' definition does not match prototype: parameter K must be TYPE, got TYPE`.
- A definition with a different return type reports `function 'f' definition does not match prototype: must return TYPE, got TYPE`.
- A later prototype with a conflicting signature reports `prototype for function 'f' does not match earlier declaration: ...`.
- A second definition after a prototype or definition reports `function 'f' is already declared`.
- A prototype with no definition reports `function 'f' is declared but not defined`.
- A prototype using a reserved built-in name reports the reserved-name semantic error.
- Prototype parameter names do not count toward the 256-declaration limit or emit function headings and instructions.

**Mutual recursion (Implemented and covered)**

- Two functions with prototypes before both definitions call each other and produce the expected alternating results.
- Two functions call each other when the later-defined function has an earlier prototype and the earlier definition supplies the other visible signature.
- A mutually recursive call checks argument count, argument types, and return types statically, including unreachable calls.
- A call to a function whose only prototype appears later reports `function 'later' is not declared`.
- Direct self-recursion works without an extra prototype, as it did before.
- Deep mutual recursion stops with the existing call depth runtime error and cleans up active frames.

**Import syntax (Implemented and covered)**

- An entry file imports a module with `import "path.bg" as alias;` and calls an exported function through `alias.fn(...)`.
- Import declarations require a string path and `as` followed by an alias identifier; a missing `as`, reversed path/alias order, or non-string path is a syntax error.
- Import declarations must precede all other top-level items; an import after a statement or function definition is a syntax error.
- An import inside a block or function body is rejected.
- A module path resolves relative to the importing file's directory, including nested modules and `../` paths, independent of the process working directory.
- A path without the `.bg` extension is treated as the exact file name and fails if that file does not exist.
- Empty, absolute, and otherwise invalid module paths report `invalid module path '<path>'` as semantic errors.
- `import` is a reserved keyword and cannot be used as an identifier, while the dropped `from` remains an ordinary identifier.
- `as` is a reserved keyword and is rejected as an identifier in variable declarations, function names, parameters, array names, and import alias positions.
- Declaring `import "path.bg" as alias;` makes `alias` a usable qualifier in that file without declaring a variable or function named `alias`.
- Two files importing the same resolved module may declare different aliases and both resolve to that module's exported functions and shared private state.
- A module's top-level variables and arrays remain private, while its functions can use and mutate its own private state.

**Qualified calls (Implemented and covered)**

- `alias.fn(args)` works as an expression and as a call statement with left-to-right argument evaluation.
- Qualified calls use existing arity and type diagnostics with the alias-qualified target name as written, such as `function 'math.add' ...`.
- A qualified call to a `void` function is valid only as a call statement, and a value-returning qualified call may discard its result as a call statement.
- Qualified calls apply the existing scalar conversions and array element type rules to arguments.
- Qualified access to a module variable or array is rejected; only calls are qualified.
- A qualified call cannot target a built-in or a non-function, and a stray `.` outside qualified call syntax is a syntax error.

**Visibility (Implemented and covered)**

- Within a module, an unqualified call resolves to its own earlier prototype or definition and does not see entry or unrelated module functions.
- An importing file sees imported exported functions only through import aliases declared in that file.
- An alias is visible only in the file that declares it; it is not visible to imported modules or other importers and is not exported.
- An imported module cannot see entry-file functions or variables, its importer's aliases, or functions of modules imported only by its importer, and imports are not re-exported to importers.
- The same function name in two different modules is allowed and resolves by each file's alias qualifier.
- An alias that matches a local variable, function, or array name does not clash: a qualified call through the alias resolves the imported function, while a bare name resolves the local variable, function, array, or built-in as before.
- A module's private global declared later is not visible to its functions, following existing global source-order rules.
- Top-level variables and arrays from a module cannot be read or modified from an importing file.

**Cycles (Implemented and covered)**

- A module importing itself reports `import cycle: a.bg -> a.bg` naming the cycle.
- Two modules importing each other report `import cycle: a.bg -> b.bg -> a.bg` at the closing import.
- A three-module cycle and a cycle involving the entry file name every module in traversal order using entry-relative source-path identities.
- A cycle diagnostic lists the cyclic portion in traversal order, repeats the starting module, and does not label entries by import aliases.
- A diamond import, including one using different aliases in different files, is not reported as a cycle and compiles the shared module once.

**Missing files (Implemented and covered)**

- An import of a nonexistent file reports semantic error `cannot read module '<path>'` at the import line.
- An import of a directory or unreadable file reports the same semantic error.
- A missing file inside an imported module is reported at that module's import line and source path.
- No program output or module initialization occurs after a missing-file semantic error.

**Duplicate and unknown names (Implemented and covered)**

- A second import in one file using an alias already used there for a different path reports `module alias 'NAME' is already used in this file` at the later import.
- Importing the same resolved path twice in one file under two aliases reports `module '<path>' is imported more than once` at the later import.
- Repeating both the same resolved path and the same alias reports the duplicate-path error before the duplicate-alias error.
- Importing the same resolved path through different relative spellings such as `"a.bg"` and `"./a.bg"` reports `module '<path>' is imported more than once`.
- The same module imported by two different files, including under different aliases, is compiled once and is not a duplicate-import error.
- Two different modules may use the same alias in different files because aliases are file-scoped and do not clash across files.
- A qualified call to an alias not imported in the current file reports `module 'name' is not imported`.
- A qualified call to an unknown function reports `module 'name' does not export function 'function'`.

**Compile order (Implemented and covered)**

- The single command-line source path is the entry point; imported modules are found from imports without extra files on the command line.
- Dependency-first post-order compiles and initializes imports before importers and the entry file last.
- Imports within a file are processed in source order, fixing the order of independent modules.
- A shared module in a diamond import is compiled and initialized once, even when different importing files use different aliases, not once per importing file.
- A module's top-level statements execute once before its importing file's top-level statements, preserving source order within the module.
- A module containing only function definitions adds no runtime output during module initialization.

**Dumps (Implemented and covered)**

- IR and bytecode dumps show each module function once in compile order with a path-identity heading, for example `function lib/math.bg.add`, while entry functions keep `function add`.
- Module calls show `call lib/math.bg.add(...)` in IR and `CALL lib/math.bg.add` in bytecode, including internal calls written unqualified in the module and calls written through any alias.
- Two files import the same resolved module under different aliases; their calls print the same resolved path target, and the module's function heading appears once under its path identity rather than either alias.
- Dump identity is the normalized entry-relative path with `/` separators and the file name and extension retained; it never includes an absolute checkout path, and two modules with the same base name in different directories have distinct headings.
- Function names remain verbatim and never receive slots; module path identities are not aliases or mangled names and never receive slots.
- Module variables, parameters, private globals, shadowed declarations, and scratch destinations use `name (slot N)` and `$tmpN (slot N)` without module prefixes.
- Prototypes produce no function headings or instructions, and a module compiled once appears once in dumps.
- Programs with no imports keep byte-identical IR and bytecode dumps, and built-ins inside modules keep their dedicated dump forms and no `CALL` lines.

**Path-aware runtime diagnostics (Implemented and covered)**

- Runtime errors in module code report the module source path and failing expression line for division and remainder by zero, signed integer overflow and invalid negation, out-of-bounds array reads and writes, string concatenation limit failures, input errors (end of input, overlong line, NUL byte), invalid and out-of-range `to_int` arguments, call depth, evaluation stack overflow, and non-void fallthrough, which names the function with its module identity even when multiple modules define the same bare function name.
- Runtime errors in entry-file code keep the entry path and existing diagnostics, and module top-level runtime errors report the executing module path and top-level expression line.

**Limits (Implemented and covered)**

- Exactly 256 variable declarations across the entry file and imported modules compile; a 257th declaration across a module boundary reports `program declares more than 256 variables`.
- Imports and prototype parameter names do not count toward the 256-declaration limit.
- Private module globals, array declarations, parameters, and body variables all count toward the whole-program 256-declaration limit.
- Exactly 65,536 instructions across the entry file and imported modules compile; a 65,537th instruction in an imported module reports `program is too large (maximum 65,536 instructions)` at the module source path and line.
- A shared module imported twice in a diamond counts its declarations and instructions once.
- Existing evaluation-stack and call-depth limits apply across module calls and report the existing runtime diagnostics.
- A module limit diagnostic identifies the offending module's source file path and line.

**Spec sections touched:** Language model; Lexical structure; Expressions and precedence (qualified calls); Functions; Errors and diagnostics; Limits; C comparison; `grammar.ebnf`.

### Phase 7 — First-class and nested functions

Adds function values, closures, and functions defined inside other functions.

- **Closures and function values** — lets programs pass and return behavior and let callbacks retain enclosing state, so higher-order code avoids global state and repeated call-site dispatch.
- **Nested functions** — lets an enclosing function keep local helpers beside their use, with lexical visibility and without adding every helper to the top-level namespace.

**Spec sections touched:** Language model; Types and values; Expressions and precedence; Functions; Errors and diagnostics; C comparison; `grammar.ebnf`.

### Phase 8 — First-class and nested arrays

Adds multidimensional arrays, arrays of arrays, and array values and literals outside declarations.

- **Multidimensional arrays and arrays of arrays** — lets a program represent grids, tables, and nested collections in their natural shape, with each dimension and element type visible in the type.
- **Array values and array literals outside declarations** — lets arrays be returned, assigned, and used wherever a value of their type is accepted, and lets a literal build an array at its use site instead of only at declaration.

**Spec sections touched:** Language model; Types and values; Statements; Expressions and precedence; Print and output; Arrays; Errors and diagnostics; Limits; C comparison; `grammar.ebnf`.

### Phase 9 — Dynamic arrays and slicing

Adds resizing and slicing for arrays.

- **Resizing** — lets a program grow or shrink an array as data arrives, so collection size follows the input instead of a fixed worst-case capacity.
- **Slicing** — lets a program address and process a contiguous subrange directly, so range operations do not need hand-written index bounds or element loops.
- **Zero-length arrays** — an empty collection is a common starting state; a program that needs one otherwise uses a length-1 array and a separate count, which is lower output quality because the count and the array can disagree.

**Spec sections touched:** Statements; Expressions and precedence; Arrays; Limits; Errors and diagnostics; C comparison; `grammar.ebnf`.

### Phase 10 — Array iteration and standard algorithms

Adds direct array iteration and standard sort and search operations.

- **Iteration constructs such as for-each** — lets a program iterate over elements directly, making traversal intent explicit instead of repeating index initialization, bounds, and increment logic.
- **Library sorting and searching** — gives programs checked standard operations with consistent ordering and search results across the array element types, instead of repeating algorithm code in each program.

**Spec sections touched:** Statements; Arrays; Built-ins (Operations, Static checks and evaluation, Tests); Errors and diagnostics; C comparison; `grammar.ebnf`.

### Phase 11 — String operations

Adds string indexing and character access, substrings, and string ordering.

- **String indexing (`s[i]`) and character access** — lets a program inspect an individual character or byte position, so content-dependent string processing does not depend only on whole-string equality and length.
- **Substrings** — lets a program extract a contiguous part of a string directly, making text parsing and formatting operations express the desired range instead of assembling it from whole-string pieces.
- **String ordering** — lets a program compare strings for ordering directly, so sorted text and range checks use a defined string relation instead of custom per-character comparisons.

**Spec sections touched:** Types and values; Strings; Expressions and precedence; Built-ins (Operations, Static checks and evaluation, Tests); Errors and diagnostics; Limits; C comparison; `grammar.ebnf`.

### Phase 12 — Formatted number output

Adds number formatting beyond plain decimal conversion.

- **Number formatting beyond decimal** — lets a program emit numbers in other bases and with explicit width, precision, or sign formatting, so reports and machine-readable text do not need hand-written digit conversion and padding.

**Spec sections touched:** Print and output; Built-ins (Operations, Static checks and evaluation, Tests); Errors and diagnostics; C comparison; `grammar.ebnf`.

### Phase 13 — Extended input sources and parsing

Adds file input, input sources beyond standard input, and reading multiple values in one call.

- **File input** — lets a program read data from a named file, so input is not limited to whatever arrives on standard input.
- **Input from anything other than standard input** — lets a program choose or pass an input source, so routines can read from an explicit stream instead of one process-wide stream.
- **Reading multiple values in one call** — lets a program extract several values from input in one operation, so structured records can be parsed without intermediate line-splitting and conversion code.

**Spec sections touched:** Built-ins (Operations, Static checks and evaluation, Standard input and output, Limits and ownership, Tests); Errors and diagnostics; Limits; C comparison; `grammar.ebnf`.

## Worked examples

Arithmetic:

```bugzero
let result = 7 + 2 * 3;
print result;           // 13
print !(result == 13);  // 0
```

Loop:

```bugzero
let total = 0;
let i = 1;
while (i <= 10) {
    total = total + i;
    i = i + 1;
}
print total;            // 55
```

Branch:

```bugzero
let score = 81;
if (score >= 70) {
    print 1;            // 1
} else {
    print 0;
}
```

For loop and loop control:

```bugzero
let total = 0;
for (let i = 1; i <= 5; i = i + 1) {
    if (i == 3) {
        continue;
    }
    if (i == 5) {
        break;
    }
    total = total + i;
}
print total;            // 7
```

Empty-clause loop with `break`:

```bugzero
let count = 0;
for (;;) {
    count = count + 1;
    if (count == 3) {
        break;
    }
}
print count;            // 3
```

Short-circuit logic:

```bugzero
print 2 && 3;           // 1
print 0 || 4;           // 1
print 1 || 0 && 0;      // 1
print 0 && (1 / 0);     // 0
print 1 || (1 / 0);     // 1
```

Strings:

```bugzero
let label = "Bug" + "zero";
print label;                // Bugzero
print label == "Bugzero";   // 1
print "";                   // blank line
print "quote: \" and slash: \\";
```

Arrays:

```bugzero
let int values[4] = {1, 2, 3};
values[1] = 5;
let i = 0;
let total = 0;
while (i < length(values)) {
    total = total + values[i];
    i = i + 1;
}
print length(values);   // 4
print total;            // 9
let bool flags[] = {0, 7};
print flags[1];         // 1
fn sum(int a[]) -> int {
    return a[0] + a[1];
}
print sum(values);      // 6
let string names[] = {"Bug", "zero"};
print names[0] + names[1];  // Bugzero
```

The complete formal grammar is in `grammar.ebnf`, whose start symbol is `program`.
