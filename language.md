# The Bugzero language

## Language model

Bugzero is a small C-style imperative language. A program is a sequence of statements and top-level function definitions executed in source order, with variables, arrays, expressions, decisions, loops, functions, and `print` output. It has no pointers, no manual memory operations, and no user-defined types.

Values have one of two static types:

- **Scalar**: a signed 64-bit integer or a boolean. Booleans are represented as `1` (true) and `0` (false).
- **String**: an immutable sequence of bytes built from double-quoted literals.

Array variables additionally hold fixed-length, homogeneous, heap-owned sequences of scalar or string elements; arrays are not values and cannot be copied, printed, compared, used in arithmetic, or returned. See [Arrays](#arrays).

A variable's type is fixed by its declaration initializer. There are no implicit conversions between strings and scalars. Every error is defined: lexical, syntax, semantic, and runtime errors stop compilation or execution with a diagnostic and a failing exit status; successful runs exit with status zero.

The implemented language is described below. Phase 5 built-ins are specified separately as **Planned** under [Built-ins (Planned)](#built-ins-planned) and are not implemented yet.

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

A scalar value is a signed 64-bit integer. Booleans use the same scalar type: `true` is the scalar value `1` and `false` is `0`. Any expression that produces a boolean produces the scalar value `1` or `0`.

A string value is an immutable byte sequence. String literals are the only string constants. Concatenation creates a new string; existing strings never change.

Each expression has a static type, either scalar or string. Static checks reject string/scalar mixing before the program runs. A variable's static type is the type of its initializer and cannot change. Assigning a string to a scalar variable or a scalar to a string variable is a semantic error.

## Statements

```bugzero
let name = expression;
let [element_type] name[] = {expression, ...};
let [element_type] name[N] = {expression, ...};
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

- **Declaration:** `let name = expression;` evaluates the initializer and introduces `name` with its static type in the innermost enclosing scope. The name becomes visible after its declaration and remains visible to the end of that scope. A declaration's initializer is checked before its name is added, so `let x = x + 1;` reports `x` as undeclared. A name may be redeclared in a nested scope, but not twice in the same scope. Array declarations use the forms and rules under [Arrays](#arrays); an explicit element type is accepted only on an array declaration.
- **Variable update:** `name = expression;` evaluates the expression and stores it in an existing variable of the same static type. It does not declare a name. An undeclared name or a type mismatch is a semantic error. An array element update `name[index] = expression;` is described under [Arrays](#arrays); assigning to a bare array name is a semantic error.
- **Print:** `print expression;` writes its value to standard output followed by a newline (described under [Print and output](#print-and-output)).
- **If:** `if (condition) statement` runs the statement when the condition is true. The optional `else` branch runs when it is false. A condition must be scalar, never a string; zero is false and every nonzero value is true. A dangling `else` binds to the nearest unmatched `if`. Each branch is a single statement, usually a block; a declaration (`let`) cannot be the direct body of `if` or `else` and must be wrapped in braces.
- **While:** `while (condition) statement` evaluates the scalar condition before every iteration. Zero skips or ends the loop; nonzero runs the body and repeats. A string condition is a semantic error. A declaration (`let`) cannot be the direct body of `while` and must be wrapped in braces.
- **For:** `for (init; condition; update) statement` runs `init` once before the first check, evaluates the scalar `condition` before every iteration, and runs `update` after the body and after a `continue`. Empty `condition` means true. `init` is a declaration without its trailing semicolon (`let name = expression` or an array declaration), a variable update without its trailing semicolon (`name = expression`), or empty. `update` is a variable update without its trailing semicolon, or empty; indexed array updates are statements, not for-update syntax. The header uses `;` separators exactly as in C, and the body is one statement. A string condition is a semantic error. The for statement has its own scope covering the initializer, condition, update, and body. A declaration in `init` is unavailable after the loop, and separate loops may each declare the same name.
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

Parentheses specify evaluation order explicitly. Scalar binary operands evaluate from left to right; `&&` and `||` evaluate their right operand only when needed, as described below. Execution stops at the first runtime error that actually occurs. Unary operators require a scalar operand; strings are rejected statically.

- **Unary `-`:** negates a scalar. Negating the minimum signed 64-bit value is a runtime error (`integer overflow in unary negation`).
- **Unary `!`:** produces `1` for a zero scalar and `0` for a nonzero scalar.
- **`+`:** adds two scalars with checked signed 64-bit arithmetic, or concatenates two strings into a new string. Mixing a string with a scalar is a semantic error.
- **`-`, `*`, `/`, `%`:** scalar arithmetic only; string operands are semantic errors. Signed overflow is a runtime error. Division truncates toward zero, and remainder has the sign of the dividend, so `-7 / 2` is `-3`, `-7 % 2` is `-1`, and `7 % -2` is `1`. Division or remainder by zero is a runtime error. `INT64_MIN / -1` is a runtime overflow error; `INT64_MIN % -1` is defined as `0`.
- **Ordering `<`, `<=`, `>`, `>=`:** compare two scalars and produce scalar `1` or `0`. Strings are rejected statically.
- **Equality `==`, `!=`:** compare two scalars or two strings and produce scalar `1` or `0`. String equality compares bytes exactly. Comparing a string with a scalar is a semantic error.
- **Logical `&&`, `||`:** require two scalar operands and produce scalar `1` or `0`; string operands are semantic errors such as `operator '&&' is not supported for strings`. `&&` evaluates its right operand only when the left operand is nonzero; `||` evaluates its right operand only when the left operand is zero. Both associate left to right, and `&&` binds tighter than `||`; both bind less tightly than `==` and `!=`. A skipped right operand has no effect and cannot raise a runtime error, so `0 && (1 / 0)` produces `0` and `1 || (1 / 0)` produces `1` without error.

## Strings

String literals are immutable byte strings of at most 4096 decoded bytes. The empty string `""` is valid. `+` concatenates two strings. `==` and `!=` compare two strings by exact byte content and produce scalar `1` or `0`, so a string comparison may be used as an `if` or `while` condition or with `!`.

Strings do not support ordering comparisons, unary `-`, unary `!`, arithmetic other than `+`, logical `&&` or `||`, or use as an `if`, `while`, or `for` condition. Mixing strings and scalars in `+`, `-`, `*`, `/`, `%`, `==`, `!=`, ordering comparisons, `&&`, or `||` is a semantic error. A variable update must preserve static type.

At runtime, concatenation may produce a string of at most 65,536 bytes. A concatenation whose result would exceed that limit is a runtime error and stops the program.

String inspection options such as `--tokens`, `--dump-ast`, `--dump-ir`, `--dump-optimized-ir`, `--dump-bytecode`, and `--dump-unoptimized-bytecode` display strings quoted with `\"`, `\\`, `\n`, `\t`, `\r`, and `\xHH` for other bytes outside printable ASCII. This display form is only for inspection; `print` writes raw bytes. In `--dump-ir` and `--dump-optimized-ir`, a variable prints with its slot (`name (slot N)`) only when the same name is declared more than once in the program; non-clashing names print without a slot. Bytecode `LOAD` and `STORE` operands always print slots. Function names print verbatim in function headings and call instructions, and parameters and body variables follow the same variable-slot rules across the whole program; see [Functions](#functions).

## Print and output

`print` writes one value to standard output and appends a newline:

- A scalar prints as a decimal signed integer, so booleans print as `1` or `0`.
- A string prints its raw decoded bytes with no surrounding quotes and no escaping, followed by the newline.

Output uses text-mode `stdout`, so on Windows newline translation applies to string output as it does to scalar output. There are no format specifiers, separators, or conversions between strings and scalars.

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
- **`semantic error`**: a statically invalid program, including a duplicate declaration, undeclared name, string/scalar type mismatch, string condition, string operand to a scalar-only operator, invalid array length or initializer, array element or index type mismatch, misuse of an array name or `length`, invalid array parameter or argument, more than 256 declared variables, or a program exceeding 65,536 compiled instructions. It also covers duplicate or undeclared functions, wrong argument count or type, using a void call as a value, `return` outside a function or with the wrong form or type, and the 256-variable limit counting every parameter, array declaration, and body declaration. The planned built-ins add semantic errors for user function definitions using a reserved built-in name, wrong built-in argument counts or types, and string indexing such as `s[i]`.
- **`runtime error`**: a defined failure while executing a successfully compiled program, including division or remainder by zero, signed integer overflow or invalid negation, exceeding the 65,536-byte concatenation limit, an out-of-bounds array index, exceeding the 4,096-value evaluation stack, or (as a defensive invariant) reading an uninitialized slot. It also covers exceeding 256 active call frames and a non-void function reaching its closing brace without returning a value. The planned built-ins add runtime errors for calling `input()` at end of input, an input line exceeding 65,536 bytes, an input line containing a NUL byte, and invalid or out-of-range `to_int` arguments.

Parsing completes before semantic analysis, so any lexical or syntax error found while parsing takes priority over semantic errors later in the program; the first such error reached stops compilation. Otherwise the first semantic error in analysis order is reported, and at runtime the first error in execution order stops the program. No category covers undefined behavior because none is allowed.

## C comparison

The table compares each feature with C; features marked **Implemented** are present in Bugzero, and features marked **Planned** are specified for the built-ins phase but not implemented yet. The reason column explains deliberate differences.

| Feature | C behaviour | Bugzero behaviour | Reason for any difference |
| --- | --- | --- | --- |
| Int width and overflow (Implemented) | Signed integer width is at least 16 bits and implementation-defined (commonly 32 or 64); signed overflow is undefined behaviour. | Signed 64-bit integers; literals are checked against the signed 64-bit range; arithmetic overflow is a defined runtime error. | Fixed width and checked arithmetic give portable, deterministic diagnostics instead of undefined behaviour. |
| Division and remainder (Implemented) | Integer division truncates toward zero; division or remainder by zero is undefined behaviour; `INT_MIN / -1` can overflow. | Division truncates toward zero; remainder has the dividend's sign; division or remainder by zero is a runtime error; `INT64_MIN / -1` is a runtime overflow error and `INT64_MIN % -1` is `0`. | Eliminates undefined cases while keeping C's quotient and remainder signs. |
| Comparisons (Implemented) | Relational and equality operators return `int` `0` or `1`; operands follow C's conversions; pointers can be compared. | Scalar comparisons return `1` or `0`. Strings compare equal or unequal by exact bytes with `==` and `!=`; ordering comparisons on strings and string/scalar comparisons are semantic errors. | Bugzero has no pointers or implicit conversions; explicit string equality prevents accidental numeric-style use of strings. |
| Truthiness (Implemented) | Conditions accept scalar values and pointers; zero and null are false, everything else is true; many expressions implicitly convert to truth values. | Conditions accept only scalar values; zero is false and nonzero is true. Strings are rejected statically as conditions. | Restricting conditions to scalars prevents ambiguous string truthiness; strings have no null value. |
| Boolean values (Implemented) | `_Bool` / `bool` is a distinct type from integer types, with `true` and `false` as values/macros and integer conversions. | `true` and `false` are scalar literals for `1` and `0`. Booleans are not a separate static type; integer and boolean scalars are interchangeable in expressions and variables. | Keeps the language's two-type model (scalar or string) simple while preserving explicit `true`/`false` and `1`/`0` results. |
| Bool annotation normalisation (Implemented) | Converting an integer value to `_Bool` produces `0` when the value is zero and `1` for any nonzero value. | A `bool` parameter and a `bool` return value always hold scalar `0` or `1`: a nonzero scalar passed to a `bool` parameter or returned from a `bool` function stores `1`, and zero stores `0`. A `bool` function's result prints as `1` or `0`. | Matches C's `_Bool` conversion at annotated boundaries while keeping Bugzero's two-type scalar/string model. |
| Short-circuit operators (Implemented) | `&&` and `\|\|` evaluate left to right, short-circuit the right operand, accept scalar operands, and return `0` or `1`; `!` returns `0` or `1`. | `&&` and `\|\|` take scalar operands, evaluate left to right with short-circuiting, reject string operands, and return `1` or `0`. `\|\|` has lower precedence than `&&`, which has lower precedence than equality. A skipped right operand cannot raise a runtime error. | Matches C's short-circuit control flow and normalized results while rejecting strings statically. |
| For loops (Implemented) | `for (init; condition; update) statement` runs `init` once, checks `condition` before each iteration, and runs `update` after each body execution; any clause can be empty and an empty condition is always true. | Same C-style three-clause loop with a single statement body. `init` is `let name = expression`, a variable update, or empty; `condition` is a scalar expression or empty; `update` is a variable update or empty. Clauses omit their own trailing semicolons inside the header. An initializer declaration belongs to the `for` statement's own scope and is unavailable after the loop; separate loops may reuse its name. | Keeps familiar C loop structure while fitting the language's two-type, statement-oriented model and allowing independent loop declarations. |
| Break and continue (Implemented) | `break;` exits the innermost enclosing loop; `continue;` starts the next iteration of the innermost enclosing loop, skipping the rest of its body. | `break;` exits the innermost `for` or `while`; `continue;` skips the rest of the body, running a `for` update before rechecking its condition or rechecking a `while` condition immediately. Using either outside a loop is a semantic error. | Matches C loop control with explicit static diagnostics for misuse outside a loop. |
| Scope (Implemented) | Each block introduces a lexical scope; inner declarations may shadow outer names; `for` initializer declarations belong to the for statement. | Top-level declarations belong to the program scope. Names become visible after declaration through the end of the scope; lookup and assignment use the nearest visible declaration. Same-scope duplicates, use before declaration, and access after scope exit are semantic errors. Each `for` has its own scope. | Lexical visibility prevents accidental sharing while allowing deliberate shadowing. |
| Functions (Implemented) | Functions have return types and typed parameters; calls pass arguments; recursion is allowed; unmatched returns and stack exhaustion can be undefined or implementation-dependent. | Top-level `fn name(type parameter, ...) -> return_type { ... }` definitions with arrow return types; `int` and `bool` are scalar annotations, `string` is string, and `void` is a return type with no value. Definitions must precede calls except direct self-recursion; no prototypes or mutual recursion. Parameters and body variables are block-scoped; earlier top-level globals are visible and may be shadowed, while later globals are not visible. Arguments evaluate left to right and are checked statically for count and static type. A non-void function returns via `return expression;` matching its declared type; falling off the end is a defined runtime error, and exceeding 256 active frames is a defined runtime error with full cleanup. | Explicit signatures and checked returns fit the two-type model; declaration-before-use and bounded frames avoid undefined fallthrough and unbounded recursion while keeping failures defined. |
| Array fixed size (Implemented) | Arrays have a fixed declared element count or are sized by an initializer; C99 adds variable-length arrays. | Fixed length set at declaration; no growth, resizing, or variable-length arrays. | Bounded fixed storage keeps every failure defined and avoids variable-length allocation rules. |
| Array element types (Implemented) | Elements may have any complete type; arrays of arrays and multidimensional arrays are allowed. | Homogeneous `int`, `bool`, or `string` elements only; no arrays of arrays or multidimensional arrays. | Keeps element storage and diagnostics simple while covering the language's scalar and string value kinds. |
| Array declarations and initializers (Implemented) | C declarations use `type name[N]` and leave omitted elements uninitialized for automatic storage; `let` is not C syntax. | `let name[] = {e1, ..., ek};` infers length `k`; `let name[N] = {e1, ..., ek};` has length `N` with `1 <= k <= N` and fills elements `k+1..N` with `0`, `false`, or `""`; `let name[N];` and uninitialized elements are not accepted. An optional leading element type (`int`, `bool`, or `string`) sets the element type for array declarations; without it, an all-scalar initializer gives `int` and an all-string initializer gives `string`. | Every array has an initializer and defined defaults, so no element is ever uninitialized. |
| Array indexing (Implemented) | `a[i]` reads and writes an element with two's-complement pointer arithmetic; the index may be any integer expression. | `name[index]` reads and `name[index] = expression;` writes one element; the index must be scalar, so a string index is a semantic error. | Restricts indexing to defined array operations without pointers or implicit string conversion. |
| Array bounds (Implemented) | Out-of-range indexing is undefined behaviour and is not required to be diagnosed. | Every index is checked at runtime; index `< 0` or `>= length` is a runtime error `index N is out of bounds for array 'name' of length L` at the indexing line. | Replaces undefined memory access with a deterministic, testable diagnostic. |
| Array length (Implemented) | Length is obtained from `sizeof`, a separate variable, or library conventions; `sizeof` is compile-time and pointer-sensitive. | `length(name)` is a built-in returning the array's length as an `int`; `length` is reserved as a built-in function name but may be used as a variable name. | A built-in length is needed to drive loops and avoids pointer decay and duplicated length variables. |
| Arrays as values (Implemented) | Array expressions decay to pointers and can be assigned, compared, printed as addresses, and returned. | Arrays are not values: they cannot be printed, assigned, used in arithmetic or comparisons, or returned; using an array name outside `length(name)` or an array function argument is a semantic error. | Prevents unsafe decay, accidental element-wise aliasing, and ambiguous value semantics. |
| Array parameters (Implemented) | `type name[]` and `type name[N]` parameters adjust to pointers and alias the caller's elements; element writes are visible to the caller. | `int a[]`, `bool a[]`, and `string a[]` are function parameters; they receive the caller's array by reference, writes are visible to the caller, and element types must match. | Keeps C-style pass-by-reference without exposing pointers and bounds loss. |
| Bool array elements (Implemented) | Assigning an integer to a `_Bool` element converts zero to `0` and nonzero to `1`; `int` elements preserve the value. | Assigning a scalar to a `bool` element stores `1` for nonzero and `0` for zero, including initializers and writes through parameters; `int` elements preserve the scalar value. | Matches C `_Bool` normalisation while preserving Bugzero's scalar `1` and `0` values. |
| Array storage and lifetime (Implemented) | C arrays have automatic, static, or manual storage; returning or freeing them risks dangling pointers and undefined behaviour. | Arrays are heap objects with the same reference-counted ownership as strings; copying a reference does not copy elements; the array and its string elements are released when the last reference is released, including on every return and error path and frame cleanup. | Provides deterministic memory safety without a garbage collector or manual pointers. |
| Array limits (Implemented) | C array lengths are limited by object size, `size_t`, and implementation resources; no language-wide 65,536-element cap exists. | Maximum length is 65,536 elements; each array declaration counts as one of the 256 variable declarations regardless of length; existing instruction and stack limits still apply. | Matches the existing 65,536-byte string and 65,536-instruction ceilings and keeps length and worst-case storage bounded and representable as `int`. |
| Array globals and scope (Implemented) | Global arrays have static storage; block and function declarations introduce scopes with shadowing rules similar to C. | Array declarations and array parameters follow the same scope and global rules as variables; a top-level array declared before a function is visible in its body, later globals are not, and parameters or body declarations may shadow it. | Reuses the existing lexical scope and global visibility model without a separate array namespace. |
| Arrays out of scope (Implemented) | C supports multidimensional arrays, initializer lists, pointer arithmetic, slicing idioms, and library sort/search operations. | The language excludes multidimensional arrays, array literals outside declarations, resizing, slicing, sorting, `sizeof`, pointers, and iteration constructs such as for-each. | Keeps the feature small and avoids features that need broader type or library design. |
| Array dumps (Implemented) | C compilers do not define a portable intermediate-code or bytecode dump format. | IR forms are `array_new type[N] {args}`, `t = a[i]`, `a[i] = t`, and `t = length(a)`; bytecode forms are `ARRAY_NEW type[N] k`, `ARRAY_GET a (slot N)`, `ARRAY_SET a (slot N)`, and `ARRAY_LEN a (slot N)`; existing name/clash rules apply and no-array dumps stay byte-identical. | Makes array operations inspectable and preserves every existing golden output. |
| Strings (Implemented) | No built-in string type; strings are usually byte arrays or pointers with library conventions, lengths, and manual or reference-managed storage; modifying a literal is undefined. | Immutable byte strings from double-quoted literals of at most 4096 decoded bytes; `+` concatenates up to 65,536 bytes; `==` and `!=` compare exact bytes; strings cannot be ordered, negated, or used as conditions; invalid escapes and overlong literals are lexical errors. | Value semantics, explicit limits, and byte-exact comparison remove pointer and NUL-terminator hazards while keeping raw byte output. |
| Print (Implemented) | C has no built-in print statement; output uses library functions such as `printf`, `puts`, or `fwrite`, with format strings and control over newlines. | Built-in `print expression;` writes one scalar as decimal or one string as raw bytes, always followed by a newline. | A single statement covers the language's scalar/string values without libraries or format-string interpretation. |
| `input` built-in (Planned) | C line input uses `fgets` or `getline` and a buffer; newline retention varies, and end of input, errors, and empty input need return-value checks. | `input()` takes no arguments and returns the next standard-input line as a string without the trailing newline; a trailing carriage return before the newline is also removed. Calling it at end of input is a runtime error `input called at end of input` at the call line; a line above 65,536 bytes is a runtime error `input line exceeds 65536 bytes` at the call line. | Returns a value in the string type with defined errors and no buffer, pointer, or sentinel ambiguity. |
| `eof` built-in (Planned) | C `feof` reports a flag only after a read attempts to pass end of input; programs combine read return values and `feof` to detect the end. | `eof()` takes no arguments, consumes no input, and returns scalar `1` when standard input has no more data and `0` otherwise. It distinguishes an empty line from end of input when used with `input()`. | Provides a direct end-of-input check without relying on a sentinel string or partial read result. |
| `length` built-in on strings (Planned) | C string length uses `strlen`, which scans for a terminating NUL byte and fails to measure bytes after an embedded NUL; array length uses `sizeof` or separate conventions. | Once the planned extension lands, `length` accepts an array or string: arrays return their element count as today and strings return their decoded byte count as scalar. String indexing is still not supported. | Keeps length as one built-in over the language's aggregate and string values without NUL terminators or pointer decay. |
| `to_int` built-in (Planned) | C conversion uses `atoi` or `strtol`; results vary with whitespace, base prefixes, partial parses, and overflow, and are reported through `errno` or sentinel values. | `to_int(string)` accepts an optional leading `-` followed by one or more decimal digits and nothing else; spaces, `+`, hexadecimal, other bases, and trailing characters are rejected. Invalid text is a runtime error `cannot convert 'TEXT' to int`; out-of-range values are a runtime error `integer out of range in to_int`. The argument must be a string statically. | Uses one exact decimal grammar and checked 64-bit range with defined diagnostics instead of C conversion ambiguity. |
| `to_string` built-in (Planned) | C conversion uses `printf`/`sprintf` formats or `itoa` with caller-supplied buffers, format strings, and implementation-specific behavior; boolean formatting is not built in. | `to_string(scalar)` returns the decimal text with a leading minus for negative values; `true` and `false` are scalar `1` and `0`, so `to_string(true)` is `"1"` and `to_string(false)` is `"0"`. A string argument is a semantic error. | Provides one deterministic decimal conversion with no format strings, buffers, or locale dependence. |
| Uninitialized variables (Implemented) | Reading an uninitialized automatic variable is undefined behaviour; static/global objects are zero-initialized. | Under block scope, structured control flow (no `goto`), and the syntax ban on bare `let` bodies for `if`/`else`/`while`, a variable cannot be read before its declaration runs. The VM retains an uninitialized-slot runtime check as a defensive invariant (not reachable from source programs). | Replaces undefined values with static scoping plus a defensive runtime invariant. |
| Undefined behaviour (none allowed) (Implemented) | Signed overflow, division/remainder by zero, out-of-bounds access, uninitialized reads, invalid returns, and similar cases can be undefined. | Every failure is defined: lexical, syntax, semantic, or runtime diagnostics; arithmetic overflow, division/remainder by zero, invalid negation, uninitialized reads, array bounds failures, and size/stack/limit violations stop with runtime or semantic errors. | Bugzero is designed so programs never invoke undefined behaviour; failures are predictable and testable. |

## Functions

Functions are **Implemented**. A function definition has this form:

```bugzero
fn name(parameter_type parameter, ...) -> return_type {
    statement ...
}
```

- **Definitions and syntax:** `fn` and `return` are keywords, and `int`, `bool`, `string`, and `void` are reserved type keywords. A definition is accepted only at top level, alongside top-level statements; nested definitions are not accepted. The parameter list may be empty; parameters are comma-separated with the type before the name, as in `int count` or `string name`. Parameter types are `int`, `bool`, or `string`; `void` is allowed only as a return type. The arrow form `-> type` is the required return syntax. Function names follow the identifier rules and must be unique among functions. Every function definition is checked statically and contributes bytecode instructions even if never called.
- **Type annotations:** Bugzero keeps its two static types, scalar and string. `int` and `bool` are both scalar annotations: each accepts and returns the existing scalar static type, and booleans remain scalar `1` and `0` with no separate Boolean static type. `string` is the string static type. Thus `int` and `bool` differ in declared intent and diagnostic spelling, not in static compatibility; a scalar expression or scalar argument satisfies either annotation. At runtime, `bool` annotations normalise stored values to scalar `0` or `1`: a scalar passed to a `bool` parameter, or returned from a `bool` function, stores `1` when it is nonzero (including negative values) and `0` when it is zero. `int` annotations preserve the scalar value unchanged, and a later assignment to a `bool` parameter normalises the stored value the same way so the parameter continues to hold only `0` or `1`. Normalisation affects only the stored parameter or returned value, not any caller variable, and a `bool` function's result therefore always prints as `1` or `0`. `void` marks a function that returns no value and is not a value type.
- **Namespaces:** Functions and variables use separate namespaces. A function name may equal a variable name, including a top-level variable, parameter, or block-scoped variable. A call `name(...)` always resolves in the function namespace, even when a variable named `name` is visible; an identifier used as a value always resolves in the variable namespace. Function names never occupy variable slots.
- **Declaration before use:** A call may name only a function defined earlier in the source file, or the function currently being defined (direct recursion). A function's signature becomes available when its definition starts, so it can call itself recursively. There are no prototypes or forward declarations; a call to a function defined later is a semantic error (`function 'name' is not declared`), and mutual recursion between two functions is therefore not available. Redefining a function is a semantic error (`function 'name' is already declared`). Function definitions do not execute or produce output; top-level statements execute in source order around them.
- **Function scope:** The function body's outermost block is the function scope. Parameters are declared in that scope before body statements, so a parameter and a top-level body declaration cannot share a name (`variable 'name' is already declared`); duplicate parameter names are also errors. Nested blocks and `for` statements inside the body introduce child scopes under the Phase 2 rules, including shadowing and `for` initializer scope. Parameters and variables declared in the body exist only during that function call and are fresh for each call, so recursive calls do not share them. `break` and `continue` still apply only to loops lexically inside the same function; `return` is a semantic error outside a function (`return outside function`).
- **Globals:** A top-level `let` declaration directly in program scope is a global variable. A function body sees each global declared before that function's definition in source order and no globals declared after it; a top-level declaration inside a block or `for` is block-scoped and is not visible in any function. Parameters and body variables shadow visible globals by the Phase 2 nearest-visible-declaration rule. Assignments to a visible global persist across calls, and its static type rules are unchanged. Any global visible to a function has already been initialized before the function can be called, because the global's top-level declaration precedes the definition and top-level statements execute in source order. The virtual machine still checks slots defensively: reading an uninitialized slot reports the existing runtime error `variable 'name' is read before its declaration runs`; under these rules that error is not reachable from a valid source program.
- **Calls:** A call expression is `name(argument, ...)`. Argument expressions are evaluated from left to right and completely before the called body starts; all arguments are evaluated before the call is entered, and an error in an argument stops execution before the body runs. Argument count and static types are checked statically, including for calls in never-executed code. `int` and `bool` parameters both accept scalar arguments; `string` parameters require string arguments. A scalar argument passed to a `bool` parameter is normalised before the callee body starts: the parameter stores `1` when the argument is nonzero and `0` when it is zero, while an `int` parameter stores the scalar unchanged. A wrong count is a semantic error `function 'name' expects N argument(s) with types (type1, ...), got M`; a wrong type is `argument K of function 'name' must be type, got scalar|string`. A call to a value-returning function yields its declared static type and may be used in expressions; a call to a `bool` function yields scalar `1` or `0`. A call to a `void` function has no value: it is valid only as a call statement `name(...);` and using it as an expression, initializer, condition, argument, `print` operand, or return value is a semantic error (`void function 'name' does not return a value`). A call statement may also call a value-returning function, in which case its result is evaluated and discarded; every call statement must end with `;`.
- **Return:** In a non-void function, `return expression;` evaluates the expression and immediately returns its value; the expression's static type must match the declared return type (`int` and `bool` both accept scalar). Returning from a `bool` function normalises the scalar to `1` when it is nonzero and `0` when it is zero, so every `bool` function result is scalar `1` or `0` and prints as `1` or `0`; an `int` function returns the scalar unchanged. A bare `return;` in a non-void function is a semantic error (`non-void function 'name' must return a value`). In a `void` function, `return;` returns immediately and a value in `return expression;` is a semantic error (`void function 'name' cannot return a value`). A mismatched return expression is a semantic error (`function 'name' must return type, got scalar|string`). `return` exits the function from any nested block or loop and skips the remaining statements. A non-void function is not required to prove statically that all paths return: if execution reaches its closing brace without returning, the program stops with runtime error `non-void function 'name' reached the end without returning a value`, reported at the line of that closing brace; all active frames and owned values are then released before exit; a `void` function that reaches its closing brace returns normally.
- **Call depth:** At most 256 user-function frames may be active at once; the top-level program is not counted as a function frame, so a call from top-level creates frame 1 and a chain of 256 active frames is allowed. Attempting to enter a 257th frame is a runtime error `call depth limit (256 frames) exceeded` reported at the call line. Arguments are evaluated left to right before the depth check and callee entry; the callee body does not run. The error stops execution, produces no further output, and performs full cleanup of all active frames, parameters and body variables, pending expression values, and strings. The 4,096-value evaluation stack limit remains separate. Expression operands and temporaries still count against that same ceiling and report its existing runtime error, so neither call depth nor stack exhaustion is undefined.
- **Variable limit:** The existing limit of 256 source variable declarations applies to the whole program. It counts top-level variables and every parameter and body variable of every function, including declarations that shadow another name; each declaration receives a unique slot. Function names do not count. Exceeding the limit is the existing semantic error `program declares more than 256 variables`. The limit stays at 256 for this phase; raising it is not part of the functions change because parameters and body variables are declared once per function, not once per call, and the existing bound keeps the fixed symbol table and worst-case frame storage bounded. It can be revisited separately if real programs need more declarations.
- **Per-call storage:** Each active call owns a separate storage frame holding that call's instances of its function's parameter and body-variable slots; recursive and nested calls never share those slots, and each call's values are independent of caller storage and globals. The frame is created when the call starts, after left-to-right argument evaluation and the call-depth check pass, with parameters stored in their slots (applying `bool` normalisation) and body declarations occupying their slots once their declarations execute. It is released when the call returns, including explicit `return;`, `return expression;`, a `void` function reaching its closing brace, and unwind on any runtime error such as a non-void function reaching its closing brace; releasing a frame releases every string reference held by its slots. Given the 256-frame and 256-variable limits, per-call storage has a fixed worst-case bound of 65,536 variable slots: at most 256 source declarations can belong to one function, and at most 256 calls can be active (256 × 256 = 65,536). This is enforced as a fixed bound, not as an additional runtime error: the 256-declaration semantic check bounds each function's frame, the 256-frame runtime check prevents entering a 257th frame, and the VM's fixed 65,536-slot per-call store therefore cannot be exceeded. Program globals occupy their own at-most-256 slots, and the 4,096-value evaluation stack remains separate.
- **Print and inspection:** `print` continues to accept any scalar or string value; it may print the result of a value-returning call but not a `void` call. In `--dump-ir` and `--dump-optimized-ir`, each function is introduced by a `function name` heading, calls name the target as `call name`, and returns appear as `return` or `return value`. Parameter and body-variable operands follow the Phase 2 clash rule across the whole program: `name (slot N)` appears only when that variable name has more than one slot in the program, and otherwise the bare name appears. In `--dump-bytecode` and `--dump-unoptimized-bytecode`, each function has a `function name` heading before its first instruction, calls print `CALL name`, and `LOAD`/`STORE` continue to print every variable slot as `name (slot N)`, so parameter slots are always visible. Function names are printed verbatim and never receive slots; when a function and variable share a name, `call name`/`CALL name`/`function name` is distinct from variable operands such as `name` or `name (slot N)`. Programs without functions keep their existing dump format unchanged.
- **Out of scope:** This phase does not add closures, function values, default arguments, variadic arguments, overloading, prototypes or forward declarations, mutual recursion without prototypes, modules, or nested functions. Functions are top-level only and are called only by direct name.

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

Arrays are **Implemented**. An array is a fixed-length, homogeneous, heap-owned sequence with zero-based indexing. Element types are `int`, `bool`, and `string`; one array holds elements of one type only, and arrays of arrays and multidimensional arrays do not exist. Array declarations share the variable namespace with scalar and string variables and follow the same scope and global rules. Array syntax uses the `[` and `]` delimiter tokens together with the existing `{`, `}`, `,`, and `=` tokens.

**Array element-type annotation.** An optional value type before the name sets the element type in array declarations, for example `let bool flags[] = {1, 0};` and `let bool flags[4] = {1, 0};`, with `int` and `string` also accepted for symmetry; when omitted, an all-scalar initializer gives an `int` array and an all-string initializer gives a `string` array. The annotation is accepted only on array declarations, so `let int x = 1;` is a syntax error. An explicit element type that conflicts with an initializer element is a semantic error.

- **Declaration:** The accepted forms are `let name[] = {e1, ..., ek};` and `let name[N] = {e1, ..., ek};`. `k` must be at least one, so `{}` is rejected by the grammar. With empty brackets, length is inferred as `k`. With `[N]`, `N` must be a positive integer literal of at most 65,536 and `k` must be at most `N`. Elements `k+1` through `N` take the default: `0` for `int`, `false` for `bool`, and `""` for `string`. `let name[N];` is not accepted; every array has an initializer and no element is ever uninitialized. All initializer elements must have the same static type; mixing string and scalar elements is a semantic error. An explicit `bool` annotation normalises scalar elements and defaults omitted elements to `false`, an explicit `int` annotation preserves scalar values, and an explicit `string` annotation requires string elements. A non-positive `N`, a length above 65,536, or more initializer elements than `N` is a semantic error. Each array declaration, including an array parameter, is one declaration for the 256-declaration limit regardless of length. An array declaration is also accepted in a `for` initializer without its trailing semicolon and uses the same `for` scope rules as other initializer declarations.
- **Indexing and assignment:** `name[index]` reads one element, and `name[index] = expression;` assigns one. `name` must be a visible array, and `index` must be a scalar expression, so a string index is a semantic error. Indexing is zero-based. For a read, the index is evaluated and then bounds-checked before the element value is produced. For an update, the index is evaluated first, then the right-hand expression, then the bounds check and store. A scalar assigned to a `bool` element stores `1` when nonzero and `0` when zero; assigning to an `int` element preserves the value. A string assigned to a scalar element or a scalar assigned to a string element is a semantic error. An array element may be used anywhere a value of its element type is accepted, including expressions, declarations, conditions, arguments, `print`, and returns.
- **Bounds:** Every index is checked at runtime. An index below `0` or at least the array's length is a runtime error with the message `index N is out of bounds for array 'name' of length L`, reported at the line of the indexing expression. `N` is the runtime index value, `name` is the array variable or parameter used in that expression, and `L` is the array's length. Evaluation of the index expression and, for an update, the right-hand expression happens before the bounds check; an error in either operand stops before the bounds check. An out-of-bounds error stops execution and releases all owned values.
- **Length:** `length(name)` is a built-in returning the array's length as an `int`. It lets a loop use the array length without duplicating it in a separate variable. `name` must be a visible array variable or array parameter. `length` takes exactly one argument, no array element or non-array value is accepted, and misuse is a semantic error. The existing call syntax matches `length(name)`; `length` is reserved as a built-in function name so a user function definition of `length` is a semantic error, while a variable named `length` remains allowed because functions and variables use separate namespaces.
- **Arrays are not values:** Arrays cannot be printed, assigned to another array, used in arithmetic or comparisons, or returned. Using an array name without an index is a semantic error except in `length(name)` or as an argument whose parameter has a matching array type. In particular, `let b = a;`, `a = b;`, `a == b`, `print a`, and `return a;` are rejected when `a` is an array. Reading `a[i]` and assigning to `a[i]` are element operations, not array-value operations. There is no array literal outside a declaration.
- **Array parameters:** An array parameter is written `int a[]`, `bool a[]`, or `string a[]`: an element `value_type`, a parameter name, and empty brackets. This extends the existing type-first `parameter = value_type , identifier ;` production to `parameter = value_type , identifier , [ "[" , "]" ] ;`; the optional suffix comes after the name, as in C array parameter notation, and does not conflict with comma-separated parameters or the closing `)` of the parameter list. Non-empty parameter brackets such as `int a[3]` are not accepted. An array parameter receives the caller's array by reference; it does not copy elements, writes through the parameter are visible to the caller, and the argument's element type must match the parameter's element type. Passing an array to a scalar or string parameter, passing a non-array to an array parameter, or passing an array with a different element type is a semantic error. Array parameters follow the existing declaration, scope, recursion, and frame rules, and count as one declaration each.
- **Bool element normalisation and storage:** A `bool` array stores only scalar `0` or `1` in every element after initialization and after every assignment, including writes through array parameters. `int` arrays store the assigned scalar unchanged. Arrays are heap objects with the same reference-counted ownership as strings: creation allocates the array and initialises its elements, copying a reference increments the reference count without copying elements, and the array storage is released when the last reference is released. Releasing an array releases its string elements; overwriting a string element releases its previous value. The storage is released on every normal return, void fallthrough, non-void fallthrough error, and runtime error path, including frame cleanup of array parameters and body arrays.
- **Limits:** Maximum array length is 65,536 elements. This matches the existing 65,536-byte string and 65,536-instruction ceilings, keeps the length representable as an `int`, and bounds worst-case array storage. A `let name[70000] = ...` declaration or an inferred length above 65,536 is a semantic error. Each array declaration counts once toward the 256-declaration limit regardless of its length, including shadowed declarations and array parameters; existing name-counting rules are unchanged. Existing limits on compiled instructions, evaluation stack, and call depth still apply, so a huge literal initializer can still exceed the instruction limit even when its length is at most 65,536.
- **Globals and scope:** Array declarations follow the same scope and global rules as variables. A top-level array declared before a function definition is a global visible in that function body; arrays declared after the function are not visible in it; a top-level declaration inside a block or `for` is block-scoped and not visible in any function. Parameters and body declarations may shadow visible arrays or variables, and nearest-visible-declaration lookup applies. Global array element writes persist across calls. A function-body array declaration executes each time control reaches it and creates a fresh heap array for that call; recursive calls do not share their body arrays unless an array parameter explicitly aliases one.
- **Out of scope:** The array feature excludes multidimensional arrays, arrays of arrays, array literals outside declarations, resizing, slicing, sorting, `sizeof`, pointers, pointer arithmetic, and iteration constructs such as for-each.

**IR and bytecode dump forms.** Arrays use the same source slots, variable-name namespace, and whole-program clash rules as variables and functions. In IR dumps, an array name prints as `name` unless that name has more than one source slot anywhere in the program, in which case every occurrence prints `name (slot N)`, including array parameters and shadowed declarations; function names remain verbatim and never receive slots. IR forms are:

```text
  a = array_new int[4] {t1, t2}     // create array; omitted slots default; resolved length and type shown
  t3 = a[t4]                        // element read; t4 is the index temporary
  a[t4] = t5                        // element write; t4 is index, t5 is value
  t6 = length(a)                    // length as scalar temporary
  call f(a, t1)                     // arrays pass by reference with existing call syntax
```

For `let a[] = {1, 2};` the resolved `array_new` shows `int[2]`. Initializer operands are evaluated into temporaries in source order before `array_new`. When a call has an array argument, scalar/string arguments are materialised into internal scratch variables when needed so the existing IR rule that call arguments are uniformly temporaries or uniformly non-temporaries still holds; array arguments are non-temporary name/slot operands. In bytecode dumps, variable operands always print `name (slot N)` as existing `LOAD` and `STORE` do. Bytecode forms are:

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

`ARRAY_NEW` shows the resolved element type, length, and number of initializer values; bool arrays normalise initializer elements and `ARRAY_SET` normalises writes according to the array's element type. `ARRAY_GET` and `ARRAY_SET` use the array variable's name and slot in diagnostics. Programs without arrays emit no new instructions and their IR and bytecode dumps remain byte-for-byte unchanged.

## Built-ins (Planned)

The built-in operations `input`, `eof`, `to_int`, `to_string`, and `length` are **Planned** for Phase 5 and are not implemented yet. Built-in calls use the existing call expression syntax; no new keyword or token is added.

### Names and calls

- **Reserved names:** `input`, `eof`, `to_int`, `to_string`, and `length` are reserved as built-in names. A user function definition with any of these names is a semantic error `function 'name' is reserved as a built-in function name` (for example, `function 'input' is reserved as a built-in function name`). This preserves and extends the existing `length` reservation.
- **Variables remain allowed:** Variables may still be named `input`, `eof`, `to_int`, `to_string`, or `length`, because functions, built-ins, and variables use separate namespaces. A bare identifier resolves to a variable; a call `name(...)` always resolves to the built-in, even when a variable of that name is visible. A bare built-in name with no matching variable is an undeclared-variable semantic error.
- **Not functions:** Built-ins are not functions, are not first-class values, cannot be passed as arguments, cannot be declared by source code, and have no source definition. They are not given function frames, function headings, or variable slots.
- **Expressions:** Every built-in call is an expression producing a static type, usable wherever that type is accepted. `input()` and `to_int(...)` can also be used as call statements with their result discarded, as described under [Static checks and evaluation](#static-checks-and-evaluation).
- **Results:** `input()` returns a string; `eof()` returns a scalar `1` or `0`; `length` returns a scalar integer; `to_int` returns a scalar integer; `to_string` returns a string.

### Operations

- **`input()`:** Takes no arguments and returns the next standard-input line as a string without the trailing newline. A trailing carriage return immediately before the newline is also removed, so a CRLF line ending is removed entirely. An empty line returns `""`; a final line without a terminating newline is returned as its content. Calling `input()` when standard input has no more data is a runtime error `input called at end of input` at the call line. A NUL byte (`0x00`) anywhere in the line is a runtime error `input line contains a NUL byte` at the call line. The returned line content may be at most 65,536 bytes; a longer line is a runtime error `input line exceeds 65536 bytes` at the call line.
- **`eof()`:** Takes no arguments, consumes no input, and returns scalar `1` when standard input has no more data and `0` otherwise. An empty standard input has `eof()` equal to `1`; an available empty line has `eof()` equal to `0`, and `input()` then returns `""`, so `eof()` distinguishes an empty line from end of input.
- **`length`:** Takes one argument and accepts an array or a string. For an array, the existing rule is unchanged: the argument must be a visible array variable or array parameter, and the result is its element count as a scalar integer. For a string, the argument may be any string expression (such as a literal, variable, parameter, concatenation, string array element, or string-returning call), which is evaluated before the built-in runs, and the result is its decoded byte count as a scalar integer (`length("Bug")` is `3` and `length("")` is `0`). Other argument types are semantic errors using the existing `length` wording updated to name both accepted types: an identifier that is neither an array nor a string reports `length expects an array or string, but 'x' is not an array or string`, and a rejected expression such as a scalar array element reports `length expects an array variable, array parameter, or string value`. A wrong argument count uses the built-in count diagnostic below.
- **`to_int(string)`:** Takes one string argument. The accepted text is an optional leading `-` followed by one or more decimal digits `0` through `9`, with nothing else: no spaces, no leading `+`, no hexadecimal or other bases, no underscores or decimal point, and no trailing characters. Leading zeros are accepted and `-0` is `0`; the valid range is `-9223372036854775808` through `9223372036854775807`. Invalid text is a runtime error `cannot convert 'TEXT' to int` at the call line, where `TEXT` is the argument text. A value outside the signed 64-bit range is a runtime error `integer out of range in to_int` at the call line. A scalar argument is a semantic error because the argument must be a string.
- **`to_string(scalar)`:** Takes one scalar argument, which includes both integer and boolean values because booleans are scalar `1` and `0`. It returns the decimal text with a leading `-` for negative values and no leading `+` or extra zeros; `to_string(true)` returns `"1"` and `to_string(false)` returns `"0"`. A string argument is a semantic error because the argument must be a scalar.

### Static checks and evaluation

Argument count and static types are checked for every call, including calls in unreachable code. Arguments are checked as follows:

- A wrong argument count is a semantic error `built-in 'name' expects N argument(s), got M`. Here `N` is the required count (`0` for `input` and `eof`, `1` for `length`, `to_int`, and `to_string`) and `M` is the supplied count.
- For `to_int`, a non-string argument is a semantic error `argument 1 of built-in 'to_int' must be string, got scalar`.
- For `to_string`, a non-scalar argument is a semantic error `argument 1 of built-in 'to_string' must be scalar, got string`.
- For `length`, wrong-type arguments use the updated `length` wording in [Operations](#operations); its wrong-count message uses the `built-in 'length' expects 1 argument(s), got M` form above instead of the current `function 'length' ...` wording.

Arguments are evaluated before the built-in runs, from left to right where more than one existed (currently every built-in takes zero or one). For `to_int`, `to_string`, and string `length`, the argument expression is fully evaluated before the built-in operation executes; a runtime error in an argument stops execution before the built-in runs and before later statements execute. Array `length(name)` keeps its existing behavior with the array name operand. Results are ordinary values of their static type: string results may be printed, compared, concatenated, returned, stored, or passed where strings are accepted, and scalar results may be used in scalar expressions, conditions, and elsewhere a scalar is accepted.

### Standard input and output

`print` continues to write to standard output as before. `input()` and `eof()` read standard input only; they take no file path, print no prompt, and read one line per `input()` call. Tests that exercise input supply standard input through a file or pipe.

### Out of scope

Strings are not indexable in this phase: `s[i]` remains a semantic error. Character access, substrings, string ordering, number formatting beyond decimal, file input, input from anything other than standard input, reading multiple values in one call, and user-defined built-ins are out of scope.

### Limits and ownership

There is no new declared-variable limit: built-ins do not count toward the 256-declaration limit. Built-in calls and results are ordinary instructions and values that follow the existing ownership and reference-counting rules for strings and scalars, the 65,536-byte runtime string limit, the 65,536-instruction limit, and the 4,096-value evaluation stack limit; no new runtime resource limit is added beyond the input line limit above.

### IR and bytecode dump forms

Built-ins are not functions in dumps: they produce no function headings, no `CALL` lines, no function entries, and no slots. Built-in names print verbatim and never receive slots; variable operands follow the existing whole-program clash rule, printing `name (slot N)` only when that variable name has more than one source slot in the program. Scalar and string arguments are evaluated in source order into temporaries like call arguments.

IR dump forms are:

```text
  t1 = input()
  t2 = eof()
  t3 = to_int(t4)
  t5 = to_string(t6)
  t7 = length(t8)        // string argument; array length remains t = length(a)
```

The existing array form `t = length(a)` is unchanged. When a built-in call is used as a call statement with its result discarded, the IR assigns it to an internal scratch destination printed `$tmpN` (for example `$tmp1 = input()`), matching the existing result-discarding scratch convention, and no `CALL` line is emitted; its bytecode stores the result in that scratch slot so existing release rules discard it.

Bytecode uses dedicated opcodes, with no operands:

```text
  BUILTIN_INPUT          // pushes the next input line as a string
  BUILTIN_EOF            // pushes scalar 1 or 0
  BUILTIN_TO_INT         // pops a string, pushes a scalar
  BUILTIN_TO_STRING      // pops a scalar, pushes a string
  BUILTIN_LENGTH         // pops a string, pushes its decoded byte count
```

The dedicated-opcode design is chosen over a single `BUILTIN` opcode with an identifier operand because each built-in has a fixed operand count, stack effect, and result type, which matches the existing one-opcode-per-operation VM design, avoids encoding identifier names and runtime dispatch in bytecode, and keeps dumps unambiguous and verifiable. Existing array `length(name)` continues to emit `ARRAY_LEN a (slot N)` in bytecode and `t = length(a)` in IR, preserving existing array dumps. Programs with no built-in calls emit no new instructions and keep byte-identical IR and bytecode dumps.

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

- `eof()` returns `1` for empty standard input before any input call.
- `eof()` returns `0` while data remains and `1` after all lines have been consumed.
- `eof()` consumes no input: repeated calls give the same result and a following `input()` still reads the available line.
- An available empty line has `eof()` equal to `0`, then `input()` returns `""`, distinguishing it from end of input.
- A final line without a newline is returned by `input()`, and `eof()` then returns `1`.

**Length**

- `length` on `int`, `bool`, and `string` arrays returns element counts as before, including declared lengths, defaults, and array parameters.
- `length` on string literals, variables, parameters, escapes, empty strings, concatenations, string array elements, and string-returning calls returns decoded byte counts.
- `length` on a scalar variable reports `length expects an array or string, but 'x' is not an array or string`.
- `length` on a rejected expression such as a scalar array element reports `length expects an array variable, array parameter, or string value`.
- `length` with zero or two arguments reports `built-in 'length' expects 1 argument(s), got M`.
- `length` on an undeclared identifier still reports the existing undeclared-variable semantic error.

**to_int**

- `to_int` converts `"0"`, `"42"`, `"-7"`, leading-zero forms, `"-0"`, and the minimum and maximum signed 64-bit decimal strings.
- `to_int` rejects `""`, `"-"`, `"+1"`, whitespace-padded text, `"0x10"`, `"1.0"`, `"12a"`, and embedded newlines with runtime error `cannot convert 'TEXT' to int` at the call line.
- `to_int` rejects decimal values below the minimum or above the maximum with runtime error `integer out of range in to_int` at the call line.
- `to_int(...)` as a call statement discards the scalar result.

**to_string**

- `to_string` converts zero, positive values, negative values, and the minimum and maximum signed 64-bit values to decimal text.
- `to_string(true)` returns `"1"` and `to_string(false)` returns `"0"`.
- `to_string` results can be printed, concatenated, compared, returned, and passed to string-accepting built-ins and user functions.

**Typing**

- Wrong argument counts for `input`, `eof`, `to_int`, `to_string`, and `length` report `built-in 'name' expects N argument(s), got M`, including in unreachable code.
- A scalar argument to `to_int` reports `argument 1 of built-in 'to_int' must be string, got scalar`.
- A string argument to `to_string` reports `argument 1 of built-in 'to_string' must be scalar, got string`.
- Built-in result types are enforced statically for expressions, declarations, conditions, arguments, print operands, and returns.
- Built-ins are not first-class: a bare built-in name cannot be assigned, passed as an argument, returned, or used as a function definition.

**Evaluation order**

- Argument expressions are evaluated before the built-in runs: `to_string(side_effect())` runs the side effect first and converts the returned scalar once.
- A runtime error in an argument stops before the built-in runs, so `to_string(1 / 0)` reports division by zero and produces no later output.
- Argument runtime errors such as failed concatenation for `to_int` or string `length` stop before the built-in executes.

**Dumps**

- `--dump-ir` and `--dump-optimized-ir` show `t = input()`, `t = eof()`, `t = to_int(t)`, `t = to_string(t)`, and string `t = length(t)` with no built-in function headings, `CALL` lines, slots, or function entries.
- `--dump-bytecode` and `--dump-unoptimized-bytecode` show `BUILTIN_INPUT`, `BUILTIN_EOF`, `BUILTIN_TO_INT`, `BUILTIN_TO_STRING`, and `BUILTIN_LENGTH` with no operands, slots, function headings, or `CALL` lines.
- Existing array dumps remain `t = length(a)` and `ARRAY_LEN a (slot N)`, and variable operand clash rules apply to built-in arguments.
- Programs with no built-in calls keep byte-identical IR and bytecode dumps, and discarded-result built-in statements emit no `CALL` line.

**Limits**

- An input line of exactly 65,536 bytes succeeds, while 65,537 bytes fails with runtime error `input line exceeds 65536 bytes` at the call line.
- A program with 256 declared variables plus built-in calls compiles because built-ins do not count toward the 256-declaration limit; a 257th declaration still fails as before.
- Built-in calls count toward the existing 65,536-instruction and 4,096-value stack limits with their existing diagnostics.
- Built-in string results and temporaries follow existing reference-counted ownership and release rules on normal exit, returns, and runtime errors without leaks.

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
