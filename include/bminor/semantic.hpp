#pragma once
#include "bminor/ast.hpp"
#include <memory>
#include <unordered_map>

namespace bminor {
enum class TypeKind { Unknown, Integer, Boolean, Char, String, Void, Array, Function };
struct Type {
    TypeKind kind{TypeKind::Unknown};
    std::shared_ptr<const Type> element; // array element or function return
    std::optional<std::size_t> size;
    std::vector<Type> parameters;
    Type() = default;
    explicit Type(TypeKind k) : kind(k) {}
    std::string str() const;
};
bool same_type(const Type& a, const Type& b);
bool accepts_argument(const Type& parameter, const Type& argument);
bool known(const Type& type);
bool scalar(const Type& type);

using SymbolId = std::size_t;
using ScopeId = std::size_t;
inline constexpr std::size_t no_id = std::numeric_limits<std::size_t>::max();

enum class SymbolKind { Variable, Function, Parameter };
std::string_view symbol_kind(SymbolKind kind);
struct Reference {
    Span span;
    bool read;
    bool write;
};
struct Symbol {
    std::string name;
    SymbolKind kind;
    Type type;
    ScopeId scope;
    Span definition_loc;
    std::vector<Span> declarations;
    std::vector<Reference> references;
    bool is_initialized{};
    bool is_used{};
    bool has_definition{};
    bool has_uninitialized_read{};
};
struct Scope {
    ScopeId parent;
    std::string kind;
    Span span;
    std::vector<ScopeId> children;
    std::vector<SymbolId> symbols;
    std::unordered_map<std::string, SymbolId> names;
    bool open_at_eof{};
};
struct SemanticResult {
    std::vector<Scope> scopes;
    std::vector<Symbol> symbols;
    std::unordered_map<NodeId, SymbolId> bindings;
    std::vector<Diagnostic> diagnostics;

    ScopeId scope_at(std::size_t offset) const;
    SymbolId lookup(ScopeId scope, std::string_view name, std::size_t offset) const;
    std::vector<SymbolId> visible(ScopeId scope, std::size_t offset) const;
    SymbolId symbol_at(std::size_t offset) const;
};
SemanticResult analyze(const Source& source, Ast& ast);

} // namespace bminor
