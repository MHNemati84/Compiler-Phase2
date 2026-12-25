#pragma once
#include "bminor/semantic.hpp"

namespace bminor {
struct Suggestion {
    std::string name;
    std::string kind;
    std::string type;
    SymbolId symbol{no_id};
    int rank{};
};
struct Completion {
    std::string context{"expression"};
    std::string prefix;
    std::optional<Type> expected;
    std::vector<Suggestion> suggestions;
};
// Positions are one-based; columns count bytes, matching Phase 1.
std::optional<std::size_t> cursor_offset(const Source& source, std::size_t line, std::size_t column);
Completion complete(const Source& source, const std::vector<Token>& tokens,
                    const SemanticResult& semantic, std::size_t offset);
void write_diagnostics_json(std::ostream&, const Source&, const std::vector<Diagnostic>&);
void write_symbols_json(std::ostream&, const Source&, const SemanticResult&);
void write_completion_json(std::ostream&, const Source&, const SemanticResult&, const Completion&);
void write_hover_json(std::ostream&, const Source&, const SemanticResult&, std::size_t offset);
std::string_view severity_name(Diagnostic::Severity);
std::string_view phase_name(Diagnostic::Phase);
} // namespace bminor
