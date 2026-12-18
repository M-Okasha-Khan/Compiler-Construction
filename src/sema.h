// sema.h - semantic analysis and type checking for Citu.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "ast.h"

class Sema {
public:
    Sema(Program& prog, Diagnostics& diag) : prog_(prog), d_(diag) {}

    // Checks the whole program, annotating every Expr with its type.
    // Errors and warnings go to the diagnostics object.
    void run();

private:
    struct Symbol {
        Type type = Type::Error;
        Pos pos;
        bool used = false;          // read in an expression
        bool assigned = false;      // target of an assignment
        bool param = false;
        bool initializing = false;  // currently inside its own initializer
    };
    struct FuncSig {
        Type ret = Type::Void;
        std::vector<Type> params;
        Pos pos;
    };

    void collectFunctions();
    void checkFunction(Function& f);
    void checkStmts(std::vector<StmtPtr>& stmts);
    void checkStmt(Stmt& s);
    Type checkExpr(Expr& e);
    Type checkValue(Expr& e);  // like checkExpr but rejects void
    void checkConv(Type from, Type to, Pos at, const std::string& ctx);

    void pushScope();
    void popScope();
    Symbol* lookup(const std::string& name);
    Symbol* declare(const std::string& name, Type type, Pos pos, bool isParam, bool* dup);

    Program& prog_;
    Diagnostics& d_;
    std::map<std::string, FuncSig> funcs_;
    std::vector<std::map<std::string, Symbol>> scopes_;
    const Function* cur_ = nullptr;
    int loopDepth_ = 0;
};
