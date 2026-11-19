# Lexical specification (B-Minor phase 1)

This document specifies the lexical behavior implemented in `src/lexer.cpp`.
Patterns below are **byte-oriented** and anchored at the current input offset;
they are notation for the scanner's behavior, not regular expressions executed
by a regex library. The scanner does not normalize the source text.

## Tokens and spellings

| Category | Rule / spellings | Emitted token kind |
| --- | --- | --- |
| Whitespace | `[ \t\r\n]+` | None (skipped) |
| Identifier | `[A-Za-z_][A-Za-z_0-9]*`, at most 256 bytes | `IDENTIFIER`, unless an exact reserved word |
| Reserved words | `array boolean char else false for function if integer print return string true void while` | A separate keyword kind for each spelling |
| Boolean literals | `true`, `false` | `True`, `False` (also entries in the reserved-word table) |
| Decimal integer | `[0-9]+` | `INTEGER_LITERAL` |
| Character literal | `'` *one unit* `'` | `CHAR_LITERAL` |
| String literal | `"` *zero to 256 units* `"` | `STRING_LITERAL` |
| Line comment | `//[^\r\n]*` | `COMMENT` |
| Block comment | `/*` followed by bytes up to the **first** `*/` | `COMMENT` |
| Two-byte operators | `++ -- == != <= >= && \|\|` | Corresponding operator kind |
| One-byte operators | `= + - * / % ^ ! < >` | Corresponding operator kind |
| Separators | `( ) [ ] { } : ; ,` | Corresponding punctuation kind |
| End of input | Empty match at byte offset `source.size()` | `EOF` |
| Unknown byte | Any byte not matched by the above | `INVALID` |

**Literal unit definition.** An unescaped unit is one printable ASCII byte
(`0x20` through `0x7E`) other than the surrounding quotation mark and the
backslash (`0x5C`). An escaped unit consists of a backslash followed by **one
printable ASCII byte** (`0x20` through `0x7E`); the lexer validates its form but
does not decode or restrict the escape to a short list. For example, `\n`, `\0`,
`\"`, and `\\` are lexically valid units in a string. The unit count is the
number of unescaped or escaped units, not the length of the source spelling.

`-42` is the `-` operator followed by the integer literal `42`; the minus
sign is **not** part of the numeric token. An integer is a maximal decimal
digit run; this lexical phase imposes no numeric-value range check. Keywords
are case-sensitive: `return` is reserved, while `Return` and `returnValue`
are identifiers. `while` is lexically reserved even though the parser in this
version does not implement a `while` statement production.

## Deterministic selection rules

The implementation processes the input from left to right and follows these
rules in order:

1. Skip whitespace. Track positions, preserving the original bytes.
2. For a letter or underscore, consume the **entire** letter/digit/underscore
   run. Reject runs longer than 256 bytes as a single invalid token. Otherwise
   compare the complete spelling with the reserved-word table, then emit the
   matching keyword or `IDENTIFIER`.
3. For a digit, consume the entire consecutive decimal-digit run.
4. For a single or double quotation mark, scan the complete quoted literal or
   report a literal error (see below).
5. Treat `//` and `/*` as comment openers before considering `/` as an
   operator. Block comments end at the first `*/` and do not nest.
6. Try all two-byte operator spellings before one-byte operators and
   separators. Thus `<=` and `++` each produce one token rather than two.
7. For any remaining byte, emit an `INVALID` token and advance by one byte.

Together, the maximal identifier/digit runs, two-byte-first symbol table, and
comment checks implement **longest match** where spellings overlap. Exact
reserved-word recognition is applied *after* the complete identifier-like run,
so a keyword prefix never splits an identifier.

## Invalid lexemes and recovery

The scanner reports lexical diagnostics without stopping tokenization:

| Situation | Behavior |
| --- | --- |
| Identifier longer than 256 bytes | One `INVALID` token covering the entire identifier-like run |
| Character literal with zero or more than one unit | One `INVALID` token covering the literal through the closing `'` |
| String literal longer than 256 units | One `INVALID` token covering the literal through the closing `"` |
| Non-printable or non-ASCII byte in a completed quoted literal | One `INVALID` token covering the literal |
| Closing quote missing before CR, LF, or EOF | One `INVALID` token starting at the opening quote; newline is left unconsumed |
| Block comment without a closing `*/` | One `INVALID` token from `/*` through EOF |
| Unrecognized byte | One single-byte `INVALID` token; scanning continues |

An escape followed immediately by a newline or EOF is treated as an
unterminated quoted literal. Since comments are tokens rather than discarded,
the syntax highlighter can reproduce them in the output.

## Locations and source preservation

Each token contains a kind and a half-open `[begin, end)` `Span` referring to
its original bytes in `Source::text`. `Source::slice(span)` returns its exact
lexeme; `Source::filename` provides the file name. Source offsets start at 0;
line and column numbers start at 1. Columns count source **bytes**, with a tab
advancing by one column (not by a display tab stop). LF, CRLF, and standalone
CR each count as one line break. A trailing `EOF` token has a zero-length span.

The lexer does not itself render code. The highlighter uses the token spans to
preserve source text and assigns presentation classes (including AST-derived
function-name roles) in a later step.

## Concrete boundary examples

| Input | Expected interpretation |
| --- | --- |
| `if if1 If` | Keyword `if`, then identifiers `if1` and `If` |
| `a<=b` | Identifier, `<=`, identifier |
| `a/**/b` | Identifier, block-comment token, identifier |
| `x//note\ny` | Identifier, line-comment token, then identifier on the next line |
| `"a\\n"` | String with two units: `a` and escaped `n` |
| `'ab'` | One invalid character literal |
| `a @ b` | Identifier, invalid `@`, identifier (scanner continues) |

See `tests/test_cli.py` for executable CLI-level examples of these rules.
