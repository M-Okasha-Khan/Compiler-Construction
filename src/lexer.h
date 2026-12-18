// lexer.h - tokens and the Citu lexer.
#pragma once

#include <string>
#include <vector>

#include "common.h"

enum class Tok {
    Eof, Ident, IntLit, FloatLit, StrLit,
    // type keywords
    KwInt32, KwInt64, KwFloat64, KwBool, KwVoid,
    // Citu keywords
    KwKaam,    // function definition
    KwShuro,   // block begin
    KwKhatam,  // block end
    KwAgar,    // if
    KwMagar,   // else
    KwJabtak,  // while
    KwLikho,   // print
    KwWapas,   // return
    KwRoko,    // break
    KwJari,    // continue
    KwMedalo,  // assignment
    KwSach,    // true
    KwJhoot,   // false
    // punctuation / operators
    LParen, RParen, Comma, Semi,
    Plus, Minus, Star, Slash, Percent,
    Lt, Le, Gt, Ge, EqEq, NotEq, AndAnd, OrOr, Bang
};

struct Token {
    Tok kind = Tok::Eof;
    std::string text;  // lexeme (decoded contents for string literals)
    Pos pos;           // start of token
    Pos endPos;        // position just past the token
    long long ival = 0;
};

class Lexer {
public:
    Lexer(const std::string& source, Diagnostics& diag);
    // Always returns a token list terminated by Tok::Eof. Lexical errors are
    // reported to the diagnostics object and lexing continues.
    std::vector<Token> tokenize();

private:
    bool atEnd() const { return i_ >= s_.size(); }
    char peek(size_t n = 0) const { return i_ + n < s_.size() ? s_[i_ + n] : '\0'; }
    char advance();
    Pos pos() const { return Pos{line_, col_}; }
    void skipTrivia();
    void lexNumber(Token& t);
    void lexString(Token& t);

    const std::string& s_;
    Diagnostics& d_;
    size_t i_ = 0;
    int line_ = 1;
    int col_ = 1;
};
