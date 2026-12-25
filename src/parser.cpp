#include "bminor/ast.hpp"

#include <utility>

namespace bminor {
namespace {

using K = TokenKind;
using N = NodeKind;

struct ParseFailure {
    Span span;
};

struct Binding {
    int precedence;
    bool right_associative;
};

Binding binding(K kind) {
    switch (kind) {
        case K::Assign: return {1, true};
        case K::Or: return {2, false};
        case K::And: return {3, false};
        case K::Equal: case K::NotEqual:
        case K::Less: case K::LessEqual: case K::Greater: case K::GreaterEqual:
            return {4, false};
        case K::Plus: case K::Minus: return {5, false};
        case K::Star: case K::Slash: case K::Percent: return {6, false};
        case K::Caret: return {7, true};
        default: return {0, false};
    }
}

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens) {
        for (const auto& token : tokens) {
            if (token.kind != K::Comment) tokens_.push_back(token);
        }
    }

    ParseResult run() {
        const Position start = current().span.begin;
        std::vector<NodeId> declarations;
        while (!at(K::End)) {
            const auto first = index_;
            try {
                declarations.push_back(declaration(true));
            } catch (const ParseFailure& failure) {
                recover(first, false);
                declarations.push_back(error_node(first, failure));
            }
        }
        result_.ast.root = node(N::Program, {start, current().span.end},
                                std::nullopt, std::move(declarations));
        return std::move(result_);
    }

private:
    std::vector<Token> tokens_;
    std::size_t index_{};
    std::size_t depth_{};
    ParseResult result_;

    class Depth {
    public:
        explicit Depth(Parser& parser) : parser_(parser) {
            if (parser_.depth_ >= 512) parser_.fail("maximum syntactic nesting exceeded");
            ++parser_.depth_;
        }
        ~Depth() { --parser_.depth_; }
    private:
        Parser& parser_;
    };

    const Token& current() const { return tokens_[index_]; }
    bool at(K kind) const { return current().kind == kind; }
    bool next_is(K kind) const { return index_ + 1 < tokens_.size() && tokens_[index_ + 1].kind == kind; }
    Token take() { return tokens_[index_++]; }

    bool match(K kind) {
        if (!at(kind)) return false;
        take();
        return true;
    }

    [[noreturn]] void fail(std::string message) {
        const Span span = current().span;
        if (!at(K::Invalid)) {
            result_.diagnostics.push_back({Diagnostic::Phase::Syntax, span, std::move(message)});
        }
        throw ParseFailure{span};
    }

    Token expect(K kind) {
        if (at(kind)) return take();
        fail("expected " + std::string(token_name(kind)) +
             ", found " + std::string(token_name(current().kind)));
    }

    NodeId node(N kind, Span span, std::optional<Token> token = std::nullopt,
                std::vector<NodeId> children = {}) {
        const NodeId id = result_.ast.nodes.size();
        result_.ast.nodes.push_back({kind, span, token, std::move(children), std::nullopt});
        return id;
    }

    Span span(NodeId id) const { return result_.ast.nodes[id].span; }
    Position previous_end() const { return tokens_[index_ - 1].span.end; }

    NodeId finished(N kind, Position start, std::optional<Token> token,
                    std::vector<NodeId> children) {
        return node(kind, {start, previous_end()}, token, std::move(children));
    }

    bool declaration_start() const { return at(K::Identifier) && next_is(K::Colon); }

    bool statement_boundary() const {
        switch (current().kind) {
            case K::If: case K::For: case K::Return: case K::Print: case K::LeftBrace:
                return true;
            default: return declaration_start();
        }
    }

    void recover(std::size_t first, bool in_block) {
        std::size_t brace_depth = 0;
        // Account for braces already consumed by the failed production.
        for (auto i = first; i < index_; ++i) {
            if (tokens_[i].kind == K::LeftBrace) ++brace_depth;
            if (tokens_[i].kind == K::RightBrace && brace_depth > 0) --brace_depth;
        }
        while (!at(K::End)) {
            if (brace_depth == 0) {
                if (at(K::RightBrace)) {
                    if (!in_block) take();
                    return;
                }
                if (match(K::Semicolon)) return;
                if (index_ > first && (in_block ? statement_boundary() : declaration_start())) {
                    return;
                }
            }
            if (match(K::LeftBrace)) {
                ++brace_depth;
            } else if (match(K::RightBrace)) {
                if (--brace_depth == 0) return;
            } else {
                take();
            }
        }
    }

