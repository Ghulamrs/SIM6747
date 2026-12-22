// Demangle.h's reader: a recursive descent over the Itanium C++ ABI's grammar ("External Names", 5.1), keeping the
// substitution table (5.1.8) and the template arguments T_ names (5.1.5.8) as it goes, and writing C++ as c++filt
// writes it - "char const*", "std::vector<int, std::allocator<int> > const&", "void (*)(int)". What it does not read
// (an expression in a template argument, decltype, a vendor qualifier) makes the whole name come back as it was given.
//
// A type is kept as the text before and after its declarator, so that a pointer or a reference to a function or an
// array goes inside: "void (" + "*" + ")(int)". The substitution candidates are every prefix of a nested name but
// the last, every template name before its arguments, and every type that is not a builtin one - qualified,
// pointed to, referred to, a function's, an array's - each as it is first finished.

#include "Demangle.h"

#include <cstring>

namespace dbg {

namespace {

struct Type {
    std::string head, tail;          // the text before and after the declarator: "void (*" and ")(int)"
    bool func = false, array = false, paren = false;
    bool ref = false;                // a reference, & or &&, at the top
    std::string str() const { return head + tail; }
};

Type named(const std::string &s) { Type t; t.head = s; return t; }

// one level deeper in the grammar while it lives: a name nested past 256 levels is not read
struct Deeper {
    int &d;
    explicit Deeper(int &x) : d(x) { ++d; }
    ~Deeper() { --d; }
    Deeper(const Deeper &) = delete;
    Deeper &operator=(const Deeper &) = delete;
};

// The last component of a name without its template arguments: the class a constructor is named after.
std::string lastComponent(const std::string &s) {
    std::string n = s;
    if (!n.empty() && n.back() == '>') {
        int depth = 0;
        for (size_t k = n.size(); k-- > 0;) {
            if (n[k] == '>') depth++;
            else if (n[k] == '<' && --depth == 0) { n.erase(k); break; }
        }
    }
    while (!n.empty() && n.back() == ' ') n.pop_back();
    size_t colon = n.rfind("::");
    return colon == std::string::npos ? n : n.substr(colon + 2);
}

struct Reader {
    const std::string &s;
    size_t at = 0;
    bool ok = true;
    int depth = 0;
    std::vector<Type> subs;          // the substitution candidates, in order: S_, S0_, S1_ ...
    std::vector<Type> targs;         // what T_, T0_ ... name: the template arguments of the name last read
    std::vector<bool> params;        // the top-level function's parameters: a reference or not
    bool function = false;           // the top-level name is a function's

    explicit Reader(const std::string &x) : s(x) {}
    char peek(size_t k = 0) const { return at + k < s.size() ? s[at + k] : '\0'; }
    bool eat(char c) { if (ok && peek() == c) { at++; return true; } return false; }
    void fail() { ok = false; }
    bool more() const { return ok && at < s.size(); }

    bool number(long long &n) {
        bool negative = eat('n');
        if (!(peek() >= '0' && peek() <= '9')) { fail(); return false; }
        n = 0;
        while (peek() >= '0' && peek() <= '9') n = n * 10 + (s[at++] - '0');
        if (negative) n = -n;
        return true;
    }

    std::string sourceName() {
        long long n = 0;
        if (!number(n) || n <= 0 || at + static_cast<size_t>(n) > s.size()) { fail(); return std::string(); }
        std::string id = s.substr(at, static_cast<size_t>(n));
        at += static_cast<size_t>(n);
        if (id.compare(0, 10, "_GLOBAL__N") == 0) return "(anonymous namespace)";
        return id;
    }

    // S_ is the first candidate, S0_ the second, S<base 36>_ the rest
    Type substitution() {
        at++;                                                   // the S
        const char c = peek();
        if (c == 'a') { at++; return named("std::allocator"); }
        if (c == 'b') { at++; return named("std::basic_string"); }
        if (c == 's') { at++; return named("std::string"); }
        if (c == 'i') { at++; return named("std::istream"); }
        if (c == 'o') { at++; return named("std::ostream"); }
        if (c == 'd') { at++; return named("std::iostream"); }
        size_t k = 0;
        if (!eat('_')) {
            size_t v = 0;
            while ((peek() >= '0' && peek() <= '9') || (peek() >= 'A' && peek() <= 'Z')) {
                const char d = s[at++];
                v = v * 36 + static_cast<size_t>(d <= '9' ? d - '0' : d - 'A' + 10);
            }
            if (!eat('_')) { fail(); return Type(); }
            k = v + 1;
        }
        if (k >= subs.size()) { fail(); return Type(); }
        return subs[k];
    }

