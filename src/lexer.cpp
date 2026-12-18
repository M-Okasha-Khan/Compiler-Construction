// lexer.cpp - converts Citu source text into tokens with line/column info.
#include "lexer.h"

#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace {

const std::unordered_map<std::string, Tok>& keywords() {
    static const std::unordered_map<std::string, Tok> k = {
        {"int32", Tok::KwInt32},   {"int64", Tok::KwInt64}, {"float64", Tok::KwFloat64},
        {"bool", Tok::KwBool},     {"void", Tok::KwVoid},   {"kaam", Tok::KwKaam},
        {"shuro", Tok::KwShuro},   {"khatam", Tok::KwKhatam}, {"agar", Tok::KwAgar},
        {"magar", Tok::KwMagar},   {"jabtak", Tok::KwJabtak}, {"likho", Tok::KwLikho},
        {"wapas", Tok::KwWapas},   {"roko", Tok::KwRoko},   {"jari", Tok::KwJari},
        {"medalo", Tok::KwMedalo}, {"sach", Tok::KwSach},   {"jhoot", Tok::KwJhoot},
    };
    return k;
}

bool isIdentStart(unsigned char c) { return std::isalpha(c) || c == '_'; }
bool isIdentChar(unsigned char c) { return std::isalnum(c) || c == '_'; }

}  // namespace

Lexer::Lexer(const std::string& source, Diagnostics& diag) : s_(source), d_(diag) {}

char Lexer::advance() {
    char c = s_[i_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

void Lexer::skipTrivia() {
    for (;;) {
        if (atEnd()) return;
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!atEnd() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            Pos start = pos();
            advance();
            advance();
            bool closed = false;
            while (!atEnd()) {
                if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                advance();
            }
            if (!closed) d_.error(start, "unterminated comment");
        } else {
            return;
        }
    }
}

void Lexer::lexNumber(Token& t) {
    size_t start = i_;
    bool isFloat = false;
    while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
        isFloat = true;
        advance();
        while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
    }
    if (peek() == 'e' || peek() == 'E') {
        size_t k = 1;
        if (peek(k) == '+' || peek(k) == '-') ++k;
        if (std::isdigit(static_cast<unsigned char>(peek(k)))) {
            isFloat = true;
            for (size_t j = 0; j < k; ++j) advance();
            while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
        }
    }
    t.text = s_.substr(start, i_ - start);
    t.kind = isFloat ? Tok::FloatLit : Tok::IntLit;

    if (!atEnd() && isIdentStart(static_cast<unsigned char>(peek()))) {
        Pos sp = pos();
        size_t sstart = i_;
        while (!atEnd() && isIdentChar(static_cast<unsigned char>(peek()))) advance();
        d_.error(sp, "invalid suffix '" + s_.substr(sstart, i_ - sstart) +
                         "' on numeric literal '" + t.text + "'");
    }

    if (!isFloat) {
        errno = 0;
        unsigned long long v = std::strtoull(t.text.c_str(), nullptr, 10);
        if (errno == ERANGE || v > static_cast<unsigned long long>(LLONG_MAX)) {
            d_.error(t.pos, "integer literal is too large (maximum is 9223372036854775807)");
            v = 0;
        }
        t.ival = static_cast<long long>(v);
    }
}

void Lexer::lexString(Token& t) {
    t.kind = Tok::StrLit;
    advance();  // opening quote
    std::string value;
    bool closed = false;
    while (!atEnd()) {
        char c = peek();
        if (c == '\n') break;
        if (c == '"') {
            advance();
            closed = true;
            break;
        }
        if (c == '\\') {
            Pos ep = pos();
            advance();
            if (atEnd() || peek() == '\n') break;
            char e = advance();
            switch (e) {
                case 'n': value += '\n'; break;
                case 't': value += '\t'; break;
                case 'r': value += '\r'; break;
                case '\\': value += '\\'; break;
                case '"': value += '"'; break;
                default:
                    d_.error(ep, std::string("unknown escape sequence '\\") + e + "'");
                    break;
            }
            continue;
        }
        value += advance();
    }
    if (!closed) d_.error(t.pos, "unterminated string literal");
    t.text = value;
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> out;
    for (;;) {
        skipTrivia();
        Token t;
        t.pos = pos();
        if (atEnd()) {
            t.kind = Tok::Eof;
            t.text = "<end of file>";
            t.endPos = t.pos;
            out.push_back(t);
            break;
        }

        unsigned char c = static_cast<unsigned char>(peek());
        bool emit = true;

        if (isIdentStart(c)) {
            size_t start = i_;
            while (!atEnd() && isIdentChar(static_cast<unsigned char>(peek()))) advance();
            t.text = s_.substr(start, i_ - start);
            auto it = keywords().find(t.text);
            t.kind = (it != keywords().end()) ? it->second : Tok::Ident;
        } else if (std::isdigit(c)) {
            lexNumber(t);
        } else if (c == '"') {
            lexString(t);
        } else {
            advance();
            switch (c) {
                case '(': t.kind = Tok::LParen; t.text = "("; break;
                case ')': t.kind = Tok::RParen; t.text = ")"; break;
                case ',': t.kind = Tok::Comma; t.text = ","; break;
                case ';': t.kind = Tok::Semi; t.text = ";"; break;
                case '+': t.kind = Tok::Plus; t.text = "+"; break;
                case '-': t.kind = Tok::Minus; t.text = "-"; break;
                case '*': t.kind = Tok::Star; t.text = "*"; break;
                case '/': t.kind = Tok::Slash; t.text = "/"; break;
                case '%': t.kind = Tok::Percent; t.text = "%"; break;
                case '<':
                    if (peek() == '=') { advance(); t.kind = Tok::Le; t.text = "<="; }
                    else { t.kind = Tok::Lt; t.text = "<"; }
                    break;
                case '>':
                    if (peek() == '=') { advance(); t.kind = Tok::Ge; t.text = ">="; }
                    else { t.kind = Tok::Gt; t.text = ">"; }
                    break;
                case '=':
                    if (peek() == '=') {
                        advance();
                        t.kind = Tok::EqEq;
                        t.text = "==";
                    } else {
                        // Recover as if the user had written 'medalo'.
                        d_.error(t.pos, "unexpected '='; Citu uses 'medalo' for assignment "
                                        "(and '==' for comparison)");
                        t.kind = Tok::KwMedalo;
                        t.text = "medalo";
                    }
                    break;
                case '!':
                    if (peek() == '=') { advance(); t.kind = Tok::NotEq; t.text = "!="; }
                    else { t.kind = Tok::Bang; t.text = "!"; }
                    break;
                case '&':
                    if (peek() == '&') { advance(); t.kind = Tok::AndAnd; t.text = "&&"; }
                    else {
                        d_.error(t.pos, "invalid character '&' (did you mean '&&'?)");
                        emit = false;
                    }
                    break;
                case '|':
                    if (peek() == '|') { advance(); t.kind = Tok::OrOr; t.text = "||"; }
                    else {
                        d_.error(t.pos, "invalid character '|' (did you mean '||'?)");
                        emit = false;
                    }
                    break;
                default: {
                    char buf[64];
                    if (c >= 32 && c < 127) {
                        std::snprintf(buf, sizeof buf, "invalid character '%c'", c);
                    } else {
                        std::snprintf(buf, sizeof buf, "invalid character (byte 0x%02X)", c);
                    }
                    d_.error(t.pos, buf);
                    emit = false;
                    break;
                }
            }
        }
        t.endPos = pos();
        if (emit) out.push_back(t);
    }
    return out;
}
