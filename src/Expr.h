// =============================================================================
//  Expr.h - one C expression evaluator for GRIDE's debuggers (the full-scale audit's D17, WP3.3): gride-dbg's
//  ?? and its conditional breakpoints on Windows, the sim6747/vm6747 shell's print, whatis and break ... if on the
//  C6747. Native C++, no CLR, no Windows: each debugger gives it its program through a Host - its variables, its
//  types, its registers, its memory - and shows the result in its own words.
//
//  What it takes (C's precedence and C's rules for the types of the results):
//    numbers (25, 0x1f, 017, 25u, 25L, 0n25 - cdb's decimal), reals (2.5, 1e3, 2.5f), characters ('A', '\n', '\x41')
//    names - a local, a parameter, a global, a member of this, C++'s a::b - as the host finds them; NULL and
//      nullptr are 0 where no variable is so named; true and false
//    registers: @rsp, @rip (cdb's) and $A4, $pc, $CSR (gdb's), as the host names them
//    ( ) [ ] . -> postfix; unary + - ! ~ * & sizeof and casts (type) - to the basic types, to pointers (any number of
//      *), to the host's own types (struct account, a typedef, a class) and to pointers to them
//    * / %  + -  << >>  < <= > >=  == !=  &  ^  |  &&  ||  ?:
//  Not taken: assignment and ++ -- (a condition or a watch changes nothing; each debugger sets a variable its own way),
//  calls, the comma, string literals. An integer is computed in 64 bits and cut to its type; a division by zero is
//  refused; && || and ?: evaluate only what C evaluates; sizeof reads nothing of an lvalue.
//
//  The messages are gdb's words where gdb has them ("No symbol \"x\" in current context.", "There is no member
//  named y.", "Division by zero", "A syntax error in expression, near `...'."); gride-dbg puts cdb's "Couldn't
//  resolve error: " in front of them.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace gride { namespace expr {

struct Type;
typedef std::shared_ptr<const Type> TypeRef;

// A type as the evaluator sees it: one of C's basic types (made here), or one of the host's (hosted: the host's own id
// for it in host/hostModule, or its name in hostName), which the host also shows values of.
struct Type {
    enum Kind { Void, Bool, Integer, Real, Pointer, Array, Record, Enum, Function, Other };
    Kind kind = Other;
    uint64_t size = 0;          // bytes
    bool isSigned = false;      // Integer, Enum
    bool isChar = false;        // an Integer of one byte that holds a character: shown with it
    bool isReference = false;   // a Pointer that C++ names a reference: used as what it refers to
    std::string name;           // C's spelling: "int", "struct account", "char *"
    TypeRef target;             // a Pointer's pointee, an Array's element
    uint64_t count = 0;         // an Array's elements (0: not known)
    bool hosted = false;
    uint64_t host = 0, hostModule = 0;
    std::string hostName;
};

// A value: an lvalue - the object at address, of type - or an rvalue: an Integer, Bool, Enum or Pointer in bits
// (a signed type's sign-extended to 64), a Real in real.
struct Value {
    bool ok = false;
    std::string error;          // when !ok: why
    bool syntax = false;        // the error is the text's own, not the program's
    TypeRef type;
    bool lvalue = false;
    uint64_t address = 0;
    bool held = false;          // an lvalue whose place is the host's own (a register): & is refused
    uint64_t bits = 0;
    double real = 0;
};

// The machine's sizes of C's types.
struct Model {
    int pointerSize = 8;        // 8 on x64, 4 on the C6747
    int longSize = 4;           // Windows and TI's EABI: 4
    int longDoubleSize = 8;
    int sizeTSize = 8;          // size_t and ptrdiff_t
    bool charSigned = true;     // cl and cl6x: char is signed
};

// What the evaluator asks of a debugger.
class Host {
public:
    virtual ~Host() {}
    virtual Model model() const = 0;
    // A name: a local, a parameter, a global, a member of this - an lvalue (or an rvalue the host holds). false, and
    // error said in out.error, when the program has none here.
    virtual bool variable(const std::string &name, Value &out) = 0;
    // A register by its name, without the @ or $: false when there is none of that name.
    virtual bool registerNamed(const std::string &name, Value &out) { (void)name; (void)out; return false; }
    // A type of the program's by name - "struct account", "account", "Rect", a typedef's name - or null.
    virtual TypeRef typeNamed(const std::string &name) { (void)name; return nullptr; }
    // A member of a hosted Record, and where it is in it: false when it has none of that name.
    virtual bool member(const Type &record, const std::string &name, uint64_t &offset, TypeRef &type) {
        (void)record; (void)name; (void)offset; (void)type; return false;
    }
    virtual bool read(uint64_t address, void *to, size_t n) = 0;
    // An element of a value the host indexes its own way (a container, a runtime array): true, and out, when it does.
    virtual bool element(const Value &base, int64_t index, Value &out) { (void)base; (void)index; (void)out; return false; }
    // An index past an array's declared length is refused (true), or read as C reads it (false).
    virtual bool checkBounds() const { return false; }
};

// The text's syntax alone, nothing looked up or read: "" when it parses, else gdb's words for where it does not.
std::string syntaxError(const std::string &text);

// The value of the text in the host's program.
Value evaluate(const std::string &text, Host &host);

// An lvalue read into an rvalue (an array or a function becomes a pointer to it); an rvalue as it is; a Record stays
// what it is (it is no number).
Value load(const Value &v, Host &host);

// A condition's truth: false, and error, when the value is no number or pointer.
bool truth(const Value &v, Host &host, bool &yes, std::string &error);

// The value as an integer (a real cut toward zero, a pointer's bits): false when it is neither.
bool integer(const Value &v, Host &host, int64_t &out);

// v converted to type to, as a cast converts it.
Value convert(const Value &v, const TypeRef &to, Host &host);

// An rvalue as both debuggers print a number: "26", "-3", "18446744073709551615", "2.5", "0x1234" (a pointer, in
// hex), "true", and a character as "65 'A'" - or, compact (gride-dbg's), "65('A')".
std::string text(const Value &v, bool compact = false);

// One of C's basic types by its name, in the host's sizes ("unsigned long", "char", "double"); null for another name.
TypeRef basicType(const std::string &name, const Model &m);

// A pointer to t, as C spells it: "int *", "struct account *", "char **".
TypeRef pointerTo(const TypeRef &t, const Model &m);

}}  // namespace gride::expr
