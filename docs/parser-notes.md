# Parser specification and EBNF correspondence

This document complements [`grammar.ebnf`](grammar.ebnf) and
[`design.md`](design.md). It describes the **syntax implemented in
`src/parser.cpp`**, not a claim that every B-Minor dialect uses these rules.
The lexer's token spelling and character-level details are in
[`lexical-rules.md`](lexical-rules.md).

## EBNF notation

| Notation | Meaning |
| --- | --- |
| `A = B, C ;` | `A` consists of `B` followed by `C` |
| `B | C` | alternative |
| `[ B ]` | optional (zero or one) |
| `{ B }` | repetition (zero or more) |
| `"if"` | literal terminal produced by the lexer |
| `IDENTIFIER`, `INTEGER_LITERAL`, etc. | token categories produced by the lexer |
| `(* ... *)` | a grammar comment, not a source-code comment |

`EOF` represents the end-of-input token. The grammar describes valid source;
`Error` nodes and recovery are implementation behavior, not valid productions.
The parser ignores comment tokens for syntax while the rendering stage preserves
them in the original source.

## From tokens to declarations

At file scope, `program` repeatedly parses a `declaration`. A declaration
begins with `IDENTIFIER ":"`. If the next token is `"function"`, the parser
reads a return type, parameter list and either `;` (prototype) or `= block`
(definition); otherwise it parses a variable type, optional initializer and
mandatory `;`. At block scope, `IDENTIFIER ":"` is a local variable
declaration; local function declarations are rejected. In a block an identifier
not followed by `:` starts an expression statement instead.

Parameter array sizes can be omitted, e.g. `a: array[] integer`;
ordinary array declarations require integer-literal sizes, e.g.
`a: array[3] integer;`. A brace initializer contains at least one element,
may nest, and cannot have a trailing comma. A type-compatible initializer is
not checked in this phase.

## How recursive descent chooses a statement

| Leading token / lookahead | Parser choice | Relevant production |
| --- | --- | --- |
| `{` | block | `block` |
| `if` | conditional | `statement` (`if`) |
| `for` | counted loop | `statement` (`for`) |
| `return` | return with optional expression | `statement` (`return`) |
| `print` | print with optional expression list | `statement` (`print`) |
| `;` | empty statement | `statement` (`[ expression ] ;`) |
| `IDENTIFIER` followed by `:` in a block | local declaration | `local_declaration` |
| any other valid expression starter | expression followed by `;` | `statement` (`[ expression ] ;`) |

The parser uses two-token lookahead only for the identifier-versus-local-
declaration distinction; it is not generated mechanically from an LL(1)
parse table. `else` is the classic dangling-else case: parsing the consequent
recursively consumes an available `else` for the **nearest unmatched `if`**.
`while` is recognized as reserved by the lexer but intentionally rejected as
a statement in this selected dialect.

## Expression precedence and associativity

The parser uses precedence climbing (`expression(minimum)`), not a separate
C++ function for each EBNF expression level. From lowest to highest binding
strength:

| Level | Operators | Associativity | AST kind |
| --- | --- | --- | --- |
| 1 | `=` | right | `AssignmentExpr` |
| 2 | `||` | left | `BinaryExpr` |
| 3 | `&&` | left | `BinaryExpr` |
| 4 | `<`, `<=`, `>`, `>=`, `==`, `!=` | left | `BinaryExpr` |
| 5 | `+`, `-` | left | `BinaryExpr` |
| 6 | `*`, `/`, `%` | left | `BinaryExpr` |
| 7 | `^` | right | `BinaryExpr` |
| above binary operators | prefix `-`, `!` | nested prefix | `UnaryExpr` |
| tighter still | calls `(...)`, subscripts `[...]`, postfix `++`, `--` | as described below | `CallExpr`, `SubscriptExpr`, `PostfixExpr` |

Examples of the **syntactic shape**, without type or semantic checking:

- `a = b = c` groups as `a = (b = c)`.
- `a + b * c` groups as `a + (b * c)`.
- `a - b - c` groups as `(a - b) - c`.
- `-a ^ b` groups as `(-a) ^ b` in this implementation.
- `f(a)[0]` first constructs `CallExpr` and then `SubscriptExpr`.

Parentheses yield a `GroupExpr`. Calls and subscripts can repeat in one
postfix chain, followed by **at most one** postfix increment/decrement.
Expression parsing does not enforce assignable left-hand sides or operand
types; those checks belong to later semantic analysis.

## Recovery and error-node contract

A failed production raises an internal parse failure and records a syntax
diagnostic unless the failure is caused directly by an `INVALID` lexical
token. The surrounding file-scope or block loop catches that failure, calls
`recover(...)`, and inserts an `Error` node while attempting to parse later
items. Recovery is a best-effort mechanism, not a guarantee that every
possible invalid input will retain all later statements.

The synchronizing conditions visible in `src/parser.cpp` are:

- a semicolon at brace nesting depth zero (consumed);
- a closing brace at depth zero (left for the enclosing block, or consumed
  at file scope);
- at file scope, a subsequent `IDENTIFIER :` declaration start;
- inside a block, a subsequent statement keyword, `{`, or `IDENTIFIER :`.

While skipping an invalid item, nested braces are counted so that the parser
is less likely to mistake a delimiter in a nested block for a synchronization
point. Malformed source can still have several plausible recovery paths.
The AST root `Program` retains recovered and valid sibling nodes; source
spans and diagnostic positions refer to original input coordinates.

## Syntax versus later phases

The parser produces an AST and syntactic diagnostics. It does **not** resolve
names, construct a symbol table, validate lvalues, check types, or verify
array-size compatibility. An expression can therefore parse successfully
while being semantically invalid. For tests of the implemented syntax and
recovery behavior, see [`../tests/test_cli.py`](../tests/test_cli.py).