    NodeId error_node(std::size_t first, const ParseFailure& failure) {
        Span skipped{tokens_[first].span.begin, failure.span.end};
        if (index_ > first) skipped.end = previous_end();
        return node(N::Error, skipped);
    }

    NodeId atomic_type(bool allow_void = false) {
        switch (current().kind) {
            case K::BooleanType: case K::CharType: case K::IntegerType: case K::StringType:
                break;
            case K::Void:
                if (allow_void) break;
                [[fallthrough]];
            default: fail(allow_void ? "expected a function return type" : "expected a value type");
        }
        const auto token = take();
        return node(N::NamedType, token.span, token);
    }

    NodeId value_type(bool parameter) {
        Depth depth(*this);
        if (!at(K::Array)) return atomic_type();
        const Token array = take();
        expect(K::LeftBracket);
        NodeId size = no_node;
        if (!parameter || !at(K::RightBracket)) {
            const Token literal = expect(K::Integer);
            size = node(N::IntegerLiteral, literal.span, literal);
        }
        expect(K::RightBracket);
        const NodeId element = value_type(parameter);
        return finished(N::ArrayType, array.span.begin, array, {size, element});
    }

    NodeId parameters() {
        const Token open = expect(K::LeftParen);
        std::vector<NodeId> list;
        if (!at(K::RightParen)) {
            do {
                const Token name = expect(K::Identifier);
                expect(K::Colon);
                const NodeId type = value_type(true);
                list.push_back(finished(N::Parameter, name.span.begin, name, {type}));
            } while (match(K::Comma));
        }
        expect(K::RightParen);
        return finished(N::ParameterList, open.span.begin, std::nullopt, std::move(list));
    }

    NodeId initializer() {
        Depth depth(*this);
        if (!at(K::LeftBrace)) return expression();
        const Token open = take();
        std::vector<NodeId> values;
        do {
            values.push_back(initializer());
        } while (match(K::Comma));
        expect(K::RightBrace);
        return finished(N::ArrayInitializer, open.span.begin, std::nullopt, std::move(values));
    }

    NodeId declaration(bool global) {
        const Token name = expect(K::Identifier);
        expect(K::Colon);
        if (at(K::Function)) {
            if (!global) fail("function declarations are only allowed at file scope");
            take();
            const NodeId type = atomic_type(true);
            const NodeId params = parameters();
            NodeId body = no_node;
            if (match(K::Assign)) {
                body = block();
            } else {
                expect(K::Semicolon);
            }
            if (body != no_node && result_.ast.nodes[body].incomplete)
                return node(N::FunctionDecl, {name.span.begin, span(body).end}, name, {type, params, body});
            return finished(N::FunctionDecl, name.span.begin, name, {type, params, body});
        }

        const bool is_array = at(K::Array);
        const NodeId type = value_type(false);
        NodeId value = no_node;
        if (match(K::Assign)) value = is_array ? initializer() : expression();
        expect(K::Semicolon);
        return finished(N::VariableDecl, name.span.begin, name, {type, value});
    }

    NodeId block() {
        const Token open = expect(K::LeftBrace);
        std::vector<NodeId> statements;
        while (!at(K::End) && !at(K::RightBrace)) {
            const auto first = index_;
            try {
                statements.push_back(declaration_start() ? declaration(false) : statement());
            } catch (const ParseFailure& failure) {
                recover(first, true);
                statements.push_back(error_node(first, failure));
            }
        }
        if (at(K::End)) {
            result_.diagnostics.push_back({Diagnostic::Phase::Syntax, current().span,
                                           "expected }, found EOF"});
            auto id = node(N::Block, {open.span.begin, current().span.end},
                           std::nullopt, std::move(statements));
            result_.ast.nodes[id].incomplete = true;
            return id;
        }
        take();
        return finished(N::Block, open.span.begin, std::nullopt, std::move(statements));
    }

    NodeId optional_expression(K terminator) {
        return at(terminator) ? no_node : expression();
    }

