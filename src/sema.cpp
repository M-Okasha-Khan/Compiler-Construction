// sema.cpp - scoping, type checking, flow checks and -Wall warnings.
#include "sema.h"

#include <algorithm>
#include <climits>

namespace {

// Implicit conversions: same type, or widening int32 -> int64 -> float64.
bool assignable(Type from, Type to) {
    if (from == Type::Error || to == Type::Error) return true;
    if (from == to) return true;
    if (from == Type::Int32 && (to == Type::Int64 || to == Type::Float64)) return true;
    if (from == Type::Int64 && to == Type::Float64) return true;
    return false;
}

Type promote(Type a, Type b) {
    if (a == Type::Float64 || b == Type::Float64) return Type::Float64;
    if (a == Type::Int64 || b == Type::Int64) return Type::Int64;
    return Type::Int32;
}

bool anyTerminates(const std::vector<StmtPtr>& v);
bool anyReturns(const std::vector<StmtPtr>& v);

// Does control never fall through the end of this statement?
bool terminates(const Stmt& s) {
    switch (s.kind) {
        case StmtKind::Return:
        case StmtKind::Break:
        case StmtKind::Continue:
            return true;
        case StmtKind::Block:
            return anyTerminates(s.body);
        case StmtKind::If:
            return s.hasElse && anyTerminates(s.body) && anyTerminates(s.elseBody);
        default:
            return false;
    }
}

bool anyTerminates(const std::vector<StmtPtr>& v) {
    for (const auto& s : v)
        if (terminates(*s)) return true;
    return false;
}

// Does every path through this statement execute a 'wapas'?
bool returns(const Stmt& s) {
    switch (s.kind) {
        case StmtKind::Return:
            return true;
        case StmtKind::Block:
            return anyReturns(s.body);
        case StmtKind::If:
            return s.hasElse && anyReturns(s.body) && anyReturns(s.elseBody);
        default:
            return false;
    }
}

bool anyReturns(const std::vector<StmtPtr>& v) {
    for (const auto& s : v)
        if (returns(*s)) return true;
    return false;
}

}  // namespace

// ---------------------------------------------------------------- scopes

void Sema::pushScope() { scopes_.emplace_back(); }

void Sema::popScope() {
    for (const auto& kv : scopes_.back()) {
        const Symbol& s = kv.second;
        if (s.param || s.used) continue;
        if (s.assigned)
            d_.warning(s.pos, "variable '" + kv.first + "' set but not used");
        else
            d_.warning(s.pos, "unused variable '" + kv.first + "'");
    }
    scopes_.pop_back();
}

Sema::Symbol* Sema::lookup(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) return &f->second;
    }
    return nullptr;
}

Sema::Symbol* Sema::declare(const std::string& name, Type type, Pos pos, bool isParam, bool* dup) {
    auto& scope = scopes_.back();
    auto it = scope.find(name);
    if (it != scope.end()) {
        if (isParam)
            d_.error(pos, "duplicate parameter '" + name + "'");
        else
            d_.error(pos, "redeclaration of '" + name + "' in the same scope (previous declaration at line " +
                              std::to_string(it->second.pos.line) + ")");
        if (dup) *dup = true;
        return &it->second;
    }
    Symbol s;
    s.type = type;
    s.pos = pos;
    s.param = isParam;
    return &scope.emplace(name, s).first->second;
}

// ---------------------------------------------------------------- program level

void Sema::run() {
    collectFunctions();
    for (auto& f : prog_.funcs) checkFunction(f);
}

void Sema::collectFunctions() {
    for (auto& f : prog_.funcs) {
        auto it = funcs_.find(f.name);
        if (it != funcs_.end()) {
            d_.error(f.pos, "redefinition of function '" + f.name + "' (first defined at line " +
                                std::to_string(it->second.pos.line) + ")");
            continue;
        }
        FuncSig sig;
        sig.ret = f.ret;
        sig.pos = f.pos;
        for (auto& p : f.params) {
            if (p.type == Type::Void) d_.error(p.pos, "parameter '" + p.name + "' cannot have type 'void'");
            sig.params.push_back(p.type);
        }
        funcs_[f.name] = sig;
    }

    auto m = funcs_.find("main");
    if (m == funcs_.end()) {
        d_.error(Pos{}, "entry point not found: define one with  kaam int32 main() shuro ... khatam");
    } else {
        if (!m->second.params.empty())
            d_.error(m->second.pos, "the entry point 'main' must not take parameters");
        if (m->second.ret != Type::Int32 && m->second.ret != Type::Void)
            d_.error(m->second.pos, "the entry point 'main' must return int32 or void");
    }
}

void Sema::checkFunction(Function& f) {
    cur_ = &f;
    loopDepth_ = 0;
    pushScope();
    for (auto& p : f.params) declare(p.name, p.type, p.pos, true, nullptr);
    checkStmts(f.body);
    if (f.ret != Type::Void && !anyReturns(f.body)) {
        d_.error(f.endPos, "control reaches end of non-void function '" + f.name + "' (missing 'wapas')");
    }
    popScope();
    cur_ = nullptr;
}

// ---------------------------------------------------------------- statements

