#include "bminor/semantic.hpp"

namespace bminor {
using T = TypeKind;
std::string Type::str() const {
    switch (kind) {
        case T::Unknown: return "<unknown>";
        case T::Integer: return "integer";
        case T::Boolean: return "boolean";
        case T::Char: return "char";
        case T::String: return "string";
        case T::Void: return "void";
        case T::Array: return "array [" + (size ? std::to_string(*size) : "") + "] " + element->str();
        case T::Function: {
            std::string s = "function " + element->str() + " (";
            for (std::size_t i = 0; i < parameters.size(); ++i) {
                if (i) s += ", ";
                s += parameters[i].str();
            }
            return s + ")";
        }
    }
    return "<unknown>";
}
bool known(const Type& t) {
    if (t.kind == T::Unknown) return false;
    if (t.element && !known(*t.element)) return false;
    for (const auto& p : t.parameters) if (!known(p)) return false;
    return true;
}
bool scalar(const Type& t) {
    return t.kind == T::Integer || t.kind == T::Boolean || t.kind == T::Char || t.kind == T::String;
}
bool same_type(const Type& a, const Type& b) {
    if (a.kind != b.kind) return false;
    if (a.kind == T::Array)
        return a.size == b.size && same_type(*a.element, *b.element);
    if (a.kind == T::Function) {
        if (!same_type(*a.element, *b.element) || a.parameters.size() != b.parameters.size()) return false;
        for (std::size_t i = 0; i < a.parameters.size(); ++i)
            if (!same_type(a.parameters[i], b.parameters[i])) return false;
    }
    return true;
}
bool accepts_argument(const Type& p, const Type& a) {
    if (p.kind == T::Array && a.kind == T::Array)
        return (!p.size || p.size == a.size) && accepts_argument(*p.element, *a.element);
    return same_type(p, a);
}
std::string_view symbol_kind(SymbolKind k) {
    switch (k) {
        case SymbolKind::Variable: return "variable";
        case SymbolKind::Function: return "function";
        case SymbolKind::Parameter: return "parameter";
    }
    return "";
}
} // namespace bminor
