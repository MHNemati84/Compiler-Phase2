#pragma once

#include "bminor/source.hpp"

#include <limits>
#include <optional>
#include <ostream>

namespace bminor {

enum class NodeKind {
    Program, VariableDecl, FunctionDecl, Parameter, ParameterList,
    NamedType, ArrayType, ArrayInitializer, Block, IfStmt, ForStmt,
    ReturnStmt, PrintStmt, ExprStmt, EmptyStmt,
    Identifier, IntegerLiteral, StringLiteral, CharLiteral, BoolLiteral,
    GroupExpr, UnaryExpr, BinaryExpr, AssignmentExpr, PostfixExpr,
    CallExpr, SubscriptExpr, Error
};

using NodeId = std::size_t;
inline constexpr NodeId no_node = std::numeric_limits<NodeId>::max();

struct Node {
    NodeKind kind;
    Span span;
    // Name, literal, named type, or operator token. Offsets refer to the source.
    std::optional<Token> token;
    // Optional children use no_node in their respective slots.
    std::vector<NodeId> children;
    std::optional<std::string> type_annotation;
    bool incomplete{}; // recovered block with missing closing brace
    std::optional<std::size_t> symbol_annotation{}; // resolved symbol ID, Phase 2
};

struct Ast {
    std::vector<Node> nodes;
    NodeId root{no_node};
};

struct ParseResult {
    Ast ast;
    std::vector<Diagnostic> diagnostics;
};

// Expects the token stream returned by lex(), including EOF.
ParseResult parse(const std::vector<Token>& tokens);
void dump_ast(std::ostream& out, const Source& source, const Ast& ast);
void write_quoted(std::ostream& out, std::string_view text);

} // namespace bminor
