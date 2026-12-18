// parser.cpp - Citu grammar (informal):
//
//   program    := { function }
//   function   := 'kaam' type IDENT '(' [ type IDENT { ',' type IDENT } ] ')' block
//   block      := 'shuro' { statement } 'khatam'
//   statement  := type IDENT [ 'medalo' expr ] { ',' IDENT [ 'medalo' expr ] } ';'
//              |  IDENT 'medalo' expr ';'
//              |  'agar' '(' expr ')' block [ 'magar' ( block | statement ) ]
//              |  'jabtak' '(' expr ')' block
//              |  'likho' '(' [ expr { ',' expr } ] ')' [ ';' ]
//              |  'wapas' [ expr ] ';'  |  'roko' ';'  |  'jari' ';'
//              |  block                       (bare nested block)
//              |  expr ';'
//   expr       := or-expr   (|| && == != < <= > >= + - * / % unary- unary! calls casts)
#include "parser.h"

#include <algorithm>

namespace {

std::string tokDesc(const Token& t) {
    switch (t.kind) {
        case Tok::Eof: return "end of file";
        case Tok::Ident: return "identifier '" + t.text + "'";
        case Tok::IntLit:
        case Tok::FloatLit: return "number '" + t.text + "'";
        case Tok::StrLit: return "string literal";
        default: return "'" + t.text + "'";
    }
}

bool isTypeTok(Tok k) {
    return k == Tok::KwInt32 || k == Tok::KwInt64 || k == Tok::KwFloat64 || k == Tok::KwBool ||
           k == Tok::KwVoid;
}

Type tokType(Tok k) {
    switch (k) {
        case Tok::KwInt32: return Type::Int32;
        case Tok::KwInt64: return Type::Int64;
        case Tok::KwFloat64: return Type::Float64;
        case Tok::KwBool: return Type::Bool;
        default: return Type::Void;
    }
}

// Tokens at which error recovery stops skipping.
bool isSyncStop(Tok k) {
    switch (k) {
        case Tok::KwInt32: case Tok::KwInt64: case Tok::KwFloat64: case Tok::KwBool:
        case Tok::KwVoid: case Tok::KwAgar: case Tok::KwJabtak: case Tok::KwLikho:
        case Tok::KwWapas: case Tok::KwRoko: case Tok::KwJari: case Tok::KwShuro:
        case Tok::KwKhatam: case Tok::KwKaam:
            return true;
        default:
            return false;
    }
}

}  // namespace

// ---------------------------------------------------------------- helpers

