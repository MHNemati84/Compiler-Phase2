#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "bminor/highlight.hpp"
#include "bminor/intellisense.hpp"
#include <charconv>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <utility>
#include <stdexcept>

namespace {

using namespace bminor;

enum class Mode { Ansi, Html, Tokens, Ast, Check, SemanticAst, Symbols, Diagnostics, Complete, Hover };

void usage(std::ostream& out) {
    out << "Usage: bminor [--ansi | --html | --tokens | --ast | --check | --semantic-ast | --symbols | --diagnostics] SOURCE\n"
           "       bminor --complete SOURCE LINE COLUMN\n"
           "       bminor --hover SOURCE LINE COLUMN\n"
           "The default is --ansi. Use - to read standard input.\n"
           "Results go to stdout; human diagnostics go to stderr.\n"
           "--diagnostics returns all diagnostics as JSON on stdout.\n"
           "Exit status: 0 success, 1 source error, 2 usage or I/O error.\n"
           "Completion and hover return 0 for successful queries even with source errors.\n";
}

std::optional<Mode> mode_from(std::string_view arg) {
    if (arg == "--ansi") return Mode::Ansi;
    if (arg == "--html") return Mode::Html;
    if (arg == "--tokens") return Mode::Tokens;
    if (arg == "--ast") return Mode::Ast;
    if (arg == "--check") return Mode::Check;
    if (arg == "--semantic-ast") return Mode::SemanticAst;
    if (arg == "--symbols") return Mode::Symbols;
    if (arg == "--diagnostics") return Mode::Diagnostics;
    if (arg == "--complete") return Mode::Complete;
    if (arg == "--hover") return Mode::Hover;
    return std::nullopt;
}

std::string read_source(const std::string& filename) {
    std::ifstream file;
    std::istream* input = &std::cin;
    if (filename != "-") {
        file.open(filename, std::ios::binary);
        if (!file) throw std::runtime_error("cannot open " + filename);
        input = &file;
    }
    std::string text;
    char buffer[8192];
    while (input->read(buffer, sizeof buffer)) text.append(buffer, sizeof buffer);
    text.append(buffer, static_cast<std::size_t>(input->gcount()));
    if (input->bad() || !input->eof()) throw std::runtime_error("cannot read " + filename);
    return text;
}

void dump_tokens(const Source& source, const std::vector<Token>& tokens) {
    for (const auto& token : tokens) {
        const auto start = token.span.begin;
        std::cout << source.filename << ':' << start.line << ':' << start.column << ' '
                  << token_name(token.kind) << ' ';
        write_quoted(std::cout, source.slice(token.span));
        std::cout << '\n';
    }
}

int run(Mode mode, const Source& source, std::optional<std::size_t> offset) {
    const bool query = mode == Mode::Complete || mode == Mode::Hover;
    const bool json_diagnostics = mode == Mode::Diagnostics;
    const bool semantic = mode == Mode::Check || mode == Mode::SemanticAst ||
                          mode == Mode::Symbols || json_diagnostics || query;
    auto lexed = lex(source);
    auto diagnostics = std::move(lexed.diagnostics);
    if (mode == Mode::Tokens) {
        dump_tokens(source, lexed.tokens);
    } else {
        auto parsed = parse(lexed.tokens);
        diagnostics.insert(diagnostics.end(), parsed.diagnostics.begin(), parsed.diagnostics.end());
        if (semantic) {
            auto sem = analyze(source, parsed.ast);
            diagnostics.insert(diagnostics.end(), sem.diagnostics.begin(), sem.diagnostics.end());
            if (mode == Mode::Symbols) write_symbols_json(std::cout, source, sem);
            if (mode == Mode::SemanticAst) dump_ast(std::cout, source, parsed.ast);
            if (mode == Mode::Complete) write_completion_json(std::cout, source, sem,
                complete(source, lexed.tokens, sem, *offset));
            if (mode == Mode::Hover) write_hover_json(std::cout, source, sem, *offset);
        } else if (mode == Mode::Ast) {
            dump_ast(std::cout, source, parsed.ast);
        } else {
            highlight(std::cout, source, lexed.tokens, parsed.ast, diagnostics,
                      mode == Mode::Html ? Format::Html : Format::Ansi);
        }
    }

    std::stable_sort(diagnostics.begin(), diagnostics.end(),
        [](const Diagnostic& a, const Diagnostic& b) {
            return a.span.begin.offset < b.span.begin.offset;
        });
    if (json_diagnostics) write_diagnostics_json(std::cout, source, diagnostics);
    if (!json_diagnostics && !query) for (const auto& diagnostic : diagnostics) {
        std::cerr << source.filename << ':' << diagnostic.span.begin.line << ':'
                  << diagnostic.span.begin.column << ": "
                  << phase_name(diagnostic.phase) << ' ' << severity_name(diagnostic.severity)
                  << ": " << diagnostic.message << '\n';
    }
    const auto errors = std::count_if(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
        return d.severity == Diagnostic::Severity::Error;
    });
    if (mode == Mode::Check) {
        std::cout << errors << " error(s), "
                  << std::count_if(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
                      return d.severity == Diagnostic::Severity::Warning;
                  }) << " warning(s), "
                  << std::count_if(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
                      return d.severity == Diagnostic::Severity::Info;
                  }) << " info message(s)\n";
    }
    std::cout.flush();
    if (!std::cout) throw std::runtime_error("cannot write output");
    return !query && errors ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    #ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        usage(std::cout);
        return 0;
    }

    auto mode = std::optional<Mode>{Mode::Ansi};
    const char* filename = nullptr;
    if (argc == 2 && !mode_from(argv[1]) && std::string_view(argv[1]).substr(0, 2) != "--") {
        filename = argv[1];
    } else if (argc == 3 || argc == 5) {
        mode = mode_from(argv[1]);
        filename = argv[2];
    }
    bool query = mode && (*mode == Mode::Complete || *mode == Mode::Hover);
    if (!mode || !filename || (query != (argc == 5))) {
        usage(std::cerr);
        return 2;
    }
    try {
        Source source{std::string_view(filename) == "-" ? "<stdin>" : filename, read_source(filename)};
        std::optional<std::size_t> offset;
        if (query) {
            auto positive = [](std::string_view str) {
                std::size_t val{};
                auto result = std::from_chars(str.data(), str.data()+str.size(), val);
                if (result.ec != std::errc{} || result.ptr != str.data()+str.size() || val == 0)
                    throw std::runtime_error("LINE and COLUMN must be positive integers");
                return val;
            };
            offset = cursor_offset(source, positive(argv[3]), positive(argv[4]));
            if (!offset) throw std::runtime_error("cursor position outside source");
        }
        return run(*mode, source, offset);
    } catch (const std::exception& error) {
        std::cerr << "bminor: " << error.what() << '\n';
        return 2;
    }
}
