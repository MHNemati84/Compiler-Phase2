#include "bminor/semantic.hpp"
#include <unordered_set>

namespace bminor {
ScopeId SemanticResult::scope_at(std::size_t offset) const {
    ScopeId id = 0;
    for (;;) {
        ScopeId next = no_id;
        for (auto c : scopes[id].children) {
            const auto& s = scopes[c];
            if (s.span.begin.offset <= offset &&
                (offset < s.span.end.offset || (s.open_at_eof && offset == s.span.end.offset))) {
                next = c;
                break;
            }
        }
        if (next == no_id) return id;
        id = next;
    }
}
SymbolId SemanticResult::lookup(ScopeId scope, std::string_view name, std::size_t offset) const {
    for (; scope != no_id; scope = scopes[scope].parent) {
        auto it = scopes[scope].names.find(std::string(name));
        if (it != scopes[scope].names.end() &&
            symbols[it->second].definition_loc.begin.offset <= offset)
            return it->second;
    }
    return no_id;
}
std::vector<SymbolId> SemanticResult::visible(ScopeId scope, std::size_t offset) const {
    std::vector<SymbolId> result;
    std::unordered_set<std::string> seen;
    for (; scope != no_id; scope = scopes[scope].parent) {
        for (auto id : scopes[scope].symbols) {
            const auto& s = symbols[id];
            if (s.definition_loc.begin.offset <= offset && seen.insert(s.name).second)
                result.push_back(id);
        }
    }
    return result;
}
SymbolId SemanticResult::symbol_at(std::size_t offset) const {
    auto contains = [offset](Span s) {
        return s.begin.offset <= offset && offset < s.end.offset;
    };
    for (SymbolId id = 0; id < symbols.size(); ++id) {
        for (auto loc : symbols[id].declarations) if (contains(loc)) return id;
        for (auto ref : symbols[id].references) if (contains(ref.span)) return id;
    }
    return no_id;
}
} // namespace bminor
