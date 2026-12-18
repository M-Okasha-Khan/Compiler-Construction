// common.cpp - type names and the diagnostics printer.
#include "common.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <utility>

const char* typeName(Type t) {
    switch (t) {
        case Type::Int32: return "int32";
        case Type::Int64: return "int64";
        case Type::Float64: return "float64";
        case Type::Bool: return "bool";
        case Type::Void: return "void";
        case Type::Str: return "string";
        case Type::Error: return "<error>";
    }
    return "?";
}

const char* cTypeName(Type t) {
    switch (t) {
        case Type::Int32: return "int32_t";
        case Type::Int64: return "int64_t";
        case Type::Float64: return "double";
        case Type::Bool: return "bool";
        case Type::Void: return "void";
        case Type::Str: return "const char *";
        case Type::Error: return "int";
    }
    return "int";
}

Diagnostics::Diagnostics(std::string file, const std::string& source, bool warningsEnabled)
    : file_(std::move(file)), warn_(warningsEnabled) {
    std::string cur;
    for (char c : source) {
        if (c == '\n') {
            lines_.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    lines_.push_back(cur);
}

void Diagnostics::error(Pos p, const std::string& msg) {
    pending_.push_back({true, p, msg});
    ++errors_;
}

void Diagnostics::warning(Pos p, const std::string& msg) {
    if (!warn_) return;
    pending_.push_back({false, p, msg});
    ++warnings_;
}

void Diagnostics::flush() {
    auto key = [](const Entry& e) {
        return std::make_pair(e.pos.line == 0 ? INT_MAX : e.pos.line, e.pos.col);
    };
    std::stable_sort(pending_.begin(), pending_.end(),
                     [&](const Entry& a, const Entry& b) { return key(a) < key(b); });
    for (const Entry& e : pending_) print(e);
    pending_.clear();
}

void Diagnostics::print(const Entry& e) const {
    const char* kind = e.isError ? "error" : "warning";
    if (e.pos.line <= 0) {
        std::fprintf(stderr, "%s: %s: %s\n", file_.c_str(), kind, e.msg.c_str());
        return;
    }
    std::fprintf(stderr, "%s:%d:%d: %s: %s\n", file_.c_str(), e.pos.line, e.pos.col, kind,
                 e.msg.c_str());
    if (static_cast<size_t>(e.pos.line) > lines_.size()) return;

    std::string text = lines_[e.pos.line - 1];
    while (!text.empty() && text.back() == '\r') text.pop_back();
    std::fprintf(stderr, "%5d | %s\n", e.pos.line, text.c_str());

    std::string pad;
    for (int i = 0; i < e.pos.col - 1; ++i) {
        pad += (i < static_cast<int>(text.size()) && text[i] == '\t') ? '\t' : ' ';
    }
    std::fprintf(stderr, "      | %s^\n", pad.c_str());
}
