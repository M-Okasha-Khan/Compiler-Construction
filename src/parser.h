// parser.h - recursive-descent parser producing the Citu AST.
#pragma once

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "ast.h"
#include "lexer.h"

class Parser {
public:
    Parser(std::vector<Token> tokens, Diagnostics& diag) : t_(std::move(tokens)), d_(diag) {}

    // Parses the whole file. Syntax errors are reported to the diagnostics
    // object; the parser recovers so that several errors can be reported.
    Program parseProgram();

private:
    struct ParseError {};  // thrown after an error was reported; caught by recovery code

    // token helpers
    const Token& cur() const { return t_[p_]; }
    const Token& peek(size_t n = 1) const { return t_[std::min(p_ + n, t_.size() - 1)]; }
    const Token& prev() const { return t_[p_ > 0 ? p_ - 1 : 0]; }
    bool check(Tok k) const { return cur().kind == k; }
    bool match(Tok k);
    const Token& advance();
    [[noreturn]] void fail(Pos at, const std::string& msg);
    const Token& expect(Tok k, const std::string& msg);
    void expectSemi(const std::string& after);
    void synchronize();
    void syncTop();

    // grammar
    Function parseFunction();
    Type parseType(const std::string& what);
    void parseBlock(std::vector<StmtPtr>& out, Pos* endPos, const std::string& what);
    void parseStatement(std::vector<StmtPtr>& out);
    void parseDecl(std::vector<StmtPtr>& out);
    StmtPtr parseIf();
    StmtPtr parseWhile();
    StmtPtr parsePrint();

    ExprPtr parseExpr();
    ExprPtr parseOr();
    ExprPtr parseAnd();
    ExprPtr parseEquality();
    ExprPtr parseRelational();
    ExprPtr parseAdditive();
    ExprPtr parseMultiplicative();
    ExprPtr parseUnary();
    ExprPtr parsePrimary();

    std::vector<Token> t_;
    size_t p_ = 0;
    Diagnostics& d_;
};
