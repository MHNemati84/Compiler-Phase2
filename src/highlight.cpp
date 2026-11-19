#include "bminor/highlight.hpp"

#include <unordered_set>

namespace bminor {
namespace {

using K = TokenKind;
using N = NodeKind;

enum class Style {
    Plain, Keyword, Type, Function, Integer, Text, Boolean, Operator, Comment, Error
};

Style base_style(K kind) {
    switch (kind) {
        case K::Array: case K::BooleanType: case K::CharType: case K::IntegerType:
        case K::StringType: case K::Void: return Style::Type;
        case K::Else: case K::For: case K::Function: case K::If: case K::Print:
        case K::Return: case K::While: return Style::Keyword;
        case K::True: case K::False: return Style::Boolean;
        case K::Integer: return Style::Integer;
        case K::Character: case K::String: return Style::Text;
        case K::Comment: return Style::Comment;
        case K::Invalid: return Style::Error;
        case K::Assign: case K::Plus: case K::Minus: case K::Star: case K::Slash:
        case K::Percent: case K::Caret: case K::Bang: case K::Increment: case K::Decrement:
        case K::Equal: case K::NotEqual: case K::Less: case K::LessEqual:
        case K::Greater: case K::GreaterEqual: case K::And: case K::Or:
            return Style::Operator;
        default: return Style::Plain;
    }
}

std::unordered_set<std::size_t> function_offsets(const Ast& ast) {
    std::unordered_set<std::size_t> offsets;
    std::vector<NodeId> pending{ast.root};
    while (!pending.empty()) {
        const auto id = pending.back();
        pending.pop_back();
        if (id == no_node) continue;
        const auto& node = ast.nodes[id];
        if (node.kind == N::FunctionDecl) {
            offsets.insert(node.token->span.begin.offset);
        } else if (node.kind == N::CallExpr) {
            auto callee = node.children.front();
            while (ast.nodes[callee].kind == N::GroupExpr) {
                callee = ast.nodes[callee].children.front();
            }
            const auto& target = ast.nodes[callee];
            if (target.kind == N::Identifier) {
                offsets.insert(target.token->span.begin.offset);
            }
        }
        pending.insert(pending.end(), node.children.begin(), node.children.end());
    }
    return offsets;
}

struct Palette {
    std::string_view css_class;
    std::string_view ansi;
};

Palette palette(Style style) {
    switch (style) {
        case Style::Keyword: return {"kw", "\033[1;34m"};
        case Style::Type: return {"type", "\033[36m"};
        case Style::Function: return {"fn", "\033[33m"};
        case Style::Integer: return {"num", "\033[38;5;208m"};
        case Style::Text: return {"text", "\033[32m"};
        case Style::Boolean: return {"bool", "\033[38;5;208m"};
        case Style::Operator: return {"op", "\033[37m"};
        case Style::Comment: return {"comment", "\033[2;3;37m"};
        case Style::Error: return {"err", "\033[4;31m"};
        case Style::Plain: return {"", ""};
    }
    return {"", ""};
}

void html_escape(std::ostream& out, std::string_view text) {
    for (char ch : text) {
        switch (ch) {
            case '&': out << "&amp;"; break;
            case '<': out << "&lt;"; break;
            case '>': out << "&gt;"; break;
            case '"': out << "&quot;"; break;
            case '\'': out << "&#39;"; break;
            case '\r': out << "&#13;"; break;
            default: out.put(ch);
        }
    }
}

void fragment(std::ostream& out, std::string_view text, Style style, Format format) {
    const auto colors = palette(style);
    const bool styled = style != Style::Plain;
    if (format == Format::Html) {
        if (styled) out << "<span class=\"" << colors.css_class << "\">";
        html_escape(out, text);
        if (styled) out << "</span>";
    } else {
        if (styled) out << colors.ansi;
        out << text;
        if (styled) out << "\033[0m";
    }
}

void html_header(std::ostream& out, const Source& source) {
    out << "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>";
    html_escape(out, source.filename);
    out << R"HTML(</title>
<style>
body { margin: 0; padding: 1rem; background: #171b24; color: #edf0f5; }
pre { margin: 0; overflow: auto; tab-size: 4; }
code { font: 0.95rem/1.6 ui-monospace, Consolas, monospace; }
.kw { color: #91b8ff; font-weight: bold; }
.type { color: #74d9dd; }
.fn { color: #f4d478; }
.num, .bool { color: #ffb36f; }
.text { color: #b4d897; }
.op { color: #c9cdd7; }
.comment { color: #a2a9b6; font-style: italic; }
.err { color: #ff9090; text-decoration: underline; }
</style>
</head>
<body>
<pre><code>)HTML";
}

} // namespace

void highlight(std::ostream& out, const Source& source, const std::vector<Token>& tokens,
               const Ast& ast, const std::vector<Diagnostic>& diagnostics, Format format) {
    const auto functions = function_offsets(ast);
    std::unordered_set<std::size_t> errors;
    for (const auto& diagnostic : diagnostics) {
        if (diagnostic.span.begin.offset < diagnostic.span.end.offset) {
            errors.insert(diagnostic.span.begin.offset);
        }
    }

    if (format == Format::Html) html_header(out, source);
    std::size_t offset = 0;
    const std::string_view text = source.text;
    for (const auto& token : tokens) {
        if (token.kind == K::End) break;
        const auto begin = token.span.begin.offset;
        fragment(out, text.substr(offset, begin - offset), Style::Plain, format);
        auto style = base_style(token.kind);
        if (token.kind == K::Identifier && functions.count(begin)) style = Style::Function;
        if (errors.count(begin)) style = Style::Error;
        fragment(out, source.slice(token.span), style, format);
        offset = token.span.end.offset;
    }
    fragment(out, text.substr(offset), Style::Plain, format);
    if (format == Format::Html) out << "</code></pre>\n</body>\n</html>\n";
}

} // namespace bminor
