#pragma once

// TI's assembly macros, as far as the hand-written sources of a CCS project use them (SPRUI03, "Macro Language"):
//
//     VEC_ENTRY .macro addr            a definition: the name in the label column, the parameters after .macro
//         STW   B0, *--B15
//         MVKL  addr, B0
//         ...
//         .endm
//     vec4:  VEC_ENTRY timer_isr       a call: the body, each parameter replaced by its argument
//
// A parameter is replaced where it stands as a whole word, and between colons inside one (lab:n: with n = 4 is lab4).
// A call may carry a label, which is placed before the body. A body may call another macro; .mexit leaves the one it
// is in. An argument in double quotes loses them. `.copy "file"` and `.include "file"` bring in another file's lines.
// What is not read is refused by name rather than assembled wrongly:
// .mlib, .var, .loop inside a body. The same file is asm6x's and the emulators' assembler's (vm6747, sim6747), so that
// a source assembles to an object and runs from its text alike.
//
// expandMacros turns a file's lines into the lines to assemble; origin[k] is the line of the file that out[k] came
// from - a call's line for every line of its body - for the messages.

#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace ti_macros {

inline bool wordChar(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '$';
}
inline std::string trimmed(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}
inline std::string upperCase(std::string s) {
    for (size_t i = 0; i < s.size(); i++) if (s[i] >= 'a' && s[i] <= 'z') s[i] = static_cast<char>(s[i] - 'a' + 'A');
    return s;
}
// The line without its comment: from a ; outside a string, or the whole of a line that starts with * or ;.
inline std::string withoutComment(const std::string &line) {
    if (!line.empty() && line[0] == '*') return std::string();
    bool quoted = false;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '"') quoted = !quoted;
        else if (line[i] == ';' && !quoted) return line.substr(0, i);
    }
    return line;
}
// A statement's parts: the label (a word in the first column, with or without its colon), the word after it, the rest.
struct Parts { std::string label, word, rest; };
inline Parts split(const std::string &line) {
    Parts p;
    // a line read where '\r' is kept (not Windows' text mode) ends a CRLF file's `.endm` with it
    std::string s = withoutComment(line);
    while (!s.empty() && s[s.size() - 1] == '\r') s.erase(s.size() - 1);
    size_t i = 0;
    if (!s.empty() && s[0] != ' ' && s[0] != '\t') {
        while (i < s.size() && s[i] != ' ' && s[i] != '\t' && s[i] != ':') i++;
        p.label = s.substr(0, i);
        if (i < s.size() && s[i] == ':') i++;
    }
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
    size_t w = i;
    while (i < s.size() && s[i] != ' ' && s[i] != '\t') i++;
    p.word = s.substr(w, i - w);
    p.rest = trimmed(s.substr(i));
    return p;
}
// Arguments, or parameters: separated by commas outside quotes and parentheses.
inline std::vector<std::string> items(const std::string &s) {
    std::vector<std::string> out;
    if (trimmed(s).empty()) return out;
    std::string cur;
    bool quoted = false;
    int depth = 0;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '"') quoted = !quoted;
        if (!quoted && c == '(') depth++;
        if (!quoted && c == ')') depth--;
        if (c == ',' && !quoted && depth == 0) { out.push_back(trimmed(cur)); cur.clear(); }
        else cur += c;
    }
    out.push_back(trimmed(cur));
    for (size_t k = 0; k < out.size(); k++)
        if (out[k].size() >= 2 && out[k][0] == '"' && out[k][out[k].size() - 1] == '"') out[k] = out[k].substr(1, out[k].size() - 2);
    return out;
}

struct Macro { std::vector<std::string> params, body; int line = 0; };

inline std::string substitute(const std::string &line, const Macro &m, const std::vector<std::string> &args) {
    std::string out;
    size_t i = 0;
    bool quoted = false;
    while (i < line.size()) {
        const char c = line[i];
        if (c == '"') { quoted = !quoted; out += c; i++; continue; }
        if (!quoted && c == ';') { out += line.substr(i); break; }
        // :name: inside a word
        if (!quoted && c == ':' && i + 1 < line.size() && wordChar(line[i + 1])) {
            size_t e = i + 1;
            while (e < line.size() && wordChar(line[e])) e++;
            if (e < line.size() && line[e] == ':') {
                const std::string name = line.substr(i + 1, e - i - 1);
                bool done = false;
                for (size_t k = 0; k < m.params.size(); k++)
                    if (m.params[k] == name) { out += k < args.size() ? args[k] : std::string(); done = true; break; }
                if (done) { i = e + 1; continue; }
            }
        }
        if (!quoted && wordChar(c) && (i == 0 || !wordChar(line[i - 1]))) {
            size_t e = i;
            while (e < line.size() && wordChar(line[e])) e++;
            const std::string word = line.substr(i, e - i);
            bool done = false;
            for (size_t k = 0; k < m.params.size(); k++)
                if (m.params[k] == word) { out += k < args.size() ? args[k] : std::string(); done = true; break; }
            if (!done) out += word;
            i = e;
            continue;
        }
        out += c;
        i++;
    }
    return out;
}

