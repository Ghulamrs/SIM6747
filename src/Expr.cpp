// Expr.cpp - the evaluator of Expr.h: the text read into a tree (so that && || ?: evaluate only what C evaluates, and
// a condition's syntax is checked before a breakpoint is set), then the tree evaluated over the host's program.
#include "Expr.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace gride { namespace expr {

namespace {

// ---- the types C makes ------------------------------------------------------------------------------------------
TypeRef make(Type::Kind kind, uint64_t size, bool isSigned, const std::string &name, bool isChar = false) {
    std::shared_ptr<Type> t = std::make_shared<Type>();
    t->kind = kind; t->size = size; t->isSigned = isSigned; t->name = name; t->isChar = isChar;
    return t;
}

TypeRef intType() { static const TypeRef t = make(Type::Integer, 4, true, "int"); return t; }

// the integer type of a size and sign, by C's name for it in the host's sizes
TypeRef integerOf(uint64_t size, bool isSigned, const Model &m) {
    if (size <= 4) return isSigned ? intType() : make(Type::Integer, 4, false, "unsigned int");
    if (m.longSize == 8) return make(Type::Integer, 8, isSigned, isSigned ? "long" : "unsigned long");
    return make(Type::Integer, 8, isSigned, isSigned ? "long long" : "unsigned long long");
}

TypeRef sizeType(const Model &m) {
    return m.sizeTSize == 8 ? make(Type::Integer, 8, false, m.longSize == 8 ? "unsigned long" : "unsigned long long")
                            : make(Type::Integer, 4, false, "unsigned int");
}

TypeRef ptrdiffType(const Model &m) {
    return m.sizeTSize == 8 ? make(Type::Integer, 8, true, m.longSize == 8 ? "long" : "long long") : intType();
}

bool isIntegral(const TypeRef &t) { return t && (t->kind == Type::Integer || t->kind == Type::Bool || t->kind == Type::Enum); }
bool isArithmetic(const TypeRef &t) { return isIntegral(t) || (t && t->kind == Type::Real); }
bool isScalar(const TypeRef &t) { return isArithmetic(t) || (t && t->kind == Type::Pointer); }

uint64_t sizeOf(const TypeRef &t, const Model &m) {
    if (!t) return 0;
    if (t->kind == Type::Pointer && t->size == 0) return static_cast<uint64_t>(m.pointerSize);
    if (t->kind == Type::Array && t->size == 0 && t->target) return t->count * sizeOf(t->target, m);
    return t->size;
}

// bits cut to the type's width, a signed type's sign carried up to 64
uint64_t fit(uint64_t bits, const TypeRef &t, const Model &m) {
    if (t->kind == Type::Bool) return bits != 0;
    const uint64_t size = t->kind == Type::Pointer ? static_cast<uint64_t>(m.pointerSize) : t->size;
    if (size == 0 || size >= 8) return bits;
    const int width = static_cast<int>(size * 8);
    const uint64_t mask = (1ull << width) - 1;
    bits &= mask;
    if (t->isSigned && (t->kind == Type::Integer || t->kind == Type::Enum) && (bits >> (width - 1)) & 1) bits |= ~mask;
    return bits;
}

// C's integer promotions: anything narrower than int, a bool and an enum, to int (or to unsigned int when an enum's
// values do not fit an int)
TypeRef promote(const TypeRef &t, const Model &m) {
    if (t->kind == Type::Bool) return intType();
    if (t->kind == Type::Enum) return integerOf(t->size < 4 ? 4 : t->size, t->isSigned || t->size < 4, m);
    if (t->kind == Type::Integer && t->size < 4) return intType();
    return t;
}

// C's usual arithmetic conversions: the type two operands of a binary operator are both taken to
TypeRef usual(TypeRef a, TypeRef b, const Model &m) {
    if (a->kind == Type::Real || b->kind == Type::Real) {
        uint64_t size = 0;
        if (a->kind == Type::Real) size = a->size;
        if (b->kind == Type::Real && b->size > size) size = b->size;
        return size <= 4 ? make(Type::Real, 4, true, "float") : size == 8 ? make(Type::Real, 8, true, "double")
                                                                           : make(Type::Real, size, true, "long double");
    }
    a = promote(a, m); b = promote(b, m);
    if (a->isSigned == b->isSigned) return a->size >= b->size ? a : b;
    const TypeRef &u = a->isSigned ? b : a, &s = a->isSigned ? a : b;
    if (u->size >= s->size) return u;
    return s;
}

// ---- the text ---------------------------------------------------------------------------------------------------
enum class Tok { End, Number, Char, Name, Register, Punct };

struct Token {
    Tok kind = Tok::End;
    std::string text;
    size_t at = 0;
};

bool nameStart(char c) { return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool nameChar(char c) { return nameStart(c) || (c >= '0' && c <= '9'); }

// the text cut into tokens; false (and where) at a character C has no token for
bool tokens(const std::string &s, std::vector<Token> &out, size_t &bad) {
    static const char *const twos[] = { "->", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "++", "--" };
    size_t i = 0;
    while (i < s.size()) {
        const char c = s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { i++; continue; }
        Token t;
        t.at = i;
        if ((c >= '0' && c <= '9') || (c == '.' && i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9')) {
            size_t j = i;
            const bool hex = c == '0' && j + 1 < s.size() && (s[j + 1] == 'x' || s[j + 1] == 'X');
            while (j < s.size()) {
                const char d = s[j];
                if (nameChar(d) || d == '.') { j++; continue; }
                // an exponent's sign: 1e-3, 0x1p+4
                if ((d == '+' || d == '-') && j > i && ((!hex && (s[j - 1] == 'e' || s[j - 1] == 'E')) || (hex && (s[j - 1] == 'p' || s[j - 1] == 'P')))) { j++; continue; }
                break;
            }
            t.kind = Tok::Number; t.text = s.substr(i, j - i); i = j;
        } else if (c == '\'') {
            size_t j = i + 1;
            while (j < s.size() && s[j] != '\'') j += s[j] == '\\' ? 2 : 1;
            if (j >= s.size()) { bad = i; return false; }
            t.kind = Tok::Char; t.text = s.substr(i + 1, j - i - 1); i = j + 1;
        } else if (nameStart(c)) {
            size_t j = i;
            for (;;) {
                while (j < s.size() && nameChar(s[j])) j++;
                if (j + 2 < s.size() && s[j] == ':' && s[j + 1] == ':' && (nameStart(s[j + 2]) || s[j + 2] == '~')) { j += 3; continue; }
                break;
            }
            t.kind = Tok::Name; t.text = s.substr(i, j - i); i = j;
        } else if ((c == '@' || c == '$') && i + 1 < s.size() && nameChar(s[i + 1])) {
            size_t j = i + 1;
            while (j < s.size() && nameChar(s[j])) j++;
            t.kind = Tok::Register; t.text = s.substr(i, j - i); i = j;
        } else {
            t.kind = Tok::Punct;
            bool two = false;
            for (const char *w : twos) if (s.compare(i, 2, w) == 0) { t.text = w; two = true; break; }
            if (!two) {
                if (std::strchr("()[].+-*/%<>!~&|^?:=,", c) == nullptr) { bad = i; return false; }
                t.text = std::string(1, c);
            }
            i += t.text.size();
        }
        out.push_back(t);
    }
    Token end;
    end.at = s.size();
    out.push_back(end);
    return true;
}

// ---- the tree ---------------------------------------------------------------------------------------------------
enum class Op { Number, Real, Char, Name, Register, Member, Arrow, Index, Deref, Address, Unary, SizeofExpr, SizeofType,
                Cast, Binary, And, Or, Cond };

// a type as written in a cast or a sizeof: C's basic type, a tag (struct account), or a name (a typedef, a class),
// and the stars after it
struct TypeName {
    std::string basic, tag, name;
    int stars = 0;
};

struct Node {
    Op op = Op::Number;
    std::string text;                 // a name, a register, a member, an operator, a number's spelling
    TypeName type;
    std::unique_ptr<Node> a, b, c;
    size_t at = 0;
};

typedef std::unique_ptr<Node> NodeP;

bool typeWord(const std::string &w) {
    static const char *const words[] = { "void", "char", "short", "int", "long", "float", "double", "signed", "unsigned",
                                         "_Bool", "bool", "const", "volatile", "struct", "union", "enum", "class", "__int64" };
    for (const char *k : words) if (w == k) return true;
    return false;
}

class Parser {
public:
    Parser(const std::string &text, const std::vector<Token> &t, Host *host) : text_(text), t_(t), host_(host) {}

    NodeP parse(std::string &error) {
        NodeP n = conditional();
        if (n && peek().kind != Tok::End) { fail(peek()); n.reset(); }
        if (!n) error = error_;
        return n;
    }

private:
    const std::string &text_;
    const std::vector<Token> &t_;
    Host *host_;
    size_t i_ = 0;
    std::string error_;

    const Token &peek(size_t k = 0) const { return t_[i_ + k < t_.size() ? i_ + k : t_.size() - 1]; }
    bool is(const char *p, size_t k = 0) const { return peek(k).kind == Tok::Punct && peek(k).text == p; }
    bool eat(const char *p) { if (!is(p)) return false; i_++; return true; }

    NodeP fail(const Token &at) {
        if (error_.empty()) {
            if (at.kind == Tok::Punct && (at.text == "=" || at.text == "++" || at.text == "--"))
                error_ = "'" + at.text + "' changes the program: a watch or a condition only reads it (set a variable with the debugger's own command)";
            else if (at.kind == Tok::Punct && at.text == ",") error_ = "A syntax error in expression, near `" + text_.substr(at.at) + "'. (the comma is not taken here)";
            else error_ = "A syntax error in expression, near `" + text_.substr(at.at) + "'.";
        }
        return NodeP();
    }

    NodeP node(Op op, const Token &at) { NodeP n(new Node); n->op = op; n->at = at.at; return n; }

    NodeP conditional() {
        NodeP c = binary(0);
        if (!c || !is("?")) return c;
        const Token &q = peek();
        i_++;
        NodeP a = conditional();
        if (!a) return a;
        if (!eat(":")) return fail(peek());
        NodeP b = conditional();
        if (!b) return b;
        NodeP n = node(Op::Cond, q);
        n->a = std::move(c); n->b = std::move(a); n->c = std::move(b);
        return n;
    }

    // C's binary operators, loosest first
    static int levelOf(const std::string &op) {
        static const char *const levels[][5] = {
            { "||" }, { "&&" }, { "|" }, { "^" }, { "&" }, { "==", "!=" }, { "<", ">", "<=", ">=" }, { "<<", ">>" },
            { "+", "-" }, { "*", "/", "%" } };
        for (int l = 0; l < 10; l++)
            for (const char *o : levels[l]) if (o != nullptr && op == o) return l;
        return -1;
    }

    NodeP binary(int level) {
        if (level == 10) return unary();
        NodeP left = binary(level + 1);
        while (left && peek().kind == Tok::Punct && levelOf(peek().text) == level) {
            const Token &op = peek();
            i_++;
            NodeP right = binary(level + 1);
            if (!right) return right;
            NodeP n = node(op.text == "&&" ? Op::And : op.text == "||" ? Op::Or : Op::Binary, op);
            n->text = op.text;
            n->a = std::move(left); n->b = std::move(right);
            left = std::move(n);
        }
        return left;
    }

    // whether the name after '(' is a type's: a word of C's types; with a host, a name that is no variable of its but a
    // type of the program's; with none (a syntax check), one that stars and ')' follow, or ')' and then an operand
    bool typeAhead() {
        const Token &t = peek();
        if (t.kind != Tok::Name) return false;
        if (typeWord(t.text)) return true;
        if (host_ != nullptr) {
            Value v;
            if (host_->variable(t.text, v)) return false;
            return host_->typeNamed(t.text) != nullptr;
        }
        size_t k = 1;
        while (is("*", k)) k++;
        if (!is(")", k)) return false;
        if (k > 1) return true;
        const Token &after = peek(k + 1);
        return after.kind == Tok::Name || after.kind == Tok::Number || after.kind == Tok::Char || after.kind == Tok::Register ||
               (after.kind == Tok::Punct && (after.text == "(" || after.text == "!" || after.text == "~"));
    }

    // a type name, up to the ')' after it (eaten)
    bool typeName(TypeName &tn) {
        int sign = 0, shorts = 0, longs = 0;
        std::string base;
        bool any = false;
        while (peek().kind == Tok::Name) {
            const std::string w = peek().text;
            if (w == "const" || w == "volatile") { i_++; continue; }
            if (w == "struct" || w == "union" || w == "enum" || w == "class") {
                if (any || peek(1).kind != Tok::Name) { fail(peek()); return false; }
                tn.tag = w; tn.name = peek(1).text; i_ += 2; any = true; continue;
            }
            if (w == "signed" || w == "unsigned") { sign = w == "signed" ? 1 : 2; i_++; any = true; continue; }
            if (w == "short") { shorts++; i_++; any = true; continue; }
            if (w == "long") { longs++; i_++; any = true; continue; }
            if (w == "void" || w == "char" || w == "int" || w == "float" || w == "double" || w == "_Bool" || w == "bool" || w == "__int64") {
                if (!base.empty()) { fail(peek()); return false; }
                base = w; i_++; any = true; continue;
            }
            if (!any) { tn.name = w; i_++; any = true; continue; }       // a typedef's name, a class's
            break;
        }
        if (!any) { fail(peek()); return false; }
        if (tn.tag.empty() && tn.name.empty()) {
            if (base == "void") tn.basic = "void";
            else if (base == "_Bool" || base == "bool") tn.basic = "bool";
            else if (base == "char") tn.basic = sign == 1 ? "signed char" : sign == 2 ? "unsigned char" : "char";
            else if (base == "float") tn.basic = "float";
            else if (base == "double") tn.basic = longs ? "long double" : "double";
            else if (base == "__int64") tn.basic = sign == 2 ? "unsigned long long" : "long long";
            else tn.basic = std::string(sign == 2 ? "unsigned " : "") + (shorts ? "short" : longs >= 2 ? "long long" : longs ? "long" : "int");
        }
        for (;;) {
            if (eat("*")) { tn.stars++; continue; }
            if (peek().kind == Tok::Name && (peek().text == "const" || peek().text == "volatile")) { i_++; continue; }
            break;
        }
        if (!eat(")")) { fail(peek()); return false; }
        return true;
    }

    NodeP unary() {
        const Token &t = peek();
        if (t.kind == Tok::Punct && (t.text == "-" || t.text == "+" || t.text == "!" || t.text == "~" || t.text == "*" || t.text == "&")) {
            i_++;
            NodeP a = unary();
            if (!a) return a;
            NodeP n = node(t.text == "*" ? Op::Deref : t.text == "&" ? Op::Address : Op::Unary, t);
            n->text = t.text;
            n->a = std::move(a);
            return n;
        }
        if (t.kind == Tok::Punct && (t.text == "++" || t.text == "--")) return fail(t);
        if (t.kind == Tok::Name && t.text == "sizeof") {
            i_++;
            if (is("(")) {
                i_++;
                if (typeAhead()) {                      // sizeof (type)
                    NodeP n = node(Op::SizeofType, t);
                    if (!typeName(n->type)) return NodeP();
                    return n;
                }
                i_--;                                   // sizeof (x): an expression in parentheses
            }
            NodeP a = unary();
            if (!a) return a;
            NodeP n = node(Op::SizeofExpr, t);
            n->a = std::move(a);
            return n;
        }
        if (is("(") && peek(1).kind == Tok::Name) {
            i_++;
            if (typeAhead()) {                          // (type) operand
                NodeP n = node(Op::Cast, t);
                if (!typeName(n->type)) return NodeP();
                NodeP a = unary();
                if (!a) return a;
                n->a = std::move(a);
                return n;
            }
            i_--;
        }
        return postfix();
    }

    NodeP postfix() {
        NodeP n = primary();
        while (n) {
            const Token &t = peek();
            if (eat("[")) {
                NodeP index = conditional();
                if (!index) return index;
                if (!eat("]")) return fail(peek());
                NodeP x = node(Op::Index, t);
                x->a = std::move(n); x->b = std::move(index);
                n = std::move(x);
            } else if (is(".") || is("->")) {
                i_++;
                if (peek().kind != Tok::Name) return fail(peek());
                NodeP x = node(t.text == "." ? Op::Member : Op::Arrow, t);
                x->text = peek().text;
                i_++;
                x->a = std::move(n);
                n = std::move(x);
            } else if (is("++") || is("--") || is("(")) {
                return fail(t);
            } else break;
        }
        return n;
    }

    NodeP primary() {
        const Token &t = peek();
        switch (t.kind) {
        case Tok::Number: { NodeP n = node(Op::Number, t); n->text = t.text; i_++; return n; }
        case Tok::Char: { NodeP n = node(Op::Char, t); n->text = t.text; i_++; return n; }
        case Tok::Register: { NodeP n = node(Op::Register, t); n->text = t.text; i_++; return n; }
        case Tok::Name:
            if (typeWord(t.text) || t.text == "sizeof") return fail(t);
            { NodeP n = node(Op::Name, t); n->text = t.text; i_++; return n; }
        case Tok::Punct:
            if (t.text == "(") {
                i_++;
                NodeP n = conditional();
                if (!n) return n;
                if (!eat(")")) return fail(peek());
                return n;
            }
            return fail(t);
        default:
            return fail(t);
        }
    }
};

NodeP parse(const std::string &text, Host *host, std::string &error) {
    std::vector<Token> t;
    size_t bad = 0;
    if (!tokens(text, t, bad)) { error = "Invalid character '" + text.substr(bad, 1) + "' in expression."; return NodeP(); }
    if (t.size() == 1) { error = "A syntax error in expression, near `'."; return NodeP(); }
    Parser p(text, t, host);
    return p.parse(error);
}

// ---- the evaluation ---------------------------------------------------------------------------------------------
Value failed(const std::string &why) { Value v; v.error = why; return v; }

Value number(uint64_t bits, const TypeRef &t) { Value v; v.ok = true; v.type = t; v.bits = bits; return v; }

std::string hex(uint64_t a) { char b[32]; std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(a)); return b; }

class Evaluator {
public:
    explicit Evaluator(Host &h) : h_(h), m_(h.model()) {}

    Value eval(const Node &n);

    Value load(const Value &v) {
        if (!v.ok || !v.lvalue) return v;
        const TypeRef &t = v.type;
        if (t->kind == Type::Array) { Value r = number(v.address, pointerTo(t->target, m_)); return r; }
        if (t->kind == Type::Function) return number(v.address, pointerTo(t, m_));
        if (t->kind == Type::Record || t->kind == Type::Other || t->kind == Type::Void) return v;
        uint64_t size = sizeOf(t, m_);
        if (size == 0 || size > 16) return failed("Cannot read a value of type " + t->name + ".");
        unsigned char b[16] = { 0 };
        if (!h_.read(v.address, b, static_cast<size_t>(size))) return failed("Cannot access memory at address " + hex(v.address));
        Value r;
        r.ok = true; r.type = t;
        if (t->kind == Type::Real) {
            if (size == 4) { float f; std::memcpy(&f, b, 4); r.real = f; }
            else if (size == 8) { double d; std::memcpy(&d, b, 8); r.real = d; }
            else return failed("Cannot read a value of type " + t->name + ".");
            return r;
        }
        uint64_t bits = 0;
        for (size_t k = static_cast<size_t>(size < 8 ? size : 8); k-- > 0;) bits = (bits << 8) | b[k];
        r.bits = fit(bits, t, m_);
        return r;
    }

    // a C++ reference is the object it refers to
    Value referent(Value v) {
        if (v.ok && v.lvalue && v.type && v.type->kind == Type::Pointer && v.type->isReference && v.type->target) {
            Value p = load(v);
            if (!p.ok) return p;
            v.address = p.bits; v.type = v.type->target; v.held = false;
        }
        return v;
    }

    Value convert(const Value &from, const TypeRef &to) {
        Value v = load(from);
        if (!v.ok) return v;
        const TypeRef &t = v.type;
        switch (to->kind) {
        case Type::Void: { Value r; r.ok = true; r.type = to; return r; }
        case Type::Bool:
        case Type::Integer:
        case Type::Enum:
            if (t->kind == Type::Real) {
                // toward zero, as C converts; what no 64-bit integer holds is held at the nearest end
                const double r = v.real;
                uint64_t bits = 0;
                if (r != r) bits = 0;
                else if (r >= 18446744073709551615.0) bits = ~0ull;
                else if (r >= 9223372036854775808.0) bits = static_cast<uint64_t>(r);
                else if (r <= -9223372036854775808.0) bits = 0x8000000000000000ull;
                else bits = static_cast<uint64_t>(static_cast<int64_t>(r));
                if (to->kind == Type::Bool) bits = r != 0;
                return number(fit(bits, to, m_), to);
            }
            if (isScalar(t)) return number(fit(v.bits, to, m_), to);
            break;
        case Type::Real:
            if (t->kind == Type::Real || isIntegral(t)) {
                Value r; r.ok = true; r.type = to;
                r.real = t->kind == Type::Real ? v.real : t->isSigned ? static_cast<double>(static_cast<int64_t>(v.bits)) : static_cast<double>(v.bits);
                if (to->size == 4) r.real = static_cast<float>(r.real);
                return r;
            }
            break;
        case Type::Pointer:
            if (isIntegral(t) || t->kind == Type::Pointer) return number(fit(v.bits, to, m_), to);
            break;
        default:
            // to the same aggregate type: the object itself
            if (v.lvalue && t->hosted && to->hosted && t->host == to->host && t->hostModule == to->hostModule && t->hostName == to->hostName) return v;
            break;
        }
        return failed("Invalid cast.");
    }

    bool truth(const Value &from, bool &yes, std::string &error) {
        Value v = load(from);
        if (!v.ok) { error = v.error; return false; }
        if (v.type->kind == Type::Real) { yes = v.real != 0; return true; }
        if (isScalar(v.type)) { yes = v.bits != 0; return true; }
        error = "Argument to a condition is not a number or a pointer: " + v.type->name + ".";
        return false;
    }

private:
    Host &h_;
    Model m_;

    TypeRef resolve(const TypeName &tn, std::string &error) {
        TypeRef t;
        if (!tn.basic.empty()) t = basicType(tn.basic, m_);
        else if (!tn.tag.empty()) {
            t = h_.typeNamed(tn.tag + " " + tn.name);
            if (!t) t = h_.typeNamed(tn.name);
            if (!t) { error = "No " + tn.tag + " type named " + tn.name + "."; return nullptr; }
        } else {
            t = h_.typeNamed(tn.name);
            if (!t) { error = "No symbol \"" + tn.name + "\" in current context."; return nullptr; }
        }
        for (int k = 0; k < tn.stars; k++) t = pointerTo(t, m_);
        return t;
    }

    Value literal(const std::string &s) {
        std::string digits = s;
        bool hexadecimal = false, octal = false;
        if (digits.size() > 2 && digits[0] == '0' && (digits[1] == 'n' || digits[1] == 'N')) digits = digits.substr(2);   // cdb's 0n25
        else if (digits.size() > 2 && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) hexadecimal = true;
        else if (digits.size() > 1 && digits[0] == '0' && digits[1] >= '0' && digits[1] <= '9') octal = true;
        const bool real = hexadecimal ? digits.find_first_of("pP") != std::string::npos
                                      : digits.find_first_of(".eE") != std::string::npos;
        if (real) {
            char *end = nullptr;
            const double d = std::strtod(digits.c_str(), &end);
            const std::string suffix = end;
            Value v; v.ok = true;
            if (suffix == "f" || suffix == "F") { v.type = make(Type::Real, 4, true, "float"); v.real = static_cast<float>(d); }
            else if (suffix.empty() || suffix == "l" || suffix == "L") { v.type = make(Type::Real, 8, true, "double"); v.real = d; }
            else return failed("Invalid number \"" + s + "\".");
            return v;
        }
        errno = 0;
        char *end = nullptr;
        const unsigned long long n = std::strtoull(digits.c_str(), &end, hexadecimal ? 16 : octal ? 8 : 10);
        if (errno == ERANGE) return failed("Numeric constant too large.");
        std::string suffix = end;
        bool u = false;
        int longs = 0;
        for (char c : suffix) {
            if (c == 'u' || c == 'U') { if (u) return failed("Invalid number \"" + s + "\"."); u = true; }
            else if (c == 'l' || c == 'L') longs++;
            else return failed("Invalid number \"" + s + "\".");
        }
        if (longs > 2) return failed("Invalid number \"" + s + "\".");
        // C's list for a constant: the first type of these its value fits (C99 6.4.4.1); a decimal one never goes unsigned
        // by itself but at the last step
        struct Choice { uint64_t size; bool isSigned; };
        std::vector<Choice> list;
        const uint64_t ls = static_cast<uint64_t>(m_.longSize);
        const bool any = hexadecimal || octal;
        if (longs == 0) { if (!u) list.push_back({ 4, true }); if (u || any) list.push_back({ 4, false }); }
        if (longs <= 1) { if (!u) list.push_back({ ls, true }); if (u || any) list.push_back({ ls, false }); }
        if (!u) list.push_back({ 8, true });
        list.push_back({ 8, false });
        for (const Choice &c : list) {
            const uint64_t most = c.size >= 8 ? (c.isSigned ? 0x7fffffffffffffffull : ~0ull)
                                              : (c.isSigned ? (1ull << (c.size * 8 - 1)) - 1 : (1ull << (c.size * 8)) - 1);
            if (n > most) continue;
            TypeRef t;
            if (c.size == 4) t = c.isSigned ? intType() : make(Type::Integer, 4, false, "unsigned int");
            else if (c.size == ls && longs == 1) t = make(Type::Integer, ls, c.isSigned, c.isSigned ? "long" : "unsigned long");
            else t = integerOf(c.size, c.isSigned, m_);
            return number(n, t);
        }
        return failed("Numeric constant too large.");
    }

    Value character(const std::string &s) {
        if (s.empty()) return failed("Empty character constant.");
        unsigned v = 0;
        size_t i = 0;
        if (s[0] != '\\') { v = static_cast<unsigned char>(s[0]); i = 1; }
        else if (s.size() >= 2) {
            const char e = s[1];
            i = 2;
            switch (e) {
            case 'n': v = '\n'; break; case 't': v = '\t'; break; case 'r': v = '\r'; break; case 'a': v = '\a'; break;
            case 'b': v = '\b'; break; case 'f': v = '\f'; break; case 'v': v = '\v'; break;
            case '\\': v = '\\'; break; case '\'': v = '\''; break; case '"': v = '"'; break; case '?': v = '?'; break;
            case 'x': {
                v = 0;
                while (i < s.size() && std::strchr("0123456789abcdefABCDEF", s[i]) != nullptr) {
                    const char d = s[i++];
                    v = v * 16 + static_cast<unsigned>(d <= '9' ? d - '0' : (d | 0x20) - 'a' + 10);
                }
                break;
            }
            default:
                if (e >= '0' && e <= '7') {
                    v = 0; i = 1;
                    for (int k = 0; k < 3 && i < s.size() && s[i] >= '0' && s[i] <= '7'; k++) v = v * 8 + static_cast<unsigned>(s[i++] - '0');
                } else v = static_cast<unsigned char>(e);
            }
        }
        if (i != s.size()) return failed("Invalid character constant '" + s + "'.");
        // C's 'A' is an int; its value that of a char (cl's and cl6x's chars are signed)
        return number(fit(m_.charSigned ? static_cast<uint64_t>(static_cast<int64_t>(static_cast<signed char>(v))) : (v & 0xff), intType(), m_), intType());
    }

    Value name(const Node &n) {
        if (n.text == "true" || n.text == "false") return number(n.text == "true" ? 1 : 0, intType());
        Value v;
        if (h_.variable(n.text, v)) { v.ok = true; return referent(v); }
        if (n.text == "NULL" || n.text == "nullptr") return number(0, intType());
        if (v.error.empty()) v.error = "No symbol \"" + n.text + "\" in current context.";
        v.ok = false;
        return v;
    }

    Value member(const Value &base, const std::string &m, bool arrow) {
        Value b = base;
        // gdb's leniency, both ways: '.' on a pointer to a struct, '->' on a struct
        if (b.ok && (arrow || (!b.lvalue || b.type->kind != Type::Record))) {
            Value p = load(b);
            if (!p.ok) return p;
            if (p.type->kind == Type::Pointer && p.type->target && p.type->target->kind == Type::Record) {
                b = Value(); b.ok = true; b.lvalue = true; b.address = p.bits; b.type = p.type->target;
            } else if (arrow && !(p.lvalue && p.type->kind == Type::Record)) {
                return failed("The -> operator needs a pointer to a struct, and this is " + p.type->name + ".");
            }
        }
        if (!b.ok) return b;
        if (!b.lvalue || b.type->kind != Type::Record) return failed("Attempt to extract a component of a value that is not a structure.");
        uint64_t offset = 0;
        TypeRef t;
        if (!h_.member(*b.type, m, offset, t) || !t) return failed("There is no member named " + m + ".");
        Value r = b;
        r.address = b.address + offset; r.type = t;
        return referent(r);
    }

    Value index(const Value &base, const Value &at) {
        int64_t k = 0;
        Value i = load(at);
        if (!i.ok) return i;
        if (!isIntegral(i.type)) return failed("An index must be an integer, and this is " + i.type->name + ".");
        k = i.type->isSigned ? static_cast<int64_t>(i.bits) : static_cast<int64_t>(i.bits);
        Value out;
        if (h_.element(base, k, out)) { out.ok = true; return referent(out); }
        if (!out.error.empty()) return failed(out.error);
        if (base.lvalue && base.type->kind == Type::Array && base.type->count > 0 && h_.checkBounds() &&
            (k < 0 || static_cast<uint64_t>(k) >= base.type->count))
            return failed("Index " + std::to_string(k) + " is out of range: the array has " + std::to_string(base.type->count) + " elements.");
        Value p = load(base);
        if (!p.ok) return p;
        if (p.type->kind != Type::Pointer || !p.type->target) return failed("cannot subscript something of type `" + p.type->name + "'");
        const uint64_t size = sizeOf(p.type->target, m_);
        if (size == 0 || p.type->target->kind == Type::Function || p.type->target->kind == Type::Void)
            return failed("cannot subscript something of type `" + p.type->name + "'");
        Value r;
        r.ok = true; r.lvalue = true; r.type = p.type->target;
        r.address = p.bits + static_cast<uint64_t>(k) * size;
        return referent(r);
    }

    Value unaryOp(const std::string &op, const Value &from) {
        if (op == "!") {
            bool yes = false; std::string why;
            if (!truth(from, yes, why)) return failed(why);
            return number(yes ? 0 : 1, intType());
        }
        Value v = load(from);
        if (!v.ok) return v;
        if (!isArithmetic(v.type)) return failed("Argument to arithmetic operation not a number or boolean.");
        if (v.type->kind == Type::Real) {
            if (op == "~") return failed("Argument to complement operation not an integer, boolean.");
            Value r = v; if (op == "-") r.real = -r.real;
            return r;
        }
        const TypeRef t = promote(v.type, m_);
        const uint64_t bits = fit(v.bits, t, m_);
        if (op == "-") return number(fit(0 - bits, t, m_), t);
        if (op == "~") return number(fit(~bits, t, m_), t);
        return number(bits, t);
    }

    Value binaryOp(const std::string &op, const Value &l, const Value &r) {
        Value a = load(l), b = load(r);
        if (!a.ok) return a;
        if (!b.ok) return b;
        const TypeRef &ta = a.type, &tb = b.type;
        const bool pa = ta->kind == Type::Pointer, pb = tb->kind == Type::Pointer;
        // pointers: + and - of an integer, the difference of two, and the comparisons
        if ((op == "+" || op == "-") && (pa || pb)) {
            if (pa && pb) {
                if (op == "+") return failed("Two pointers cannot be added.");
                const uint64_t size = ta->target ? sizeOf(ta->target, m_) : 1;
                const int64_t diff = static_cast<int64_t>(a.bits - b.bits) / static_cast<int64_t>(size ? size : 1);
                const TypeRef t = ptrdiffType(m_);
                return number(fit(static_cast<uint64_t>(diff), t, m_), t);
            }
            const Value &p = pa ? a : b, &n = pa ? b : a;
            if (!isIntegral(n.type) || (op == "-" && pb)) return failed("Argument to arithmetic operation not a number or boolean.");
            uint64_t size = p.type->target ? sizeOf(p.type->target, m_) : 1;
            if (size == 0 || (p.type->target && p.type->target->kind == Type::Function)) size = 1;
            const uint64_t step = n.bits * size;
            return number(fit(op == "+" ? p.bits + step : p.bits - step, p.type, m_), p.type);
        }
        const bool compare = op == "==" || op == "!=" || op == "<" || op == ">" || op == "<=" || op == ">=";
        if (compare && (pa || pb)) {
            if (!(pa || isIntegral(ta)) || !(pb || isIntegral(tb))) return failed("Argument to comparison operation not a number, a pointer or a boolean.");
            const uint64_t x = a.bits, y = b.bits;
            const bool yes = op == "==" ? x == y : op == "!=" ? x != y : op == "<" ? x < y : op == ">" ? x > y : op == "<=" ? x <= y : x >= y;
            return number(yes ? 1 : 0, intType());
        }
        if (!isArithmetic(ta) || !isArithmetic(tb)) return failed("Argument to arithmetic operation not a number or boolean.");
        const bool shift = op == "<<" || op == ">>";
        const bool integral = shift || op == "%" || op == "&" || op == "|" || op == "^";
        if (integral && (!isIntegral(ta) || !isIntegral(tb))) return failed("Integral type expected for operator " + op + ".");
        const TypeRef t = shift ? promote(ta, m_) : usual(ta, tb, m_);
        if (t->kind == Type::Real) {
            const double x = ta->kind == Type::Real ? a.real : ta->isSigned ? static_cast<double>(static_cast<int64_t>(a.bits)) : static_cast<double>(a.bits);
            const double y = tb->kind == Type::Real ? b.real : tb->isSigned ? static_cast<double>(static_cast<int64_t>(b.bits)) : static_cast<double>(b.bits);
            if (compare) {
                const bool yes = op == "==" ? x == y : op == "!=" ? x != y : op == "<" ? x < y : op == ">" ? x > y : op == "<=" ? x <= y : x >= y;
                return number(yes ? 1 : 0, intType());
            }
            if (op == "/" && y == 0) return failed("Division by zero");
            Value v; v.ok = true; v.type = t;
            v.real = op == "+" ? x + y : op == "-" ? x - y : op == "*" ? x * y : x / y;
            if (t->size == 4) v.real = static_cast<float>(v.real);
            return v;
        }
        // integers: both converted to t, the result cut to it
        const uint64_t x = fit(a.bits, t, m_);
        const uint64_t y = shift ? b.bits : fit(b.bits, t, m_);
        if (compare) {
            bool yes;
            if (t->isSigned) {
                const int64_t sx = static_cast<int64_t>(x), sy = static_cast<int64_t>(y);
                yes = op == "==" ? sx == sy : op == "!=" ? sx != sy : op == "<" ? sx < sy : op == ">" ? sx > sy : op == "<=" ? sx <= sy : sx >= sy;
            } else yes = op == "==" ? x == y : op == "!=" ? x != y : op == "<" ? x < y : op == ">" ? x > y : op == "<=" ? x <= y : x >= y;
            return number(yes ? 1 : 0, intType());
        }
        uint64_t z = 0;
        if (op == "+") z = x + y;
        else if (op == "-") z = x - y;
        else if (op == "*") z = x * y;
        else if (op == "/" || op == "%") {
            if (y == 0) return failed("Division by zero");
            if (t->isSigned) {
                const int64_t sx = static_cast<int64_t>(x), sy = static_cast<int64_t>(y);
                if (sy == -1) z = op == "/" ? 0 - x : 0;                 // INT64_MIN / -1 kept from trapping
                else z = static_cast<uint64_t>(op == "/" ? sx / sy : sx % sy);
            } else z = op == "/" ? x / y : x % y;
        }
        else if (op == "&") z = x & y;
        else if (op == "|") z = x | y;
        else if (op == "^") z = x ^ y;
        else if (shift) {
            const int64_t count = tb->isSigned ? static_cast<int64_t>(b.bits) : static_cast<int64_t>(b.bits & 0x7fffffffffffffffull);
            const int64_t width = static_cast<int64_t>(t->size * 8);
            if (count < 0) return failed("A negative shift count.");
            if (op == "<<") z = count >= width ? 0 : x << count;
            else if (count >= width) z = t->isSigned && static_cast<int64_t>(x) < 0 ? ~0ull : 0;
            else z = t->isSigned ? static_cast<uint64_t>(static_cast<int64_t>(x) >> count) : x >> count;
        }
        return number(fit(z, t, m_), t);
    }
};

Value Evaluator::eval(const Node &n) {
    switch (n.op) {
    case Op::Number: return literal(n.text);
    case Op::Char: return character(n.text);
    case Op::Real: return literal(n.text);
    case Op::Name: return name(n);
    case Op::Register: {
        Value v;
        if (h_.registerNamed(n.text.substr(1), v)) { v.ok = true; return v; }
        return failed(n.text[0] == '@' ? "Bad register error at '" + n.text + "'" : "There is no register named " + n.text + ".");
    }
    case Op::Member:
    case Op::Arrow: {
        Value b = eval(*n.a);
        if (!b.ok) return b;
        return member(b, n.text, n.op == Op::Arrow);
    }
    case Op::Index: {
        Value b = eval(*n.a);
        if (!b.ok) return b;
        Value i = eval(*n.b);
        if (!i.ok) return i;
        return index(b, i);
    }
    case Op::Deref: {
        Value v = load(eval(*n.a));
        if (!v.ok) return v;
        if (v.type->kind != Type::Pointer || !v.type->target || v.type->target->kind == Type::Void)
            return failed("Attempt to take contents of a non-pointer value.");
        Value r;
        r.ok = true; r.lvalue = true; r.address = v.bits; r.type = v.type->target;
        return r;
    }
    case Op::Address: {
        Value v = eval(*n.a);
        if (!v.ok) return v;
        if (!v.lvalue || v.held) return failed("Attempt to take address of value not located in memory.");
        return number(v.address, pointerTo(v.type, m_));
    }
    case Op::Unary: {
        Value v = eval(*n.a);
        if (!v.ok) return v;
        return unaryOp(n.text, v);
    }
    case Op::SizeofExpr: {
        Value v = eval(*n.a);
        if (!v.ok) return v;
        const uint64_t size = sizeOf(v.type, m_);
        if (size == 0 || v.type->kind == Type::Function) return failed("The size of " + v.type->name + " is not known.");
        return number(size, sizeType(m_));
    }
    case Op::SizeofType: {
        std::string why;
        TypeRef t = resolve(n.type, why);
        if (!t) return failed(why);
        const uint64_t size = t->kind == Type::Void ? 1 : sizeOf(t, m_);
        if (size == 0) return failed("The size of " + t->name + " is not known.");
        return number(size, sizeType(m_));
    }
    case Op::Cast: {
        std::string why;
        TypeRef t = resolve(n.type, why);
        if (!t) return failed(why);
        Value v = eval(*n.a);
        if (!v.ok) return v;
        return convert(v, t);
    }
    case Op::Binary: {
        Value a = eval(*n.a);
        if (!a.ok) return a;
        Value b = eval(*n.b);
        if (!b.ok) return b;
        return binaryOp(n.text, a, b);
    }
    case Op::And:
    case Op::Or: {
        bool x = false, y = false;
        std::string why;
        if (!truth(eval(*n.a), x, why)) return failed(why);
        if (n.op == Op::And ? !x : x) return number(x ? 1 : 0, intType());
        if (!truth(eval(*n.b), y, why)) return failed(why);
        return number(y ? 1 : 0, intType());
    }
    case Op::Cond: {
        bool x = false;
        std::string why;
        if (!truth(eval(*n.a), x, why)) return failed(why);
        return eval(x ? *n.b : *n.c);
    }
    }
    return failed("A syntax error in expression.");
}

}  // namespace

// ---- the interface ----------------------------------------------------------------------------------------------
TypeRef basicType(const std::string &name, const Model &m) {
    const uint64_t ls = static_cast<uint64_t>(m.longSize);
    if (name == "void") return make(Type::Void, 1, false, "void");
    if (name == "bool" || name == "_Bool") return make(Type::Bool, 1, false, name);
    if (name == "char") return make(Type::Integer, 1, m.charSigned, "char", true);
    if (name == "signed char") return make(Type::Integer, 1, true, name, true);
    if (name == "unsigned char") return make(Type::Integer, 1, false, name, true);
    if (name == "short" || name == "short int" || name == "signed short") return make(Type::Integer, 2, true, "short");
    if (name == "unsigned short" || name == "unsigned short int") return make(Type::Integer, 2, false, "unsigned short");
    if (name == "int" || name == "signed" || name == "signed int") return intType();
    if (name == "unsigned" || name == "unsigned int") return make(Type::Integer, 4, false, "unsigned int");
    if (name == "long" || name == "long int" || name == "signed long") return make(Type::Integer, ls, true, "long");
    if (name == "unsigned long" || name == "unsigned long int") return make(Type::Integer, ls, false, "unsigned long");
    if (name == "long long" || name == "long long int" || name == "__int64" || name == "int64") return make(Type::Integer, 8, true, "long long");
    if (name == "unsigned long long" || name == "unsigned long long int" || name == "unsigned __int64" || name == "unsigned int64")
        return make(Type::Integer, 8, false, "unsigned long long");
    if (name == "float") return make(Type::Real, 4, true, "float");
    if (name == "double") return make(Type::Real, 8, true, "double");
    if (name == "long double") return make(Type::Real, static_cast<uint64_t>(m.longDoubleSize), true, "long double");
    return nullptr;
}

TypeRef pointerTo(const TypeRef &t, const Model &m) {
    std::shared_ptr<Type> p = std::make_shared<Type>();
    p->kind = Type::Pointer;
    p->size = static_cast<uint64_t>(m.pointerSize);
    p->target = t;
    const std::string &n = t ? t->name : std::string("void");
    if (t && t->kind == Type::Array) {
        // int (*)[5]
        std::string element = t->target ? t->target->name : std::string("?");
        p->name = element + " (*)[" + std::to_string(t->count) + "]";
    } else p->name = !n.empty() && n.back() == '*' ? n + "*" : n + " *";
    return p;
}

std::string syntaxError(const std::string &text) {
    std::string error;
    NodeP n = parse(text, nullptr, error);
    return n ? std::string() : error;
}

Value evaluate(const std::string &text, Host &host) {
    std::string error;
    NodeP n = parse(text, &host, error);
    if (!n) { Value v = failed(error); v.syntax = true; return v; }
    Evaluator e(host);
    return e.eval(*n);
}

Value load(const Value &v, Host &host) { Evaluator e(host); return e.load(v); }

bool truth(const Value &v, Host &host, bool &yes, std::string &error) { Evaluator e(host); return e.truth(v, yes, error); }

bool integer(const Value &v, Host &host, int64_t &out) {
    Evaluator e(host);
    Value r = e.load(v);
    if (!r.ok) return false;
    if (r.type->kind == Type::Real) { out = static_cast<int64_t>(r.real); return true; }
    if (!isScalar(r.type)) return false;
    out = static_cast<int64_t>(r.bits);
    return true;
}

Value convert(const Value &v, const TypeRef &to, Host &host) { Evaluator e(host); return e.convert(v, to); }

std::string text(const Value &v, bool compact) {
    char b[64];
    if (!v.ok || !v.type) return v.error;
    switch (v.type->kind) {
    case Type::Void: return "void";
    case Type::Bool: return v.bits ? "true" : "false";
    case Type::Real:
        if (compact) std::snprintf(b, sizeof b, v.type->size == 4 ? "%.9g" : "%.17g", v.real);
        else std::snprintf(b, sizeof b, "%g", v.real);
        return b;
    case Type::Pointer:
        if (compact) std::snprintf(b, sizeof b, "0x%016llx", static_cast<unsigned long long>(v.bits));
        else std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(v.bits));
        return b;
    case Type::Integer:
    case Type::Enum: {
        if (v.type->isSigned) std::snprintf(b, sizeof b, "%lld", static_cast<long long>(v.bits));
        else std::snprintf(b, sizeof b, "%llu", static_cast<unsigned long long>(v.bits));
        std::string out = b;
        if (v.type->isChar) {
            const unsigned char c = static_cast<unsigned char>(v.bits);
            if (c >= 32 && c < 127) out += compact ? std::string("('") + static_cast<char>(c) + "')" : std::string(" '") + static_cast<char>(c) + "'";
        }
        return out;
    }
    default:
        return "{...}";
    }
}

}}  // namespace gride::expr