    Type templateParam() {
        at++;                                                   // the T
        size_t k = 0;
        if (!eat('_')) {
            long long n = 0;
            if (!number(n) || n < 0 || !eat('_')) { fail(); return Type(); }
            k = static_cast<size_t>(n) + 1;
        }
        if (k >= targs.size()) { fail(); return Type(); }
        return targs[k];
    }

    std::string operatorName(bool &conversion) {
        static const char *const ops[][2] = {
            { "nw", "new" }, { "na", "new[]" }, { "dl", "delete" }, { "da", "delete[]" }, { "ps", "+" }, { "ng", "-" },
            { "ad", "&" }, { "de", "*" }, { "co", "~" }, { "pl", "+" }, { "mi", "-" }, { "ml", "*" }, { "dv", "/" },
            { "rm", "%" }, { "an", "&" }, { "or", "|" }, { "eo", "^" }, { "aS", "=" }, { "pL", "+=" }, { "mI", "-=" },
            { "mL", "*=" }, { "dV", "/=" }, { "rM", "%=" }, { "aN", "&=" }, { "oR", "|=" }, { "eO", "^=" }, { "ls", "<<" },
            { "rs", ">>" }, { "lS", "<<=" }, { "rS", ">>=" }, { "eq", "==" }, { "ne", "!=" }, { "lt", "<" }, { "gt", ">" },
            { "le", "<=" }, { "ge", ">=" }, { "ss", "<=>" }, { "nt", "!" }, { "aa", "&&" }, { "oo", "||" }, { "pp", "++" },
            { "mm", "--" }, { "cm", "," }, { "pm", "->*" }, { "pt", "->" }, { "cl", "()" }, { "ix", "[]" }, { "qu", "?" } };
        if (peek() == 'c' && peek(1) == 'v') {
            at += 2;
            conversion = true;
            return "operator " + type().str();
        }
        if (peek() == 'l' && peek(1) == 'i') { at += 2; return "operator\"\" " + sourceName(); }
        if (peek() == 'v' && peek(1) >= '0' && peek(1) <= '9') { at += 2; return "operator " + sourceName(); }
        for (const auto &o : ops)
            if (peek() == o[0][0] && peek(1) == o[0][1]) {
                at += 2;
                const char *t = o[1];
                return std::string("operator") + ((t[0] >= 'a' && t[0] <= 'z') ? " " : "") + t;
            }
        fail();
        return std::string();
    }

    // A name's last part: an operator, a constructor or destructor (named after cls), a source name, an unnamed type.
    std::string unqualified(const std::string &cls, bool &special) {
        eat('L');                                               // internal linkage (a static function): nothing to say
        const char c = peek();
        if (c >= '0' && c <= '9') return sourceName();
        if (c == 'C' && (peek(1) == '1' || peek(1) == '2' || peek(1) == '3' || peek(1) == '4' || peek(1) == '5')) {
            at += 2; special = true; return cls;
        }
        if (c == 'C' && peek(1) == 'I' && (peek(2) == '1' || peek(2) == '2')) { at += 3; type(); special = true; return cls; }
        if (c == 'D' && (peek(1) == '0' || peek(1) == '1' || peek(1) == '2' || peek(1) == '4' || peek(1) == '5')) {
            at += 2; special = true; return "~" + cls;
        }
        if (c == 'U' && peek(1) == 't') {                       // an unnamed type: Ut [n] _
            at += 2;
            long long n = -1;
            if (peek() != '_') number(n);
            if (!eat('_')) fail();
            return "{unnamed type#" + std::to_string(n + 2) + "}";
        }
        if (c == 'U' && peek(1) == 'l') {                       // a lambda: Ul <parameters> E [n] _
            at += 2;
            std::string ps = parameters('E');
            if (!eat('E')) fail();
            long long n = -1;
            if (peek() != '_') number(n);
            if (!eat('_')) fail();
            return "{lambda(" + ps + ")#" + std::to_string(n + 2) + "}";
        }
        if (c >= 'a' && c <= 'z') { bool conversion = false; std::string o = operatorName(conversion); if (conversion) special = true; return o; }
        fail();
        return std::string();
    }

