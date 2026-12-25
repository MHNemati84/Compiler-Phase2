#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace bminor {

struct Position {
    std::size_t offset{};
    std::size_t line{1};
    std::size_t column{1};
};

struct Span {
    Position begin;
    Position end;
};

struct Source {
    std::string filename;
    std::string text;

    std::string_view slice(Span span) const {
        return std::string_view(text).substr(span.begin.offset,
                                            span.end.offset - span.begin.offset);
    }
};

struct Diagnostic {
    enum class Phase { Lexical, Syntax, Semantic };
    enum class Severity { Error, Warning, Info };
    Phase phase;
    Span span;
    std::string message;
    Severity severity{Severity::Error};
    std::string code{};
};

enum class TokenKind {
    End, Invalid, Comment, Identifier, Integer, String, Character,
    Array, BooleanType, CharType, Else, False, For, Function, If,
    IntegerType, Print, Return, StringType, True, Void, While,
    LeftParen, RightParen, LeftBracket, RightBracket, LeftBrace, RightBrace,
    Colon, Semicolon, Comma, Assign, Plus, Minus, Star, Slash, Percent, Caret,
    Bang, Increment, Decrement, Equal, NotEqual, Less, LessEqual,
    Greater, GreaterEqual, And, Or
};

struct Token {
    TokenKind kind;
    Span span;
    bool unterminated{}; // Lexer reached a recovery boundary before the closing delimiter.
};

struct LexResult {
    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;
};

std::string_view token_name(TokenKind kind);
LexResult lex(const Source& source);

} // namespace bminor
