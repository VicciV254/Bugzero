# The Bugzero language

## Language model

Bugzero is a small C-style imperative language. A program is a sequence of statements executed in source order, with variables, expressions, decisions, loops, and `print` output. It has no pointers, no manual memory operations, and no user-defined types.

Values have one of two static types:

- **Scalar**: a signed 64-bit integer or a boolean. Booleans are represented as `1` (true) and `0` (false).
- **String**: an immutable sequence of bytes built from double-quoted literals.

A variable's type is fixed by its declaration initializer. There are no implicit conversions between strings and scalars. Every error is defined: lexical, syntax, semantic, and runtime errors stop compilation or execution with a diagnostic and a failing exit status; successful runs exit with status zero.

The implemented language is described below. Features marked **Planned** are specified here for future work but are not yet accepted by the compiler.

## Lexical structure

Source is a sequence of bytes. Whitespace separates tokens and has no other effect: space, tab, carriage return, form feed, vertical tab, and newline.

| Element | Rule | Examples |
| --- | --- | --- |
| Identifier | ASCII letter or `_`, followed by letters, digits, or `_`; at most 63 characters; case-sensitive | `total`, `_limit2` |
| Integer literal | One or more decimal digits with a value from `0` through `9223372036854775807` | `0`, `922`, `007` |
| String literal | Double-quoted bytes with the escapes below; at most 4096 decoded bytes; cannot span lines | `"bugzero"`, `""`, `"line\nbreak"` |
| Keywords | `let`, `print`, `if`, `else`, `while`, `for`, `break`, `continue`, `true`, `false` | `while` |
| Arithmetic operators | `+`, `-`, `*`, `/`, `%` | `total + i` |
| Comparison operators | `==`, `!=`, `<`, `<=`, `>`, `>=` | `i <= 10` |
| Logical operators | `&&`, `\|\|` | `ready && count > 0` |
| Unary operators | `-`, `!` | `-4`, `!done` |
| Delimiters and separators | `(`, `)`, `{`, `}`, `;` | `print (2 + 3);` |
| Update operator | `=` | `i = i + 1;` |

Keywords are reserved and cannot be identifiers. A single `&` or `|` is not an operator and is a lexical error. An identifier longer than 63 characters is a lexical error. An integer literal outside the signed 64-bit range is a lexical error; the magnitude `9223372036854775808` is rejected even after unary `-`, so the minimum signed 64-bit value is formed as `-9223372036854775807 - 1`.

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
name = expression;
print expression;
if (expression) statement else statement
while (expression) statement
for (init; condition; update) statement
break;
continue;
{ statement ... }
```

- **Declaration:** `let name = expression;` evaluates the initializer and introduces `name` with its static type. Under the implemented rule, all names across the program share one program-wide namespace and each name may be declared only once. A name becomes visible in source order after its declaration, including uses inside nested blocks and uses later in the program after a block closes. A declaration's initializer is checked before its name is added, so `let x = x + 1;` reports `x` as undeclared.
- **Variable update:** `name = expression;` evaluates the expression and stores it in an existing variable of the same static type. It does not declare a name. An undeclared name or a type mismatch is a semantic error.
- **Print:** `print expression;` writes its value to standard output followed by a newline (described under [Print and output](#print-and-output)).
- **If:** `if (condition) statement` runs the statement when the condition is true. The optional `else` branch runs when it is false. A condition must be scalar, never a string; zero is false and every nonzero value is true. A dangling `else` binds to the nearest unmatched `if`. Each branch is a single statement, usually a block.
- **While:** `while (condition) statement` evaluates the scalar condition before every iteration. Zero skips or ends the loop; nonzero runs the body and repeats. A string condition is a semantic error.
- **For:** `for (init; condition; update) statement` runs `init` once before the first check, evaluates the scalar `condition` before every iteration, and runs `update` after the body and after a `continue`. Empty `condition` means true. `init` is a declaration without its trailing semicolon (`let name = expression`), a variable update without its trailing semicolon (`name = expression`), or empty. `update` is a variable update without its trailing semicolon, or empty. The header uses `;` separators exactly as in C, and the body is one statement. A string condition is a semantic error. Under the current program-wide namespace, a declaration in `init` joins the same namespace as every other declaration and remains visible after the loop; two `for` loops that both declare the same name are a semantic error, `variable 'name' is already declared`. This limitation remains until the planned block-scope rule is implemented.
- **Break:** `break;` exits the innermost enclosing `for` or `while` loop. Outside a loop it is a semantic error, `break outside loop`.
- **Continue:** `continue;` skips the rest of the innermost enclosing loop body and continues that loop: a `for` runs its `update` and then rechecks its `condition`; a `while` rechecks its `condition` immediately. Outside a loop it is a semantic error, `continue outside loop`.
- **Block:** `{ ... }` contains zero or more statements, executed in order. Under the implemented rule a block does not create a name scope; declarations inside it join the program-wide namespace. The **Planned** scope rule changes this.

A declaration executes when control reaches it. A later read of a variable whose declaration has been skipped produces a runtime error; see [Uninitialized variables](#uninitialized-variables).

## Expressions and precedence

Primary expressions are integer literals, `true`, `false`, string literals, identifiers, and parenthesized expressions. Operators, from highest to lowest precedence:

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

String inspection options such as `--tokens`, `--dump-ast`, `--dump-ir`, `--dump-optimized-ir`, `--dump-bytecode`, and `--dump-unoptimized-bytecode` display strings quoted with `\"`, `\\`, `\n`, `\t`, `\r`, and `\xHH` for other bytes outside printable ASCII. This display form is only for inspection; `print` writes raw bytes.

