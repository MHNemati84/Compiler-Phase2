#include "bminor/semantic.hpp"
#include <algorithm>
#include <charconv>
#include <unordered_set>

namespace bminor {
namespace {
using N = NodeKind;
using K = TokenKind;
using T = TypeKind;
using S = SymbolKind;
using Severity = Diagnostic::Severity;
using InitSet = std::unordered_set<SymbolId>;

InitSet intersection(const InitSet& a, const InitSet& b) {
    InitSet r;
    for (auto i : a) if (b.count(i)) r.insert(i);
    return r;
}

class Analyzer {
    const Source& source_;
    Ast& ast_;
    SemanticResult result_;
    ScopeId scope_{0};
    Type return_type_{T::Void};
    InitSet initialized_;
    std::size_t depth_{};
    std::unordered_map<NodeId, Type> declared_types_;

    const Node& n(NodeId id) const { return ast_.nodes[id]; }
    Span loc(NodeId id) const { return n(id).token ? n(id).token->span : n(id).span; }
    std::string name(NodeId id) const { return std::string(source_.slice(loc(id))); }
    Type annotate(NodeId id, Type t) {
        ast_.nodes[id].type_annotation = t.str();
        return t;
    }
    void report(std::string code, Span span, std::string msg, Severity severity = Severity::Error) {
        result_.diagnostics.push_back({Diagnostic::Phase::Semantic, span, std::move(msg), severity, std::move(code)});
    }
    void error(std::string code, NodeId id, std::string msg) {
        report(std::move(code), loc(id), std::move(msg));
    }
    ScopeId new_scope(std::string kind, Span span, bool open = false) {
        auto id = result_.scopes.size();
        result_.scopes.push_back({scope_, std::move(kind), span, {}, {}, {}, open});
        result_.scopes[scope_].children.push_back(id);
        return id;
    }
    bool open_block(NodeId id) const {
        return n(id).incomplete;
    }
    Type type(NodeId id) {
        auto it = declared_types_.find(id);
        if (it != declared_types_.end()) return it->second;
        auto t = parse_type(id);
        declared_types_.emplace(id, t);
        return t;
    }
    Type parse_type(NodeId id) {
        const auto& node = n(id);
        if (node.kind == N::ArrayType) {
            Type t(T::Array);
            if (node.children[0] != no_node) {
                auto size = node.children[0];
                annotate(size, Type(T::Integer));
                auto text = source_.slice(n(size).span);
                std::size_t v{};
                auto parsed = std::from_chars(text.data(), text.data()+text.size(), v);
                if (parsed.ec != std::errc{} || v == 0 || v > 9223372036854775807ULL) {
                    error("invalid-array-size", size, "array size must be a positive representable integer");
                    type(node.children[1]);
                    return annotate(id, Type{});
                }
                t.size = v;
            }
            t.element = std::make_shared<Type>(type(node.children[1]));
            return annotate(id, t);
        }
        T k = T::Unknown;
        switch (node.token->kind) {
            case K::IntegerType: k = T::Integer; break;
            case K::BooleanType: k = T::Boolean; break;
            case K::CharType: k = T::Char; break;
            case K::StringType: k = T::String; break;
            case K::Void: k = T::Void; break;
            default: break;
        }
        return annotate(id, Type(k));
    }
    Type function_type(NodeId id) {
        const auto& c = n(id).children;
        Type t(T::Function);
        t.element = std::make_shared<Type>(type(c[0]));
        for (auto p : n(c[1]).children) {
            auto pt = type(n(p).children[0]);
            annotate(p, pt);
            t.parameters.push_back(pt);
        }
        return annotate(id, t);
    }
    SymbolId declare(NodeId id, S kind, Type t, bool defined = true) {
        std::string text = name(id);
        auto& current = result_.scopes[scope_];
        auto found = current.names.find(text);
        if (found != current.names.end()) {
            auto idx = found->second;
            auto& prev = result_.symbols[idx];
            if (kind == S::Function && prev.kind == S::Function) {
                if (known(t) && known(prev.type) && !same_type(t, prev.type)) {
                    error("conflicting-signature", id, "conflicting signature for '" + text +
                          "': expected " + prev.type.str() + ", got " + t.str());
                    return no_id;
                }
                if (defined && prev.has_definition) {
                    error("duplicate-declaration", id, "duplicate definition of function '" + text + "'");
                    return no_id;
                }
                prev.has_definition |= defined;
                prev.declarations.push_back(loc(id));
                result_.bindings[id] = idx;
                ast_.nodes[id].symbol_annotation = idx;
                return idx;
            }
            error("duplicate-declaration", id, "duplicate declaration of '" + text + "' in the same scope");
            return no_id;
        }
        if (current.parent != no_id &&
            result_.lookup(current.parent, text, loc(id).begin.offset) != no_id)
            report("shadowing", loc(id), "'" + text + "' shadows an outer declaration", Severity::Warning);
        SymbolId sym = result_.symbols.size();
        bool init = kind != S::Variable || t.kind == T::Array || scope_ == 0;
        result_.symbols.push_back({text, kind, std::move(t), scope_, loc(id), {loc(id)}, {}, init, false, defined});
        current.names.emplace(text, sym);
        current.symbols.push_back(sym);
        result_.bindings[id] = sym;
        ast_.nodes[id].symbol_annotation = sym;
        if (init) initialized_.insert(sym);
        return sym;
    }
    bool match(NodeId id, const Type& expected, const Type& got, std::string code, std::string context,
               bool argument = false) {
        if (!known(expected) || !known(got)) return false;
        if (argument ? accepts_argument(expected, got) : same_type(expected, got)) return true;
        error(std::move(code), id, context + ": expected " + expected.str() + ", got " + got.str());
        return false;
    }
    SymbolId resolve(NodeId id, bool read, bool write) {
        auto text = name(id);
        auto sym = result_.lookup(scope_, text, loc(id).begin.offset);
        if (sym == no_id) {
            error("undefined-symbol", id, "undefined symbol '" + text + "' (not declared before use)");
            return sym;
        }
        auto& s = result_.symbols[sym];
        s.references.push_back({loc(id), read, write});
        result_.bindings[id] = sym;
        ast_.nodes[id].symbol_annotation = sym;
        if (read) {
            s.is_used = true;
            if (s.kind == S::Variable && !initialized_.count(sym)) {
                s.has_uninitialized_read = true;
                report("uninitialized-read", loc(id), "'" + text + "' may be used before initialization", Severity::Warning);
            }
        }
        return sym;
    }
    NodeId ungroup(NodeId id) const {
        while (n(id).kind == N::GroupExpr) id = n(id).children[0];
        return id;
    }
    bool lvalue(NodeId id) const {
        id = ungroup(id);
        if (n(id).kind == N::SubscriptExpr) return lvalue(n(id).children[0]);
        if (n(id).kind != N::Identifier) return false;
        auto it = result_.bindings.find(id);
        return it != result_.bindings.end() && result_.symbols[it->second].kind != S::Function;
    }
    void mark_assigned(NodeId id) {
        id = ungroup(id);
        if (n(id).kind != N::Identifier) return;
        auto it = result_.bindings.find(id);
        if (it != result_.bindings.end()) {
            initialized_.insert(it->second);
            result_.symbols[it->second].is_initialized = true;
        }
    }
    // A write-only target does not count as a read; array bases and indices must be evaluated.
    Type expr(NodeId id, bool read = true, bool write = false) {
        if (id == no_node) return Type{};
        if (depth_ >= 1024) {
            error("semantic-depth", id, "maximum semantic expression nesting exceeded");
            return annotate(id, Type{});
        }
        ++depth_;
        auto t = expression(id, read, write);
        --depth_;
        return annotate(id, t);
    }
    Type expression(NodeId id, bool read, bool write) {
        const auto& node = n(id);
        const auto& c = node.children;
        switch (node.kind) {
            case N::Error: return Type{};
            case N::IntegerLiteral: {
                auto s = source_.slice(node.span);
                unsigned long long v{};
                auto r = std::from_chars(s.data(), s.data()+s.size(), v);
                if (r.ec != std::errc{} || v > 9223372036854775807ULL) {
                    error("integer-range", id, "integer literal exceeds signed 64-bit range");
                    return Type{};
                }
                return Type(T::Integer);
            }
            case N::BoolLiteral: return Type(T::Boolean);
            case N::CharLiteral: return Type(T::Char);
            case N::StringLiteral: return Type(T::String);
            case N::Identifier: {
                auto sym = resolve(id, read, write);
                return sym == no_id ? Type{} : result_.symbols[sym].type;
            }
            case N::GroupExpr: return expr(c[0], read, write);
            case N::UnaryExpr: {
                auto k = node.token->kind;
                // The most negative signed integer is representable only with its sign.
                if (k == K::Minus && n(c[0]).kind == N::IntegerLiteral &&
                    source_.slice(n(c[0]).span) == "9223372036854775808") {
                    annotate(c[0], Type(T::Integer));
                    return Type(T::Integer);
                }
                auto wanted = Type(k == K::Bang ? T::Boolean : T::Integer);
                auto got = expr(c[0]);
                return match(id, wanted, got, "operator-type", "invalid unary operand") ? wanted : Type{};
            }
            case N::PostfixExpr: {
                auto t = expr(c[0], true, true);
                bool ok = match(id, Type(T::Integer), t, "operator-type", "postfix operator requires integer");
                if (known(t) && !lvalue(c[0])) {
                    error("invalid-lvalue", id, "postfix operator requires an assignable variable or array element");
                    ok = false;
                }
                if (ok) mark_assigned(c[0]);
                return ok ? t : Type{};
            }
            case N::AssignmentExpr: {
                auto a = expr(c[0], false, true);
                auto b = expr(c[1]);
                if (!known(a)) return Type{};
                if (!lvalue(c[0]) || !scalar(a)) {
                    error("invalid-lvalue", c[0], "assignment requires a scalar variable or array element");
                    return Type{};
                }
                if (match(id, a, b, "assignment-type", "type mismatch in assignment")) {
                    mark_assigned(c[0]);
                    return a;
                }
                return Type{};
            }
            case N::BinaryExpr: {
                auto a = expr(c[0]);
                auto op = node.token->kind;
                auto before = initialized_;
                auto b = expr(c[1]);
                if (op == K::And || op == K::Or) initialized_ = intersection(before, initialized_);
                if (!known(a) || !known(b)) return Type{};
                bool equality = op == K::Equal || op == K::NotEqual;
                bool logical = op == K::And || op == K::Or;
                bool order = op == K::Less || op == K::LessEqual || op == K::Greater || op == K::GreaterEqual;
                T k = logical ? T::Boolean : T::Integer;
                bool ok = equality ? scalar(a) && same_type(a, b) : a.kind == k && b.kind == k;
                if (!ok) {
                    error("operator-type", id, "operator '" + name(id) + "' cannot combine " + a.str() + " and " + b.str());
                    return Type{};
                }
                return Type(equality || logical || order ? T::Boolean : T::Integer);
            }
            case N::SubscriptExpr: {
                auto a = expr(c[0], true, write);
                auto i = expr(c[1]);
                bool valid = match(c[1], Type(T::Integer), i, "index-type", "array index");
                if (known(a) && a.kind != T::Array) error("not-array", c[0], "subscript requires an array, got " + a.str());
                return a.kind == T::Array && valid ? *a.element : Type{};
            }
            case N::CallExpr: {
                auto f = expr(c[0]);
                bool ok = known(f) && f.kind == T::Function;
                if (known(f) && !ok) error("not-callable", c[0], "cannot call a value of type " + f.str());
                if (ok && f.parameters.size() != c.size()-1) {
                    error("argument-count", id, "wrong number of arguments: expected " +
                          std::to_string(f.parameters.size()) + ", got " + std::to_string(c.size()-1));
                    ok = false;
                }
                for (std::size_t i = 1; i < c.size(); ++i) {
                    auto a = expr(c[i]);
                    if (f.kind == T::Function && i <= f.parameters.size()) {
                        if (!match(c[i], f.parameters[i-1], a, "argument-type",
                                   "argument " + std::to_string(i), true)) ok = false;
                    }
                }
                return ok ? *f.element : Type{};
            }
            default: return Type{};
        }
    }
    bool constant(NodeId id) const {
        // Iterative to handle long operator chains without another recursion limit.
        std::vector<NodeId> stack{id};
        while (!stack.empty()) {
            auto i = stack.back(); stack.pop_back();
            const auto& x = n(i);
            switch (x.kind) {
                case N::IntegerLiteral: case N::BoolLiteral: case N::StringLiteral: case N::CharLiteral: break;
                case N::ArrayInitializer: case N::GroupExpr: case N::UnaryExpr: case N::BinaryExpr:
                    stack.insert(stack.end(), x.children.begin(), x.children.end()); break;
                default: return false;
            }
        }
        return true;
    }
    bool initializer(NodeId id, const Type& t) {
        if (n(id).kind != N::ArrayInitializer) {
            auto a = expr(id);
            if (t.kind == T::Array) {
                if (known(a)) error("array-initializer", id, "array initialization requires a brace initializer");
                return false;
            }
            return match(id, t, a, "initializer-type", "type mismatch in initialization");
        }
        bool ok = t.kind == T::Array && known(t);
        if (known(t) && t.kind != T::Array)
            error("array-initializer", id, "unexpected brace initializer for " + t.str());
        if (t.kind == T::Array && t.size && n(id).children.size() != *t.size) {
            error("array-size-mismatch", id, "array initializer expects " + std::to_string(*t.size) +
                " elements, got " + std::to_string(n(id).children.size()));
            ok = false;
        }
        for (auto c : n(id).children) {
            if (!initializer(c, t.kind == T::Array ? *t.element : Type{})) ok = false;
        }
        annotate(id, ok ? t : Type{});
        return ok;
    }
    void variable(NodeId id, bool global) {
        const auto& c = n(id).children;
        SymbolId sym = no_id;
        Type t;
        if (global) {
            auto it = result_.bindings.find(id);
            if (it != result_.bindings.end()) {
                sym = it->second;
                t = result_.symbols[sym].type;
            } else t = type(c[0]);
        } else {
            t = type(c[0]);
            annotate(id,t);
            sym = declare(id, S::Variable, t);
        }
        if (c[1] != no_node) {
            bool ok = initializer(c[1], t);
            if (global && ok && !constant(c[1])) {
                error("global-initializer", c[1], "global initializer must be a constant expression");
                ok = false;
            }
            if (ok && sym != no_id) {
                initialized_.insert(sym);
                result_.symbols[sym].is_initialized = true;
            }
        }
    }
    void block(NodeId id, bool own_scope = true) {
        auto old = scope_;
        if (own_scope) scope_ = new_scope("block", n(id).span, open_block(id));
        for (auto child : n(id).children) statement(child);
        if (own_scope) {
            for (auto sym : result_.scopes[scope_].symbols) initialized_.erase(sym);
            scope_ = old;
        }
    }
    void statement(NodeId id) {
        if (id == no_node) return;
        const auto& c = n(id).children;
        switch (n(id).kind) {
            case N::VariableDecl: variable(id, false); break;
            case N::Block: block(id); break;
            case N::ExprStmt: expr(c[0]); break;
            case N::IfStmt: {
                match(c[0], Type(T::Boolean), expr(c[0]), "condition-type", "if condition");
                auto base = initialized_;
                statement(c[1]);
                auto yes = initialized_;
                initialized_ = base;
                statement(c[2]);
                initialized_ = intersection(yes, initialized_);
                break;
            }
            case N::ForStmt: {
                expr(c[0]);
                if (c[1] != no_node)
                    match(c[1], Type(T::Boolean), expr(c[1]), "condition-type", "for condition");
                auto base = initialized_;
                statement(c[3]);
                expr(c[2]);
                initialized_ = base; // loop may execute zero times
                break;
            }
            case N::ReturnStmt: {
                auto got = c[0] == no_node ? Type(T::Void) : expr(c[0]);
                if (c[0] != no_node && got.kind == T::Void && return_type_.kind == T::Void)
                    error("return-type", id, "void function must return without a value");
                else match(c[0] == no_node ? id : c[0], return_type_, got, "return-type", "return type mismatch");
                break;
            }
            case N::PrintStmt:
                for (auto v : c) {
                    auto t = expr(v);
                    if (known(t) && !scalar(t)) error("print-type", v, "cannot print value of type " + t.str());
                }
                break;
            default: break;
        }
    }
    void function(NodeId id) {
        const auto& c = n(id).children;
        auto saved = initialized_;
        auto old = scope_;
        // The outermost body block shares the function scope with its parameters.
        scope_ = new_scope(c[2] == no_node ? "prototype" : "function",
                           {n(c[1]).span.begin, n(id).span.end}, c[2] != no_node && open_block(c[2]));
        return_type_ = type(c[0]);
        for (auto p : n(c[1]).children)
            declare(p, S::Parameter, type(n(p).children[0]));
        if (c[2] != no_node) block(c[2], false);
        initialized_ = std::move(saved);
        scope_ = old;
    }
public:
    Analyzer(const Source& source, Ast& ast) : source_(source), ast_(ast) {}
    SemanticResult run() {
        result_.scopes.push_back({no_id, "global", {{0,1,1},n(ast_.root).span.end}, {}, {}, {}, true});
        // Pass 1: register file-scope declarations and validate prototypes.
        for (auto id : n(ast_.root).children) {
            const auto& node = n(id);
            if (node.kind == N::VariableDecl) {
                auto t = type(node.children[0]);
                annotate(id, t);
                declare(id, S::Variable, t);
            } else if (node.kind == N::FunctionDecl) {
                declare(id, S::Function, function_type(id), node.children[2] != no_node);
            }
        }
        // Pass 2: resolve references with declaration-order visibility and check expressions.
        for (auto id : n(ast_.root).children) {
            if (n(id).kind == N::VariableDecl) variable(id, true);
            else if (n(id).kind == N::FunctionDecl) function(id);
        }
        for (auto& s : result_.symbols) {
            // A later assignment must not conceal an earlier use-before-initialization.
            if (s.has_uninitialized_read) s.is_initialized = false;
            std::stable_sort(s.references.begin(), s.references.end(), [](const auto& a, const auto& b) {
                return a.span.begin.offset < b.span.begin.offset;
            });
            if (s.kind == S::Variable && !s.is_used) {
                report("unused-variable", s.definition_loc, "variable '" + s.name + "' is never read", Severity::Info);
            }
        }
        return std::move(result_);
    }
};
}
SemanticResult analyze(const Source& source, Ast& ast) { return Analyzer(source, ast).run(); }
} // namespace bminor
