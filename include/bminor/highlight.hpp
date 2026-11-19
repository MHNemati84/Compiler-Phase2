#pragma once

#include "bminor/ast.hpp"

namespace bminor {

enum class Format { Ansi, Html };
void highlight(std::ostream& out, const Source& source, const std::vector<Token>& tokens,
               const Ast& ast, const std::vector<Diagnostic>& diagnostics, Format format);

} // namespace bminor
