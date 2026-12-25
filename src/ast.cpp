#include "bminor/ast.hpp"

#include <algorithm>
#include <utility>

namespace bminor {
namespace {

std::string_view name(NodeKind kind) {
    using N = NodeKind;
    switch (kind) {
        case N::Program: return "Program";
        case N::VariableDecl: return "VariableDecl";
        case N::FunctionDecl: return "FunctionDecl";
        case N::Parameter: return "Parameter";
        case N::ParameterList: return "ParameterList";
        case N::NamedType: return "NamedType";
        case N::ArrayType: return "ArrayType";
        case N::ArrayInitializer: return "ArrayInitializer";
        case N::Block: return "Block";
        case N::IfStmt: return "IfStmt";
        case N::ForStmt: return "ForStmt";
        case N::ReturnStmt: return "ReturnStmt";
        case N::PrintStmt: return "PrintStmt";
        case N::ExprStmt: return "ExprStmt";
        case N::EmptyStmt: return "EmptyStmt";
        case N::Identifier: return "Identifier";
        case N::IntegerLiteral: return "IntegerLiteral";
        case N::StringLiteral: return "StringLiteral";
        case N::CharLiteral: return "CharLiteral";
        case N::BoolLiteral: return "BoolLiteral";
        case N::GroupExpr: return "GroupExpr";
        case N::UnaryExpr: return "UnaryExpr";
        case N::BinaryExpr: return "BinaryExpr";
        case N::AssignmentExpr: return "AssignmentExpr";
        case N::PostfixExpr: return "PostfixExpr";
        case N::CallExpr: return "CallExpr";
        case N::SubscriptExpr: return "SubscriptExpr";
        case N::Error: return "Error";
    }
    return "Unknown";
}

} // namespace

void write_quoted(std::ostream& out, std::string_view text) {
    constexpr std::string_view hex = "0123456789abcdef";
    out << '"';
    for (const unsigned char ch : text) {
        switch (ch) {
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            case '\\': out << "\\\\"; break;
            case '"': out << "\\\""; break;
            default:
                if (ch < 32 || ch > 126) {
                    out << "\\x" << hex[ch >> 4] << hex[ch & 15];
                } else {
                    out << static_cast<char>(ch);
                }
        }
    }
    out << '"';
}

void dump_ast(std::ostream& out, const Source& source, const Ast& ast) {
    std::vector<std::pair<NodeId, std::size_t>> pending{{ast.root, 0}};
    while (!pending.empty()) {
        const auto [id, depth] = pending.back();
        pending.pop_back();
        out << std::string(2 * std::min<std::size_t>(depth, 64), ' ');
        if (depth > 64) out << '[' << depth << "] ";
        if (id == no_node) {
            out << "(absent)\n";
            continue;
        }
        const auto& node = ast.nodes[id];
        out << name(node.kind);
        if (node.token) {
            out << ' ';
            write_quoted(out, source.slice(node.token->span));
        }
        out << " @" << node.span.begin.line << ':' << node.span.begin.column
            << '-' << node.span.end.line << ':' << node.span.end.column
            << " type=" << node.type_annotation.value_or("null");
        if (node.symbol_annotation) out << " symbol=" << *node.symbol_annotation;
        out << '\n';
        for (auto it = node.children.rbegin(); it != node.children.rend(); ++it) {
            pending.emplace_back(*it, depth + 1);
        }
    }
}

} // namespace bminor