    // <name>: the encoding's or a class type's. template: it ends with template arguments; special: it is a
    // constructor, destructor or conversion, which has no return type; quals: a member function's const (N K ... E).
    std::string name(bool forName, bool &templ, bool &special, std::string &quals) {
        templ = false; special = false;
        if (peek() == 'N') return nested(forName, templ, special, quals);
        if (peek() == 'Z') {                                    // a local name: Z <encoding> E <entity> [<discriminator>]
            at++;
            std::string outer = encoding(false);
            if (!eat('E')) { fail(); return std::string(); }
            std::string inner;
            if (eat('s')) inner = "string literal";
            else inner = name(forName, templ, special, quals);
            if (eat('_')) {                                     // a discriminator: _ <digit> or __ <number> _
                long long n = 0;
                if (eat('_')) { number(n); eat('_'); } else if (peek() >= '0' && peek() <= '9') at++;
            }
            return outer + "::" + inner;
        }
        std::string n;
        if (peek() == 'S' && peek(1) == 't') { at += 2; n = "std::" + unqualified(std::string(), special); }
        else if (peek() == 'S') {
            n = substitution().str();
            if (peek() != 'I') { fail(); return n; }            // only a template's name is substituted here
            n += templateArgs(forName);
            templ = true;
            return n;
        }
        else n = unqualified(std::string(), special);
        if (peek() == 'I') {
            subs.push_back(named(n));                           // the template's name
            n += templateArgs(forName);
            templ = true;
        }
        return n;
    }

    std::string nested(bool forName, bool &templ, bool &special, std::string &quals) {
        at++;                                                   // the N
        std::string q;
        if (eat('r')) q += " restrict";
        if (eat('V')) q += " volatile";
        if (eat('K')) q += " const";
        if (eat('R')) q += " &"; else if (eat('O')) q += " &&";
        quals = q;
        std::string cur;
        const Deeper guard(depth);
        while (more() && !eat('E')) {
            if (depth > 256) { fail(); break; }
            bool add = true;
            if (peek() == 'S' && peek(1) == 't') { at += 2; cur = "std"; add = false; }
            else if (peek() == 'S') { cur = substitution().str(); add = false; templ = false; }
            else if (peek() == 'T') { cur = templateParam().str(); templ = false; }
            else if (peek() == 'I') {
                if (cur.empty()) { fail(); break; }
                cur += templateArgs(forName);
                templ = true;
            }
            else if (peek() == 'D' && (peek(1) == 't' || peek(1) == 'T')) { fail(); break; }
            else if (peek() == 'M') { at++; continue; }        // a data member's closure prefix
            else {
                special = false;
                const std::string u = unqualified(lastComponent(cur), special);
                cur = cur.empty() ? u : cur + "::" + u;
                templ = false;
            }
            if (add && peek() != 'E') subs.push_back(named(cur));
        }
        return cur;
    }

    std::string templateArgs(bool forName) {
        at++;                                                   // the I
        std::vector<Type> args;
        std::string out = "<";
        while (more() && !eat('E')) {
            Type a = templateArg();
            if (!ok) break;
            out += (args.empty() ? "" : ", ") + a.str();
            args.push_back(a);
        }
        if (!out.empty() && out.back() == '>') out += ' ';
        out += '>';
        if (forName) targs = args;
        return out;
    }

    Type templateArg() {
        if (peek() == 'L') {                                    // a literal: L <type> <value> E, or L _Z <encoding> E
            at++;
            if (peek() == '_' && peek(1) == 'Z') { at += 2; Type t = named("&" + encoding(false)); if (!eat('E')) fail(); return t; }
            const std::string t = type().str();
            std::string v;
            if (eat('n')) v = "-";
            while (more() && peek() != 'E') v += s[at++];
            if (!eat('E')) { fail(); return Type(); }
            if (t == "bool") return named(v == "0" ? "false" : "true");
            if (t == "int") return named(v);
            if (t == "unsigned int") return named(v + "u");
            if (t == "long") return named(v + "l");
            if (t == "unsigned long") return named(v + "ul");
            if (t == "long long") return named(v + "ll");
            if (t == "unsigned long long") return named(v + "ull");
            return named("(" + t + ")" + v);
        }
        if (peek() == 'J') {                                    // a pack
            at++;
            std::string out;
            while (more() && !eat('E')) { Type a = templateArg(); out += (out.empty() ? "" : ", ") + a.str(); }
            return named(out);
        }
        if (peek() == 'X') { fail(); return Type(); }           // an expression: not read
        return type();
    }

