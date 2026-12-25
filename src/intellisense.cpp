#include "bminor/intellisense.hpp"
#include <algorithm>

namespace bminor {
namespace {
using K = TokenKind;

bool word_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}
bool open(K k) { return k == K::LeftParen || k == K::LeftBracket || k == K::LeftBrace; }
bool close(K k) { return k == K::RightParen || k == K::RightBracket || k == K::RightBrace; }
bool paired(K a, K b) {
    return (a == K::LeftParen && b == K::RightParen) ||
           (a == K::LeftBracket && b == K::RightBracket) ||
           (a == K::LeftBrace && b == K::RightBrace);
}
struct Frame {
    K delimiter;
    SymbolId callee{no_id};
    std::size_t argument{};
    bool for_header{};
    bool call_syntax{}; // call-shaped parentheses, even with an unresolved callee
    bool parameter_list{};
};

bool statement_keyword(K k) {
    return k == K::Print || k == K::Return || k == K::If || k == K::Else || k == K::For;
}
bool ends_expression(const std::vector<Token>& tokens, std::size_t i) {
    auto k = tokens[i].kind;
    if (k == K::RightParen) {
        // A control header's closing parenthesis is followed by a statement,
        // not an expression suffix: if (condition) (f)(argument).
        std::size_t depth = 1;
        while (i > 0) {
            --i;
            if (tokens[i].kind == K::RightParen) ++depth;
            else if (tokens[i].kind == K::LeftParen && --depth == 0) {
                if (i > 0 && (tokens[i-1].kind == K::If || tokens[i-1].kind == K::For))
                    return false;
                break;
            }
        }
        return true;
    }
    return k == K::Identifier || k == K::RightBracket ||
           k == K::Integer || k == K::String || k == K::Character ||
           k == K::True || k == K::False || k == K::Increment || k == K::Decrement;
}
}
std::optional<std::size_t> cursor_offset(const Source& source, std::size_t line, std::size_t column) {
    if (!line || !column) return std::nullopt;
    std::size_t l = 1, start = 0;
    while (l < line && start < source.text.size()) {
        char c = source.text[start++];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && start < source.text.size() && source.text[start] == '\n') ++start;
            ++l;
        }
    }
    if (l != line) return std::nullopt;
    auto end = start;
    while (end < source.text.size() && source.text[end] != '\r' && source.text[end] != '\n') ++end;
    if (column-1 > end-start) return std::nullopt;
    return start+column-1;
}
Completion complete(const Source& source, const std::vector<Token>& tokens,
                    const SemanticResult& sem, std::size_t offset) {
    Completion r;
    std::size_t start = offset;
    while (start && word_char(source.text[start-1])) --start;
    r.prefix = source.text.substr(start, offset-start);
    for (const auto& tok : tokens) {
        auto k = tok.kind;
        if (tok.span.begin.offset < offset && offset < tok.span.end.offset &&
            (k == K::Comment || k == K::String || k == K::Character || k == K::Invalid)) {
            r.context = "literal-or-comment";
            return r;
        }
        // A line comment or an unfinished literal/comment is still open at
        // its right edge (EOF or newline). A closed but invalid token, such
        // as a multi-character char literal, does not have this property.
        if (tok.span.end.offset == offset &&
            (tok.unterminated ||
             (k == K::Comment && source.slice(tok.span).substr(0,2) == "//"))) {
            r.context = "literal-or-comment";
            return r;
        }
    }
    std::vector<Token> before;
    for (const auto& tok : tokens)
        if (tok.kind != K::Comment && tok.kind != K::End && tok.span.end.offset <= start)
            before.push_back(tok);
    K prev = before.empty() ? K::End : before.back().kind;
    bool want_type = prev == K::Colon || prev == K::Function;
    // "array [n] <type>" and "array [] <type>".
    if (prev == K::RightBracket) {
        auto i = before.size()-1;
        if (i && before[i-1].kind == K::Integer) --i;
        if (i >= 2 && before[i-1].kind == K::LeftBracket && before[i-2].kind == K::Array)
            want_type = true;
    }
    auto starts = [&r](std::string_view s) { return s.substr(0,r.prefix.size()) == r.prefix; };
    if (want_type) {
        r.context = "type";
        std::vector<std::string> types{"integer","boolean","char","string"};
        if (prev == K::Function) types.push_back("void");
        else types.push_back("array");
        // "function" is valid after a global declaration colon only.
        if (prev == K::Colon && sem.scope_at(start) == 0) {
            // A partially typed parameter list may not have an AST scope yet.
            std::size_t nesting = 0;
            for (const auto& tok : before) {
                if (open(tok.kind)) ++nesting;
                else if (close(tok.kind) && nesting) --nesting;
            }
            if (!nesting) types.push_back("function");
        }
        for (auto& t : types) if (starts(t)) r.suggestions.push_back({t,"type",t,no_id,0});
        return r;
    }
    // Scan delimiter frames to discover the innermost active call. Each comma
    // belongs to the top frame only, so nested calls and array indices work.
    std::vector<Frame> stack;
    for (std::size_t i = 0; i < before.size(); ++i) {
        const auto& tok = before[i];
        if (open(tok.kind)) {
            Frame frame{tok.kind};
            frame.for_header = tok.kind == K::LeftParen && i > 0 && before[i-1].kind == K::For;
            if (tok.kind == K::LeftParen && i) {
                frame.call_syntax = ends_expression(before,i-1);
                // A function header is the one valid occurrence of a
                // declaration colon inside a parameter list.
                frame.parameter_list = i >= 2 && before[i-2].kind == K::Function;
                std::size_t j = i;
                // Unwrap a parenthesized identifier, e.g. ((f))(argument).
                std::size_t groups = 0;
                while (j && before[j-1].kind == K::RightParen) { --j; ++groups; }
                const bool grouped = groups > 0;
                if (j && before[j-1].kind == K::Identifier) {
                    const auto& callee = before[j-1];
                    std::size_t left = j-1;
                    while (groups && left && before[left-1].kind == K::LeftParen) { --left; --groups; }
                    // g(f)(...) is a call on the result of g(f), not f(...).
                    if (!groups && !(grouped && left && ends_expression(before,left-1))) {
                        auto sym = sem.symbol_at(callee.span.begin.offset);
                        if (sym == no_id) sym = sem.lookup(sem.scope_at(callee.span.begin.offset),
                                    source.slice(callee.span), callee.span.begin.offset);
                        if (sym != no_id && sem.symbols[sym].kind == SymbolKind::Function) frame.callee = sym;
                    }
                }
            }
            stack.push_back(frame);
        } else if (close(tok.kind)) {
            // Recover from unmatched delimiters without losing enclosing scopes.
            while (!stack.empty() && !paired(stack.back().delimiter,tok.kind)) stack.pop_back();
            if (!stack.empty()) stack.pop_back();
        } else if (tok.kind == K::Comma && !stack.empty()) {
            ++stack.back().argument;
        } else if (tok.kind == K::Semicolon || statement_keyword(tok.kind) ||
                   (tok.kind == K::Colon && i && before[i-1].kind == K::Identifier &&
                    (stack.empty() || !stack.back().parameter_list))) {
            // Recover at a statement boundary, including non-call grouping
            // and subscript frames that may sit above an unfinished call.
            // A declaration colon also starts a new statement outside a
            // function parameter list. A semicolon inside a for header
            // preserves that header itself.
            while (!stack.empty() && stack.back().delimiter != K::LeftBrace &&
                   !(tok.kind == K::Semicolon && stack.back().for_header)) {
                stack.pop_back();
            }
        }
    }
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (it->delimiter == K::LeftBrace || it->delimiter == K::LeftBracket) break;
        // Grouping parentheses are transparent, but an unresolved or
        // non-callable inner callee must not borrow the outer signature.
        if (it->callee == no_id) {
            if (it->call_syntax || it->parameter_list) break;
            continue;
        }
        const auto& params = sem.symbols[it->callee].type.parameters;
        r.context = "argument";
        if (it->argument < params.size() && known(params[it->argument])) r.expected = params[it->argument];
        break;
    }
    // Use real lexical scope and declaration order, not a textual symbol scan.
    for (auto sym : sem.visible(sem.scope_at(start),start)) {
        const auto& s = sem.symbols[sym];
        if (!starts(s.name)) continue;
        int rank = 0;
        if (r.expected) {
            Type value = s.kind == SymbolKind::Function ? *s.type.element : s.type;
            // Compatible results come first. Other symbols remain available because
            // an argument may start a larger expression (e.g. arr[i] or n>0).
            rank = known(value) && accepts_argument(*r.expected,value) ? 0 : 1;
        }
        r.suggestions.push_back({s.name,std::string(symbol_kind(s.kind)),s.type.str(),sym,rank});
    }
    std::stable_sort(r.suggestions.begin(),r.suggestions.end(),[](const auto& a, const auto& b) {
        return a.rank != b.rank ? a.rank < b.rank : a.name < b.name;
    });
    return r;
}
} // namespace bminor