void Sema::checkStmts(std::vector<StmtPtr>& stmts) {
    bool dead = false, warned = false;
    for (auto& s : stmts) {
        if (dead && !warned) {
            d_.warning(s->pos, "unreachable code");
            warned = true;
        }
        checkStmt(*s);
        if (terminates(*s)) dead = true;
    }
}

void Sema::checkConv(Type from, Type to, Pos at, const std::string& ctx) {
    if (assignable(from, to)) return;
    std::string msg = std::string("cannot convert '") + typeName(from) + "' to '" + typeName(to) + "' " + ctx;
    if (isNumeric(from) && isNumeric(to))
        msg += std::string(" (narrowing needs an explicit cast, e.g. ") + typeName(to) + "(expr))";
    d_.error(at, msg);
}

void Sema::checkStmt(Stmt& s) {
    switch (s.kind) {
        case StmtKind::VarDecl: {
            bool dup = false;
            Symbol* sym = declare(s.name, s.declType, s.namePos, false, &dup);
            if (s.expr) {
                if (!dup) sym->initializing = true;
                Type t = checkValue(*s.expr);
                if (!dup) sym->initializing = false;
                checkConv(t, s.declType, s.expr->start, "in the initializer of '" + s.name + "'");
            }
            break;
        }
        case StmtKind::Assign: {
            Symbol* sym = lookup(s.name);
            Type vt = checkValue(*s.expr);
            if (!sym) {
                if (funcs_.count(s.name))
                    d_.error(s.namePos, "cannot assign to '" + s.name + "': it is a function");
                else
                    d_.error(s.namePos, "assignment to undeclared variable '" + s.name + "'");
                break;
            }
            sym->assigned = true;
            checkConv(vt, sym->type, s.expr->start, "in assignment to '" + s.name + "'");
            break;
        }
        case StmtKind::If:
        case StmtKind::While: {
            bool isWhile = s.kind == StmtKind::While;
            Type ct = checkValue(*s.expr);
            if (ct != Type::Bool && ct != Type::Error) {
                d_.error(s.expr->start, std::string("condition of '") + (isWhile ? "jabtak" : "agar") +
                                            "' must be bool, got '" + typeName(ct) + "'");
            }
            if (isWhile) ++loopDepth_;
            pushScope();
            checkStmts(s.body);
            popScope();
            if (isWhile) --loopDepth_;
            if (s.hasElse) {
                pushScope();
                checkStmts(s.elseBody);
                popScope();
            }
            break;
        }
        case StmtKind::Print:
            for (auto& a : s.args) {
                if (a->kind == ExprKind::StrLit)
                    a->type = Type::Str;
                else
                    checkValue(*a);
            }
            break;
        case StmtKind::Return: {
            Type want = cur_ ? cur_->ret : Type::Void;
            const std::string fname = cur_ ? cur_->name : "?";
            if (s.expr) {
                Type t = checkValue(*s.expr);
                if (want == Type::Void)
                    d_.error(s.expr->start, "void function '" + fname + "' should not return a value");
                else
                    checkConv(t, want, s.expr->start, "in 'wapas' of function '" + fname + "'");
            } else if (want != Type::Void) {
                d_.error(s.pos, "non-void function '" + fname + "' must return a value of type '" +
                                    typeName(want) + "'");
            }
            break;
        }
        case StmtKind::Break:
            if (loopDepth_ == 0) d_.error(s.pos, "'roko' used outside of a 'jabtak' loop");
            break;
        case StmtKind::Continue:
            if (loopDepth_ == 0) d_.error(s.pos, "'jari' used outside of a 'jabtak' loop");
            break;
        case StmtKind::ExprStmt: {
            Type t = checkExpr(*s.expr);
            if (s.expr->kind != ExprKind::Call && t != Type::Error)
                d_.warning(s.expr->start, "statement has no effect");
            break;
        }
        case StmtKind::Block:
            pushScope();
            checkStmts(s.body);
            popScope();
            break;
    }
}

// ---------------------------------------------------------------- expressions

Type Sema::checkValue(Expr& e) {
    Type t = checkExpr(e);
    if (t == Type::Void) {
        d_.error(e.start, "void value not allowed here: function '" + e.str + "' returns void");
        e.type = Type::Error;
        return Type::Error;
    }
    return t;
}