## Print and output

`print` writes one value to standard output and appends a newline:

- A scalar prints as a decimal signed integer, so booleans print as `1` or `0`.
- A string prints its raw decoded bytes with no surrounding quotes and no escaping, followed by the newline.

Output uses text-mode `stdout`, so on Windows newline translation applies to string output as it does to scalar output. There are no format specifiers, separators, or conversions between strings and scalars.

## Uninitialized variables

A variable exists in the program-wide namespace from its declaration onward in source order, but its storage becomes initialized only when its declaration statement executes. If control skips a declaration (for example, a declaration inside an `if` branch that is not taken) and a later statement reads that variable, the program raises a runtime error: the variable is read before its declaration runs. Reading a variable whose declaration has executed yields its latest stored value. This is a defined runtime check, never undefined behavior.

## Limits

| Item | Limit | Violation |
| --- | --- | --- |
| Identifier length | 63 characters | Lexical error |
| Integer literal magnitude | `0` through `9223372036854775807` | Lexical error outside the signed 64-bit range |
| String literal | 4096 decoded bytes | Lexical error |
| Concatenation result | 65,536 bytes | Runtime error |
| Declared variables | 256 per program | Semantic error |
| Compiled program instructions | 65,536 per program | Semantic error |
| Runtime evaluation stack | 4,096 values | Runtime error |

## Errors and diagnostics

Every error writes a diagnostic to standard error in the form:

```text
<path>:<line>: <category>: <message>
```

The process exits with a failure status. The categories are:

- **`lexical error`**: an invalid source token, including unexpected characters, an identifier longer than 63 characters, an integer literal outside the signed 64-bit range, an invalid string escape, an unterminated string, a string literal longer than 4096 decoded bytes, or an unterminated block comment.
- **`syntax error`**: the token sequence does not match the grammar, such as a missing `;`, `)`, `}`, or expression.
- **`semantic error`**: a statically invalid program, including a duplicate declaration, undeclared name, string/scalar type mismatch, string condition, string operand to a scalar-only operator, more than 256 declared variables, or a program exceeding 65,536 compiled instructions.
- **`runtime error`**: a defined failure while executing a successfully compiled program, including division or remainder by zero, signed integer overflow or invalid negation, reading a variable before its declaration executes, exceeding the 65,536-byte concatenation limit, or exceeding the 4,096-value evaluation stack.

Parsing completes before semantic analysis, so any lexical or syntax error found while parsing takes priority over semantic errors later in the program; the first such error reached stops compilation. Otherwise the first semantic error in analysis order is reported, and at runtime the first error in execution order stops the program. No category covers undefined behavior because none is allowed.

## C comparison

The table compares each feature with C and marks whether it is **Implemented** or **Planned** in Bugzero. The reason column explains deliberate differences.

