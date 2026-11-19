#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "bminor/highlight.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <utility>
#include <stdexcept>

namespace {

using namespace bminor;

enum class Mode { Ansi, Html, Tokens, Ast };

void usage(std::ostream& out) {
    out << "Usage: bminor [--ansi | --html | --tokens | --ast] SOURCE\n"
           "The default is --ansi. Use - to read standard input.\n"
           "Results go to stdout and diagnostics to stderr.\n"
           "Exit status: 0 success, 1 source diagnostics, 2 usage or I/O error.\n";
}

std::optional<Mode> mode_from(std::string_view arg) {
    if (arg == "--ansi") return Mode::Ansi;
    if (arg == "--html") return Mode::Html;
    if (arg == "--tokens") return Mode::Tokens;
    if (arg == "--ast") return Mode::Ast;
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

int run(Mode mode, const Source& source) {
    auto lexed = lex(source);
    auto diagnostics = std::move(lexed.diagnostics);
    if (mode == Mode::Tokens) {
        dump_tokens(source, lexed.tokens);
    } else {
        auto parsed = parse(lexed.tokens);
        diagnostics.insert(diagnostics.end(), parsed.diagnostics.begin(), parsed.diagnostics.end());
        if (mode == Mode::Ast) {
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
    for (const auto& diagnostic : diagnostics) {
        std::cerr << source.filename << ':' << diagnostic.span.begin.line << ':'
                  << diagnostic.span.begin.column << ": "
                  << (diagnostic.phase == Diagnostic::Phase::Lexical ? "lexical" : "syntax")
                  << " error: " << diagnostic.message << '\n';
    }
    std::cout.flush();
    if (!std::cout) throw std::runtime_error("cannot write output");
    return diagnostics.empty() ? 0 : 1;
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
    } else if (argc == 3) {
        mode = mode_from(argv[1]);
        filename = argv[2];
    }
    if (!mode || !filename) {
        usage(std::cerr);
        return 2;
    }
    try {
        return run(*mode, {std::string_view(filename) == "-" ? "<stdin>" : filename,
                           read_source(filename)});
    } catch (const std::exception& error) {
        std::cerr << "bminor: " << error.what() << '\n';
        return 2;
    }
}