    NodeId statement() {
        Depth depth(*this);
        const Token start = current();
        switch (start.kind) {
            case K::LeftBrace: return block();
            case K::If: {
                take();
                expect(K::LeftParen);
                const auto condition = expression();
                expect(K::RightParen);
                const auto yes = statement();
                const auto no = match(K::Else) ? statement() : no_node;
                return finished(N::IfStmt, start.span.begin, std::nullopt, {condition, yes, no});
            }
            case K::For: {
                take();
                expect(K::LeftParen);
                const auto init = optional_expression(K::Semicolon);
                expect(K::Semicolon);
                const auto condition = optional_expression(K::Semicolon);
                expect(K::Semicolon);
                const auto step = optional_expression(K::RightParen);
                expect(K::RightParen);
                const auto body = statement();
                return finished(N::ForStmt, start.span.begin, std::nullopt, {init, condition, step, body});
            }
            case K::Return: {
                take();
                const auto value = optional_expression(K::Semicolon);
                expect(K::Semicolon);
                return finished(N::ReturnStmt, start.span.begin, std::nullopt, {value});
            }
            case K::Print: {
                take();
                auto values = expression_list(K::Semicolon);
                expect(K::Semicolon);
                return finished(N::PrintStmt, start.span.begin, std::nullopt, std::move(values));
            }
            case K::While:
                fail("while is reserved in this dialect; use a for statement");
            case K::Semicolon:
                take();
                return node(N::EmptyStmt, start.span);
            default: {
                const auto expr = expression();
                expect(K::Semicolon);
                return finished(N::ExprStmt, start.span.begin, std::nullopt, {expr});
            }
        }
    }

    std::vector<NodeId> expression_list(K terminator) {
        std::vector<NodeId> values;
        if (!at(terminator)) {
            do {
                values.push_back(expression());
            } while (match(K::Comma));
        }
        return values;
    }

    NodeId expression(int minimum = 1) {
        Depth depth(*this);
        auto left = unary();
        for (auto rule = binding(current().kind); rule.precedence >= minimum;
             rule = binding(current().kind)) {
            const Token op = take();
            const auto right = expression(rule.precedence + (rule.right_associative ? 0 : 1));
            const auto kind = op.kind == K::Assign ? N::AssignmentExpr : N::BinaryExpr;
            left = node(kind, {span(left).begin, span(right).end}, op, {left, right});
        }
        return left;
    }

    NodeId unary() {
        Depth depth(*this);
        if (!at(K::Minus) && !at(K::Bang)) return postfix();
        const Token op = take();
        const auto operand = unary();
        return finished(N::UnaryExpr, op.span.begin, op, {operand});
    }

    NodeId postfix() {
        auto base = primary();
        while (true) {
            const Position start = span(base).begin;
            if (match(K::LeftParen)) {
                auto children = expression_list(K::RightParen);
                expect(K::RightParen);
                children.insert(children.begin(), base);
                base = finished(N::CallExpr, start, std::nullopt, std::move(children));
            } else if (match(K::LeftBracket)) {
                const auto subscript = expression();
                expect(K::RightBracket);
                base = finished(N::SubscriptExpr, start, std::nullopt, {base, subscript});
            } else {
                break;
            }
        }
        if (at(K::Increment) || at(K::Decrement)) {
            const Token op = take();
            base = finished(N::PostfixExpr, span(base).begin, op, {base});
        }
        return base;
    }

    NodeId primary() {
        // A name followed by ':' cannot start an expression in B-Minor.
        // Preserve the name for declaration recovery instead of swallowing
        // it as an argument after an unfinished call or expression.
        if (declaration_start()) fail("expected expression before declaration");
        const Token token = current();
        N kind;
        switch (token.kind) {
            case K::Identifier: kind = N::Identifier; break;
            case K::Integer: kind = N::IntegerLiteral; break;
            case K::String: kind = N::StringLiteral; break;
            case K::Character: kind = N::CharLiteral; break;
            case K::True: case K::False: kind = N::BoolLiteral; break;
            case K::LeftParen: {
                take();
                const auto expr = expression();
                expect(K::RightParen);
                return finished(N::GroupExpr, token.span.begin, std::nullopt, {expr});
            }
            default:
                fail("expected expression, found " + std::string(token_name(token.kind)));
        }
        take();
        return node(kind, token.span, token);
    }
};

} // namespace

ParseResult parse(const std::vector<Token>& tokens) { return Parser(tokens).run(); }

} // namespace bminor
