// ast.h - the Citu abstract syntax tree.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "common.h"

enum class ExprKind { IntLit, FloatLit, BoolLit, StrLit, Var, Unary, Binary, Call, Cast };
enum class BinOp { Add, Sub, Mul, Div, Mod, Lt, Le, Gt, Ge, Eq, Ne, And, Or };
enum class UnOp { Neg, Not };

inline const char* binOpText(BinOp op) {
    switch (op) {
        case BinOp::Add: return "+";
        case BinOp::Sub: return "-";
        case BinOp::Mul: return "*";
        case BinOp::Div: return "/";
        case BinOp::Mod: return "%";
        case BinOp::Lt: return "<";
        case BinOp::Le: return "<=";
        case BinOp::Gt: return ">";
        case BinOp::Ge: return ">=";
        case BinOp::Eq: return "==";
        case BinOp::Ne: return "!=";
        case BinOp::And: return "&&";
        case BinOp::Or: return "||";
    }
    return "?";
}

struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

struct Expr {
    ExprKind kind;
    Pos pos;    // primary location (operator for binary, name for var/call)
    Pos start;  // leftmost location of the whole expression
    Type type = Type::Error;  // filled in by the semantic analyzer

    long long ival = 0;   // IntLit
    double fval = 0;      // FloatLit
    bool bval = false;    // BoolLit
    std::string str;      // StrLit contents, FloatLit text, Var/Call name
    BinOp bop = BinOp::Add;
    UnOp uop = UnOp::Neg;
    Type castTo = Type::Error;  // Cast target type
    ExprPtr lhs, rhs;           // Binary operands; Unary/Cast operand is lhs
    std::vector<ExprPtr> args;  // Call arguments

    Expr(ExprKind k, Pos p) : kind(k), pos(p), start(p) {}
};

enum class StmtKind { VarDecl, Assign, If, While, Print, Return, Break, Continue, ExprStmt, Block };

struct Stmt;
using StmtPtr = std::unique_ptr<Stmt>;

struct Stmt {
    StmtKind kind;
    Pos pos;      // start of the statement
    Pos namePos;  // position of the variable name (VarDecl / Assign)

    Type declType = Type::Error;  // VarDecl
    std::string name;             // VarDecl / Assign target
    ExprPtr expr;                 // initializer, assigned value, condition, return value, expression
    std::vector<StmtPtr> body;    // If/While body, Block contents
    std::vector<StmtPtr> elseBody;
    bool hasElse = false;
    std::vector<ExprPtr> args;    // Print arguments

    Stmt(StmtKind k, Pos p) : kind(k), pos(p), namePos(p) {}
};

struct Param {
    Type type = Type::Error;
    std::string name;
    Pos pos;
};

struct Function {
    std::string name;
    Type ret = Type::Void;
    std::vector<Param> params;
    std::vector<StmtPtr> body;
    Pos pos;     // position of the function name
    Pos endPos;  // position of the closing 'khatam'
};

struct Program {
    std::vector<Function> funcs;
};
