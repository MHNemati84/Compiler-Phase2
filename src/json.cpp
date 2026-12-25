#include "bminor/intellisense.hpp"
#include <ostream>

namespace bminor {
namespace {
void quoted(std::ostream& out, std::string_view s) {
    const char* hex = "0123456789abcdef";
    out << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out << '\\' << static_cast<char>(c);
        else if (c < 32) out << "\\u00" << hex[c>>4] << hex[c&15];
        else out << static_cast<char>(c);
    }
    out << '"';
}
void loc(std::ostream& out, const Source& src, Span s) {
    out << "{\"file\":";
    quoted(out,src.filename);
    out << ",\"line\":" << s.begin.line << ",\"column\":" << s.begin.column
        << ",\"length\":" << s.end.offset-s.begin.offset << ",\"offset\":" << s.begin.offset
        << ",\"end_line\":" << s.end.line << ",\"end_column\":" << s.end.column << '}';
}
void ids(std::ostream& out, const std::vector<std::size_t>& v) {
    out << '[';
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) out << ',';
        out << v[i];
    }
    out << ']';
}
void symbol(std::ostream& out, const Source& src, const Symbol& s, SymbolId id) {
    out << "{\"id\":" << id << ",\"name\":";
    quoted(out,s.name);
    out << ",\"kind\":"; quoted(out,symbol_kind(s.kind));
    out << ",\"type\":"; quoted(out,s.type.str());
    out << ",\"scope\":" << s.scope << ",\"definition_loc\":"; loc(out,src,s.definition_loc);
    out << ",\"declarations\":[";
    for (std::size_t i=0;i<s.declarations.size();++i) {
        if (i) out << ',';
        loc(out,src,s.declarations[i]);
    }
    out << "],\"references\":[";
    for (std::size_t i=0;i<s.references.size();++i) {
        if (i) out << ',';
        const auto& r=s.references[i];
        out << "{\"location\":"; loc(out,src,r.span);
        out << ",\"read\":" << (r.read?"true":"false") << ",\"write\":" << (r.write?"true":"false") << '}';
    }
    out << "],\"signature\":";
    if (s.kind == SymbolKind::Function) {
        out << "{\"return_type\":"; quoted(out,s.type.element->str());
        out << ",\"parameter_types\":[";
        for (std::size_t i=0;i<s.type.parameters.size();++i) {
            if (i) out << ',';
            quoted(out,s.type.parameters[i].str());
        }
        out << "]}";
    } else out << "null";
    out << ",\"is_initialized\":" << (s.is_initialized?"true":"false")
        << ",\"has_uninitialized_read\":" << (s.has_uninitialized_read?"true":"false")
        << ",\"is_used\":" << (s.is_used?"true":"false")
        << ",\"has_definition\":" << (s.has_definition?"true":"false") << '}';
}
}
std::string_view severity_name(Diagnostic::Severity s) {
    switch (s) {
        case Diagnostic::Severity::Error: return "error";
        case Diagnostic::Severity::Warning: return "warning";
        case Diagnostic::Severity::Info: return "info";
    }
    return "error";
}
std::string_view phase_name(Diagnostic::Phase p) {
    switch (p) {
        case Diagnostic::Phase::Lexical: return "lexical";
        case Diagnostic::Phase::Syntax: return "syntax";
        case Diagnostic::Phase::Semantic: return "semantic";
    }
    return "";
}
void write_diagnostics_json(std::ostream& out, const Source& src, const std::vector<Diagnostic>& ds) {
    out << "[\n";
    for (std::size_t i=0;i<ds.size();++i) {
        if (i) out << ",\n";
        const auto& d=ds[i];
        out << "  {\"phase\":"; quoted(out,phase_name(d.phase));
        out << ",\"severity\":"; quoted(out,severity_name(d.severity));
        out << ",\"code\":"; quoted(out,d.code.empty() ? std::string(phase_name(d.phase))+"-error" : d.code);
        out << ",\"message\":"; quoted(out,d.message);
        out << ",\"file\":"; quoted(out,src.filename);
        out << ",\"line\":" << d.span.begin.line << ",\"column\":" << d.span.begin.column
            << ",\"length\":" << d.span.end.offset-d.span.begin.offset
            << ",\"offset\":" << d.span.begin.offset << ",\"end_line\":" << d.span.end.line
            << ",\"end_column\":" << d.span.end.column << '}';
    }
    out << "\n]\n";
}
void write_symbols_json(std::ostream& out, const Source& src, const SemanticResult& sem) {
    out << "{\"scopes\":[\n";
    for (ScopeId i=0;i<sem.scopes.size();++i) {
        if (i) out << ",\n";
        const auto& s=sem.scopes[i];
        out << "  {\"id\":" << i << ",\"kind\":"; quoted(out,s.kind);
        out << ",\"parent\":";
        if(s.parent==no_id) out << "null"; else out << s.parent;
        out << ",\"location\":"; loc(out,src,s.span);
        out << ",\"children\":"; ids(out,s.children);
        out << ",\"symbols\":"; ids(out,s.symbols);
        out << '}';
    }
    out << "\n],\"symbols\":[\n";
    for (SymbolId i=0;i<sem.symbols.size();++i) {
        if (i) out << ",\n";
        out << "  "; symbol(out,src,sem.symbols[i],i);
    }
    out << "\n]}\n";
}
void write_completion_json(std::ostream& out, const Source& src, const SemanticResult& sem, const Completion& c) {
    out << "{\"context\":"; quoted(out,c.context);
    out << ",\"prefix\":"; quoted(out,c.prefix);
    out << ",\"expected_type\":";
    if(c.expected) quoted(out,c.expected->str()); else out << "null";
    out << ",\"suggestions\":[\n";
    for (std::size_t i=0;i<c.suggestions.size();++i) {
        if (i) out << ",\n";
        const auto& s=c.suggestions[i];
        out << "  {\"name\":"; quoted(out,s.name);
        out << ",\"kind\":"; quoted(out,s.kind);
        out << ",\"type\":"; quoted(out,s.type);
        out << ",\"rank\":" << s.rank;
        if(s.symbol!=no_id) {
            out << ",\"symbol_id\":" << s.symbol << ",\"definition_loc\":";
            loc(out,src,sem.symbols[s.symbol].definition_loc);
        }
        out << '}';
    }
    out << "\n]}\n";
}
void write_hover_json(std::ostream& out, const Source& src, const SemanticResult& sem, std::size_t offset) {
    auto id=sem.symbol_at(offset);
    if(id==no_id) out << "null";
    else symbol(out,src,sem.symbols[id],id);
    out << '\n';
}
} // namespace bminor