| Feature | C behaviour | Bugzero behaviour | Reason for any difference |
| --- | --- | --- | --- |
| Int width and overflow (Implemented) | Signed integer width is at least 16 bits and implementation-defined (commonly 32 or 64); signed overflow is undefined behaviour. | Signed 64-bit integers; literals are checked against the signed 64-bit range; arithmetic overflow is a defined runtime error. | Fixed width and checked arithmetic give portable, deterministic diagnostics instead of undefined behaviour. |
| Division and remainder (Implemented) | Integer division truncates toward zero; division or remainder by zero is undefined behaviour; `INT_MIN / -1` can overflow. | Division truncates toward zero; remainder has the dividend's sign; division or remainder by zero is a runtime error; `INT64_MIN / -1` is a runtime overflow error and `INT64_MIN % -1` is `0`. | Eliminates undefined cases while keeping C's quotient and remainder signs. |
| Comparisons (Implemented) | Relational and equality operators return `int` `0` or `1`; operands follow C's conversions; pointers can be compared. | Scalar comparisons return `1` or `0`. Strings compare equal or unequal by exact bytes with `==` and `!=`; ordering comparisons on strings and string/scalar comparisons are semantic errors. | Bugzero has no pointers or implicit conversions; explicit string equality prevents accidental numeric-style use of strings. |
| Truthiness (Implemented) | Conditions accept scalar values and pointers; zero and null are false, everything else is true; many expressions implicitly convert to truth values. | Conditions accept only scalar values; zero is false and nonzero is true. Strings are rejected statically as conditions. | Restricting conditions to scalars prevents ambiguous string truthiness; strings have no null value. |
| Boolean values (Implemented) | `_Bool` / `bool` is a distinct type from integer types, with `true` and `false` as values/macros and integer conversions. | `true` and `false` are scalar literals for `1` and `0`. Booleans are not a separate static type; integer and boolean scalars are interchangeable in expressions and variables. | Keeps the language's two-type model (scalar or string) simple while preserving explicit `true`/`false` and `1`/`0` results. |
| Short-circuit operators (Implemented) | `&&` and `\|\|` evaluate left to right, short-circuit the right operand, accept scalar operands, and return `0` or `1`; `!` returns `0` or `1`. | `&&` and `\|\|` take scalar operands, evaluate left to right with short-circuiting, reject string operands, and return `1` or `0`. `\|\|` has lower precedence than `&&`, which has lower precedence than equality. A skipped right operand cannot raise a runtime error. | Matches C's short-circuit control flow and normalized results while rejecting strings statically. |
| For loops (Implemented) | `for (init; condition; update) statement` runs `init` once, checks `condition` before each iteration, and runs `update` after each body execution; any clause can be empty and an empty condition is always true. | Same C-style three-clause loop with a single statement body. `init` is `let name = expression`, a variable update, or empty; `condition` is a scalar expression or empty; `update` is a variable update or empty. Clauses omit their own trailing semicolons inside the header. A declaration in `init` uses the current program-wide namespace until scopes are implemented. | Keeps familiar C loop structure while fitting the language's two-type, statement-oriented model; shared names in separate loops remain a documented limitation until lexical scope is implemented. |
| Break and continue (Implemented) | `break;` exits the innermost enclosing loop; `continue;` starts the next iteration of the innermost enclosing loop, skipping the rest of its body. | `break;` exits the innermost `for` or `while`; `continue;` skips the rest of the body, running a `for` update before rechecking its condition or rechecking a `while` condition immediately. Using either outside a loop is a semantic error. | Matches C loop control with explicit static diagnostics for misuse outside a loop. |
| Scope (Planned) | Declarations are block-scoped; an inner declaration may shadow an outer one; names are visible from their declaration to the end of the enclosing block. | Currently one program-wide namespace with names visible in source order after their single declaration. Planned: lexical block scopes with shadowing, same-scope duplicate errors, use-before-declaration errors, and no access after a block ends. | The current global namespace is simpler for the initial implementation; planned lexical scoping prevents accidental sharing and matches familiar C visibility. |
| Functions (Planned) | Functions are declared with return types and typed parameters; calls pass arguments; recursion is allowed; unmatched returns and stack exhaustion can be undefined or implementation-dependent. | Not yet implemented. Planned: top-level `fn name(params) -> type { ... }` definitions with explicit `scalar` or `string` parameter and return types, static arity/type checks, left-to-right argument evaluation, `return` with matching type, required return on all paths, and a runtime error on call-depth exhaustion. | Not yet implemented; explicit two-type signatures and checked returns fit Bugzero's static model and avoid undefined fallthrough or stack corruption. |
| Arrays (Planned) | Arrays are fixed-size contiguous sequences with unchecked indexing; indexing out of bounds is undefined behaviour; arrays decay to pointers. | Not yet implemented. Planned: fixed-length homogeneous arrays of scalar or string values from literals `[e1, e2, ...]`, zero-based indexing `a[i]`, element updates `a[i] = expr;`, and runtime bounds checks with a runtime error for an invalid index. No pointer arithmetic or slicing. | Not yet implemented; checked bounds and no pointer decay preserve Bugzero's rule that every failure is defined. |
| Strings (Implemented) | No built-in string type; strings are usually byte arrays or pointers with library conventions, lengths, and manual or reference-managed storage; modifying a literal is undefined. | Immutable byte strings from double-quoted literals of at most 4096 decoded bytes; `+` concatenates up to 65,536 bytes; `==` and `!=` compare exact bytes; strings cannot be ordered, negated, or used as conditions; invalid escapes and overlong literals are lexical errors. | Value semantics, explicit limits, and byte-exact comparison remove pointer and NUL-terminator hazards while keeping raw byte output. |
| Print (Implemented) | C has no built-in print statement; output uses library functions such as `printf`, `puts`, or `fwrite`, with format strings and control over newlines. | Built-in `print expression;` writes one scalar as decimal or one string as raw bytes, always followed by a newline. | A single statement covers the language's scalar/string values without libraries or format-string interpretation. |
| Uninitialized variables (Implemented) | Reading an uninitialized automatic variable is undefined behaviour; static/global objects are zero-initialized. | A variable read before its declaration statement has executed is a defined runtime error; a declaration evaluates and initializes its variable when reached. | Replaces undefined values with a deterministic check and diagnostic. |
| Undefined behaviour (none allowed) (Implemented) | Signed overflow, division/remainder by zero, out-of-bounds access, uninitialized reads, invalid returns, and similar cases can be undefined. | Every failure is defined: lexical, syntax, semantic, or runtime diagnostics; arithmetic overflow, division/remainder by zero, invalid negation, uninitialized reads, and size/stack/limit violations stop with runtime or semantic errors. Planned arrays add checked bounds. | Bugzero is designed so programs never invoke undefined behaviour; failures are predictable and testable. |