inline bool expand(const std::map<std::string, Macro> &macros, const std::string &line, int origin, int depth,
                   std::vector<std::string> &out, std::vector<int> &origins, std::string &error) {
    const Parts p = split(line);
    std::map<std::string, Macro>::const_iterator m = p.word.empty() ? macros.end() : macros.find(p.word);
    if (m == macros.end()) { out.push_back(line); origins.push_back(origin); return true; }
    if (depth > 32) { error = "line " + std::to_string(origin) + ": the macro '" + p.word + "' calls itself without end"; return false; }
    const std::vector<std::string> args = items(p.rest);
    if (args.size() > m->second.params.size()) {
        error = "line " + std::to_string(origin) + ": the macro '" + p.word + "' takes " + std::to_string(m->second.params.size()) +
                " argument" + (m->second.params.size() == 1 ? "" : "s") + ", and " + std::to_string(args.size()) + " were given";
        return false;
    }
    if (!p.label.empty()) { out.push_back(p.label + ":"); origins.push_back(origin); }
    for (size_t k = 0; k < m->second.body.size(); k++) {
        const std::string text = substitute(m->second.body[k], m->second, args);
        const std::string word = upperCase(split(text).word);
        if (word == ".MEXIT") break;
        if (word == ".LOOP" || word == ".VAR" || word == ".MLIB") {
            error = "line " + std::to_string(origin) + ": " + split(text).word + " in the macro '" + p.word + "' is not read by this assembler";
            return false;
        }
        if (!expand(macros, text, origin, depth + 1, out, origins, error)) return false;
    }
    return true;
}

}   // namespace ti_macros

namespace ti_macros {

// One file's lines: its macros defined, its calls expanded, and `.copy "file"` / `.include "file"` replaced by that
// file's lines, read the same way - beside the file that names it, where the name is not a whole path. `top` is the
// line of the outermost file every line here is charged to, or 0 for that file itself.
inline bool process(const std::vector<std::string> &in, int top, const std::string &dir, int depth, std::map<std::string, Macro> &macros,
                    std::vector<std::string> &out, std::vector<int> &origin, std::string &error) {
    for (size_t i = 0; i < in.size(); i++) {
        const int at = top != 0 ? top : static_cast<int>(i) + 1;
        const std::string where = "line " + std::to_string(at) + ": ";
        const Parts p = split(in[i]);
        const std::string word = upperCase(p.word);
        if (word == ".MACRO") {
            if (p.label.empty()) { error = where + ".macro needs the macro's name before it, in the first column"; return false; }
            Macro m;
            m.params = items(p.rest);
            m.line = at;
            size_t k = i + 1;
            for (; k < in.size(); k++) {
                const std::string w = upperCase(split(in[k]).word);
                if (w == ".ENDM") break;
                if (w == ".MACRO") { error = where + "a macro defined inside the macro '" + p.label + "' is not read by this assembler"; return false; }
                m.body.push_back(in[k]);
            }
            if (k == in.size()) { error = where + "the macro '" + p.label + "' has no .endm"; return false; }
            macros[p.label] = m;
            i = k;
            continue;
        }
        if (word == ".ENDM") { error = where + ".endm without a .macro before it"; return false; }
        if (word == ".MLIB") { error = where + ".mlib, a library of macros, is not read by this assembler"; return false; }
        if (word == ".COPY" || word == ".INCLUDE") {
            std::vector<std::string> names = items(p.rest);
            if (names.size() != 1 || names[0].empty()) { error = where + p.word + " takes one file name"; return false; }
            if (depth > 16) { error = where + p.word + " of '" + names[0] + "': the files include one another without end"; return false; }
            std::string path = names[0];
            const bool whole = path.size() > 1 && (path[0] == '/' || path[0] == '\\' || path[1] == ':');
            if (!whole && !dir.empty()) path = dir + "/" + path;
            std::ifstream f(path.c_str());
            if (!f) { error = where + p.word + ": cannot open '" + path + "'"; return false; }
            std::vector<std::string> lines;
            std::string text;
            while (std::getline(f, text)) {
                if (!text.empty() && text[text.size() - 1] == '\r') text.erase(text.size() - 1);
                lines.push_back(text);
            }
            const size_t slash = path.find_last_of("/\\");
            if (!process(lines, at, slash == std::string::npos ? std::string() : path.substr(0, slash), depth + 1, macros, out, origin, error)) {
                error += " (in " + names[0] + ")";
                return false;
            }
            continue;
        }
        if (macros.empty()) { out.push_back(in[i]); origin.push_back(at); continue; }
        if (!expand(macros, in[i], at, 0, out, origin, error)) return false;
    }
    return true;
}

}   // namespace ti_macros

// `dir` is the directory of the file the lines came from, for .copy and .include.
inline bool expandMacros(const std::vector<std::string> &in, std::vector<std::string> &out, std::vector<int> &origin, std::string &error,
                         const std::string &dir = std::string()) {
    std::map<std::string, ti_macros::Macro> macros;
    out.clear(); origin.clear();
    return ti_macros::process(in, 0, dir, 0, macros, out, origin, error);
}