Type Sema::checkExpr(Expr& e) {
    switch (e.kind) {
        case ExprKind::IntLit:
            e.type = (e.ival > INT_MAX) ? Type::Int64 : Type::Int32;
            break;
        case ExprKind::FloatLit:
            e.type = Type::Float64;
            break;
        case ExprKind::BoolLit:
            e.type = Type::Bool;
            break;
        case ExprKind::StrLit:
            d_.error(e.pos, "a string literal can only be used directly as an argument of 'likho'");
            e.type = Type::Error;
            break;
        case ExprKind::Var: {
            Symbol* s = lookup(e.str);
            if (!s) {
                if (funcs_.count(e.str))
                    d_.error(e.pos, "'" + e.str + "' is a function, not a variable (call it as " + e.str + "(...))");
                else
                    d_.error(e.pos, "undeclared variable '" + e.str + "'");
                e.type = Type::Error;
                break;
            }
            s->used = true;
            if (s->initializing) {
                d_.error(e.pos, "variable '" + e.str + "' is used in its own initializer");
                e.type = Type::Error;
                break;
            }
            e.type = s->type;
            break;
        }
        case ExprKind::Unary: {
            Type t = checkValue(*e.lhs);
            if (t == Type::Error) {
                e.type = Type::Error;
            } else if (e.uop == UnOp::Neg) {
                if (isNumeric(t)) {
                    e.type = t;
                } else {
                    d_.error(e.pos, std::string("invalid operand to unary '-' (have '") + typeName(t) + "')");
                    e.type = Type::Error;
                }
            } else {
                if (t == Type::Bool) {
                    e.type = Type::Bool;
                } else {
                    d_.error(e.pos, std::string("invalid operand to '!' (have '") + typeName(t) +
                                        "'; expected bool)");
                    e.type = Type::Error;
                }
            }
            break;
        }
        case ExprKind::Binary: {
            Type l = checkValue(*e.lhs);
            Type r = checkValue(*e.rhs);
            if (l == Type::Error || r == Type::Error) {
                e.type = Type::Error;
                break;
            }
            auto invalid = [&](const std::string& hint) {
                d_.error(e.pos, std::string("invalid operands to binary '") + binOpText(e.bop) + "' (have '" +
                                    typeName(l) + "' and '" + typeName(r) + "')" + hint);
                e.type = Type::Error;
            };
            switch (e.bop) {
                case BinOp::Add:
                case BinOp::Sub:
                case BinOp::Mul:
                    if (isNumeric(l) && isNumeric(r)) e.type = promote(l, r);
                    else invalid("");
                    break;
                case BinOp::Div:
                case BinOp::Mod:
                    if (e.bop == BinOp::Mod && !(isInteger(l) && isInteger(r))) {
                        invalid(" ('%' needs integer operands)");
                    } else if (!(isNumeric(l) && isNumeric(r))) {
                        invalid("");
                    } else {
                        e.type = promote(l, r);
                        if (isInteger(e.type) && e.rhs->kind == ExprKind::IntLit && e.rhs->ival == 0) {
                            d_.error(e.rhs->pos, e.bop == BinOp::Div ? "division by zero" : "modulo by zero");
                            e.type = Type::Error;
                        }
                    }
                    break;
                case BinOp::Lt:
                case BinOp::Le:
                case BinOp::Gt:
                case BinOp::Ge:
                    if (isNumeric(l) && isNumeric(r)) e.type = Type::Bool;
                    else invalid(" (ordering needs numeric operands)");
                    break;
                case BinOp::Eq:
                case BinOp::Ne:
                    if ((isNumeric(l) && isNumeric(r)) || (l == Type::Bool && r == Type::Bool))
                        e.type = Type::Bool;
                    else
                        invalid("");
                    break;
                case BinOp::And:
                case BinOp::Or:
                    if (l == Type::Bool && r == Type::Bool) e.type = Type::Bool;
                    else invalid(" (logical operators need bool operands)");
                    break;
            }
            break;
        }
        case ExprKind::Call: {
            auto it = funcs_.find(e.str);
            if (it == funcs_.end()) {
                if (lookup(e.str))
                    d_.error(e.pos, "'" + e.str + "' is a variable, not a function");
                else
                    d_.error(e.pos, "call to undeclared function '" + e.str + "'");
                for (auto& a : e.args) checkValue(*a);
                e.type = Type::Error;
                break;
            }
            const FuncSig& sig = it->second;
            std::vector<Type> at;
            for (auto& a : e.args) at.push_back(checkValue(*a));
            if (at.size() < sig.params.size()) {
                d_.error(e.pos, "too few arguments to function '" + e.str + "' (expected " +
                                    std::to_string(sig.params.size()) + ", got " + std::to_string(at.size()) + ")");
            } else if (at.size() > sig.params.size()) {
                d_.error(e.pos, "too many arguments to function '" + e.str + "' (expected " +
                                    std::to_string(sig.params.size()) + ", got " + std::to_string(at.size()) + ")");
            }
            size_t n = std::min(at.size(), sig.params.size());
            for (size_t i = 0; i < n; ++i) {
                checkConv(at[i], sig.params[i], e.args[i]->start,
                          "in argument " + std::to_string(i + 1) + " of call to '" + e.str + "'");
            }
            e.type = sig.ret;
            break;
        }
        case ExprKind::Cast: {
            Type t = checkValue(*e.lhs);
            if (!isNumeric(e.castTo)) {
                d_.error(e.pos, std::string("cannot cast to '") + typeName(e.castTo) +
                                    "' (only int32, int64 and float64 casts exist)");
                e.type = Type::Error;
            } else if (t == Type::Error) {
                e.type = Type::Error;
            } else if (!isNumeric(t)) {
                d_.error(e.pos, std::string("cannot cast '") + typeName(t) + "' to '" + typeName(e.castTo) + "'");
                e.type = Type::Error;
            } else {
                e.type = e.castTo;
            }
            break;
        }
    }
    return e.type;
}
