#include "bminor/source.hpp"

#include <utility>

namespace bminor {
namespace {

using K = TokenKind;
using Rule = std::pair<std::string_view, K>;

constexpr Rule keywords[] = {
    {"array", K::Array}, {"boolean", K::BooleanType}, {"char", K::CharType},
    {"else", K::Else}, {"false", K::False}, {"for", K::For},
    {"function", K::Function}, {"if", K::If}, {"integer", K::IntegerType},
    {"print", K::Print}, {"return", K::Return}, {"string", K::StringType},
    {"true", K::True}, {"void", K::Void}, {"while", K::While}
};

// Equal-length entries may appear in any order. Longer spellings go first.
constexpr Rule symbols[] = {
    {"++", K::Increment}, {"--", K::Decrement}, {"==", K::Equal},
    {"!=", K::NotEqual}, {"<=", K::LessEqual}, {">=", K::GreaterEqual},
    {"&&", K::And}, {"||", K::Or},
    {"(", K::LeftParen}, {")", K::RightParen}, {"[", K::LeftBracket},
    {"]", K::RightBracket}, {"{", K::LeftBrace}, {"}", K::RightBrace},
    {":", K::Colon}, {";", K::Semicolon}, {",", K::Comma}, {"=", K::Assign},
    {"+", K::Plus}, {"-", K::Minus}, {"*", K::Star}, {"/", K::Slash},
    {"%", K::Percent}, {"^", K::Caret}, {"!", K::Bang}, {"<", K::Less},
    {">", K::Greater}
};

bool digit(char ch) { return ch >= '0' && ch <= '9'; }
bool letter(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
}
bool newline(char ch) { return ch == '\r' || ch == '\n'; }
bool whitespace(char ch) { return ch == ' ' || ch == '\t' || newline(ch); }

class Lexer {
public:
    explicit Lexer(const Source& source) : source_(source) {}

    LexResult run() {
        while (!done()) {
            if (whitespace(peek())) {
                advance();
                continue;
            }
            start_ = position_;
            scan();
        }
        start_ = position_;
        emit(K::End);
        return std::move(result_);
    }

private:
    const Source& source_;
    Position start_;
    Position position_;
    LexResult result_;

    bool done() const { return position_.offset == source_.text.size(); }

    char peek() const { return done() ? '\0' : source_.text[position_.offset]; }

    bool starts_with(std::string_view prefix) const {
        return std::string_view(source_.text).substr(position_.offset, prefix.size()) == prefix;
    }

    char advance() {
        const auto offset = position_.offset++;
        const char ch = source_.text[offset];
        if (ch == '\r' || (ch == '\n' && (offset == 0 || source_.text[offset - 1] != '\r'))) {
            ++position_.line;
            position_.column = 1;
        } else if (ch != '\n') {
            ++position_.column;
        }
        return ch;
    }

    void emit(K kind, bool unterminated = false) {
        result_.tokens.push_back({kind, {start_, position_}, unterminated});
    }

    void invalid(std::string message, bool unterminated = false) {
        emit(K::Invalid, unterminated);
        result_.diagnostics.push_back({Diagnostic::Phase::Lexical,
                                       {start_, position_}, std::move(message)});
    }

    void identifier() {
        do {
            advance();
        } while (letter(peek()) || digit(peek()));
        const auto word = source_.slice({start_, position_});
        if (word.size() > 256) {
            invalid("identifier exceeds 256 characters");
            return;
        }
        for (const auto& [spelling, kind] : keywords) {
            if (spelling == word) {
                emit(kind);
                return;
            }
        }
        emit(K::Identifier);
    }

    void quoted(char quote) {
        advance();
        std::size_t length = 0;
        bool printable = true;
        while (!done() && !newline(peek())) {
            const char ch = advance();
            if (ch == quote) {
                if (!printable) {
                    invalid("literal contains a non-printable or non-ASCII source byte");
                } else if (quote == '\'' && length != 1) {
                    invalid("character literal must contain exactly one character");
                } else if (quote == '"' && length > 256) {
                    invalid("string literal exceeds 256 decoded characters");
                } else {
                    emit(quote == '"' ? K::String : K::Character);
                }
                return;
            }
            char content = ch;
            if (ch == '\\') {
                if (done() || newline(peek())) {
                    break;
                }
                content = advance();
            }
            printable = printable && content >= ' ' && content <= '~';
            ++length;
        }
        invalid(quote == '"' ? "unterminated string literal" : "unterminated character literal", true);
    }

    void block_comment() {
        advance();
        advance();
        while (!done() && !starts_with("*/")) {
            advance();
        }
        if (done()) {
            invalid("unterminated block comment", true);
            return;
        }
        advance();
        advance();
        emit(K::Comment);
    }

    void scan() {
        if (letter(peek())) {
            identifier();
            return;
        }
        if (digit(peek())) {
            do {
                advance();
            } while (digit(peek()));
            emit(K::Integer);
            return;
        }
        if (peek() == '"' || peek() == '\'') {
            quoted(peek());
            return;
        }
        if (starts_with("//")) {
            while (!done() && !newline(peek())) {
                advance();
            }
            emit(K::Comment);
            return;
        }
        if (starts_with("/*")) {
            block_comment();
            return;
        }
        for (const auto& [spelling, kind] : symbols) {
            if (starts_with(spelling)) {
                for (std::size_t i = 0; i < spelling.size(); ++i) {
                    advance();
                }
                emit(kind);
                return;
            }
        }
        advance();
        invalid("unrecognized source byte");
    }
};

} // namespace

std::string_view token_name(TokenKind kind) {
    for (const auto& [spelling, token] : keywords) {
        if (kind == token) return spelling;
    }
    for (const auto& [spelling, token] : symbols) {
        if (kind == token) return spelling;
    }
    switch (kind) {
        case K::Identifier: return "IDENTIFIER";
        case K::Integer: return "INTEGER_LITERAL";
        case K::Character: return "CHAR_LITERAL";
        case K::String: return "STRING_LITERAL";
        case K::Comment: return "COMMENT";
        case K::Invalid: return "INVALID";
        case K::End: return "EOF";
        default: return "unknown token";
    }
}

LexResult lex(const Source& source) { return Lexer(source).run(); }

} // namespace bminor
