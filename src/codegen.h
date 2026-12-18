// codegen.h - translates a checked Citu AST into C source code.
#pragma once

#include <string>

#include "ast.h"

class CodeGen {
public:
    // Returns a complete, self-contained C translation unit.
    std::string generate(const Program& prog, const std::string& sourceName);

private:
    void emitFunction(const Function& f);
    void emitStmts(const std::vector<StmtPtr>& stmts, int indent);
    void emitStmt(const Stmt& s, int indent);
    void emitIf(const Stmt& s, int indent, bool continued);
    void emitPrint(const Stmt& s, int indent);

    std::string expr(const Expr& e);
    std::string binary(const Expr& e);
    std::string binaryCore(const Expr& e, const std::string& l, const std::string& r);
    std::string call(const Expr& e);
    static bool hasCall(const Expr& e);
    static std::string pad(int indent);
    static std::string zeroValue(Type t);

    std::string out_;
    int tmp_ = 0;
};
