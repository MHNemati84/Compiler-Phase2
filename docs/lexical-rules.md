# Lexical rules

The expressions below describe byte sequences anchored at the current scan
position. Quoted terminals in the grammar have their literal spellings. The
scanner preserves the original source buffer. A token contains its kind and a
half-open span into that buffer; the slice of the span is the exact lexeme. The
buffer also owns the filename. Lines and columns start at 1, column counts bytes
(including one for a tab), and LF, CRLF and bare CR each count as one newline.

| Category | Pattern or exact spelling |
| --- | --- |
| Whitespace | `[ \t\r\n]+` |
| Identifier | `[A-Za-z_][A-Za-z_0-9]{0,255}` |
| Reserved words | `array boolean char else false for function if integer print return string true void while` |
| Boolean literals | `true` or `false` (separate kinds in the reserved-word table) |
| Decimal integer literal | `[0-9]+`; a leading minus is a separate token |
| Character literal | One printable ASCII character excluding apostrophe and backslash, or one escape unit, surrounded by single quotes |
| String literal | Zero to 256 units, each being printable ASCII excluding double quote and backslash, or an escape unit, surrounded by double quotes |
| Escape unit | A backslash followed by a printable ASCII byte. The textbook's decoded values for `\n` and `\0` are newline and NUL. Other escaped bytes denote themselves. This phase validates the unit and retains the spelling for rendering. |
| Line comment | `//[^\r\n]*` |
| Block comment | `/\*([^*]|\*+[^*/])*\*+/` (ends at the first `*/`; no nesting) |
| Two-byte operators | `++ -- == != <= >= &&` and `\|\|` |
| One-byte operators | `= + - * / % ^ ! < >` |
| Separators | `( ) [ ] { } : ; ,` |
| EOF | A zero-length token at the end of the input |

A string or character with a newline or EOF before its closing delimiter is one
`INVALID` span starting at the opening quote. The newline is left for the next
scan iteration. An unclosed block comment is one `INVALID` span ending at EOF.
Empty or multi-character character literals, overlong identifiers and strings,
and non-printable bytes within a quoted literal are reported as invalid. Each
otherwise unknown input byte becomes one `INVALID` token.

## Choosing a match

The scanner consumes the maximal letter/digit/underscore run first. It either
rejects an overlong run as one token or checks the entire spelling against the
reserved-word table. This makes `return` a keyword and `returnValue` an
identifier. Digit runs are maximal. Comment openers take precedence over the
one-byte division operator. The operator table tries all two-byte spellings
before one-byte punctuation, so `<=` is one token. Whitespace is skipped; comment
tokens remain available to the renderer.