    // the parameters up to end, as a function's list says them: "" for (void)
    std::string parameters(char end, std::vector<Type> *kept = nullptr) {
        std::vector<Type> ps;
        while (more() && peek() != end && peek() != '.') {
            if (end == 'E' && (peek() == 'R' || peek() == 'O') && peek(1) == 'E') break;   // a function type's ref-qualifier
            ps.push_back(type());
        }
        if (ps.size() == 1 && ps[0].str() == "void") ps.clear();
        std::string out;
        for (size_t k = 0; k < ps.size(); k++) out += (k ? ", " : "") + ps[k].str();
        if (kept) *kept = ps;
        return out;
    }

    static Type indirect(const Type &t, const char *sym) {
        Type r;
        if ((t.func || t.array) && !t.paren) { r.head = t.head + "(" + sym; r.tail = ")" + t.tail; r.paren = true; }
        else { r.head = t.head + sym; r.tail = t.tail; r.paren = t.paren; }
        return r;
    }

    Type builtin(const char *n) { at++; return named(n); }

    Type type() {
        if (!ok) return Type();
        const Deeper guard(depth);
        if (depth > 256) { fail(); return Type(); }
        const char c = peek();
        switch (c) {
        case 'v': return builtin("void");
        case 'w': return builtin("wchar_t");
        case 'b': return builtin("bool");
        case 'c': return builtin("char");
        case 'a': return builtin("signed char");
        case 'h': return builtin("unsigned char");
        case 's': return builtin("short");
        case 't': return builtin("unsigned short");
        case 'i': return builtin("int");
        case 'j': return builtin("unsigned int");
        case 'l': return builtin("long");
        case 'm': return builtin("unsigned long");
        case 'x': return builtin("long long");
        case 'y': return builtin("unsigned long long");
        case 'n': return builtin("__int128");
        case 'o': return builtin("unsigned __int128");
        case 'f': return builtin("float");
        case 'd': return builtin("double");
        case 'e': return builtin("long double");
        case 'g': return builtin("__float128");
        case 'z': return builtin("...");
        default: break;
        }
        Type t;
        if (c == 'P' || c == 'R' || c == 'O') {
            at++;
            const Type to = type();
            t = indirect(to, c == 'P' ? "*" : c == 'R' ? "&" : "&&");
            t.ref = c != 'P';
        } else if (c == 'K' || c == 'V' || c == 'r') {
            std::string q;
            if (eat('r')) q += " restrict";
            if (eat('V')) q += " volatile";
            if (eat('K')) q += " const";
            t = type();
            if (t.func) t.tail += q; else t.head += q;
        } else if (c == 'F') {
            at++;
            eat('Y');
            const Type ret = type();
            const std::string ps = parameters('E');
            std::string refq;
            if (eat('R')) refq = " &"; else if (eat('O')) refq = " &&";
            if (!eat('E')) { fail(); return Type(); }
            t.head = ret.str() + " ";
            t.tail = "(" + ps + ")" + refq;
            t.func = true;
        } else if (c == 'A') {
            at++;
            std::string dim;
            while (peek() >= '0' && peek() <= '9') dim += s[at++];
            if (!eat('_')) { fail(); return Type(); }
            const Type el = type();
            t.head = el.array || el.paren ? el.head : el.head + " ";
            t.tail = "[" + dim + "]" + el.tail;
            t.array = true;
            t.paren = el.paren;
        } else if (c == 'M') {
            at++;
            const Type cls = type();
            const Type mem = type();
            if (mem.func) { t.head = mem.head + "(" + cls.str() + "::*"; t.tail = ")" + mem.tail; t.paren = true; }
            else { t.head = mem.str() + " " + cls.str() + "::*"; }
        } else if (c == 'T') {
            t = templateParam();
            subs.push_back(t);
            if (peek() == 'I') t = named(t.str() + templateArgs(false));
            else { return t; }
        } else if (c == 'S' && peek(1) != 't') {
            t = substitution();
            if (peek() != 'I') { return t; }          // a substitution is not a candidate again
            t = named(t.str() + templateArgs(false));
        } else if (c == 'D') {
            const char d = peek(1);
            if (d == 'p') { at += 2; t = type(); }                    // a pack expanded: its types, as c++filt
            else if (d == 'n') { at += 2; return named("decltype(nullptr)"); }
            else if (d == 'a') { at += 2; return named("auto"); }
            else if (d == 'c') { at += 2; return named("decltype(auto)"); }
            else if (d == 'i') { at += 2; return named("char32_t"); }
            else if (d == 's') { at += 2; return named("char16_t"); }
            else if (d == 'u') { at += 2; return named("char8_t"); }
            else if (d == 'f') { at += 2; return named("decimal32"); }
            else if (d == 'd') { at += 2; return named("decimal64"); }
            else if (d == 'e') { at += 2; return named("decimal128"); }
            else if (d == 'h') { at += 2; return named("half"); }
            else { fail(); return Type(); }
        } else if (c == 'u') {
            at++;
            t = named(sourceName());
        } else if (c == 'N' || c == 'Z' || (c >= '0' && c <= '9') || (c == 'S' && peek(1) == 't')) {
            bool templ = false, special = false;
            std::string quals;
            t = named(name(false, templ, special, quals));
        } else { fail(); return Type(); }
        subs.push_back(t);
        return t;
    }

