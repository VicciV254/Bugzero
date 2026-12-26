# The Bugzero language

## Language model

Bugzero is a C-style imperative language. A program is a sequence of statements and top-level function definitions executed in source order, with variables, arrays, expressions, decisions, loops, functions, and `print` output. It has no pointers, no manual memory operations, and no user-defined types.

Values have one of three static types:

- **Int**: a signed 64-bit integer.
- **Bool**: a boolean value, `true` or `false`, represented at runtime as `1` or `0`.
- **String**: an immutable sequence of bytes built from double-quoted literals.

`int` and `bool` are the scalar value types; `string` is the string type. Array variables additionally hold fixed-length, homogeneous, heap-owned sequences of `int`, `bool`, or `string` elements; arrays are not values and cannot be copied, printed, compared, used in arithmetic, or returned. See [Arrays](#arrays).

A variable's static type is fixed when it is declared and cannot change. Int and bool convert in both directions as specified under [Types and values](#types-and-values), but there are no implicit conversions between strings and int or bool values. Every error is defined: lexical, syntax, semantic, and runtime errors stop compilation or execution with a diagnostic and a failing exit status; successful runs exit with status zero.

Everything described below is **Implemented** in the current compiler unless marked **Planned Stage 1 correction** or **Planned**. The **Planned Stage 1 corrections** are the separate static `bool` type and its type-precise diagnostics (including scalar `let` and `for` type annotations, static bool array typing and inference, and `bool` results from comparisons and logical operators), and always-slot variable naming in IR dumps. The current compiler still treats `int` and `bool` as one scalar static type, accepts a leading value type only on array declarations, uses the older `scalar` and `integer or boolean` diagnostic wording, and prints IR slots only when a source variable name has multiple slots (scratch variables print bare). Phase 5 built-ins are **Planned** under [Built-ins (Planned)](#built-ins-planned) and are not implemented yet; their specification below uses the corrected static types, diagnostics, and dump naming. Later features are **Planned** under [Planned phases after Phase 5](#planned-phases-after-phase-5); that section assigns each future feature area in order and does not specify its semantics until its own specification stage.

## Lexical structure

Source is a sequence of bytes. Whitespace separates tokens and has no other effect: space, tab, carriage return, form feed, vertical tab, and newline.

| Element | Rule | Examples |
| --- | --- | --- |
| Identifier | ASCII letter or `_`, followed by letters, digits, or `_`; at most 63 characters; case-sensitive | `total`, `_limit2` |
| Integer literal | One or more decimal digits with a value from `0` through `9223372036854775807` | `0`, `922`, `007` |
| String literal | Double-quoted bytes with the escapes below; at most 4096 decoded bytes; cannot span lines | `"bugzero"`, `""`, `"line\nbreak"` |
| Keywords | `let`, `print`, `if`, `else`, `while`, `for`, `break`, `continue`, `true`, `false`, `fn`, `return`, `int`, `bool`, `string`, `void` | `while` |
| Arithmetic operators | `+`, `-`, `*`, `/`, `%` | `total + i` |
| Comparison operators | `==`, `!=`, `<`, `<=`, `>`, `>=` | `i <= 10` |
| Logical operators | `&&`, `\|\|` | `ready && count > 0` |
| Unary operators | `-`, `!` | `-4`, `!done` |
| Delimiters and separators | `(`, `)`, `{`, `}`, `[`, `]`, `;`, `,`, `->` | `print (2 + 3);`, `values[0]` |
| Update operator | `=` | `i = i + 1;` |

All keywords are reserved and cannot be identifiers. A single `&` or `|` is not an operator and is a lexical error. An identifier longer than 63 characters is a lexical error. An integer literal outside the signed 64-bit range is a lexical error; the magnitude `9223372036854775808` is rejected even after unary `-`, so the minimum signed 64-bit value is formed as `-9223372036854775807 - 1`.

Comments are whitespace:

- `//` starts a line comment that continues to the end of the line.
- `/*` starts a block comment that continues through the first `*/`. Block comments may span lines and do not nest. Reaching end of file before `*/` is a lexical error reported at the line where the comment opened.

Comment delimiters have no special meaning inside string literals.

String literals decode these escapes to one byte each: `\"` (double quote), `\\` (backslash), `\n` (newline, byte `0x0A`), `\t` (tab, byte `0x09`), and `\r` (carriage return, byte `0x0D`). Any other backslash sequence, a raw newline before the closing quote, a backslash immediately before a newline, or end of file before the closing quote is a lexical error. A literal whose decoded length exceeds 4096 bytes is a lexical error. String errors are reported at the line where the literal starts. Raw source bytes other than `"`, `\`, and newline are kept unchanged.

Bugzero has no floating-point values, Unicode escapes, string interpolation, or implicit number-to-string conversion.

## Types and values

**Planned Stage 1 correction:** Separate static `bool` typing, scalar type annotations, and the type-precise diagnostics described in this specification are not yet in the current compiler; see [Language model](#language-model).

`int` is a signed 64-bit integer. `bool` is a distinct static boolean type with the two values `true` and `false`, represented at runtime as `1` and `0`. `true` and `false` are keywords of type `bool`. Every `bool` value stored in a variable, array element, parameter, or return value is canonical `0` or `1`; converting an `int` into a `bool` context stores `true` (`1`) for every nonzero value, including negative values, and `false` (`0`) for zero.

A string value is an immutable byte sequence. String literals are the only string constants. Concatenation creates a new string; existing strings never change.

Each expression has one static type: `int`, `bool`, or `string`; `void` marks a call with no value. `int` and `bool` are the scalar types when a rule accepts either. Operations that require a scalar accept `int` or `bool` and convert or test them as follows:

- **Bool-to-int promotion:** where an `int` is expected, a `bool` operand or value converts to `1` for `true` and `0` for `false` without error. This applies to arithmetic operands, unary `-`, ordering and equality comparison operands, assignments to `int` variables, explicit `int` declaration initializers, `int` array initializer elements and writes, arguments to `int` parameters, and values returned from `int` functions.
- **Int-to-bool conversion:** where a `bool` is expected, an `int` operand or value converts to `true` (`1`) when nonzero, including negative values, and to `false` (`0`) when zero. This applies to explicit `bool` declaration initializers, assignments to `bool` variables, `bool` array initializer elements and writes, arguments to `bool` parameters, and values returned from `bool` functions. The conversion changes only the stored or returned value, never the source variable or expression.
- **Truth conditions and bool results:** `if`, `while`, and `for` conditions accept `int` or `bool`; `false` and zero are false, while `true` and every nonzero integer are true. `!`, `&&`, and `||` accept `int` or `bool` operands and produce `bool`; ordering and equality comparisons produce `bool`; and `true`/`false` literals and `eof()` have type `bool`. Their runtime values are `1` for `true` and `0` for `false`.
- There are no implicit conversions between strings and int or bool values. Mixing a string with an `int` or `bool` value where one side requires the other is a semantic error. `int[]` and `bool[]` remain distinct array types and do not convert to each other.

A variable's static type is fixed at declaration: an optional leading `value_type` selects `int`, `bool`, or `string`, and without one the initializer's static type is used (`let flag = true;` and `let isLess = 1 < 2;` declare `bool` variables, while `let n = true + 1;` declares an `int` variable). Assignment converts between int and bool as above but never changes the variable's type. Assigning a string to an int or bool variable, or an int or bool value to a string variable, is a semantic error. Type diagnostics name the precise static types `int`, `bool`, and `string`: rules accepting either scalar type say `int or bool`, and mismatch messages report the actual type found. Examples are `argument 1 of function 'f' must be bool, got string`, `argument 1 of function 'f' must be string, got int`, `function 'f' must return int, got string`, `cannot assign a string to bool variable 'flag'`, `cannot assign a string to int variable 'n'`, `cannot assign a bool to string variable 's'`, `cannot assign an int to string variable 's'`, `cannot initialize bool variable 'flag' with string`, `cannot initialize int variable 'n' with string`, `cannot initialize string variable 's' with bool`, `cannot initialize string variable 's' with int`, `array 'a' expects bool elements, got string`, `array 'a' is declared bool[] but element 1 has type string`, `array 'a' is declared string[] but element 1 has type int`, `operator '+' cannot mix strings with int or bool`, `if condition must be int or bool, not string`, and `array index must be int or bool, not string`. Int and bool never produce a type-mismatch diagnostic in scalar positions because their conversions are defined, except when the required type is `string`.

## Statements

```bugzero
let [value_type] name = expression;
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

- **Declaration:** `let [value_type] name = expression;` evaluates the initializer and introduces `name` in the innermost enclosing scope. When `value_type` is omitted, the variable's static type is the initializer's static type (`int`, `bool`, or `string`). When an explicit `int`, `bool`, or `string` is present, the initializer must be a type accepted by that annotation: `int` accepts `int` or `bool` (promoting `bool`), `bool` accepts `bool` or `int` (normalising to canonical `bool`), and `string` accepts only `string`. Thus `let bool flag = 1;` stores `true` and `let int count = true;` stores `1`, while `let bool flag = "x";`, `let int n = "x";`, and `let string s = true;` are semantic errors (`cannot initialize bool variable 'flag' with string`, `cannot initialize int variable 'n' with string`, and `cannot initialize string variable 's' with bool`). The name becomes visible after its declaration and remains visible to the end of that scope. A declaration's initializer is checked before its name is added, so `let x = x + 1;` reports `x` as undeclared. A name may be redeclared in a nested scope, but not twice in the same scope. Array declarations use the forms and rules under [Arrays](#arrays) and accept the same optional leading value type for their element type. Optional scalar `let` annotations are part of the planned Stage 1 correction; the current compiler accepts a leading value type only on array declarations.
- **Variable update:** `name = expression;` evaluates the expression and stores it in an existing variable. The variable's static type does not change: an `int` target accepts `int` or `bool` (promoting `true` to `1`), a `bool` target accepts `bool` or `int` (converting nonzero to `true` and zero to `false`), and a `string` target accepts only a string. Assignment to an int or bool variable from a string, or to a string variable from an int or bool, is a semantic error: `cannot assign a string to int variable 'n'`, `cannot assign a string to bool variable 'flag'`, `cannot assign an int to string variable 's'`, and `cannot assign a bool to string variable 's'`. It does not declare a name; an undeclared name is a semantic error. An array element update `name[index] = expression;` is described under [Arrays](#arrays); assigning to a bare array name is a semantic error.
- **Print:** `print expression;` writes its value to standard output followed by a newline (described under [Print and output](#print-and-output)).
- **If:** `if (condition) statement` runs the statement when the condition is true. The optional `else` branch runs when it is false. A condition must be an `int` or `bool`, never a string; zero is false and every nonzero value is true. A dangling `else` binds to the nearest unmatched `if`. Each branch is a single statement, usually a block; a declaration (`let`) cannot be the direct body of `if` or `else` and must be wrapped in braces. A string condition is a semantic error `if condition must be int or bool, not string`.
- **While:** `while (condition) statement` evaluates the `int` or `bool` condition before every iteration. Zero skips or ends the loop; nonzero runs the body and repeats. A string condition is a semantic error `while condition must be int or bool, not string`. A declaration (`let`) cannot be the direct body of `while` and must be wrapped in braces.
- **For:** `for (init; condition; update) statement` runs `init` once before the first check, evaluates the `int` or `bool` `condition` before every iteration, and runs `update` after the body and after a `continue`. Empty `condition` means true. `init` is a declaration without its trailing semicolon (`let [value_type] name = expression` or an array declaration), a variable update without its trailing semicolon (`name = expression`), or empty. `update` is a variable update without its trailing semicolon, or empty; indexed array updates are statements, not for-update syntax. The header uses `;` separators exactly as in C, and the body is one statement. A string condition is a semantic error `for condition must be int or bool, not string`. The for statement has its own scope covering the initializer, condition, update, and body. A declaration in `init` is unavailable after the loop, and separate loops may each declare the same name.
- **Break:** `break;` exits the innermost enclosing `for` or `while` loop. Outside a loop it is a semantic error, `break outside loop`.
- **Continue:** `continue;` skips the rest of the innermost enclosing loop body and continues that loop: a `for` runs its `update` and then rechecks its `condition`; a `while` rechecks its `condition` immediately. Outside a loop it is a semantic error, `continue outside loop`.
- **Return and call statements:** `return;`, `return expression;`, and `name(arguments);` are described under [Functions](#functions). A function definition itself is valid only at top level.
- **Block:** `{ ... }` contains zero or more statements, executed in order, and introduces a lexical scope. Declarations belong to that block, may shadow names from enclosing scopes, and are unavailable after the block ends. Top-level declarations belong to the program scope.

A declaration executes when control reaches it. Because Bugzero has structured control flow (no `goto`), block scoping, and forbids bare declarations as the direct body of `if`, `else`, or `while`, a variable can only be read in its scope after its declaration has executed; see [Uninitialized variables](#uninitialized-variables).

## Expressions and precedence

Primary expressions are integer literals, `true`, `false`, string literals, identifiers, indexed array element reads (`name[index]`), function calls, and parenthesized expressions. Operators, from highest to lowest precedence:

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

String inspection options such as `--tokens`, `--dump-ast`, `--dump-ir`, `--dump-optimized-ir`, `--dump-bytecode`, and `--dump-unoptimized-bytecode` display strings quoted with `\"`, `\\`, `\n`, `\t`, `\r`, and `\xHH` for other bytes outside printable ASCII. This display form is only for inspection; `print` writes raw bytes. In `--dump-ir` and `--dump-optimized-ir`, the planned Stage 1 correction prints every variable operand with its slot as `name (slot N)`, including shadowed declarations, parameters, array variables, and internal scratch variables printed as `$tmpN (slot N)`; numbered temporaries `tN` print without slots, and the current compiler prints slots only when a source variable name has multiple slots (scratch variables print bare). Bytecode `LOAD`, `STORE`, and array instructions always print variable slots in the same `name (slot N)` form, including scratch variables. Function names print verbatim in function headings and call instructions and never receive slots; see [Functions](#functions).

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
| Input line (Planned) | 65,536 bytes of returned line content | Runtime error `input line exceeds 65536 bytes` |
| Input line NUL byte (Planned) | No NUL byte (`0x00`) in the line | Runtime error `input line contains a NUL byte` |
| Declared variables | 256 source variable declarations across the whole program, including all parameters and array declarations and variables declared in function bodies | Semantic error |
| Compiled program instructions | 65,536 per program, including all function bodies | Semantic error |
| Runtime evaluation stack | 4,096 values | Runtime error |
| Call depth | 256 active user function frames | Runtime error |

## Errors and diagnostics

Every error writes a diagnostic to standard error in the form:

```text
<path>:<line>: <category>: <message>
```

The process exits with a failure status. The categories are:

- **`lexical error`**: an invalid source token, including unexpected characters, an identifier longer than 63 characters, an integer literal outside the signed 64-bit range, an invalid string escape, an unterminated string, a string literal longer than 4096 decoded bytes, or an unterminated block comment.
- **`syntax error`**: the token sequence does not match the grammar, such as a missing `;`, `)`, `}`, or expression.
- **`semantic error`**: a statically invalid program, including a duplicate declaration, undeclared name, type mismatch between a string and an `int` or `bool` in an initializer, assignment, argument, return, array element, operator, or condition, invalid array length or initializer, array element or index type mismatch, mismatch between `int[]` and `bool[]`, misuse of an array name or `length`, invalid array parameter or argument, more than 256 declared variables, or a program exceeding 65,536 compiled instructions. It also covers duplicate or undeclared functions, wrong argument count or type, using a void call as a value, `return` outside a function or with the wrong form or type, and the 256-variable limit counting every parameter, array declaration, and body declaration. The planned built-ins add semantic errors for user function definitions using a reserved built-in name and wrong built-in argument counts or types. String indexing such as `s[i]` is a semantic error in the current language and remains rejected by the planned Phase 5 built-ins; string indexing is planned for Phase 11.
- **`runtime error`**: a defined failure while executing a successfully compiled program, including division or remainder by zero, signed integer overflow or invalid negation, exceeding the 65,536-byte concatenation limit, an out-of-bounds array index, exceeding the 4,096-value evaluation stack, or (as a defensive invariant) reading an uninitialized slot. It also covers exceeding 256 active call frames and a non-void function reaching its closing brace without returning a value. The planned built-ins add runtime errors for calling `input()` at end of input, an input line exceeding 65,536 bytes, an input line containing a NUL byte, and invalid or out-of-range `to_int` arguments.

Parsing completes before semantic analysis, so any lexical or syntax error found while parsing takes priority over semantic errors later in the program; the first such error reached stops compilation. Otherwise the first semantic error in analysis order is reported, and at runtime the first error in execution order stops the program. No category covers undefined behavior because none is allowed.

## C comparison

The table compares each feature with C; features marked **Implemented** are present in Bugzero, and features marked **Planned** are specified for Phase 5 built-ins but not implemented yet. Details identified as **Planned Stage 1 corrections** under [Language model](#language-model) (separate static `bool`, scalar annotations, type-precise diagnostics, and always-slot IR naming) are also not yet in the current compiler. Extensions assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5). The reason column explains deliberate differences.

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
| Functions (Implemented) | Functions have return types and typed parameters; calls pass arguments; recursion is allowed; unmatched returns and stack exhaustion can be undefined or implementation-dependent. | Top-level `fn name(type parameter, ...) -> return_type { ... }` definitions with arrow return types; `int`, `bool`, and `string` are distinct parameter and return types, and `void` is a return type with no value. Definitions must precede calls except direct self-recursion; prototypes, forward declarations, and mutual recursion are planned for Phase 6, and nested functions and function values for Phase 7. Parameters and body variables are block-scoped; earlier top-level globals are visible and may be shadowed, while later globals are not visible. Arguments evaluate left to right and are checked statically for count and static type, with `int`/`bool` conversions allowed. A non-void function returns via `return expression;` matching its declared type; falling off the end is a defined runtime error, and exceeding 256 active frames is a defined runtime error with full cleanup. | Explicit signatures and checked returns fit the typed value model; declaration-before-use and bounded frames turn undefined fallthrough and unbounded recursion into defined diagnostics. |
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
| `input` built-in (Planned) | C line input uses `fgets` or `getline` and a buffer; newline retention varies, and end of input, errors, and empty input need return-value checks. | `input()` takes no arguments and returns the next standard-input line as a string without the trailing newline; a trailing carriage return before the newline is also removed. Calling it at end of input is a runtime error `input called at end of input` at the call line; a line above 65,536 bytes is a runtime error `input line exceeds 65536 bytes` at the call line, and a line containing a NUL byte is a runtime error `input line contains a NUL byte` at the call line. | Returns a value in the string type with defined errors and no buffer, pointer, or sentinel ambiguity. |
| `eof` built-in (Planned) | C `feof` reports a flag only after a read attempts to pass end of input; programs combine read return values and `feof` to detect the end. | `eof()` takes no arguments, consumes no input, and returns a `bool`: `true` (runtime `1`) when standard input has no more data and `false` (`0`) otherwise. It distinguishes an empty line from end of input when used with `input()`. | Provides a direct end-of-input check with a typed boolean result without relying on a sentinel string or partial read result. |
| `length` built-in on strings (Planned) | C string length uses `strlen`, which scans for a terminating NUL byte and fails to measure bytes after an embedded NUL; array length uses `sizeof` or separate conventions. | Once the planned extension lands, `length` accepts an array or string: arrays return their element count and strings return their decoded byte count, both as `int`. String indexing is planned for Phase 11. | Keeps length as one `int`-returning built-in over arrays and strings without NUL terminators or pointer decay. |
| `to_int` built-in (Planned) | C conversion uses `atoi` or `strtol`; results vary with whitespace, base prefixes, partial parses, and overflow, and are reported through `errno` or sentinel values. | `to_int(string)` accepts an optional leading `-` followed by one or more decimal digits and nothing else; spaces, `+`, hexadecimal, other bases, and trailing characters are rejected. Invalid text is a runtime error `cannot convert 'TEXT' to int`; out-of-range values are a runtime error `integer out of range in to_int`. The argument must be a string statically and the result is `int`. | Uses one exact decimal grammar and checked 64-bit range with defined diagnostics instead of C conversion ambiguity. |
| `to_string` built-in (Planned) | C conversion uses `printf`/`sprintf` formats or `itoa` with caller-supplied buffers, format strings, and implementation-specific behavior; boolean formatting is not built in. | `to_string(int or bool)` returns the decimal text with a leading minus for negative values; `true` and `false` print as `1` and `0`, so `to_string(true)` is `"1"` and `to_string(false)` is `"0"`. A string argument is a semantic error. | Provides one deterministic decimal conversion over both scalar types with no format strings, buffers, or locale dependence. |
| Uninitialized variables (Implemented) | Reading an uninitialized automatic variable is undefined behaviour; static/global objects are zero-initialized. | Under block scope, structured control flow (no `goto`), and the syntax ban on bare `let` bodies for `if`/`else`/`while`, a variable cannot be read before its declaration runs. The VM retains an uninitialized-slot runtime check as a defensive invariant (not reachable from source programs). | Replaces undefined values with static scoping plus a defensive runtime invariant. |
| Undefined behaviour (none allowed) (Implemented) | Signed overflow, division/remainder by zero, out-of-bounds access, uninitialized reads, invalid returns, and similar cases can be undefined. | Every failure is defined: lexical, syntax, semantic, or runtime diagnostics; arithmetic overflow, division/remainder by zero, invalid negation, uninitialized reads, array bounds failures, and size/stack/limit violations stop with runtime or semantic errors. | Bugzero is designed so programs never invoke undefined behaviour; failures are predictable and testable. |

## Functions

Functions are **Implemented**. A function definition has this form:

```bugzero
fn name(parameter_type parameter, ...) -> return_type {
    statement ...
}
```

- **Definitions and syntax:** `fn` and `return` are keywords, and `int`, `bool`, `string`, and `void` are reserved type keywords. A definition is accepted only at top level, alongside top-level statements; nested definitions are not accepted in the current language (nested functions are planned for Phase 7). The parameter list may be empty; parameters are comma-separated with the type before the name, as in `int count` or `string name`. Parameter types are `int`, `bool`, or `string`; `void` is allowed only as a return type. The arrow form `-> type` is the required return syntax. Function names follow the identifier rules and must be unique among functions. Every function definition is checked statically and contributes bytecode instructions even if never called.
- **Type annotations:** Bugzero has the three static types `int`, `bool`, and `string` described under [Types and values](#types-and-values); `int` and `bool` are the scalar types. `int` annotations accept `int` or `bool`, promoting a `bool` argument or return value to `1` or `0`; `bool` annotations accept `int` or `bool`, converting a nonzero value (including negative values) to `true` (`1`) and zero to `false` (`0`); `string` annotations accept only strings. A `bool` parameter always stores canonical `true`/`false` (`1`/`0`), including on later assignments, and a `bool` function always returns canonical `1` or `0`, which `print` displays as `1` or `0`. An `int` parameter or return value stores the `int` value, promoting a `bool` argument or result without changing static type compatibility. Conversions affect only the stored parameter or returned value, not the caller's expression or variable. `void` marks a function that returns no value and is not a value type. Distinct `int`/`bool` annotations and their type-precise diagnostics are part of the planned Stage 1 correction; the current compiler treats both as one scalar static type.
- **Namespaces:** Functions and variables use separate namespaces. A function name may equal a variable name, including a top-level variable, parameter, or block-scoped variable. A call `name(...)` always resolves in the function namespace, even when a variable named `name` is visible; an identifier used as a value always resolves in the variable namespace. Function names never occupy variable slots.
- **Declaration before use:** A call may name only a function defined earlier in the source file, or the function currently being defined (direct recursion). A function's signature becomes available when its definition starts, so it can call itself recursively. In the current language there are no prototypes or forward declarations; a call to a function defined later is a semantic error (`function 'name' is not declared`), and mutual recursion between two functions is therefore not available. Prototypes, forward declarations, and mutual recursion are planned for Phase 6. Redefining a function is a semantic error (`function 'name' is already declared`). Function definitions do not execute or produce output; top-level statements execute in source order around them.
- **Function scope:** The function body's outermost block is the function scope. Parameters are declared in that scope before body statements, so a parameter and a top-level body declaration cannot share a name (`variable 'name' is already declared`); duplicate parameter names are also errors. Nested blocks and `for` statements inside the body introduce child scopes under the Phase 2 rules, including shadowing and `for` initializer scope. Parameters and variables declared in the body exist only during that function call and are fresh for each call, so recursive calls do not share them. `break` and `continue` still apply only to loops lexically inside the same function; `return` is a semantic error outside a function (`return outside function`).
- **Globals:** A top-level `let` declaration directly in program scope is a global variable. A function body sees each global declared before that function's definition in source order and no globals declared after it; a top-level declaration inside a block or `for` is block-scoped and is not visible in any function. Parameters and body variables shadow visible globals by the Phase 2 nearest-visible-declaration rule. Assignments to a visible global persist across calls, and its static type rules are unchanged. Any global visible to a function has already been initialized before the function can be called, because the global's top-level declaration precedes the definition and top-level statements execute in source order. The virtual machine still checks slots defensively: reading an uninitialized slot reports the existing runtime error `variable 'name' is read before its declaration runs`; under these rules that error is not reachable from a valid source program.
- **Calls:** A call expression is `name(argument, ...)`. Argument expressions are evaluated from left to right and completely before the called body starts; all arguments are evaluated before the call is entered, and an error in an argument stops execution before the body runs. Argument count and static types are checked statically, including for calls in never-executed code. `int` and `bool` parameters both accept `int` or `bool` arguments: a `bool` argument passed to an `int` parameter is promoted to `1` or `0`, and an `int` or `bool` argument passed to a `bool` parameter is normalised before the callee body starts so the parameter stores `true` (`1`) for nonzero and `false` (`0`) for zero. `string` parameters accept only string arguments, and array parameters require the exact matching array element type (`int[]`, `bool[]`, or `string[]`) with no array-type conversion. A wrong count is a semantic error `function 'name' expects N argument(s) with types (type1, ...), got M`; a wrong scalar type is `argument K of function 'name' must be type, got int|bool|string`, naming the expected type and the actual static type, such as `argument 1 of function 'f' must be bool, got string` or `argument 1 of function 'f' must be string, got int`. A call to a value-returning function yields its declared static type and may be used in expressions; a call to a `bool` function yields a `bool` whose runtime value is `1` or `0`. A call to a `void` function has no value: it is valid only as a call statement `name(...);` and using it as an expression, initializer, condition, argument, `print` operand, or return value is a semantic error (`void function 'name' does not return a value`). A call statement may also call a value-returning function, in which case its result is evaluated and discarded; every call statement must end with `;`.
- **Return:** In a non-void function, `return expression;` evaluates the expression and immediately returns its value. An `int` function accepts an `int` or `bool` expression, promoting `bool` to `1` or `0`; a `bool` function accepts an `int` or `bool` expression, converting nonzero values to `true` (`1`) and zero to `false` (`0`), so every `bool` function result is canonical `1` or `0` and prints as `1` or `0`; a `string` function accepts only a string expression. A bare `return;` in a non-void function is a semantic error (`non-void function 'name' must return a value`). In a `void` function, `return;` returns immediately and a value in `return expression;` is a semantic error (`void function 'name' cannot return a value`). A mismatched return expression is a semantic error `function 'name' must return type, got int|bool|string`, naming the expected type and actual static type, such as `function 'f' must return int, got string` or `function 'f' must return string, got bool`. `return` exits the function from any nested block or loop and skips the remaining statements. A non-void function is not required to prove statically that all paths return: if execution reaches its closing brace without returning, the program stops with runtime error `non-void function 'name' reached the end without returning a value`, reported at the line of that closing brace; all active frames and owned values are then released before exit; a `void` function that reaches its closing brace returns normally.
- **Call depth:** At most 256 user-function frames may be active at once; the top-level program is not counted as a function frame, so a call from top-level creates frame 1 and a chain of 256 active frames is allowed. Attempting to enter a 257th frame is a runtime error `call depth limit (256 frames) exceeded` reported at the call line. Arguments are evaluated left to right before the depth check and callee entry; the callee body does not run. The error stops execution, produces no further output, and performs full cleanup of all active frames, parameters and body variables, pending expression values, and strings. The 4,096-value evaluation stack limit remains separate. Expression operands and temporaries still count against that same ceiling and report its existing runtime error, so neither call depth nor stack exhaustion is undefined.
- **Variable limit:** The existing limit of 256 source variable declarations applies to the whole program. It counts top-level variables and every parameter and body variable of every function, including declarations that shadow another name; each declaration receives a unique slot. Function names do not count. Exceeding the limit is the existing semantic error `program declares more than 256 variables`. The limit remains 256 because the 256-declaration and 256-frame ceilings together bound per-call storage at 65,536 slots, giving deterministic diagnostics and fixed worst-case frame storage; parameters and body variables are declared once per function, not once per call, so calls do not multiply their symbol-table entries. Raising or removing the bound would change that storage guarantee and is not part of this specification.
- **Per-call storage:** Each active call owns a separate storage frame holding that call's instances of its function's parameter and body-variable slots; recursive and nested calls never share those slots, and each call's values are independent of caller storage and globals. The frame is created when the call starts, after left-to-right argument evaluation and the call-depth check pass, with parameters stored in their slots (applying `bool` conversion to canonical `1` or `0`) and body declarations occupying their slots once their declarations execute. It is released when the call returns, including explicit `return;`, `return expression;`, a `void` function reaching its closing brace, and unwind on any runtime error such as a non-void function reaching its closing brace; releasing a frame releases every string reference held by its slots. Given the 256-frame and 256-variable limits, per-call storage has a fixed worst-case bound of 65,536 variable slots: at most 256 source declarations can belong to one function, and at most 256 calls can be active (256 × 256 = 65,536). This is enforced as a fixed bound, not as an additional runtime error: the 256-declaration semantic check bounds each function's frame, the 256-frame runtime check prevents entering a 257th frame, and the VM's fixed 65,536-slot per-call store therefore cannot be exceeded. Program globals occupy their own at-most-256 slots, and the 4,096-value evaluation stack remains separate.
- **Print and inspection:** `print` continues to accept any `int`, `bool`, or string value; it may print the result of a value-returning call but not a `void` call. In `--dump-ir` and `--dump-optimized-ir`, each function is introduced by a `function name` heading, calls name the target as `call name`, and returns appear as `return` or `return value`. Every variable operand prints as `name (slot N)` across the whole program, including parameters, globals, body variables, arrays, and internal scratch variables (`$tmpN (slot N)`); numbered temporaries (`tN`) print without slots. In `--dump-bytecode` and `--dump-unoptimized-bytecode`, each function has a `function name` heading before its first instruction, calls print `CALL name`, and `LOAD`/`STORE` and array instructions print every variable and scratch slot as `name (slot N)`, matching the IR naming. Function names print verbatim and never receive slots; when a function and variable share a name, `call name`/`CALL name`/`function name` is distinct from the variable operand `name (slot N)`. The always-slot IR naming is part of the planned Stage 1 correction; the current compiler prints slots only when a source variable name has multiple slots and prints scratch variables bare.
- **Out of scope:** The following function features are deliberate **keep out** decisions; function features assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).
  - **Default arguments** — keep out: programs lose omitted trailing arguments; every call states its full argument list, so arity, types, and left-to-right evaluation are visible and checked at the call site.
  - **Variadic arguments** — keep out: programs lose variable-arity calls; fixed signatures give every argument an exact declared type and count, so no call can pass unchecked extra values.
  - **Overloading** — keep out: programs lose type-selected same-name functions; unique function names make every call's target readable from the name alone and keep diagnostics unambiguous.
Functions are top-level only and are called only by direct name in the current language; later planned phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).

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

## Arrays

Arrays are **Implemented**. An array is a fixed-length, homogeneous, heap-owned sequence with zero-based indexing. Element types are `int`, `bool`, and `string`; one array holds elements of one type only, and arrays of arrays and multidimensional arrays do not exist in the current language (they are planned for Phase 8). Array declarations share the variable namespace with `int`, `bool`, and `string` variables and follow the same scope and global rules. Array syntax uses the `[` and `]` delimiter tokens together with the existing `{`, `}`, `,`, and `=` tokens.

**Array element-type annotation.** An optional value type before the name sets the element type in array declarations, for example `let bool flags[] = {1, 0};` and `let bool flags[4] = {1, 0};`; `int` and `string` annotations use the same form. When omitted, an all-`bool` initializer gives a `bool` array, an all-string initializer gives a `string` array, and an initializer mixing `int` and `bool` elements gives an `int` array with `bool` elements promoted to `1` or `0`. Mixing strings with `int` or `bool` elements is a semantic error `array 'a' initializer cannot mix strings with int or bool`. Explicit annotations accept the same conversions as scalar contexts: `int[]` accepts `int` or `bool` elements (promoting `bool`), `bool[]` accepts `int` or `bool` elements (normalising to canonical `bool`), and `string[]` accepts only string elements. The same optional leading `value_type` is accepted on scalar `let` and `for` declarations as described under [Types and values](#types-and-values); scalar annotations are part of the planned Stage 1 correction, while array element annotations are implemented.

**Planned Stage 1 correction:** Unannotated inference to `bool[]`, static `bool` typing of elements read from a `bool[]`, and the type-precise diagnostics below are not yet in the current compiler; the current compiler types every array element expression as `scalar` or `string`, infers an unannotated boolean array as `int[]`, and reports the actual type in mismatches using the older `scalar` wording. Explicit `int`, `bool`, and `string` array annotations and array parameters are implemented.

- **Declaration:** The accepted forms are `let [value_type] name[] = {e1, ..., ek};` and `let [value_type] name[N] = {e1, ..., ek};`. `k` must be at least one, so `{}` is rejected by the grammar. With empty brackets, length is inferred as `k`. With `[N]`, `N` must be a positive integer literal of at most 65,536 and `k` must be at most `N`. Elements `k+1` through `N` take the default: `0` for `int`, `false` for `bool`, and `""` for `string`. `let name[N];` is not accepted; every array has an initializer and no element is ever uninitialized. An annotated array accepts only elements convertible to its element type, and an unannotated array's element type follows the inference rules above. Mismatches report the array, expected type, and actual element type: `array 'a' is declared bool[] but element 1 has type string`, `array 'a' is declared int[] but element 1 has type string`, `array 'a' is declared string[] but element 1 has type int`, and `array 'a' is declared string[] but element 1 has type bool`. An explicit `bool` annotation normalises `int` or `bool` elements to canonical `bool` and defaults omitted elements to `false`, an explicit `int` annotation promotes `bool` elements and defaults omitted elements to `0`, and an explicit `string` annotation requires string elements and defaults omitted elements to `""`. A non-positive `N`, a length above 65,536, or more initializer elements than `N` is a semantic error. Each array declaration, including an array parameter, is one declaration for the 256-declaration limit regardless of length. An array declaration is also accepted in a `for` initializer without its trailing semicolon and uses the same `for` scope rules as other initializer declarations.
- **Indexing and assignment:** `name[index]` reads one element, and `name[index] = expression;` assigns one. `name` must be a visible array, and `index` must be an `int` or `bool` expression; a `bool` index promotes to `1` for `true` and `0` for `false`, and a string index is a semantic error `array index must be int or bool, not string`. Indexing is zero-based. For a read, the index is evaluated and then bounds-checked before the element value is produced. For an update, the index is evaluated first, then the right-hand expression, then the bounds check and store. An `int` or `bool` assigned to a `bool` element stores canonical `true`/`false` (`1`/`0`), an `int` element promotes a `bool` and preserves an `int`, and strings are accepted only by `string` elements. A mismatch is a semantic error using the array's actual expected type and the value's actual static type: `array 'a' expects int elements, got string`, `array 'a' expects bool elements, got string`, `array 'a' expects string elements, got int`, and `array 'a' expects string elements, got bool`. An array element may be used anywhere a value of its element type is accepted, including expressions, declarations, conditions, arguments, `print`, and returns.
- **Bounds:** Every index is checked at runtime. An index below `0` or at least the array's length is a runtime error with the message `index N is out of bounds for array 'name' of length L`, reported at the line of the indexing expression. `N` is the runtime index value, `name` is the array variable or parameter used in that expression, and `L` is the array's length. Evaluation of the index expression and, for an update, the right-hand expression happens before the bounds check; an error in either operand stops before the bounds check. An out-of-bounds error stops execution and releases all owned values.
- **Length:** `length(name)` is a built-in returning the array's length as an `int`. It lets a loop use the array length without duplicating it in a separate variable. `name` must be a visible array variable or array parameter. `length` takes exactly one argument, no array element or non-array value is accepted, and misuse is a semantic error. The existing call syntax matches `length(name)`; `length` is reserved as a built-in function name so a user function definition of `length` is a semantic error, while a variable named `length` remains allowed because functions and variables use separate namespaces.
- **Arrays are not values:** Arrays cannot be printed, assigned to another array, used in arithmetic or comparisons, or returned. Using an array name without an index is a semantic error except in `length(name)` or as an argument whose parameter has a matching array type. In particular, `let b = a;`, `a = b;`, `a == b`, `print a`, and `return a;` are rejected when `a` is an array. Reading `a[i]` and assigning to `a[i]` are element operations, not array-value operations. There is no array literal outside a declaration in the current language (array values and array literals outside declarations are planned for Phase 8).
- **Array parameters:** An array parameter is written `int a[]`, `bool a[]`, or `string a[]`: an element `value_type`, a parameter name, and empty brackets. This extends the existing type-first `parameter = value_type , identifier ;` production to `parameter = value_type , identifier , [ "[" , "]" ] ;`; the optional suffix comes after the name, as in C array parameter notation, and does not conflict with comma-separated parameters or the closing `)` of the parameter list. Non-empty parameter brackets such as `int a[3]` are not accepted. An array parameter receives the caller's array by reference; it does not copy elements, writes through the parameter are visible to the caller, and the argument's element type must match the parameter's element type. Passing an array to an `int`, `bool`, or `string` parameter, passing a non-array to an array parameter, or passing an array with a different element type (such as `bool[]` to `int[]`) is a semantic error; the existing array argument diagnostics name the exact expected and actual types, such as `argument 1 of function 'f' must be int[], got bool[]`. Array parameters follow the existing declaration, scope, recursion, and frame rules, and count as one declaration each.
- **Bool element normalisation and storage:** A `bool` array stores only canonical `true`/`false` (`1`/`0`) in every element after initialization and after every assignment to an `int` or `bool` value, including writes through array parameters. An `int` array stores `int` values and promotes `bool` elements and assignments to `1` or `0`; a `string` array stores only strings. Arrays are heap objects with the same reference-counted ownership as strings: creation allocates the array and initialises its elements, copying a reference increments the reference count without copying elements, and the array storage is released when the last reference is released. Releasing an array releases its string elements; overwriting a string element releases its previous value. The storage is released on every normal return, void fallthrough, non-void fallthrough error, and runtime error path, including frame cleanup of array parameters and body arrays.
- **Limits:** Maximum array length is 65,536 elements. This matches the existing 65,536-byte string and 65,536-instruction ceilings, keeps the length representable as an `int`, and bounds worst-case array storage. A `let name[70000] = ...` declaration or an inferred length above 65,536 is a semantic error. Each array declaration counts once toward the 256-declaration limit regardless of its length, including shadowed declarations and array parameters; existing name-counting rules are unchanged. Existing limits on compiled instructions, evaluation stack, and call depth still apply, so a huge literal initializer can still exceed the instruction limit even when its length is at most 65,536.
- **Globals and scope:** Array declarations follow the same scope and global rules as variables. A top-level array declared before a function definition is a global visible in that function body; arrays declared after the function are not visible in it; a top-level declaration inside a block or `for` is block-scoped and not visible in any function. Parameters and body declarations may shadow visible arrays or variables, and nearest-visible-declaration lookup applies. Global array element writes persist across calls. A function-body array declaration executes each time control reaches it and creates a fresh heap array for that call; recursive calls do not share their body arrays unless an array parameter explicitly aliases one.
- **Out of scope:** The following array features are deliberate **keep out** decisions; array features assigned to later phases are listed under [Planned phases after Phase 5](#planned-phases-after-phase-5).
  - **`sizeof`** — keep out: no program loses a defined operation; `length(name)` reports an array's element count, and planned string `length` reports decoded byte count, while a byte-size query would expose storage layout rather than a language value.
  - **Pointers and pointer arithmetic** — keep out: programs lose raw addresses and pointer arithmetic; keeping addresses out guarantees every element access is bounds-checked and defined instead of allowing arbitrary memory reads, writes, or aliasing.
  - **Empty initializer `{}` and declarations without an initializer** — keep out: programs lose initializer-free declarations; requiring a non-empty initializer keeps every array non-empty and every element defined, while `[N]` with an initializer still supplies defaults for omitted elements.
  - **Non-empty array parameter brackets (`int a[3]`)** — keep out: programs lose a written fixed length in an array parameter; empty brackets avoid promising a length that may differ from the caller's array, and `length` reports the actual length.

**IR and bytecode dump forms.** Arrays use the same source slots, variable-name namespace, and always-slot operand naming as scalar and string variables. In IR dumps, every variable operand prints as `name (slot N)`, including array variables, array parameters, globals, shadowed declarations, and scratch variables (`$tmpN (slot N)`); numbered temporaries (`tN`) print without slots, and function names remain verbatim and never receive slots. IR forms are:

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

## Built-ins (Planned)

The built-in operations `input`, `eof`, `to_int`, `to_string`, and `length` are **Planned** for Phase 5 and are not implemented yet. Built-in calls use the existing call expression syntax; no new keyword or token is added.

### Names and calls

- **Reserved names:** `input`, `eof`, `to_int`, `to_string`, and `length` are reserved as built-in names. A user function definition with any of these names is a semantic error `function 'name' is reserved as a built-in function name` (for example, `function 'input' is reserved as a built-in function name`). This preserves and extends the existing `length` reservation.
- **Variables remain allowed:** Variables may still be named `input`, `eof`, `to_int`, `to_string`, or `length`, because functions, built-ins, and variables use separate namespaces. A bare identifier resolves to a variable; a call `name(...)` always resolves to the built-in, even when a variable of that name is visible. A bare built-in name with no matching variable is an undeclared-variable semantic error.
- **Not functions:** Built-ins are not functions, are not first-class values, cannot be passed as arguments, cannot be declared by source code, and have no source definition. They are not given function frames, function headings, or variable slots.
- **Expressions:** Every built-in call is an expression producing a static type, usable wherever that type is accepted. `input()` and `to_int(...)` can also be used as call statements with their result discarded, as described under [Static checks and evaluation](#static-checks-and-evaluation).
- **Results:** `input()` returns a string; `eof()` returns a `bool` (runtime `1` for `true` and `0` for `false`); `length` returns an `int`; `to_int` returns an `int`; `to_string` returns a string.

### Operations

- **`input()`:** Takes no arguments and returns the next standard-input line as a string without the trailing newline. A trailing carriage return immediately before the newline is also removed, so a CRLF line ending is removed entirely. An empty line returns `""`; a final line without a terminating newline is returned as its content. Calling `input()` when standard input has no more data is a runtime error `input called at end of input` at the call line. A NUL byte (`0x00`) anywhere in the line is a runtime error `input line contains a NUL byte` at the call line. The returned line content may be at most 65,536 bytes; a longer line is a runtime error `input line exceeds 65536 bytes` at the call line.
- **`eof()`:** Takes no arguments, consumes no input, and returns a `bool`: `true` (runtime `1`) when standard input has no more data and `false` (`0`) otherwise. Empty standard input has `eof()` equal to `true` (`1`); an available empty line has `eof()` equal to `false` (`0`), and `input()` then returns `""`, so `eof()` distinguishes an empty line from end of input.
- **`length`:** Takes one argument and accepts an array or a string. For an array, the existing rule is unchanged: the argument must be a visible array variable or array parameter, and the result is its element count as an `int`. For a string, the argument may be any string expression (such as a literal, variable, parameter, concatenation, string array element, or string-returning call), which is evaluated before the built-in runs, and the result is its decoded byte count as an `int` (`length("Bug")` is `3` and `length("")` is `0`). Other argument types are semantic errors using the existing `length` wording updated to name both accepted types: an identifier that is neither an array nor a string reports `length expects an array or string, but 'x' is not an array or string`, and a rejected expression such as an `int`/`bool` array element or other non-string value reports `length expects an array variable, array parameter, or string value`. A wrong argument count uses the built-in count diagnostic below.
- **`to_int(string)`:** Takes one string argument. The accepted text is an optional leading `-` followed by one or more decimal digits `0` through `9`, with nothing else: no spaces, no leading `+`, no hexadecimal or other bases, no underscores or decimal point, and no trailing characters. Leading zeros are accepted and `-0` is `0`; the valid range is `-9223372036854775808` through `9223372036854775807`. Invalid text is a runtime error `cannot convert 'TEXT' to int` at the call line, where `TEXT` is the argument text. A value outside the signed 64-bit range is a runtime error `integer out of range in to_int` at the call line. An `int` or `bool` argument is a semantic error because the argument must be a string; the mismatch diagnostic reports the actual type.
- **`to_string(int or bool)`:** Takes one argument of type `int` or `bool`. It returns the decimal text with a leading `-` for negative values and no leading `+` or extra zeros; `true` and `false` are bool values printed as `1` and `0`, so `to_string(true)` returns `"1"` and `to_string(false)` returns `"0"`. A string argument is a semantic error because the argument must be `int` or `bool`.

### Static checks and evaluation

Argument count and static types are checked for every call, including calls in unreachable code. Arguments are checked as follows:

- A wrong argument count is a semantic error `built-in 'name' expects N argument(s), got M`. Here `N` is the required count (`0` for `input` and `eof`, `1` for `length`, `to_int`, and `to_string`) and `M` is the supplied count.
- For `to_int`, a non-string argument is a semantic error `argument 1 of built-in 'to_int' must be string, got T`, where `T` is the actual static type `int` or `bool` (for example `argument 1 of built-in 'to_int' must be string, got int`).
- For `to_string`, a non-`int`/`bool` argument is a semantic error `argument 1 of built-in 'to_string' must be int or bool, got string`.
- For `length`, wrong-type arguments use the updated `length` wording in [Operations](#operations); its wrong-count message uses the `built-in 'length' expects 1 argument(s), got M` form above instead of the current `function 'length' ...` wording.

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

### Planned tests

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
- Built-ins are not first-class: a bare built-in name cannot be assigned, passed as an argument, returned, or used as a function definition.

**Evaluation order**

- Argument expressions are evaluated before the built-in runs: `to_string(side_effect())` runs the side effect first and converts the returned `int` or `bool` once.
- A runtime error in an argument stops before the built-in runs, so `to_string(1 / 0)` reports division by zero and produces no later output.
- Argument runtime errors such as failed concatenation for `to_int` or string `length` stop before the built-in executes.

**Dumps**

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

The phases below are **Planned** feature areas in order. They do not change the implemented language or specify detailed syntax and semantics until each phase's own specification stage. Each feature moved out of a keep-out list appears only under its planned phase; kept-out features remain only in the section out-of-scope lists.

### Phase 6 — Whole-program function visibility and modules

Adds forward-visible function interfaces, mutual recursion, and multi-file program organization.

- **Prototypes and forward declarations** — lets a program state a function's interface before its body, so call sites and definitions can follow the program's reading order rather than definition-before-use order.
- **Mutual recursion without prototypes** — lets functions call each other directly, so mutually recursive algorithms can match their natural structure instead of being merged into one routine or rewritten as a state machine.
- **Modules** — lets a program split into files with explicit imported names and visibility, so large programs have clear boundaries and controlled name access.

**Spec sections touched:** Language model; Functions; Errors and diagnostics; C comparison; `grammar.ebnf`.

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

**Spec sections touched:** Statements; Arrays; Built-ins (Planned) (Operations, Static checks and evaluation, Planned tests); Errors and diagnostics; C comparison; `grammar.ebnf`.

### Phase 11 — String operations

Adds string indexing and character access, substrings, and string ordering.

- **String indexing (`s[i]`) and character access** — lets a program inspect an individual character or byte position, so content-dependent string processing does not depend only on whole-string equality and length.
- **Substrings** — lets a program extract a contiguous part of a string directly, making text parsing and formatting operations express the desired range instead of assembling it from whole-string pieces.
- **String ordering** — lets a program compare strings for ordering directly, so sorted text and range checks use a defined string relation instead of custom per-character comparisons.

**Spec sections touched:** Types and values; Strings; Expressions and precedence; Built-ins (Planned) (Operations, Static checks and evaluation, Planned tests); Errors and diagnostics; Limits; C comparison; `grammar.ebnf`.

### Phase 12 — Formatted number output

Adds number formatting beyond plain decimal conversion.

- **Number formatting beyond decimal** — lets a program emit numbers in other bases and with explicit width, precision, or sign formatting, so reports and machine-readable text do not need hand-written digit conversion and padding.

**Spec sections touched:** Print and output; Built-ins (Planned) (Operations, Static checks and evaluation, Planned tests); Errors and diagnostics; C comparison; `grammar.ebnf`.

### Phase 13 — Extended input sources and parsing

Adds file input, input sources beyond standard input, and reading multiple values in one call.

- **File input** — lets a program read data from a named file, so input is not limited to whatever arrives on standard input.
- **Input from anything other than standard input** — lets a program choose or pass an input source, so routines can read from an explicit stream instead of one process-wide stream.
- **Reading multiple values in one call** — lets a program extract several values from input in one operation, so structured records can be parsed without intermediate line-splitting and conversion code.

**Spec sections touched:** Built-ins (Planned) (Operations, Static checks and evaluation, Standard input and output, Limits and ownership, Planned tests); Errors and diagnostics; Limits; C comparison; `grammar.ebnf`.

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
