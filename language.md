# The Bugzero language

## Purpose

Bugzero is a small language for numeric exercises and byte strings. It supports signed 64-bit integers, booleans represented as `1` and `0`, and immutable string values built from double-quoted literals. It has structured control flow and no garbage collector; string values are released deterministically as the virtual machine finishes with them.

## A complete example

```bugzero
// Sum integers from 1 to 10.
let total = 0;
let i = 1;
while (i <= 10) {
    total = total + i;
    i = i + 1;
}
print total;
```

The program prints `55`. `let` introduces a name; assignments update it; braces group statements; `while` repeats its body as long as the condition is nonzero; and `print` writes a value followed by a newline: integers as decimal digits, booleans as `1` or `0`, and strings as raw decoded bytes.

## Lexical elements

| Element | Rule | Examples |
| --- | --- | --- |
| Identifier | ASCII letter or `_`, followed by letters, digits, or `_`; at most 63 characters | `total`, `_limit2` |
| Integer | One or more decimal digits with a value from `0` through `9223372036854775807`; unary `-` forms negative values | `0`, `922` |
| String literal | Double-quoted sequence of raw source bytes with the escapes below; at most 4096 decoded bytes; cannot span lines | `"bugzero"`, `""`, `"line\nbreak"` |
| Keywords | `let`, `print`, `if`, `else`, `while`, `true`, `false` | `while` |
| Arithmetic operators | `+`, `-`, `*`, `/`, `%` | `total + i` |
| Comparison operators | `==`, `!=`, `<`, `<=`, `>`, `>=` | `i <= 10` |
| Unary operators | `-`, `!` | `-4`, `!done` |
| Delimiters | `(`, `)`, `{`, `}`, `;` | `print (2 + 3);` |
| Assignment | `=` | `i = i + 1;` |
| Comments | `//` to line end or `/* ... */` | `// note` |

Whitespace separates tokens but has no effect on program meaning. Keywords are reserved and cannot be used as identifiers. Bugzero has no string interpolation, arrays, indexing or slicing, string library functions, functions, floating point values, Unicode operations, automatic number-to-string conversion, or logical `&&`/`||` operators.

The magnitude `9223372036854775808` is rejected as a literal. The minimum signed 64-bit value can be formed with the expression `-9223372036854775807 - 1`.

String literals decode the escapes `\"` (double quote), `\\` (backslash), `\n` (newline), `\t` (tab), and `\r` (carriage return). Any other backslash escape is a lexical error, as is a string that reaches a newline or end of file before its closing quote or whose decoded length exceeds 4096 bytes. Lexical errors report the line where the string literal starts. Raw source bytes other than the closing quote, backslash, and newline are kept as string bytes without further decoding.

## Statements and rules

```bugzero
let name = expression;
name = expression;
print expression;
if (expression) statement else statement
while (expression) statement
{ statement ... }
```

The `else` branch is optional. `if` and `while` conditions must be scalar expressions (integer or boolean), not strings; scalar truthiness is zero is false and every nonzero value is true. `true` and `false` are literals for `1` and `0`. Comparisons and `!` also produce `1` or `0`.

Each declaration name may appear once in the program. Names share a program-wide namespace, and a name must be declared earlier in source order before an expression or assignment refers to it. A declaration inside a block is visible after that declaration in source order; if control skips its initialization and a later path reads it, the VM reports an uninitialized read. Assignment statements do not declare names.

Each variable has a fixed type determined by its initializer: scalar (integer or boolean) or string. Assignment must preserve that type; assigning a string to a scalar variable or a scalar to a string variable is a semantic error.

## Strings and operations

String literals are immutable strings of raw bytes. The empty string `""` is valid. `+` concatenates two strings into a new string, and `==` and `!=` compare two strings by their byte content and produce scalar `1` or `0`. Because the result is a scalar, a string comparison may be used in an `if` or `while` condition or with `!`.

Mixing a string with an integer or boolean is a semantic error in arithmetic, assignment, `==`, or `!=`. Unary `-` and `!` are not supported for strings, and ordering comparisons (`<`, `<=`, `>`, `>=`) are not supported for strings. Mixing strings and scalars in `+` is also a semantic error.

At runtime, concatenation may produce a string of at most 65,536 bytes. A concatenation whose result would exceed that limit is a runtime error reported as `<path>:<line>: runtime error: ...` and stops the program.

`print` writes a scalar as a decimal integer followed by a newline. For a string it writes the string's raw decoded bytes followed by a newline, with no surrounding quotes and no escaping. Output uses text-mode `stdout`, so on Windows newline translation applies to string output just as it does to integer output.

## Expression precedence

From highest to lowest; operators at the same tier group from left to right. Unary `-` and `!` group from right to left.

| Level | Operators | Example |
| --- | --- | --- |
| 1 | unary `-`, `!` | `-(1 + 2)`, `!false` |
| 2 | `*`, `/`, `%` | `6 * 7 % 5` |
| 3 | `+`, `-` | `1 + 2 * 3` is `7` |
| 4 | `<`, `<=`, `>`, `>=` | `score >= 70` |
| 5 | `==`, `!=` | `answer != 0` |

Parentheses can make grouping explicit. Integer division truncates toward zero; remainder follows C integer remainder rules. Arithmetic overflow, division by zero, remainder by zero, and exceeding the string concatenation limit are runtime errors.

## Worked examples

Arithmetic:

```bugzero
let result = 7 + 2 * 3;
print result;           // 13
print !(result == 13);  // 0
```

Branch:

```bugzero
let score = 81;
if (score >= 70) {
    print 1;
} else {
    print 0;
}
```

Strings:

```bugzero
let label = "Bug" + "zero";
print label;             // Bugzero
print label == "Bugzero"; // 1
print "";                // blank line
print "quote: \" and slash: \\";
```

String examination commands such as `--tokens`, `--dump-ast`, `--dump-ir`, `--dump-optimized-ir`, `--dump-bytecode`, and `--dump-unoptimized-bytecode` display strings in an escaped, quoted form; only runtime `print` writes raw decoded bytes.

The complete formal grammar is in `grammar.ebnf`, whose start symbol is `program`.