bool Parser::match(Tok k) {
    if (check(k)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::advance() {
    const Token& t = t_[p_];
    if (t.kind != Tok::Eof) ++p_;
    return t;
}

void Parser::fail(Pos at, const std::string& msg) {
    d_.error(at, msg);
    throw ParseError{};
}

const Token& Parser::expect(Tok k, const std::string& msg) {
    if (check(k)) return advance();
    fail(cur().pos, msg + ", found " + tokDesc(cur()));
}

void Parser::expectSemi(const std::string& after) {
    if (match(Tok::Semi)) return;
    // gcc style: point just past the last token of the incomplete statement.
    fail(prev().endPos, "expected ';' after " + after);
}

void Parser::synchronize() {
    while (!check(Tok::Eof)) {
        if (check(Tok::Semi)) {
            advance();
            return;
        }
        if (isSyncStop(cur().kind)) return;
        advance();
    }
}

void Parser::syncTop() {
    while (!check(Tok::Eof) && !check(Tok::KwKaam)) advance();
}

// ---------------------------------------------------------------- program

Program Parser::parseProgram() {
    Program prog;
    while (!check(Tok::Eof)) {
        if (check(Tok::KwKaam)) {
            try {
                prog.funcs.push_back(parseFunction());
            } catch (ParseError&) {
                syncTop();
            }
        } else {
            d_.error(cur().pos, "expected a function definition ('kaam') at top level, found " +
                                    tokDesc(cur()));
            advance();
            syncTop();
        }
    }
    return prog;
}

Type Parser::parseType(const std::string& what) {
    if (!isTypeTok(cur().kind)) {
        fail(cur().pos, "expected a type (int32, int64, float64, bool, void) " + what +
                            ", found " + tokDesc(cur()));
    }
    return tokType(advance().kind);
}

Function Parser::parseFunction() {
    advance();  // 'kaam'
    Function f;
    f.ret = parseType("as the return type after 'kaam'");
    const Token& name = expect(Tok::Ident, "expected a function name");
    f.name = name.text;
    f.pos = name.pos;
    expect(Tok::LParen, "expected '(' after function name");
    if (!check(Tok::RParen)) {
        do {
            Param p;
            p.type = parseType("for the parameter");
            const Token& pn = expect(Tok::Ident, "expected a parameter name");
            p.name = pn.text;
            p.pos = pn.pos;
            f.params.push_back(p);
        } while (match(Tok::Comma));
    }
    expect(Tok::RParen, "expected ')' after parameters");
    parseBlock(f.body, &f.endPos, "the body of function '" + f.name + "'");
    return f;
}

// ---------------------------------------------------------------- statements

void Parser::parseBlock(std::vector<StmtPtr>& out, Pos* endPos, const std::string& what) {
    const Token& open = expect(Tok::KwShuro, "expected 'shuro' to begin " + what);
    Pos openPos = open.pos;
    while (!check(Tok::KwKhatam) && !check(Tok::Eof) && !check(Tok::KwKaam)) {
        size_t before = p_;
        try {
            parseStatement(out);
        } catch (ParseError&) {
            synchronize();
            if (p_ == before) advance();  // guarantee progress
        }
    }
    if (check(Tok::KwKhatam)) {
        if (endPos) *endPos = cur().pos;
        advance();
    } else {
        if (endPos) *endPos = cur().pos;
        d_.error(cur().pos, "expected 'khatam' to close the block opened at line " +
                                std::to_string(openPos.line) + ":" + std::to_string(openPos.col));
    }
}

void Parser::parseStatement(std::vector<StmtPtr>& out) {
    Pos start = cur().pos;
    Tok k = cur().kind;

    if (isTypeTok(k) && peek().kind != Tok::LParen) {
        parseDecl(out);
        return;
    }

    switch (k) {
        case Tok::KwAgar:
            out.push_back(parseIf());
            return;
        case Tok::KwJabtak:
            out.push_back(parseWhile());
            return;
        case Tok::KwLikho:
            out.push_back(parsePrint());
            return;
        case Tok::KwWapas: {
            advance();
            auto s = std::make_unique<Stmt>(StmtKind::Return, start);
            if (!check(Tok::Semi)) s->expr = parseExpr();
            expectSemi("'wapas'");
            out.push_back(std::move(s));
            return;
        }
        case Tok::KwRoko:
        case Tok::KwJari: {
            advance();
            auto s = std::make_unique<Stmt>(k == Tok::KwRoko ? StmtKind::Break : StmtKind::Continue,
                                            start);
            expectSemi(k == Tok::KwRoko ? "'roko'" : "'jari'");
            out.push_back(std::move(s));
            return;
        }
        case Tok::KwShuro: {
            auto s = std::make_unique<Stmt>(StmtKind::Block, start);
            parseBlock(s->body, nullptr, "a block");
            out.push_back(std::move(s));
            return;
        }
        case Tok::KwMedalo:
            fail(start, "'medalo' needs a variable name on its left (syntax: name medalo expression;)");
        case Tok::Ident:
            if (peek().kind == Tok::KwMedalo) {
                const Token& name = advance();
                advance();  // medalo
                auto s = std::make_unique<Stmt>(StmtKind::Assign, start);
                s->name = name.text;
                s->namePos = name.pos;
                s->expr = parseExpr();
                expectSemi("assignment");
                out.push_back(std::move(s));
                return;
            }
            break;
        default:
            break;
    }

    // expression statement (calls, or things like  x > 10;)
    auto s = std::make_unique<Stmt>(StmtKind::ExprStmt, start);
    s->expr = parseExpr();
    expectSemi("expression");
    out.push_back(std::move(s));
}

void Parser::parseDecl(std::vector<StmtPtr>& out) {
    const Token& ty = advance();
    Type t = tokType(ty.kind);
    if (t == Type::Void) d_.error(ty.pos, "a variable cannot have type 'void'");
    do {
        const Token& name = expect(Tok::Ident, "expected a variable name after the type");
        auto s = std::make_unique<Stmt>(StmtKind::VarDecl, ty.pos);
        s->declType = t;
        s->name = name.text;
        s->namePos = name.pos;
        if (match(Tok::KwMedalo)) s->expr = parseExpr();
        out.push_back(std::move(s));
    } while (match(Tok::Comma));
    expectSemi("variable declaration");
}

StmtPtr Parser::parseIf() {
    Pos start = advance().pos;  // 'agar'
    auto s = std::make_unique<Stmt>(StmtKind::If, start);
    expect(Tok::LParen, "expected '(' after 'agar'");
    s->expr = parseExpr();
    expect(Tok::RParen, "expected ')' after the condition");
    parseBlock(s->body, nullptr, "the body of 'agar'");
    if (match(Tok::KwMagar)) {
        s->hasElse = true;
        if (check(Tok::KwShuro)) {
            parseBlock(s->elseBody, nullptr, "the body of 'magar'");
        } else {
            parseStatement(s->elseBody);  // 'magar agar ...' chains, or a single statement
        }
    }
    return s;
}

StmtPtr Parser::parseWhile() {
    Pos start = advance().pos;  // 'jabtak'
    auto s = std::make_unique<Stmt>(StmtKind::While, start);
    expect(Tok::LParen, "expected '(' after 'jabtak'");
    s->expr = parseExpr();
    expect(Tok::RParen, "expected ')' after the condition");
    parseBlock(s->body, nullptr, "the body of 'jabtak'");
    return s;
}

StmtPtr Parser::parsePrint() {
    Pos start = advance().pos;  // 'likho'
    auto s = std::make_unique<Stmt>(StmtKind::Print, start);
    expect(Tok::LParen, "expected '(' after 'likho'");
    if (!check(Tok::RParen)) {
        do {
            s->args.push_back(parseExpr());
        } while (match(Tok::Comma));
    }
    expect(Tok::RParen, "expected ')' to close 'likho'");
    match(Tok::Semi);  // the semicolon after likho(...) is optional
    return s;
}

// ---------------------------------------------------------------- expressions

namespace {
ExprPtr makeBinary(BinOp op, Pos opPos, ExprPtr l, ExprPtr r) {
    auto e = std::make_unique<Expr>(ExprKind::Binary, opPos);
    e->start = l->start;
    e->bop = op;
    e->lhs = std::move(l);
    e->rhs = std::move(r);
    return e;
}
}  // namespace

ExprPtr Parser::parseExpr() { return parseOr(); }

ExprPtr Parser::parseOr() {
    ExprPtr l = parseAnd();
    while (check(Tok::OrOr)) {
        Pos p = advance().pos;
        l = makeBinary(BinOp::Or, p, std::move(l), parseAnd());
    }
    return l;
}

ExprPtr Parser::parseAnd() {
    ExprPtr l = parseEquality();
    while (check(Tok::AndAnd)) {
        Pos p = advance().pos;
        l = makeBinary(BinOp::And, p, std::move(l), parseEquality());
    }
    return l;
}

ExprPtr Parser::parseEquality() {
    ExprPtr l = parseRelational();
    while (check(Tok::EqEq) || check(Tok::NotEq)) {
        const Token& op = advance();
        l = makeBinary(op.kind == Tok::EqEq ? BinOp::Eq : BinOp::Ne, op.pos, std::move(l),
                       parseRelational());
    }
    return l;
}

ExprPtr Parser::parseRelational() {
    ExprPtr l = parseAdditive();
    while (check(Tok::Lt) || check(Tok::Le) || check(Tok::Gt) || check(Tok::Ge)) {
        const Token& op = advance();
        BinOp b = op.kind == Tok::Lt ? BinOp::Lt
                  : op.kind == Tok::Le ? BinOp::Le
                  : op.kind == Tok::Gt ? BinOp::Gt
                                       : BinOp::Ge;
        l = makeBinary(b, op.pos, std::move(l), parseAdditive());
    }
    return l;
}

ExprPtr Parser::parseAdditive() {
    ExprPtr l = parseMultiplicative();
    while (check(Tok::Plus) || check(Tok::Minus)) {
        const Token& op = advance();
        l = makeBinary(op.kind == Tok::Plus ? BinOp::Add : BinOp::Sub, op.pos, std::move(l),
                       parseMultiplicative());
    }
    return l;
}

ExprPtr Parser::parseMultiplicative() {
    ExprPtr l = parseUnary();
    while (check(Tok::Star) || check(Tok::Slash) || check(Tok::Percent)) {
        const Token& op = advance();
        BinOp b = op.kind == Tok::Star ? BinOp::Mul : op.kind == Tok::Slash ? BinOp::Div : BinOp::Mod;
        l = makeBinary(b, op.pos, std::move(l), parseUnary());
    }
    return l;
}

ExprPtr Parser::parseUnary() {
    if (check(Tok::Minus) || check(Tok::Bang)) {
        const Token& op = advance();
        auto e = std::make_unique<Expr>(ExprKind::Unary, op.pos);
        e->uop = op.kind == Tok::Minus ? UnOp::Neg : UnOp::Not;
        e->lhs = parseUnary();
        return e;
    }
    return parsePrimary();
}

ExprPtr Parser::parsePrimary() {
    const Token& t = cur();
    switch (t.kind) {
        case Tok::IntLit: {
            advance();
            auto e = std::make_unique<Expr>(ExprKind::IntLit, t.pos);
            e->ival = t.ival;
            e->str = t.text;
            return e;
        }
        case Tok::FloatLit: {
            advance();
            auto e = std::make_unique<Expr>(ExprKind::FloatLit, t.pos);
            e->str = t.text;
            e->fval = std::stod(t.text);
            return e;
        }
        case Tok::KwSach:
        case Tok::KwJhoot: {
            advance();
            auto e = std::make_unique<Expr>(ExprKind::BoolLit, t.pos);
            e->bval = (t.kind == Tok::KwSach);
            return e;
        }
        case Tok::StrLit: {
            advance();
            auto e = std::make_unique<Expr>(ExprKind::StrLit, t.pos);
            e->str = t.text;
            return e;
        }
        case Tok::Ident: {
            advance();
            if (check(Tok::LParen)) {
                advance();
                auto e = std::make_unique<Expr>(ExprKind::Call, t.pos);
                e->str = t.text;
                if (!check(Tok::RParen)) {
                    do {
                        e->args.push_back(parseExpr());
                    } while (match(Tok::Comma));
                }
                expect(Tok::RParen, "expected ')' after the arguments of '" + t.text + "'");
                return e;
            }
            auto e = std::make_unique<Expr>(ExprKind::Var, t.pos);
            e->str = t.text;
            return e;
        }
        case Tok::LParen: {
            advance();
            ExprPtr e = parseExpr();
            expect(Tok::RParen, "expected ')' to close the parenthesized expression");
            return e;
        }
        case Tok::KwInt32:
        case Tok::KwInt64:
        case Tok::KwFloat64:
        case Tok::KwBool:
        case Tok::KwVoid: {
            if (peek().kind != Tok::LParen) {
                fail(t.pos, "unexpected type name " + tokDesc(t) +
                                " in an expression (a cast looks like int32(x))");
            }
            advance();
            advance();  // '('
            auto e = std::make_unique<Expr>(ExprKind::Cast, t.pos);
            e->castTo = tokType(t.kind);
            e->lhs = parseExpr();
            expect(Tok::RParen, "expected ')' to close the cast");
            return e;
        }
        default:
            fail(t.pos, "expected an expression, found " + tokDesc(t));
    }
}
