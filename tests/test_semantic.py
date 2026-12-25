"""Phase 2 contract tests through the public CLI; no third-party packages."""
import json
import subprocess
import unittest
from test_cli import BINARY

def run(mode, source, *args):
    return subprocess.run([str(BINARY), mode, "-", *map(str, args)],
                          input=source.encode(), capture_output=True, timeout=5)

def diagnostics(source):
    result = run("--diagnostics", source)
    ds = json.loads(result.stdout)
    assert result.returncode == int(any(d["severity"] == "error" for d in ds))
    return ds

def codes(source, severity="error"):
    return [d["code"] for d in diagnostics(source) if d["severity"] == severity]

def body(code):
    return "main: function integer () = {\n" + code + "\nreturn 0;\n}"

def cursor(mode, source):
    pos = source.index("|")
    source = source[:pos] + source[pos+1:]
    line = source[:pos].count("\n") + 1
    column = len(source[:pos].rsplit("\n", 1)[-1].encode()) + 1
    result = run(mode, source, line, column)
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)

def complete(source):
    return cursor("--complete", source)

def symbols(source):
    return json.loads(run("--symbols", source).stdout)

class SemanticTests(unittest.TestCase):
    def assert_clean(self, source):
        self.assertEqual(codes(source), [])

    def test_valid_all_types_operators(self):
        self.assert_clean(body("""
a: integer = 4;
b: boolean = !(a < 0) && true || false;
s: string = "hello";
c: char = 'a';
a = (a ^ 2 + 5 - 1) * 2 / 3 % 4;
a++; a--;
b = (s == "hi") || (c != 'z') || (a >= 2) || (a <= 9);
if (b) print a, b, s, c;
for (a=0; a<3; a++) print a;
"""))

    def test_assignment_initializer_and_no_implicit_conversions(self):
        self.assertEqual(codes(body('x: integer = true; x = "hi"; x = \'a\';')),
                         ["initializer-type", "assignment-type", "assignment-type"])

    def test_illegal_operations(self):
        self.assertEqual(codes(body("""
print true + false, 1 && 2, 'a' < 'b', 1 == true,
      -true, !1, true++;
""")).count("operator-type"), 7)

    def test_comparisons_forbid_arrays_void_functions(self):
        src = "f: function void ();\n" + body("a: array[2] integer; print a == a, f == f, f() == f();")
        self.assertEqual(codes(src), ["operator-type"]*3)

    def test_lvalues_and_postfix(self):
        self.assertEqual(codes(body("x: integer=1; 2=x; (x+1)++; (x)=2;")),
                         ["invalid-lvalue", "invalid-lvalue"])

    def test_undefined_non_cascading_and_recovery(self):
        src = body("x: integer = missing + true;\n@; broken: integer = ;\ny: boolean = 5;")
        ds = diagnostics(src)
        self.assertEqual([d["code"] for d in ds if d["severity"]=="error"],
                         ["undefined-symbol","lexical-error","syntax-error","initializer-type"])

    def test_forward_prototype_and_recursion(self):
        self.assert_clean("""
f: function integer (x: integer);
g: function integer (x: integer) = { return f(x); }
f: function integer (a: integer) = { if(a==0) return 0; return f(a-1)+g(a-1); }
""")

    def test_declared_before_use_and_future_shadow(self):
        src = """main: function integer () = { print later; return f(); }
later: integer=1;
f: function integer () = { return 1; }"""
        self.assertEqual(codes(src), ["undefined-symbol","undefined-symbol"])
        src = "x:integer=1;\n" + body("{ print x; x:boolean=true; print x; }")
        s = symbols(src)["symbols"]
        xs = [x for x in s if x["name"]=="x"]
        self.assertEqual([len(x["references"]) for x in xs], [1,1])

    def test_prototype_signature_and_duplicates(self):
        src = """
f: function integer (x: integer);
f: function integer (different: integer) = { return different; }
f: function integer (y: integer) = { return y; }
f: function boolean (x: integer);
f: integer;
"""
        self.assertEqual(codes(src),["duplicate-declaration","conflicting-signature","duplicate-declaration"])
        f = symbols(src)["symbols"][0]
        self.assertEqual(len(f["declarations"]),2)
        self.assertTrue(f["has_definition"])
        self.assertEqual(f["signature"]["parameter_types"],["integer"])

    def test_duplicate_parameters_and_parameter_scope(self):
        self.assertEqual(codes("f: function void (a: integer, a: char);"), ["duplicate-declaration"])
        self.assertEqual(codes("f: function void (a: integer) = { a: integer; }"), ["duplicate-declaration"])

    def test_nested_scope_and_reference_binding(self):
        src = "x: integer=1;\n"+body("print x; {x: boolean=true; print x;} print x;")
        self.assertEqual(codes(src,"warning"),["shadowing"])
        data=symbols(src)
        xs=[s for s in data["symbols"] if s["name"]=="x"]
        self.assertEqual([len(x["references"]) for x in xs],[2,1])
        self.assertNotEqual(xs[0]["id"],xs[1]["id"])
        self.assertEqual(data["scopes"][xs[1]["scope"]]["parent"],1)

    def test_out_of_scope_and_same_scope_redeclaration(self):
        self.assertEqual(codes(body("{ z: integer=1; } print z; a: integer; a: char;")),
                         ["undefined-symbol","duplicate-declaration"])

    def test_usage_initialization_and_severity(self):
        src=body("x:integer; y:integer; print x; y=3; x=1; print x;")
        ds=diagnostics(src)
        self.assertEqual(codes(src,"warning"),["uninitialized-read"])
        self.assertEqual(codes(src,"info"),["unused-variable"])
        data=symbols(src)["symbols"]
        y=next(s for s in data if s["name"]=="y")
        self.assertTrue(y["is_initialized"])
        self.assertFalse(y["is_used"])
        self.assertEqual((y["references"][0]["read"],y["references"][0]["write"]),(False,True))
        self.assertEqual(run("--check",src).returncode,0)
        self.assertTrue(all({"severity","message","file","line","column","length"}<=d.keys() for d in ds))

    def test_definite_initialization_branches_loops_and_short_circuit(self):
        src=body("""
a: integer; b: integer; c: integer; d: integer;
if(true) a=1; else a=2;
if(true) b=1;
for(;true;) c=1;
false && ((d=1)==1);
print a,b,c,d;
""")
        ds=[d for d in diagnostics(src) if d["code"]=="uninitialized-read"]
        self.assertEqual(len(ds),3)
        self.assertTrue(all("'" + k + "'" in d["message"] for k,d in zip("bcd",ds)))

    def test_function_call_type_arity_non_callable(self):
        src="f: function char (a: char);\n"+body("x: integer=1; f(65); f(); f('a','b'); x();")
        self.assertEqual(codes(src),["argument-type","argument-count","argument-count","not-callable"])

    def test_return_and_conditions(self):
        self.assertEqual(codes("f: function void () = { return 1; }\ng: function char () = { return; }\n"+
                               body("if(1) print 1; for(;1;) ;")),
                         ["return-type","return-type","condition-type","condition-type"])

    def test_array_types_nested_and_unsized_parameter(self):
        self.assert_clean("get: function integer (a: array [] array [2] integer) = {return a[0][1];}\n"+
                          body("a: array[2] array[2] integer={{1,2},{3,4}}; a[1][0]=4; print get(a);"))
        src=body("a: array[2] integer={true,2,3}; print a[true]; print 3[0]; a[1]=false;")
        self.assertEqual(codes(src), ["array-size-mismatch","initializer-type","index-type","not-array","assignment-type"])

    def test_array_dimensions_and_value_rules(self):
        src="f: function void (a: array[2] integer);\n"+body(
            "x:array[3] integer; y:array[3] integer; f(x); x=y; z:array[0] integer;")
        self.assertEqual(codes(src),["argument-type","invalid-lvalue","invalid-array-size"])

    def test_constant_global_initializers(self):
        self.assert_clean("x: integer=2+3*4; s:string=\"x\"; a:array[2] integer={1,2};")
        self.assertEqual(codes("x:integer=1; y:integer=x+1;"), ["global-initializer"])

    def test_typed_ast_and_unknown(self):
        out=run("--semantic-ast",body("print 1+2, true==false, missing+1;")).stdout.decode()
        self.assertRegex(out,r'BinaryExpr "\+" .* type=integer')
        self.assertRegex(out,r'BinaryExpr "==" .* type=boolean')
        self.assertRegex(out,r'Identifier "missing" .* type=<unknown>')
        out=run("--semantic-ast",body("x:integer=1; print x;")).stdout.decode()
        self.assertRegex(out,r'Identifier "x" .* type=integer symbol=\d+')

    def test_diagnostic_range_crlf_and_escaped_json(self):
        ds=diagnostics('main: function integer()={\r\n\tprint missing;\r\nreturn 0;}')
        d=next(x for x in ds if x["code"]=="undefined-symbol")
        self.assertEqual((d["line"],d["column"],d["length"]),(2,8,7))

    def test_completion_prefix_scope_and_shadow(self):
        src="""glob: integer=1;
main:function integer(param:integer)={
    apple:integer=2;
    { apple:boolean=true; apricot:integer=3; ap|; }
    after:integer=0;
}"""
        c=complete(src)
        self.assertEqual(c["prefix"],"ap")
        self.assertEqual([(i["name"],i["type"]) for i in c["suggestions"]],
                         [("apple","boolean"),("apricot","integer")])
        c=complete(src.replace("ap|;","ap;").replace("after:","ap|; after:"))
        self.assertEqual([i["name"] for i in c["suggestions"]],["apple"])

    def test_completion_incomplete_eof_and_declaration_order(self):
        c=complete("g:integer=1;\nmain:function integer(p:integer)={\nlocal:integer=2;\n{ nested:char='a';\n|")
        self.assertEqual({i["name"] for i in c["suggestions"]},{"g","main","p","local","nested"})
        c=complete("main:function integer()={\n|\nfuture:integer=2;\nreturn 0;}\nlater:integer=1;")
        self.assertEqual([i["name"] for i in c["suggestions"]],["main"])

    def test_completion_after_nested_closing_brace(self):
        c=complete("main:function integer()={\nouter:integer=2; { inner:integer=1; }\n|")
        self.assertEqual({i["name"] for i in c["suggestions"]},{"main","outer"})

    def test_completion_argument_rank_and_nested_call(self):
        base="""f: function void(a:integer,b:char);
g: function integer(a: integer);
main:function integer()={
a_int:integer=1;
z_char:char='a';
f(g(a_int), |"""
        c=complete(base)
        self.assertEqual(c["expected_type"],"char")
        self.assertEqual(c["suggestions"][0]["name"],"z_char")
        self.assertEqual(c["suggestions"][0]["rank"],0)
        c=complete(base.replace("g(a_int), |","g(|"))
        self.assertEqual(c["expected_type"],"integer")

    def test_completion_type_context_and_comments(self):
        self.assertEqual([s["name"] for s in complete("x: in|")["suggestions"]],["integer"])
        self.assertIn("void",[s["name"] for s in complete("f: function |")["suggestions"]])
        self.assertEqual(complete("x: array [2] ch|")["suggestions"][0]["name"],"char")
        self.assertEqual(complete(body("// hello|"))["suggestions"],[])

    def test_completion_unterminated_literal_or_comment_at_boundary(self):
        # Both EOF and a newline are valid cursor positions at the end of
        # an unfinished literal. Completion must not treat them as code.
        prefix = "main:function integer()={ hello:integer=1; "
        fragments = (
            'print "hel|',
            'print "hel|\nreturn 0;}',
            "print 'h|",
            "print 'h|\nreturn 0;}",
            'print "hel\\|',
            'print "hel\\"|',
            '/* hel|',
            '/* multiline\nhel|',
            '// hel|',
        )
        for fragment in fragments:
            with self.subTest(fragment=fragment):
                c=complete(prefix+fragment)
                self.assertEqual(c["context"], "literal-or-comment")
                self.assertEqual(c["suggestions"], [])

    def test_completion_after_closed_literal_or_comment(self):
        # A closed token is different from an unterminated token. At its
        # right edge, the cursor is back in code, even when the token is
        # invalid for another reason (e.g. too many character literal bytes).
        prefix = "main:function integer()={ hello:integer=1; "
        for fragment in ('print "hello"|', "print 'h'|", "print 'ab'|", "/* hello */|"):
            with self.subTest(fragment=fragment):
                c=complete(prefix+fragment)
                self.assertEqual(c["context"], "expression")
                self.assertIn("hello", [s["name"] for s in c["suggestions"]])

    def test_completion_recovers_after_bad_call(self):
        prefix = ("writechar: function void(c:char);\n"
                  "main:function integer()={ num:integer=4; ch:char='c'; ")
        for broken in ("writechar((ch; ", "writechar(ch; ", "writechar(num[0; "):
            with self.subTest(broken=broken):
                c=complete(prefix+broken+"print |; return 0;}")
                self.assertEqual(c["context"], "expression")
                self.assertIsNone(c["expected_type"])
                self.assertTrue(all(s["rank"] == 0 for s in c["suggestions"]))
                self.assertIn("num", [s["name"] for s in c["suggestions"]])

    def test_completion_recovers_at_statement_keyword(self):
        src = ("writechar: function void(c:char);\n"
               "main:function integer()={ num:integer=4; ch:char='c'; "
               "writechar((ch print |; return 0;}")
        c=complete(src)
        self.assertEqual(c["context"], "expression")
        self.assertIsNone(c["expected_type"])

    def test_completion_recovers_at_declaration_after_bad_call(self):
        prefix = ("f:function void(c:char); "
                  "main:function integer()={ num:integer=1; ch:char='a'; ")
        for broken in ("f(\n", "f((\n", "f(num[\n"):
            with self.subTest(broken=broken):
                c=complete(prefix+broken+"next:integer= nu|; return 0;}")
                self.assertEqual(c["context"], "expression")
                self.assertIsNone(c["expected_type"])
                self.assertEqual([s["name"] for s in c["suggestions"]], ["num"])
                self.assertEqual(c["suggestions"][0]["rank"], 0)

    def test_parser_keeps_declaration_after_unfinished_call(self):
        src = ("f:function void(c:char); "
               "main:function integer()={ f(\n next:integer=1; print next; return 0;}")
        self.assertEqual(codes(src), ["syntax-error"])
        n=next(s for s in symbols(src)["symbols"] if s["name"] == "next")
        self.assertEqual(n["type"], "integer")
        self.assertEqual(len(n["references"]), 1)

    def test_completion_unknown_nested_call_blocks_outer_type(self):
        prefix = ("f:function void(c:char); g:function char(i:integer); "
                  "main:function integer()={ num:integer=1; ch:char='a'; ")
        for inner in ("unknown(", "((unknown))(", "num(", "g(num)("):
            with self.subTest(inner=inner):
                c=complete(prefix+"f("+inner+"|")
                self.assertIsNone(c["expected_type"])
                self.assertTrue(all(s["rank"] == 0 for s in c["suggestions"]))
                self.assertIn("num", [s["name"] for s in c["suggestions"]])

    def test_completion_grouping_and_known_nested_call_still_rank(self):
        prefix = ("f:function void(c:char); g:function char(i:integer); "
                  "main:function integer()={ num:integer=1; ch:char='a'; ")
        self.assertEqual(complete(prefix+"f((|")["expected_type"], "char")
        self.assertEqual(complete(prefix+"f(g(|")["expected_type"], "integer")
        self.assertEqual(complete(prefix+"f(g(num),|")["expected_type"], None)
        c=complete("f:function void(a:integer, b:ch|")
        self.assertEqual([s["name"] for s in c["suggestions"]], ["char"])

    def test_completion_call_result_not_grouped_callee(self):
        src = ("f:function void(c:char); g:function integer(i:integer); "
               "main:function integer()={ g(f)(|")
        c=complete(src)
        self.assertEqual(c["context"], "expression")
        self.assertIsNone(c["expected_type"])

    def test_completion_grouped_callee_after_control_header(self):
        prefix = ("f:function void(c:char); "
                  "main:function integer()={ ch:char='a'; ")
        for control in ("if(true) ", "if((1+2)>0) ", "for(;;) "):
            with self.subTest(control=control):
                c=complete(prefix+control+"((f))(|")
                self.assertEqual(c["expected_type"], "char")

    def test_completion_fresh_call_after_bad_call(self):
        prefix = ("writechar: function void(c:char);\n"
                  "get: function integer(i: integer);\n"
                  "main:function integer()={ num:integer=4; ch:char='c'; ")
        c=complete(prefix+"writechar((ch; get(|")
        self.assertEqual(c["expected_type"], "integer")

    def test_completion_inside_for_header(self):
        # Valid for-header semicolons are not statement boundaries that
        # should destroy the matching for parenthesis.
        prefix = ("check: function boolean(c:char);\n"
                  "main:function integer()={ i:integer=0; ch:char='c'; ")
        c=complete(prefix+"for(i=0; check(|")
        self.assertEqual(c["expected_type"], "char")
        c=complete(prefix+"for(i=0; check(ch); i++) print |; return 0;}")
        self.assertEqual(c["context"], "expression")
        self.assertIsNone(c["expected_type"])

    def test_hover_exact_symbol_not_same_spelling(self):
        src="x:integer=1;\n"+body("{x:boolean=true; print |x;} print x;")
        h=cursor("--hover",src)
        self.assertEqual(h["type"],"boolean")
        self.assertNotEqual(h["scope"],0)
        h=cursor("--hover",src.replace("print |x","print x").replace("} print x","} print |x"))
        self.assertEqual(h["type"],"integer")
        self.assertEqual(h["scope"],0)
        self.assertIsNone(cursor("--hover",body("print |unknown;")))

    def test_completion_grouped_callee(self):
        c=complete("f:function void(c:char); main:function integer()={((f))(|")
        self.assertEqual(c["expected_type"],"char")

    def test_reference_to_array_element_write(self):
        s=symbols(body("a:array[2] integer; a[0]=1; print a[0];"))["symbols"]
        a=next(x for x in s if x["name"]=="a")
        self.assertTrue(a["references"][0]["write"])
        self.assertFalse(a["references"][1]["write"])

    def test_use_before_initialization_summary(self):
        s=symbols(body("a:integer; print a; a=1;"))["symbols"]
        a=next(x for x in s if x["name"]=="a")
        self.assertFalse(a["is_initialized"])
        self.assertTrue(a["has_uninitialized_read"])

    def test_hover_function_signature(self):
        src="f:function char(c:char);\n"+body("print |f('a');")
        self.assertEqual(cursor("--hover",src)["signature"],{"return_type":"char","parameter_types":["char"]})

    def test_invalid_cursor_and_error_exit(self):
        self.assertEqual(run("--complete","",1,2).returncode,2)
        self.assertEqual(run("--hover","",0,1).returncode,2)
        self.assertEqual(run("--check",body("print unknown;")).returncode,1)

if __name__ == "__main__":
    unittest.main()
