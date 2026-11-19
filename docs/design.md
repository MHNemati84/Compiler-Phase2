# Design and dialect

The supplied assignment gives the requirements for phase one. Its appendix
explains EBNF, and the listing on page 11 is an example grammar for C. The archive
does not include a separate language reference for the B-Minor dialect taught in
class. The project uses the textbook B-Minor of Douglas Thain as its baseline:
https://dthain.github.io/books/compiler/chapterB.pdf

The following choices resolve details that affect parsing. Check these against
the course's language notes if they become available.

- `while` is reserved by the textbook's token list and its statements chapter
  excludes while loops. The lexer reserves it and the parser rejects it.
- Comparison operators share one precedence level, following the textbook
  table. Assignment and exponentiation associate to the right; the other
  binary operators associate to the left. Prefix negation binds tighter than
  exponentiation according to the order in that table.
- Parameters use `name: type` as in the textbook's definitions and prototypes.
  Array sizes in declarations are unsigned decimal literals, with optional size
  for parameter arrays. Array types and brace initializers may be nested.
  Brace initializers require at least one element and do not allow a
  trailing comma. Expression initializers for arrays are syntactically
  accepted; compatibility is for the semantic phase.
- The parser accepts empty files, empty expression statements, bare `print;`
  and `return;`, and any omitted expression in a `for` header. Local variable
  declarations occur as block items. Function prototypes and definitions are
  restricted to file scope. The grammar rejects later-dialect features such as
  `auto`, floats, hexadecimal numbers and conditional expressions.
- Identifier and decoded string contents are limited to 256 characters.
  Literal characters and escapes are printable ASCII at the source level.
  Numeric value range, assignment target validity, array-size consistency,
  declaration binding, type checking, and the entry point contract belong to
  later phases.

## Parser and AST

The implementation uses top-down recursive descent with two-token lookahead
for the common `IDENTIFIER` prefix of local declarations and expression
statements. At file scope the parser consumes the name and colon before
branching on `function` versus the first token of a value type. The alternatives
for type and statement keywords have distinct leading tokens. Optional
parameter, argument and expression lists are decided by their closing
delimiter, and separator loops enter only after their comma. The discriminating
tokens for expression suffixes are `(`, `[`, `++` and `--`. For
`else`, the optional branch's FIRST token can also follow an inner statement;
the parser resolves that conflict by consuming it inside the innermost
eligible `if` before returning to its caller.

The expression levels in the EBNF use repetition for left-associative
operators. The parser implements those same levels with precedence climbing.
After consuming an operator of precedence p, it parses the right operand at
threshold p+1 for left association, or p for right association. A new
`BinaryExpr` combines the old left operand and that result. Every recursive
cycle consumes a token before reentering the same production. A shared nesting
limit prevents stack exhaustion; arbitrarily long left-associative chains are
built iteratively.

The AST owns nodes in a vector and stores child indices. This makes node
references independent of vector relocation and allows deep tree traversal
and cleanup without call-stack recursion. Every node has a source span and an
initially empty type annotation. Semantic structure lives in the node kinds
and ordered children. Declarations, parameters, literal leaves, and operator
nodes additionally retain the individual name, literal, or operator token.
A function stores return type, parameters, and body. An array type stores size
and element type. A variable stores type and initializer. An if stores
condition, consequent, and alternative; a for stores three expressions
and a body. Absent children use an explicit sentinel. Debug output prints
these slots so missing header parts remain distinguishable in the AST.

## Diagnostics and rendering

The lexer advances after invalid input and emits a positioned diagnostic.
The parser synchronizes at file and block boundaries, using semicolons,
closing braces and recognizable starts of declarations or statements. It skips
over balanced braces while discarding a malformed item. Error nodes stand in
for skipped items, and later successfully parsed siblings stay in the tree.
The parser suppresses a duplicate syntax diagnostic when a lexer-produced
`INVALID` token directly causes the failure. Diagnostics are printed in source
order on stderr. They do not prevent partial AST or highlighted output.

The highlighter traverses the reachable AST and records the exact offsets of
function declarations and named callees of call expressions, including grouped
callees. Other categories come from token kinds. A token associated with a
diagnostic receives error styling. Zero-width EOF diagnostics still appear on
stderr. Both renderers copy gaps and token text from the same source spans.
ANSI adds escapes around styled spans. HTML escapes text into an inline-styled
standalone document with a preformatted code block. Text is rendered as UTF-8
in the browser; a browser can substitute replacement characters for malformed
UTF-8 or NUL in invalid source input.