    // A call offset of a thunk: h <offset> _ or v <offset> _ <offset> _
    void callOffset() {
        long long n = 0;
        if (eat('h')) { number(n); if (!eat('_')) fail(); }
        else if (eat('v')) { number(n); if (!eat('_')) fail(); number(n); if (!eat('_')) fail(); }
        else fail();
    }

    // <encoding>: a function with its parameters, an object, or one of the special names
    std::string encoding(bool top) {
        if (peek() == 'T' && peek(1) != '_' && !(peek(1) >= '0' && peek(1) <= '9')) {
            const char k = peek(1);
            at += 2;
            if (k == 'V') return "vtable for " + type().str();
            if (k == 'T') return "VTT for " + type().str();
            if (k == 'I') return "typeinfo for " + type().str();
            if (k == 'S') return "typeinfo name for " + type().str();
            if (k == 'W') { bool a, b; std::string q; return "TLS wrapper function for " + name(false, a, b, q); }
            if (k == 'H') { bool a, b; std::string q; return "TLS init function for " + name(false, a, b, q); }
            if (k == 'h') { callOffset(); return "non-virtual thunk to " + encoding(false); }
            if (k == 'v') { callOffset(); return "virtual thunk to " + encoding(false); }
            if (k == 'c') { callOffset(); callOffset(); return "covariant return thunk to " + encoding(false); }
            fail();
            return std::string();
        }
        if (peek() == 'G' && peek(1) == 'V') { at += 2; bool a, b; std::string q; return "guard variable for " + name(false, a, b, q); }
        if (peek() == 'G' && peek(1) == 'R') {
            at += 2;
            bool a, b; std::string q;
            std::string n = name(false, a, b, q);
            while (more() && peek() != '_') at++;
            eat('_');
            return "reference temporary for " + n;
        }
        bool templ = false, special = false;
        std::string quals;
        const std::string n = name(true, templ, special, quals);
        if (!ok) return n;
        if (!more() || peek() == 'E' || peek() == '.') return n;          // an object
        if (templ && !special) type();                                     // a template function's return type
        std::vector<Type> ps;
        const std::string list = parameters(top ? '\0' : 'E', &ps);
        if (top) {
            function = true;
            params.clear();
            for (const Type &p : ps) params.push_back(p.ref);
        }
        return n + "(" + list + ")" + quals;
    }
};

}  // namespace

std::string demangle(const std::string &name) {
    if (name.size() < 3 || name.compare(0, 2, "_Z") != 0) return name;
    Reader r(name);
    r.at = 2;
    std::string text = r.encoding(true);
    if (!r.ok) return name;
    if (r.at < name.size()) {
        if (name[r.at] != '.') return name;
        text += " [clone " + name.substr(r.at) + "]";          // a compiler's copy of the function: f.constprop.0
    }
    return text;
}

bool referenceParameters(const std::string &name, std::vector<bool> &references) {
    references.clear();
    if (name.size() < 3 || name.compare(0, 2, "_Z") != 0) return false;
    Reader r(name);
    r.at = 2;
    r.encoding(true);
    if (!r.ok || !r.function || (r.at < name.size() && name[r.at] != '.')) return false;
    references = r.params;
    return true;
}

}  // namespace dbg
