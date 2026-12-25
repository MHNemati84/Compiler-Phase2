import re
import os
import subprocess
import unittest
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = Path(os.environ.get("BMINOR_BINARY", ROOT / "build" / ("bminor.exe" if os.name == "nt" else "bminor")))
ANSI = re.compile(rb"\x1b\[[0-9;]*m")


class CodeText(HTMLParser):
    def __init__(self):
        super().__init__()
        self.in_code = False
        self.parts = []

    def handle_starttag(self, tag, attrs):
        if tag == "code":
            self.in_code = True

    def handle_endtag(self, tag):
        if tag == "code":
            self.in_code = False

    def handle_data(self, data):
        if self.in_code:
            self.parts.append(data)


def run(mode, source):
    return subprocess.run(
        [str(BINARY), mode, "-"], input=source, capture_output=True, timeout=3
    )


def function(body):
    return b"main: function integer () = {" + body + b"}"


class CliTest(unittest.TestCase):
    def assert_ok(self, result):
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, b"")

    def test_longest_match_and_keyword_boundary(self):
        result = run("--tokens", b"return returnValue <= < = ++ + /*x*/ / //y\ntrue true1")
        self.assert_ok(result)
        self.assertEqual(
            [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()],
            b"return IDENTIFIER <= < = ++ + COMMENT / COMMENT true IDENTIFIER EOF".split(),
        )

    def test_keywords_are_case_sensitive_and_require_exact_match(self):
        source = b"if if1 _if IF If true TRUE boolean boolean_"
        result = run("--tokens", source)
        self.assert_ok(result)
        kinds = [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()]
        self.assertEqual(kinds, [
            b"if", b"IDENTIFIER", b"IDENTIFIER", b"IDENTIFIER",
            b"IDENTIFIER", b"true", b"IDENTIFIER", b"boolean",
            b"IDENTIFIER", b"EOF",
        ])

    def test_adjacent_symbols_use_maximal_munch(self):
        source = b"a++--b<=c>=d==e!=f&&g||h"
        result = run("--tokens", source)
        self.assert_ok(result)
        kinds = [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()]
        self.assertEqual(kinds, [
            b"IDENTIFIER", b"++", b"--", b"IDENTIFIER", b"<=",
            b"IDENTIFIER", b">=", b"IDENTIFIER", b"==",
            b"IDENTIFIER", b"!=", b"IDENTIFIER", b"&&",
            b"IDENTIFIER", b"||", b"IDENTIFIER", b"EOF",
        ])

    def test_comments_do_not_consume_following_code(self):
        source = b"x/*block*/y//line comment\nreturn 42;"
        result = run("--tokens", source)
        self.assert_ok(result)
        kinds = [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()]
        self.assertEqual(kinds, [
            b"IDENTIFIER", b"COMMENT", b"IDENTIFIER", b"COMMENT",
            b"return", b"INTEGER_LITERAL", b";", b"EOF",
        ])
        self.assertIn(b'<stdin>:2:1 return "return"', result.stdout)

    def test_invalid_byte_does_not_hide_surrounding_tokens(self):
        result = run("--tokens", b"before @ after")
        self.assertEqual(result.returncode, 1)
        kinds = [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()]
        self.assertEqual(kinds, [
            b"IDENTIFIER", b"INVALID", b"IDENTIFIER", b"EOF",
        ])
        self.assertIn(b"lexical error:", result.stderr)

    def test_operators_and_separators(self):
        spellings = b"++ -- == != <= >= && || ( ) [ ] { } : ; , = + - * / % ^ ! < >"
        result = run("--tokens", spellings)
        self.assert_ok(result)
        labels = [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()]
        self.assertEqual(labels, spellings.split() + [b"EOF"])

    def test_positions_and_eof(self):
        result = run("--tokens", b"/*\r\n  */\r\n\tvalue:\rnext\n")
        self.assert_ok(result)
        self.assertIn(b'<stdin>:3:2 IDENTIFIER "value"', result.stdout)
        self.assertIn(b'<stdin>:4:1 IDENTIFIER "next"', result.stdout)
        self.assertIn(b'<stdin>:5:1 EOF ""', result.stdout)

    def test_escaped_delimiters_and_character_errors(self):
        valid = br'''"a\"&b" '\'' '\\' '\n' '\0' '\q' ""'''
        result = run("--tokens", valid)
        self.assert_ok(result)
        self.assertEqual(
            [line.split(maxsplit=2)[1] for line in result.stdout.splitlines()],
            b"STRING_LITERAL CHAR_LITERAL CHAR_LITERAL CHAR_LITERAL CHAR_LITERAL "
            b"CHAR_LITERAL STRING_LITERAL EOF".split(),
        )
        result = run("--tokens", b"'' 'ab' '\n@\n'\t'\nnext")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout.count(b"INVALID"), 5)
        self.assertIn(b"unterminated character literal", result.stderr)
        self.assertIn(b'<stdin>:4:1 IDENTIFIER "next"', result.stdout)

    def test_identifier_and_string_limits(self):
        name = b"x" * 256
        content = br"\n" * 256
        self.assert_ok(run("--tokens", name + b' "' + content + b'"'))
        result = run("--tokens", name + b'x "' + content + b'x"')
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout.count(b"INVALID"), 2)
        self.assertIn(b"identifier exceeds", result.stderr)
        self.assertIn(b"string literal exceeds", result.stderr)

    def test_demo_ast_and_source_locations(self):
        source = (ROOT / "examples" / "demo.bminor").read_bytes()
        result = run("--ast", source)
        self.assert_ok(result)
        for node in (b"FunctionDecl", b"Parameter", b"ArrayType", b"ArrayInitializer",
                     b"ForStmt", b"IfStmt", b"SubscriptExpr", b"CallExpr", b"CharLiteral"):
            self.assertIn(node, result.stdout)
        self.assertIn(b'FunctionDecl "square" @2:1-', result.stdout)
        self.assertIn(b"type=null", result.stdout)

    def test_precedence_and_associativity(self):
        result = run("--ast", function(b"a=b=c; a+b*c; a-b-c; -a^b^c;"))
        self.assert_ok(result)
        operators = [line.split(b" @")[0] for line in result.stdout.splitlines()
                     if b"Expr \"" in line]
        self.assertEqual(operators, [
            b'        AssignmentExpr "="', b'          AssignmentExpr "="',
            b'        BinaryExpr "+"', b'          BinaryExpr "*"',
            b'        BinaryExpr "-"', b'          BinaryExpr "-"',
            b'        BinaryExpr "^"', b'          UnaryExpr "-"', b'          BinaryExpr "^"',
        ])
        tree = result.stdout.decode()
        self.assertRegex(tree, r'(?m)^          BinaryExpr "-" .*\n            Identifier "a"')

    def test_else_attaches_to_innermost_if(self):
        result = run("--ast", function(b"if(a)if(b)return 1;else return 2;"))
        self.assert_ok(result)
        self.assertRegex(result.stdout, rb'(?m)^          ReturnStmt .+\n +IntegerLiteral "2" .+\n        \(absent\)')

    def test_function_prototypes_void_and_parameter_arrays(self):
        source = (b"f: function void (a: array [] integer);"
                  b"f: function void(a: array [] integer)={for(;;){} return;}")
        result = run("--ast", source)
        self.assert_ok(result)
        self.assertEqual(result.stdout.count(b'FunctionDecl "f"'), 2)
        self.assertIn(b"ArrayType", result.stdout)

    def test_nested_arrays_and_call_arguments(self):
        result = run("--ast", function(
            b"a: array[2] array[2] integer = {{1,2},{3,4}}; print f(a[1][0],true);"
        ))
        self.assert_ok(result)
        self.assertEqual(result.stdout.count(b"ArrayInitializer"), 3)
        self.assertEqual(result.stdout.count(b"SubscriptExpr"), 2)

    def test_recovery_in_block_and_at_file_scope(self):
        source = b"wrong: integer = ; " + function(b"x: integer = ; @ print 2; return 0;")
        result = run("--ast", source + b"tail: boolean = true;")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count(b"syntax error:"), 2)
        self.assertEqual(result.stderr.count(b"lexical error:"), 1)
        self.assertIn(b"PrintStmt", result.stdout)
        self.assertIn(b"ReturnStmt", result.stdout)
        self.assertIn(b'VariableDecl "tail"', result.stdout)

    def test_missing_semicolon_keeps_following_statement(self):
        result = run("--ast", function(b"x: integer = 1 return 2;"))
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count(b"syntax error:"), 1)
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_unterminated_string_comment_and_following_code(self):
        result = run("--ast", b'x:string="abc\ny:integer=9;\n/* comment')
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"<stdin>:1:10: lexical error: unterminated string literal", result.stderr)
        self.assertIn(b"<stdin>:3:1: lexical error: unterminated block comment", result.stderr)
        self.assertIn(b'VariableDecl "y"', result.stdout)

    def test_unexpected_braces_and_eof(self):
        result = run("--ast", b"} broken: function integer () = {return 4;")
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"expected IDENTIFIER, found }", result.stderr)
        self.assertIn(b"expected }, found EOF", result.stderr)
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_while_is_reserved_without_a_statement_production(self):
        self.assert_ok(run("--tokens", b"while whileValue"))
        result = run("--ast", function(b"while(x) {} return 1;"))
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"while is reserved", result.stderr)
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_nested_function_is_rejected_and_next_statement_survives(self):
        result = run("--ast", function(b"nested: function void () = {} return 1;"))
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"only allowed at file scope", result.stderr)
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_html_and_ansi_reconstruct_source_and_color_calls(self):
        source = (b'\n\t// < &\r\n'
                  b'f: function void (); main: function integer () = {\n'
                  b'    f(); print f, "<script>&";\n}'
                  b'\n  ')
        html = run("--html", source)
        ansi = run("--ansi", source)
        self.assert_ok(html)
        self.assert_ok(ansi)
        self.assertIn(b'&lt;script&gt;&amp;', html.stdout)
        self.assertNotIn(b'<script>', html.stdout)
        self.assertEqual(html.stdout.count(b'<span class="fn">f</span>'), 2)
        self.assertIn(b' f,', html.stdout)
        parser = CodeText()
        parser.feed(html.stdout.decode("utf-8"))
        self.assertEqual("".join(parser.parts).encode(), source)
        self.assertEqual(ANSI.sub(b"", ansi.stdout), source)
        self.assertEqual(ansi.stdout.count(b"\x1b[33mf\x1b[0m"), 2)

    def test_invalid_token_and_syntax_error_are_highlighted(self):
        result = run("--html", function(b"@; return +;"))
        self.assertEqual(result.returncode, 1)
        self.assertIn(b'<span class="err">@</span>', result.stdout)
        self.assertIn(b'<span class="err">+</span>', result.stdout)

    def test_empty_input_and_deep_input(self):
        self.assert_ok(run("--ast", b""))
        result = run("--ast", function(b"return " + b"(" * 2000 + b"1" + b")" * 2000 + b";"))
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"maximum syntactic nesting", result.stderr)
        self.assert_ok(run("--html", function(b"x=" + b"1+" * 4000 + b"1;")))

    def test_parentheses_override_arithmetic_precedence(self):
        result = run("--ast", function(b"print (a+b)*c; return 0;"))
        self.assert_ok(result)
        self.assertRegex(result.stdout, rb'BinaryExpr "\*"[^\n]*\n +GroupExpr[^\n]*\n +BinaryExpr "\+"')
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_assignment_preserves_nested_expression_structure(self):
        result = run("--ast", function(b"a=b+c*d; return 0;"))
        self.assert_ok(result)
        self.assertRegex(result.stdout, rb'AssignmentExpr "="[^\n]*\n +Identifier "a"[^\n]*\n +BinaryExpr "\+"[^\n]*\n +Identifier "b"[^\n]*\n +BinaryExpr "\*"')
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_file_scope_recovery_keeps_multiple_following_declarations(self):
        source = b"broken: integer = ; first: integer = 1; second: boolean = true;"
        result = run("--ast", source)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count(b"syntax error:"), 1)
        self.assertIn(b"expected expression, found ;", result.stderr)
        self.assertIn(b"Error @", result.stdout)
        self.assertIn(b'VariableDecl "first"', result.stdout)
        self.assertIn(b'VariableDecl "second"', result.stdout)

    def test_nested_block_recovery_preserves_outer_statements(self):
        source = function(b"if (true) { x: integer = ; } print 7; return 0;")
        result = run("--ast", source)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count(b"syntax error:"), 1)
        self.assertIn(b"IfStmt", result.stdout)
        self.assertIn(b"Error @", result.stdout)
        self.assertIn(b"PrintStmt", result.stdout)
        self.assertIn(b"ReturnStmt", result.stdout)

    def test_ast_spans_track_multiline_declarations(self):
        source = b"first: integer = 7;\nsecond: boolean = true;\n"
        result = run("--ast", source)
        self.assert_ok(result)
        for expected in (
            b"Program @1:1-3:1 type=null",
            b'VariableDecl "first" @1:1-1:20 type=null',
            b'IntegerLiteral "7" @1:18-1:19 type=null',
            b'VariableDecl "second" @2:1-2:24 type=null',
            b'BoolLiteral "true" @2:19-2:23 type=null',
        ):
            self.assertIn(expected, result.stdout)

    def test_ast_spans_handle_crlf_tabs_and_nested_expressions(self):
        source = (b"\r\nmain: function integer () = {\r\n"
                  b"\tprint (4+5);\r\n\treturn 0;\r\n}\r\n")
        result = run("--ast", source)
        self.assert_ok(result)
        for expected in (
            b"Program @2:1-6:1 type=null",
            b'FunctionDecl "main" @2:1-5:2 type=null',
            b"Block @2:29-5:2 type=null",
            b"PrintStmt @3:2-3:14 type=null",
            b"GroupExpr @3:8-3:13 type=null",
            b'BinaryExpr "+" @3:9-3:12 type=null',
            b'IntegerLiteral "4" @3:9-3:10 type=null',
            b'IntegerLiteral "5" @3:11-3:12 type=null',
            b"ReturnStmt @4:2-4:11 type=null",
        ):
            self.assertIn(expected, result.stdout)

    def test_highlighting_distinguishes_function_names_from_variables(self):
        source = (b"f: function integer (); f_value: integer = 2; "
                  b"main: function integer () = { print f_value; return f(); }")
        html = run("--html", source)
        ansi = run("--ansi", source)
        self.assert_ok(html)
        self.assert_ok(ansi)
        self.assertEqual(html.stdout.count(b'<span class="fn">f</span>'), 2)
        self.assertEqual(html.stdout.count(b'<span class="fn">main</span>'), 1)
        self.assertNotIn(b'<span class="fn">f_value</span>', html.stdout)
        self.assertIn(b'print</span> f_value;', html.stdout)
        self.assertEqual(ansi.stdout.count(b"\x1b[33mf\x1b[0m"), 2)
        self.assertNotIn(b"\x1b[33mf_value\x1b[0m", ansi.stdout)
        self.assertEqual(ANSI.sub(b"", ansi.stdout), source)

    def test_highlighting_preserves_escaped_literals_and_plain_identifiers(self):
        source = (b'main: function integer () = { x: integer = 4; '
                  b'print x, true, "<x>&"; return x; }')
        html = run("--html", source)
        ansi = run("--ansi", source)
        self.assert_ok(html)
        self.assert_ok(ansi)
        self.assertIn(b'<span class="text">&quot;&lt;x&gt;&amp;&quot;</span>', html.stdout)
        self.assertIn(b'<span class="bool">true</span>', html.stdout)
        self.assertNotIn(b'<span class="fn">x</span>', html.stdout)
        parser = CodeText()
        parser.feed(html.stdout.decode("utf-8"))
        self.assertEqual("".join(parser.parts).encode("utf-8"), source)
        self.assertEqual(ANSI.sub(b"", ansi.stdout), source)

    def test_usage_and_missing_file(self):
        result = subprocess.run([BINARY, "--html"], capture_output=True, timeout=3)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"Usage:", result.stderr)
        result = subprocess.run([BINARY, ROOT / "no-such-file"], capture_output=True, timeout=3)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"cannot open", result.stderr)


if __name__ == "__main__":
    unittest.main()


