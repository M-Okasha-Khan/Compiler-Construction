// common.h - shared types and diagnostics for the Citu compiler.
#pragma once

#include <string>
#include <vector>

struct Pos {
    int line = 0;  // 1-based; 0 means "no location"
    int col = 0;   // 1-based
};

// Citu's value types. Str only exists for string literals inside likho(...).
// Error is used by the semantic analyzer to suppress cascading diagnostics.
enum class Type { Int32, Int64, Float64, Bool, Void, Str, Error };

const char* typeName(Type t);   // Citu spelling, e.g. "int32"
const char* cTypeName(Type t);  // C spelling, e.g. "int32_t"

inline bool isNumeric(Type t) {
    return t == Type::Int32 || t == Type::Int64 || t == Type::Float64;
}
inline bool isInteger(Type t) { return t == Type::Int32 || t == Type::Int64; }

// Collects diagnostics and prints them gcc-style:
//   file:line:col: error: message
// followed by the offending source line and a caret.
class Diagnostics {
public:
    Diagnostics(std::string file, const std::string& source, bool warningsEnabled);

    void error(Pos p, const std::string& msg);
    void warning(Pos p, const std::string& msg);  // ignored unless -Wall

    // Print everything collected so far, ordered by source position.
    void flush();

    int errorCount() const { return errors_; }
    int warningCount() const { return warnings_; }
    const std::string& file() const { return file_; }

private:
    struct Entry {
        bool isError;
        Pos pos;
        std::string msg;
    };
    void print(const Entry& e) const;

    std::string file_;
    std::vector<std::string> lines_;
    bool warn_;
    std::vector<Entry> pending_;
    int errors_ = 0;
    int warnings_ = 0;
};