## Planned features

These features are specified for future phases and are not accepted by the current compiler. Their planned grammar productions appear in `grammar.ebnf` marked as planned.

### Scope

When implemented, every block introduces a lexical scope. A declaration belongs to the innermost enclosing block, becomes visible after its declaration, and is visible through the end of that block. An inner declaration may shadow an outer name; updating a name uses the nearest visible declaration, and the outer name becomes visible again when the inner block ends. Duplicate declarations in the same scope, references before a declaration in its scope, and references outside a declaration's scope are semantic errors. Top-level declarations belong to the program scope. The current implementation uses the program-wide namespace described under [Statements](#statements); lexical scope is **Planned**.

### Functions

When implemented, top-level function declarations use this form:

```bugzero
fn name(parameter: type, ...) -> type {
    return expression;
}
```

A parameter list is optional. Each parameter and the return type are `scalar` or `string`. Function names are top-level names and cannot duplicate other top-level names. Function bodies are blocks with their own scope; parameters are declarations in that scope. A call `name(argument, ...)` is an expression whose type is the declared return type. Arguments evaluate left to right, and their count and static types must match the declaration. `return expression;` exits the current function with a value matching the declared return type; every path through a function body must return a matching value, otherwise the program has a semantic error. Functions must be declared before they are called. Recursion is allowed; exceeding the planned call-depth limit is a runtime error. Functions are **Planned**.

### Arrays

When implemented, an array literal `[expression, ...]` contains one or more expressions of the same static type, either all scalar or all string, and creates a fixed-length array of that element type. A variable initialized with an array has that array type. `a[i]` reads an element, and `a[i] = expression;` updates an element of a variable array; the index must be a scalar integer expression and the value must match the element type. Indexing is zero-based, and any index outside `0` through `length - 1` is a runtime error. Arrays do not decay to pointers, support no pointer arithmetic, comparison, slicing, or resizing, and contain only scalar or string elements, not nested arrays. Arrays are **Planned**.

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

The complete formal grammar is in `grammar.ebnf`, whose start symbol is `program`.
