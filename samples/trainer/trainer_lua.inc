#pragma once
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#ifdef _MSC_VER
#include <intrin.h>
#endif
namespace vylua {
inline bool Room() {
#ifdef _MSC_VER
    const char here = 0;
    return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&here)) > __readgsqword(0x1478) + 160 * 1024;
#else
    return true;
#endif
}
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct Table; struct Func; struct Interp;
struct Value {
    enum T : std::uint8_t { Nil, Bool, Int, Num, Str, Tab, Fn } t = Nil;
    union { bool b; std::int64_t i; double n; };
    std::shared_ptr<const std::string> s;
    std::shared_ptr<Table> tab;
    std::shared_ptr<Func> fn;
    Value() : i(0) {}
    Value(bool v) : t(Bool), i(0) { b = v; }
    Value(int v) : t(Int), i(v) {}
    Value(std::int64_t v) : t(Int), i(v) {}
    Value(double v) : t(Num), n(v) {}
    Value(float v) : t(Num), n(v) {}
    Value(std::string v) : t(Str), i(0), s(std::make_shared<const std::string>(std::move(v))) {}
    Value(const char* v) : Value(std::string(v)) {}
    Value(std::shared_ptr<Table> v) : t(Tab), i(0), tab(std::move(v)) {}
    Value(std::shared_ptr<Func> v) : t(Fn), i(0), fn(std::move(v)) {}
    bool True() const { return t != Nil && !(t == Bool && !b); }
    bool Number() const { return t == Int || t == Num; }
    double D() const { return t == Int ? static_cast<double>(i) : n; }
    const char* Name() const { static const char* const k[] = {"nil", "boolean", "number", "number", "string", "table", "function"}; return k[t]; }
    bool operator==(const Value& o) const {
        if (Number() && o.Number()) return t == Int && o.t == Int ? i == o.i : D() == o.D();
        if (t != o.t) return false;
        switch (t) { case Nil: return true; case Bool: return b == o.b; case Str: return *s == *o.s; case Tab: return tab == o.tab; default: return fn == o.fn; }
    }
    bool operator<(const Value& o) const {
        const int a = Number() ? 2 : t, c = o.Number() ? 2 : o.t;
        if (a != c) return a < c;
        switch (t) { case Nil: return false; case Bool: return b < o.b; case Int: case Num: return t == Int && o.t == Int ? i < o.i : D() < o.D(); case Str: return *s < *o.s; case Tab: return tab.get() < o.tab.get(); default: return fn.get() < o.fn.get(); }
    }
};
using List = std::vector<Value>;
inline std::string Text(const Value& v) {
    char b[48];
    switch (v.t) {
    case Value::Nil: return "nil";
    case Value::Bool: return v.b ? "true" : "false";
    case Value::Int: std::snprintf(b, sizeof(b), "%lld", static_cast<long long>(v.i)); return b;
    case Value::Num: std::snprintf(b, sizeof(b), "%.14g", v.n); return std::isfinite(v.n) && !std::strpbrk(b, ".e") ? std::string(b) + ".0" : std::string(b);
    case Value::Str: return *v.s;
    default: std::snprintf(b, sizeof(b), "%s: %p", v.Name(), v.t == Value::Tab ? static_cast<const void*>(v.tab.get()) : static_cast<const void*>(v.fn.get())); return b;
    }
}
struct Table {
    List arr;
    std::map<Value, Value> map;
    static Value Key(const Value& k) { if (k.t == Value::Num && k.n == std::floor(k.n) && std::fabs(k.n) < 9e15) return Value(static_cast<std::int64_t>(k.n)); return k; }
    Value Get(const Value& k0) const {
        const Value k = Key(k0);
        if (k.t == Value::Int && k.i >= 1 && k.i <= static_cast<std::int64_t>(arr.size())) return arr[static_cast<std::size_t>(k.i - 1)];
        const auto it = map.find(k);
        return it == map.end() ? Value() : it->second;
    }
    void Set(const Value& k0, Value v) {
        const Value k = Key(k0);
        if (k.t == Value::Nil) throw Error("a table index is nil");
        const std::int64_t n = static_cast<std::int64_t>(arr.size());
        if (k.t == Value::Int && k.i >= 1 && k.i <= n) {
            if (v.t != Value::Nil || k.i < n) arr[static_cast<std::size_t>(k.i - 1)] = std::move(v);
            else { arr.pop_back(); while (!arr.empty() && arr.back().t == Value::Nil) arr.pop_back(); }
            return;
        }
        if (k.t == Value::Int && k.i == n + 1 && v.t != Value::Nil) {
            arr.push_back(std::move(v));
            map.erase(k);
            for (auto it = map.find(Value(static_cast<std::int64_t>(arr.size() + 1))); it != map.end(); it = map.find(Value(static_cast<std::int64_t>(arr.size() + 1)))) arr.push_back(it->second), map.erase(it);
            return;
        }
        if (v.t == Value::Nil) map.erase(k); else map[k] = std::move(v);
    }
};
struct Env { std::shared_ptr<Env> up; std::vector<std::pair<int, Value>> vars; };
struct Node; using P = std::unique_ptr<Node>;
struct Body { std::vector<int> params; bool dots = false; std::vector<P> code; std::string name; };
using Native = std::function<void(Interp&, List&, List&)>;
struct Func { std::shared_ptr<Body> body; std::shared_ptr<Env> env; Native native; };
enum K : std::uint8_t { KNil, KTrue, KFalse, KConst, KDots, KName, KIndex, KCall, KMethod, KFunc, KBin, KUn, KAnd, KOr, KTable, KParen,
                        SLocal, SAssign, SCall, SIf, SWhile, SRepeat, SFor, SForIn, SDo, SReturn, SBreak, SLocalFn };
struct Node { K k; int line = 0, op = 0; int name = 0; Value v; std::vector<P> a, b; std::vector<int> names; std::vector<std::vector<P>> blocks; std::shared_ptr<Body> body; };
enum Op { OAdd, OSub, OMul, ODiv, OIDiv, OMod, OPow, OCat, OEq, ONe, OLt, OLe, OGt, OGe, OBAnd, OBOr, OBXor, OShl, OShr, ONeg, ONot, OLen, OBNot };
struct Tok { enum T { End, Name, Num, Str, Sym } t = End; std::string s; Value v; int line = 1; };

struct Interp {
    std::map<std::string, int> ids; std::vector<std::string> names;
    std::map<int, Value> globals;
    std::string file = "script";
    long long steps = 0; int depth = 0;
    int Id(const std::string& s) { const auto it = ids.find(s); if (it != ids.end()) return it->second; const int n = static_cast<int>(names.size()); names.push_back(s); ids[s] = n; return n; }
    [[noreturn]] void Fail(int line, const std::string& what) const { throw Error("line " + std::to_string(line) + ": " + what); }
    void Pay(long long n, int line) { if ((steps -= n) < 0) Fail(line, "this takes too long (a loop that never ends?)"); }
    void Give(const std::string& name, Native f) { auto x = std::make_shared<Func>(); x->native = std::move(f); globals[Id(name)] = Value(x); }
    static Value Make(Native f) { auto x = std::make_shared<Func>(); x->native = std::move(f); return Value(x); }
    std::vector<Tok> toks; std::size_t at = 0;
    void Lex(const std::string& src) {
        toks.clear(), at = 0;
        std::size_t i = 0; int line = 1;
        const auto longText = [&](std::size_t p, std::string* out) -> std::size_t {
            std::size_t q = p + 1, eq = 0;
            while (q < src.size() && src[q] == '=') ++q, ++eq;
            if (q >= src.size() || src[q] != '[') return 0;
            const std::string end = "]" + std::string(eq, '=') + "]";
            const std::size_t e = src.find(end, ++q);
            if (e == std::string::npos) Fail(line, "[[ is never closed");
            if (q < e && src[q] == '\r') ++q;
            if (q < e && src[q] == '\n') ++q;
            *out = src.substr(q, e - q);
            for (std::size_t k = p; k < e; ++k) line += src[k] == '\n';
            return e + end.size();
        };
        if (src.rfind("\xEF\xBB\xBF", 0) == 0) i = 3;
        while (i < src.size()) {
            const char c = src[i];
            if (c == '\n') { ++line, ++i; continue; }
            if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
            if (c == '-' && i + 1 < src.size() && src[i + 1] == '-') {
                std::string skip; std::size_t e = i + 2 < src.size() && src[i + 2] == '[' ? longText(i + 2, &skip) : 0;
                if (e) { i = e; continue; }
                while (i < src.size() && src[i] != '\n') ++i;
                continue;
            }
            Tok t; t.line = line;
            if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
                std::size_t e = i;
                while (e < src.size() && (std::isalnum(static_cast<unsigned char>(src[e])) || src[e] == '_')) ++e;
                t.t = Tok::Name, t.s = src.substr(i, e - i), i = e;
            } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i + 1 < src.size() && std::isdigit(static_cast<unsigned char>(src[i + 1])))) {
                char* end = nullptr;
                t.t = Tok::Num;
                if (c == '0' && i + 1 < src.size() && (src[i + 1] == 'x' || src[i + 1] == 'X')) { t.v = Value(static_cast<std::int64_t>(std::strtoull(src.c_str() + i, &end, 16))); }
                else {
                    std::size_t e = i; bool whole = true;
                    while (e < src.size() && (std::isalnum(static_cast<unsigned char>(src[e])) || src[e] == '.' || ((src[e] == '-' || src[e] == '+') && (src[e - 1] == 'e' || src[e - 1] == 'E')))) {
                        if (src[e] == '.' && e + 1 < src.size() && src[e + 1] == '.') break;
                        whole &= std::isdigit(static_cast<unsigned char>(src[e])) != 0, ++e;
                    }
                    const std::string n = src.substr(i, e - i);
                    char* stop = nullptr;
                    if (whole && n.size() < 19) t.v = Value(static_cast<std::int64_t>(std::strtoll(n.c_str(), &stop, 10))); else t.v = Value(std::strtod(n.c_str(), &stop));
                    if (*stop) Fail(line, "not a number: " + n);
                    end = const_cast<char*>(src.c_str()) + e;
                }
                i = static_cast<std::size_t>(end - src.c_str());
                if (i < src.size() && (std::isalnum(static_cast<unsigned char>(src[i])) || src[i] == '_')) Fail(line, "not a number");
            } else if (c == '"' || c == '\'') {
                t.t = Tok::Str; std::string o;
                for (++i;; ++i) {
                    if (i >= src.size() || src[i] == '\n') Fail(line, "the text is never closed");
                    if (src[i] == c) { ++i; break; }
                    if (src[i] != '\\') { o += src[i]; continue; }
                    if (++i >= src.size()) Fail(line, "the text is never closed");
                    switch (src[i]) {
                    case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break; case '0': o += '\0'; break;
                    case '\n': ++line; o += '\n'; break;
                    default: o += src[i];
                    }
                }
                t.v = Value(o);
            } else if (std::string o; c == '[' && i + 1 < src.size() && (src[i + 1] == '[' || src[i + 1] == '=')) {
                const std::size_t e = longText(i, &o);
                if (!e) Fail(line, "a [ too many");
                t.t = Tok::Str, t.v = Value(o), i = e;
            } else {
                static const char* const k3[] = {"...", "..", "==", "~=", "!=", "<=", ">=", "//", "::", "<<", ">>"};
                t.t = Tok::Sym;
                for (const char* k : k3) if (!src.compare(i, std::strlen(k), k)) { t.s = k; break; }
                if (t.s.empty()) { if (!std::strchr("+-*/%^#&~|<>=(){}[];:,.", c)) Fail(line, std::string("a sign that does not belong here: ") + c); t.s = std::string(1, c); }
                i += t.s.size();
                if (t.s == "!=") t.s = "~=";
            }
            toks.push_back(std::move(t));
        }
        Tok e; e.line = line; toks.push_back(e);
    }
    const Tok& Now() const { return toks[at]; }
    bool Is(const char* s) const { return (Now().t == Tok::Name || Now().t == Tok::Sym) && Now().s == s; }
    bool Take(const char* s) { if (!Is(s)) return false; ++at; return true; }
    std::string Seen() const { return Now().t == Tok::End ? "the end of the file" : Now().t == Tok::Str ? "a text" : Now().t == Tok::Num ? "a number" : "'" + Now().s + "'"; }
    void Need(const char* s, int from = 0) { if (!Take(s)) Fail(Now().line, std::string("'") + s + "' is missing" + (from && from != Now().line ? " (for line " + std::to_string(from) + ")" : "") + ", found " + Seen()); }
    static bool Word(const std::string& s) {
        static const char* const k[] = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"};
        for (const char* w : k) if (s == w) return true;
        return false;
    }
    int TakeName() { if (Now().t != Tok::Name || Word(Now().s)) Fail(Now().line, "a name is missing, found " + Seen()); return Id(toks[at++].s); }
    P New(K k) const { P n = std::make_unique<Node>(); n->k = k, n->line = Now().line; return n; }
    int nest = 0;
    struct Deep { Interp& i; explicit Deep(Interp& x) : i(x) { if (++i.nest > 120 || !Room()) i.Fail(i.Now().line, "too many things inside each other"); } ~Deep() { --i.nest; } };
    std::vector<P> Block(std::initializer_list<const char*> ends) {
        Deep d(*this);
        std::vector<P> out;
        for (;;) {
            if (Now().t == Tok::End) { for (const char* e : ends) if (!*e) return out; Fail(Now().line, std::string("'") + *ends.begin() + "' is missing at the end of the file"); }
            for (const char* e : ends) if (*e && Is(e)) return out;
            if (Take(";")) continue;
            out.push_back(Statement());
        }
    }
    std::shared_ptr<Body> FuncBody(const std::string& name, bool self) {
        auto b = std::make_shared<Body>();
        const int line = Now().line;
        b->name = name;
        if (self) b->params.push_back(Id("self"));
        Need("(");
        if (!Is(")")) do { if (Take("...")) { b->dots = true; break; } b->params.push_back(TakeName()); } while (Take(","));
        Need(")");
        b->code = Block({"end"});
        Need("end", line);
        return b;
    }
    std::vector<P> Exprs() { std::vector<P> o; do o.push_back(Expr(0)); while (Take(",")); return o; }
    P Statement() {
        const int line = Now().line;
        if (Is("local")) {
            ++at;
            if (Take("function")) { P n = New(SLocalFn); n->name = TakeName(), n->body = FuncBody(names[static_cast<std::size_t>(n->name)], false); return n; }
            P n = New(SLocal);
            do { n->names.push_back(TakeName()); if (Take("<")) TakeName(), Need(">"); } while (Take(","));
            if (Take("=")) n->a = Exprs();
            return n;
        }
        if (Is("function")) {
            P n = New(SAssign); ++at;
            std::string full = Now().s;
            P t = New(KName); t->name = TakeName();
            bool self = false;
            while (Is(".") || Is(":")) {
                self = Is(":"); ++at;
                P x = New(KIndex), key = New(KConst);
                full += (self ? ":" : ".") + Now().s, key->v = Value(names[static_cast<std::size_t>(TakeName())]);
                x->a.push_back(std::move(t)), x->a.push_back(std::move(key)), t = std::move(x);
                if (self) break;
            }
            P f = New(KFunc); f->body = FuncBody(full, self);
            n->a.push_back(std::move(t)), n->b.push_back(std::move(f));
            return n;
        }
        if (Is("if")) {
            P n = New(SIf);
            do { ++at; n->a.push_back(Expr(0)); Need("then"); n->blocks.push_back(Block({"end", "else", "elseif"})); } while (Is("elseif"));
            if (Take("else")) n->blocks.push_back(Block({"end"}));
            Need("end", line);
            return n;
        }
        if (Is("while")) { P n = New(SWhile); ++at; n->a.push_back(Expr(0)); Need("do"); n->blocks.push_back(Block({"end"})); Need("end", line); return n; }
        if (Is("repeat")) { P n = New(SRepeat); ++at; n->blocks.push_back(Block({"until"})); Need("until", line); n->a.push_back(Expr(0)); return n; }
        if (Is("do")) { P n = New(SDo); ++at; n->blocks.push_back(Block({"end"})); Need("end", line); return n; }
        if (Is("break")) { P n = New(SBreak); ++at; return n; }
        if (Is("return")) { P n = New(SReturn); ++at; if (!Is("end") && !Is("else") && !Is("elseif") && !Is("until") && !Is(";") && Now().t != Tok::End) n->a = Exprs(); Take(";"); return n; }
        if (Is("for")) {
            P n = New(SFor); ++at;
            n->names.push_back(TakeName());
            if (Take("=")) { n->a.push_back(Expr(0)); Need(","); n->a.push_back(Expr(0)); if (Take(",")) n->a.push_back(Expr(0)); }
            else { n->k = SForIn; while (Take(",")) n->names.push_back(TakeName()); Need("in"); n->a = Exprs(); }
            Need("do"); n->blocks.push_back(Block({"end"})); Need("end", line);
            return n;
        }
        if (Is("goto")) Fail(line, "goto is not supported");
        P e = Suffix();
        if (Is("=") || Is(",")) {
            P n = New(SAssign); n->line = line;
            n->a.push_back(std::move(e));
            while (Take(",")) n->a.push_back(Suffix());
            for (const P& t : n->a) if (t->k != KName && t->k != KIndex) Fail(line, "something cannot be given a value here");
            Need("=");
            n->b = Exprs();
            return n;
        }
        if (e->k != KCall && e->k != KMethod) Fail(line, "this line does nothing (found " + Seen() + ")");
        P n = New(SCall); n->line = line, n->a.push_back(std::move(e));
        return n;
    }
    P Suffix() {
        Deep d(*this);
        P e;
        if (Take("(")) { P n = New(KParen); n->a.push_back(Expr(0)); Need(")"); e = std::move(n); }
        else { e = New(KName); e->name = TakeName(); }
        for (;;) {
            if (Take(".")) { P n = New(KIndex), k = New(KConst); k->v = Value(names[static_cast<std::size_t>(TakeName())]); n->a.push_back(std::move(e)), n->a.push_back(std::move(k)), e = std::move(n); }
            else if (Take("[")) { P n = New(KIndex); n->a.push_back(std::move(e)); n->a.push_back(Expr(0)); Need("]"); e = std::move(n); }
            else if (Is(":") || Is("(") || Is("{") || Now().t == Tok::Str) {
                P n = New(KCall);
                if (Take(":")) n->k = KMethod, n->name = TakeName();
                n->a.push_back(std::move(e));
                if (Now().t == Tok::Str) { P k = New(KConst); k->v = toks[at++].v; n->a.push_back(std::move(k)); }
                else if (Is("{")) n->a.push_back(TableExpr());
                else { Need("("); if (!Is(")")) for (P& x : Exprs()) n->a.push_back(std::move(x)); Need(")"); }
                e = std::move(n);
            } else return e;
        }
    }
    P TableExpr() {
        P n = New(KTable); const int line = Now().line;
        Need("{");
        while (!Is("}")) {
            if (Take("[")) { n->a.push_back(Expr(0)); Need("]"); Need("="); }
            else if (Now().t == Tok::Name && !Word(Now().s) && toks[at + 1].t == Tok::Sym && toks[at + 1].s == "=") { P k = New(KConst); k->v = Value(toks[at].s); at += 2; n->a.push_back(std::move(k)); }
            else n->a.push_back(nullptr);
            n->b.push_back(Expr(0));
            if (!Take(",") && !Take(";")) break;
        }
        Need("}", line);
        return n;
    }
    P Simple() {
        P n;
        if (Now().t == Tok::Num || Now().t == Tok::Str) { n = New(KConst); n->v = toks[at++].v; return n; }
        if (Is("nil")) { n = New(KNil); ++at; return n; }
        if (Is("true")) { n = New(KTrue); ++at; return n; }
        if (Is("false")) { n = New(KFalse); ++at; return n; }
        if (Is("...")) { n = New(KDots); ++at; return n; }
        if (Is("{")) return TableExpr();
        if (Is("function")) { n = New(KFunc); ++at; n->body = FuncBody("a function", false); return n; }
        return Suffix();
    }
    static bool BinOp(const std::string& s, int* op, int* left, int* right) {
        static const struct { const char* s; int op, l, r; } k[] = {{"or", -2, 1, 1}, {"and", -1, 2, 2}, {"<", OLt, 3, 3}, {">", OGt, 3, 3}, {"<=", OLe, 3, 3}, {">=", OGe, 3, 3}, {"~=", ONe, 3, 3}, {"==", OEq, 3, 3},
            {"|", OBOr, 4, 4}, {"~", OBXor, 5, 5}, {"&", OBAnd, 6, 6}, {"<<", OShl, 7, 7}, {">>", OShr, 7, 7}, {"..", OCat, 9, 8}, {"+", OAdd, 10, 10}, {"-", OSub, 10, 10}, {"*", OMul, 11, 11}, {"/", ODiv, 11, 11}, {"//", OIDiv, 11, 11}, {"%", OMod, 11, 11}, {"^", OPow, 14, 13}};
        for (const auto& x : k) if (s == x.s) { *op = x.op, *left = x.l, *right = x.r; return true; }
        return false;
    }
    P Expr(int limit) {
        Deep d(*this);
        P l;
        const int un = Is("not") ? ONot : Is("-") ? ONeg : Is("#") ? OLen : Is("~") ? OBNot : -1;
        if (un >= 0) { P n = New(KUn); ++at; n->op = un, n->a.push_back(Expr(12)); l = std::move(n); } else l = Simple();
        int op = 0, pl = 0, pr = 0;
        while ((Now().t == Tok::Sym || Now().t == Tok::Name) && BinOp(Now().s, &op, &pl, &pr) && pl > limit) {
            P n = New(op == -1 ? KAnd : op == -2 ? KOr : KBin); ++at;
            n->op = op, n->a.push_back(std::move(l)), n->a.push_back(Expr(pr)), l = std::move(n);
        }
        return l;
    }
    Value Load(const std::string& src) {
        Lex(src);
        auto b = std::make_shared<Body>();
        b->dots = true, b->name = "the script", b->code = Block({""});
        toks.clear();
        auto f = std::make_shared<Func>();
        f->body = b;
        return Value(f);
    }
    struct Frame { std::shared_ptr<Env> env; const List* dots; };
    enum Flow { Go, Broke, Back };
    static Value* Look(Env* e, int id) { for (; e; e = e->up.get()) for (std::size_t i = e->vars.size(); i-- > 0;) if (e->vars[i].first == id) return &e->vars[i].second; return nullptr; }
    std::string What(const Node& n) const {
        if (n.k == KName) return "'" + names[static_cast<std::size_t>(n.name)] + "'";
        if (n.k == KIndex && n.a[1]->k == KConst && n.a[1]->v.t == Value::Str) return "'" + *n.a[1]->v.s + "'";
        if (n.k == KMethod) return "'" + names[static_cast<std::size_t>(n.name)] + "'";
        return "this";
    }
    void Call(const Value& f, List& args, List& out, int line = 0, const std::string& what = "this") {
        if (f.t != Value::Fn) Fail(line, what + " is " + (f.t == Value::Nil ? "not known (nil)" : std::string("a ") + f.Name()) + ", it cannot be called");
        Pay(2, line);
        if (depth >= 110 || !Room()) Fail(line, "functions call each other without end");
        struct In { int& d; explicit In(int& x) : d(x) { ++d; } ~In() { --d; } } in(depth);
        const std::shared_ptr<Func> keep = f.fn;
        if (keep->native) {
            try { keep->native(*this, args, out); } catch (const Error& e) { if (!std::strncmp(e.what(), "line ", 5) || !line) throw; Fail(line, e.what()); }
            return;
        }
        const Body& b = *keep->body;
        Frame fr{std::make_shared<Env>(), nullptr};
        fr.env->up = keep->env;
        for (std::size_t i = 0; i < b.params.size(); ++i) fr.env->vars.emplace_back(b.params[i], i < args.size() ? args[i] : Value());
        List rest;
        if (b.dots && args.size() > b.params.size()) rest.assign(args.begin() + static_cast<std::ptrdiff_t>(b.params.size()), args.end());
        fr.dots = &rest;
        Run(b.code, fr, out);
    }
    void Many(const std::vector<P>& v, std::size_t from, Frame& fr, List& out) {
        for (std::size_t i = from; i < v.size(); ++i) {
            const Node& n = *v[i];
            if (i + 1 == v.size() && (n.k == KCall || n.k == KMethod)) DoCall(n, fr, out);
            else if (i + 1 == v.size() && n.k == KDots) out.insert(out.end(), fr.dots->begin(), fr.dots->end());
            else out.push_back(Eval(n, fr));
        }
    }
    void DoCall(const Node& n, Frame& fr, List& out) {
        List args, got;
        Value f;
        if (n.k == KMethod) {
            Value self = Eval(*n.a[0], fr);
            f = Index(self, Value(names[static_cast<std::size_t>(n.name)]), n.line, *n.a[0]);
            args.push_back(self);
        } else f = Eval(*n.a[0], fr);
        Many(n.a, 1, fr, args);
        Call(f, args, got, n.line, What(n.k == KMethod ? n : *n.a[0]));
        for (Value& v : got) out.push_back(std::move(v));
    }
    Value Index(const Value& t, const Value& k, int line, const Node& of) {
        if (t.t == Value::Tab) return t.tab->Get(k);
        if (t.t == Value::Str) { const auto it = globals.find(Id("string")); return it != globals.end() && it->second.t == Value::Tab ? it->second.tab->Get(k) : Value(); }
        Fail(line, What(of) + " is " + (t.t == Value::Nil ? "not known (nil)" : std::string("a ") + t.Name()) + ", nothing is inside it");
    }
    static bool ToNum(const Value& v, Value* o) {
        if (v.Number()) { *o = v; return true; }
        if (v.t != Value::Str) return false;
        const char* s = v.s->c_str(); char* e = nullptr;
        while (std::isspace(static_cast<unsigned char>(*s))) ++s;
        if (!*s) return false;
        const bool hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
        const long long i = hex ? static_cast<long long>(std::strtoull(s, &e, 16)) : std::strtoll(s, &e, 10);
        while (std::isspace(static_cast<unsigned char>(*e))) ++e;
        if (!*e) { *o = Value(static_cast<std::int64_t>(i)); return true; }
        const double d = std::strtod(s, &e);
        while (std::isspace(static_cast<unsigned char>(*e))) ++e;
        if (*e || e == s) return false;
        *o = Value(d);
        return true;
    }
    std::int64_t Whole(const Value& v, int line) const {
        Value n;
        if (!ToNum(v, &n) || (n.t == Value::Num && !(std::fabs(n.n) < 9.2e18))) Fail(line, std::string("a whole number is needed, this is a ") + v.Name());
        return n.t == Value::Int ? n.i : static_cast<std::int64_t>(std::floor(n.n));
    }
    Value Bin(int op, const Value& a, const Value& b, int line) {
        if (op == OEq) return Value(a == b);
        if (op == ONe) return Value(!(a == b));
        if (op == OCat) {
            if ((a.t != Value::Str && !a.Number()) || (b.t != Value::Str && !b.Number())) Fail(line, std::string("'..' joins texts and numbers, this is ") + (a.t != Value::Str && !a.Number() ? a.Name() : b.Name()));
            std::string s = Text(a) + Text(b);
            if (s.size() > 1000000) Fail(line, "the text gets too long");
            Pay(static_cast<long long>(s.size() / 64), line);
            return Value(std::move(s));
        }
        if (op >= OLt && op <= OGe) {
            int c = 0;
            if (a.t == Value::Str && b.t == Value::Str) c = a.s->compare(*b.s);
            else if (a.Number() && b.Number()) { if (std::isnan(a.D()) || std::isnan(b.D())) return Value(false); c = a.t == Value::Int && b.t == Value::Int ? (a.i < b.i ? -1 : a.i > b.i) : a.D() < b.D() ? -1 : a.D() > b.D(); }
            else Fail(line, std::string("a ") + a.Name() + " and a " + b.Name() + " cannot be compared");
            return Value(op == OLt ? c < 0 : op == OLe ? c <= 0 : op == OGt ? c > 0 : c >= 0);
        }
        if (op >= OBAnd && op <= OShr) {
            const std::uint64_t x = static_cast<std::uint64_t>(Whole(a, line)), y = static_cast<std::uint64_t>(Whole(b, line));
            return Value(static_cast<std::int64_t>(op == OBAnd ? x & y : op == OBOr ? x | y : op == OBXor ? x ^ y : y > 63 ? 0 : op == OShl ? x << y : x >> y));
        }
        Value x, y;
        if (!ToNum(a, &x) || !ToNum(b, &y)) Fail(line, std::string("a number is needed here, this is ") + (ToNum(a, &x) ? b : a).Name());
        if (x.t == Value::Int && y.t == Value::Int && op != ODiv && op != OPow) {
            const std::uint64_t p = static_cast<std::uint64_t>(x.i), q = static_cast<std::uint64_t>(y.i);
            if (op == OAdd) return Value(static_cast<std::int64_t>(p + q));
            if (op == OSub) return Value(static_cast<std::int64_t>(p - q));
            if (op == OMul) return Value(static_cast<std::int64_t>(p * q));
            if (!y.i) Fail(line, "divided by zero");
            if (y.i == -1) return Value(op == OMod ? std::int64_t{0} : static_cast<std::int64_t>(0 - p));
            const std::int64_t d = x.i / y.i, m = x.i % y.i, off = m && ((m < 0) != (y.i < 0));
            return Value(op == OMod ? m + (off ? y.i : 0) : d - off);
        }
        const double p = x.D(), q = y.D();
        switch (op) {
        case OAdd: return Value(p + q); case OSub: return Value(p - q); case OMul: return Value(p * q); case ODiv: return Value(p / q); case OPow: return Value(std::pow(p, q)); case OIDiv: return Value(std::floor(p / q));
        default: { double m = std::fmod(p, q); if (m != 0 && (m < 0) != (q < 0)) m += q; return Value(m); }
        }
    }
    Value Eval(const Node& n, Frame& fr) {
        Pay(1, n.line);
        switch (n.k) {
        case KNil: return Value();
        case KTrue: return Value(true);
        case KFalse: return Value(false);
        case KConst: return n.v;
        case KDots: return fr.dots->empty() ? Value() : (*fr.dots)[0];
        case KName: { if (const Value* v = Look(fr.env.get(), n.name)) return *v; const auto it = globals.find(n.name); return it == globals.end() ? Value() : it->second; }
        case KIndex: { const Value t = Eval(*n.a[0], fr), k = Eval(*n.a[1], fr); return Index(t, k, n.line, *n.a[0]); }
        case KCall: case KMethod: { List out; DoCall(n, fr, out); return out.empty() ? Value() : std::move(out[0]); }
        case KParen: return Eval(*n.a[0], fr);
        case KFunc: { auto f = std::make_shared<Func>(); f->body = n.body, f->env = fr.env; return Value(f); }
        case KAnd: { Value a = Eval(*n.a[0], fr); return a.True() ? Eval(*n.a[1], fr) : a; }
        case KOr: { Value a = Eval(*n.a[0], fr); return a.True() ? a : Eval(*n.a[1], fr); }
        case KBin: { const Value a = Eval(*n.a[0], fr), b = Eval(*n.a[1], fr); return Bin(n.op, a, b, n.line); }
        case KUn: {
            const Value a = Eval(*n.a[0], fr);
            if (n.op == ONot) return Value(!a.True());
            if (n.op == OBNot) return Value(~Whole(a, n.line));
            if (n.op == OLen) { if (a.t == Value::Str) return Value(static_cast<std::int64_t>(a.s->size())); if (a.t == Value::Tab) return Value(static_cast<std::int64_t>(a.tab->arr.size())); Fail(n.line, What(*n.a[0]) + " is a " + a.Name() + ", it has no length"); }
            Value x;
            if (!ToNum(a, &x)) Fail(n.line, std::string("a number is needed after '-', this is ") + a.Name());
            return x.t == Value::Int ? Value(static_cast<std::int64_t>(0 - static_cast<std::uint64_t>(x.i))) : Value(-x.n);
        }
        case KTable: {
            auto t = std::make_shared<Table>();
            std::int64_t next = 1;
            for (std::size_t i = 0; i < n.b.size(); ++i) {
                if (n.a[i]) { const Value k = Eval(*n.a[i], fr); t->Set(k, Eval(*n.b[i], fr)); continue; }
                const Node& x = *n.b[i];
                if (i + 1 == n.b.size() && (x.k == KCall || x.k == KMethod || x.k == KDots)) { List l; if (x.k == KDots) l = *fr.dots; else DoCall(x, fr, l); for (Value& v : l) t->Set(Value(next++), std::move(v)); }
                else t->Set(Value(next++), Eval(x, fr));
            }
            return Value(t);
        }
        default: Fail(n.line, "not a value");
        }
    }
    void Put(const Node& t, Value v, Frame& fr) {
        if (t.k == KName) { if (Value* p = Look(fr.env.get(), t.name)) *p = std::move(v); else globals[t.name] = std::move(v); return; }
        const Value o = Eval(*t.a[0], fr), k = Eval(*t.a[1], fr);
        if (o.t != Value::Tab) Fail(t.line, What(*t.a[0]) + " is " + (o.t == Value::Nil ? "not known (nil)" : std::string("a ") + o.Name()) + ", nothing can be put in it");
        try { o.tab->Set(k, std::move(v)); } catch (const Error& e) { Fail(t.line, e.what()); }
    }
    Flow Inner(const std::vector<P>& b, Frame& fr, List& out, const std::vector<std::pair<int, Value>>& with = {}) {
        Frame in{std::make_shared<Env>(), fr.dots};
        in.env->up = fr.env, in.env->vars = with;
        return Run(b, in, out);
    }
    Flow Run(const std::vector<P>& code, Frame& fr, List& out) {
        for (const P& s : code) {
            const Node& n = *s;
            Pay(1, n.line);
            switch (n.k) {
            case SLocal: { List v; Many(n.a, 0, fr, v); for (std::size_t i = 0; i < n.names.size(); ++i) fr.env->vars.emplace_back(n.names[i], i < v.size() ? v[i] : Value()); break; }
            case SLocalFn: { auto f = std::make_shared<Func>(); f->body = n.body, f->env = fr.env; fr.env->vars.emplace_back(n.name, Value(f)); break; }
            case SAssign: { List v; Many(n.b, 0, fr, v); for (std::size_t i = 0; i < n.a.size(); ++i) Put(*n.a[i], i < v.size() ? v[i] : Value(), fr); break; }
            case SCall: { List v; DoCall(*n.a[0], fr, v); break; }
            case SDo: if (const Flow f = Inner(n.blocks[0], fr, out); f != Go) return f; break;
            case SIf: {
                std::size_t i = 0;
                while (i < n.a.size() && !Eval(*n.a[i], fr).True()) ++i;
                if (i < n.blocks.size()) if (const Flow f = Inner(n.blocks[i], fr, out); f != Go) return f;
                break;
            }
            case SWhile: while (Eval(*n.a[0], fr).True()) { Pay(1, n.line); const Flow f = Inner(n.blocks[0], fr, out); if (f == Broke) break; if (f == Back) return f; } break;
            case SRepeat:
                for (;;) {
                    Pay(1, n.line);
                    Frame in{std::make_shared<Env>(), fr.dots};
                    in.env->up = fr.env;
                    const Flow f = Run(n.blocks[0], in, out);
                    if (f == Broke) break;
                    if (f == Back) return f;
                    if (Eval(*n.a[0], in).True()) break;
                }
                break;
            case SFor: {
                Value a, b, c(1);
                if (!ToNum(Eval(*n.a[0], fr), &a) || !ToNum(Eval(*n.a[1], fr), &b) || (n.a.size() > 2 && !ToNum(Eval(*n.a[2], fr), &c))) Fail(n.line, "'for' needs numbers");
                if (c.D() == 0) Fail(n.line, "'for' with a step of 0 never ends");
                const bool whole = a.t == Value::Int && c.t == Value::Int;
                const double times = std::floor((b.D() - a.D()) / c.D() + 1e-9);
                for (double k = 0; k <= times; k += 1) {
                    Pay(1, n.line);
                    const Value v = whole ? Value(a.i + static_cast<std::int64_t>(k) * c.i) : Value(a.D() + k * c.D());
                    const Flow f = Inner(n.blocks[0], fr, out, {{n.names[0], v}});
                    if (f == Broke) break;
                    if (f == Back) return f;
                }
                break;
            }
            case SForIn: {
                List it; Many(n.a, 0, fr, it);
                it.resize(3);
                for (;;) {
                    Pay(1, n.line);
                    List args{it[1], it[2]}, got;
                    Call(it[0], args, got, n.line, "what comes after 'in' (use pairs or ipairs)");
                    if (got.empty() || got[0].t == Value::Nil) break;
                    it[2] = got[0];
                    std::vector<std::pair<int, Value>> with;
                    for (std::size_t i = 0; i < n.names.size(); ++i) with.emplace_back(n.names[i], i < got.size() ? got[i] : Value());
                    const Flow f = Inner(n.blocks[0], fr, out, with);
                    if (f == Broke) break;
                    if (f == Back) return f;
                }
                break;
            }
            case SBreak: return Broke;
            case SReturn: Many(n.a, 0, fr, out); return Back;
            default: Fail(n.line, "not a line that can run");
            }
        }
        return Go;
    }
    static const Value& Arg(const List& a, std::size_t i) { static const Value none; return i < a.size() ? a[i] : none; }
    static double Num(const List& a, std::size_t i, const char* who) { Value v; if (!ToNum(Arg(a, i), &v)) throw Error(std::string(who) + " needs a number in place " + std::to_string(i + 1) + ", got " + Arg(a, i).Name()); return v.D(); }
    static double Num(const List& a, std::size_t i, const char* who, double other) { return Arg(a, i).t == Value::Nil ? other : Num(a, i, who); }
    static std::string Txt(const List& a, std::size_t i, const char* who) { const Value& v = Arg(a, i); if (v.t != Value::Str && !v.Number()) throw Error(std::string(who) + " needs a text in place " + std::to_string(i + 1) + ", got " + v.Name()); return Text(v); }
    static Table& Tb(const List& a, std::size_t i, const char* who) { if (Arg(a, i).t != Value::Tab) throw Error(std::string(who) + " needs a table in place " + std::to_string(i + 1) + ", got " + Arg(a, i).Name()); return *a[i].tab; }
    static std::string Format(const List& a) {
        const std::string f = Txt(a, 0, "string.format");
        std::string o; std::size_t k = 1;
        for (std::size_t i = 0; i < f.size(); ++i) {
            if (f[i] != '%') { o += f[i]; continue; }
            if (++i < f.size() && f[i] == '%') { o += '%'; continue; }
            std::string spec = "%";
            while (i < f.size() && std::strchr("-+ #0123456789.", f[i]) && spec.size() < 10) spec += f[i++];
            if (i >= f.size()) throw Error("string.format: the text ends after %");
            char b[400]; const char c = f[i];
            for (std::size_t q = 1, n = 0; q < spec.size(); ++q) { n = std::isdigit(static_cast<unsigned char>(spec[q])) ? n * 10 + static_cast<std::size_t>(spec[q] - '0') : 0; if (n > 60) throw Error("string.format: too wide"); }
            if (c == 'd' || c == 'i' || c == 'x' || c == 'X') std::snprintf(b, sizeof(b), (spec + "ll" + c).c_str(), static_cast<long long>(std::floor(Num(a, k++, "string.format")))), o += b;
            else if (std::strchr("fgeFGE", c)) std::snprintf(b, sizeof(b), (spec + c).c_str(), Num(a, k++, "string.format")), o += b;
            else if (c == 's') { const std::string s = Text(Arg(a, k++)); if (spec == "%") o += s; else std::snprintf(b, sizeof(b), (spec + "s").c_str(), s.substr(0, 300).c_str()), o += b; }
            else throw Error(std::string("string.format: %") + c + " is not known");
        }
        return o;
    }
    void Base() {
        Give("type", [](Interp&, List& a, List& o) { o.push_back(Value(Arg(a, 0).Name())); });
        Give("tostring", [](Interp&, List& a, List& o) { o.push_back(Value(Text(Arg(a, 0)))); });
        Give("tonumber", [](Interp&, List& a, List& o) { Value v; o.push_back(ToNum(Arg(a, 0), &v) ? v : Value()); });
        Give("error", [](Interp&, List& a, List&) { throw Error(Text(Arg(a, 0))); });
        Give("assert", [](Interp&, List& a, List& o) { if (!Arg(a, 0).True()) throw Error(a.size() > 1 ? Text(a[1]) : "assert: not true"); o = a; });
        Give("select", [](Interp&, List& a, List& o) {
            if (Arg(a, 0).t == Value::Str && *a[0].s == "#") { o.push_back(Value(static_cast<std::int64_t>(a.size() - 1))); return; }
            const double n = Num(a, 0, "select");
            for (std::size_t i = n < 1 ? 1 : static_cast<std::size_t>(n); i < a.size(); ++i) o.push_back(a[i]);
        });
        Give("pcall", [](Interp& in, List& a, List& o) {
            const int d = in.depth;
            List rest(a.begin() + (a.empty() ? 0 : 1), a.end()), got;
            try { in.Call(Arg(a, 0), rest, got); o.push_back(Value(true)); for (Value& v : got) o.push_back(v); }
            catch (const Error& e) { if (in.steps < 0) throw; in.depth = d, o.clear(), o.push_back(Value(false)), o.push_back(Value(e.what())); }
        });
        Give("ipairs", [](Interp&, List& a, List& o) {
            Tb(a, 0, "ipairs");
            o = {Make([](Interp&, List& x, List& r) { const std::int64_t i = x[1].i + 1; Value v = x[0].tab->Get(Value(i)); if (v.t != Value::Nil) r = {Value(i), v}; }), a[0], Value(0)};
        });
        Give("pairs", [](Interp& in, List& a, List& o) {
            Table& t = Tb(a, 0, "pairs");
            auto keys = std::make_shared<List>();
            for (std::size_t i = 0; i < t.arr.size(); ++i) keys->push_back(Value(static_cast<std::int64_t>(i + 1)));
            for (const auto& kv : t.map) keys->push_back(kv.first);
            in.Pay(static_cast<long long>(keys->size()), 0);
            auto n = std::make_shared<std::size_t>(0);
            o = {Make([keys, n](Interp&, List& x, List& r) { while (*n < keys->size()) { const Value& k = (*keys)[(*n)++]; Value v = x[0].tab->Get(k); if (v.t != Value::Nil) { r = {k, v}; return; } } }), a[0], Value()};
        });
        auto m = std::make_shared<Table>();
        const auto put = [](std::shared_ptr<Table>& t, const char* n, Native f) { t->Set(Value(n), Make(std::move(f))); };
        m->Set(Value("pi"), Value(3.14159265358979323846)), m->Set(Value("huge"), Value(HUGE_VAL));
        const auto one = [&](const char* n, double (*f)(double)) { put(m, n, [n, f](Interp&, List& a, List& o) { o.push_back(Value(f(Num(a, 0, n)))); }); };
        one("sin", [](double x) { return std::sin(x); }), one("cos", [](double x) { return std::cos(x); }), one("tan", [](double x) { return std::tan(x); }), one("sqrt", [](double x) { return std::sqrt(x); });
        one("asin", [](double x) { return std::asin(x); }), one("acos", [](double x) { return std::acos(x); }), one("exp", [](double x) { return std::exp(x); }), one("log", [](double x) { return std::log(x); });
        one("rad", [](double x) { return x * 3.14159265358979323846 / 180; }), one("deg", [](double x) { return x * 180 / 3.14159265358979323846; });
        const auto round = [&](const char* n, double (*f)(double)) { put(m, n, [n, f](Interp&, List& a, List& o) { const double d = f(Num(a, 0, n)); o.push_back(std::fabs(d) < 9e18 ? Value(static_cast<std::int64_t>(d)) : Value(d)); }); };
        round("floor", [](double x) { return std::floor(x); }), round("ceil", [](double x) { return std::ceil(x); });
        put(m, "abs", [](Interp&, List& a, List& o) { if (Arg(a, 0).t == Value::Int) o.push_back(Value(a[0].i < 0 ? -a[0].i : a[0].i)); else o.push_back(Value(std::fabs(Num(a, 0, "abs")))); });
        put(m, "atan", [](Interp&, List& a, List& o) { o.push_back(Value(std::atan2(Num(a, 0, "atan"), Num(a, 1, "atan", 1)))); });
        put(m, "min", [](Interp&, List& a, List& o) { Num(a, 0, "min"); Value b = a[0]; for (std::size_t i = 1; i < a.size(); ++i) if (Num(a, i, "min") < b.D()) b = a[i]; o.push_back(b); });
        put(m, "max", [](Interp&, List& a, List& o) { Num(a, 0, "max"); Value b = a[0]; for (std::size_t i = 1; i < a.size(); ++i) if (Num(a, i, "max") > b.D()) b = a[i]; o.push_back(b); });
        put(m, "random", [](Interp&, List& a, List& o) {
            static std::uint64_t r = 0x9E3779B97F4A7C15ull ^ static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&a));
            r ^= r << 13, r ^= r >> 7, r ^= r << 17;
            const double x = static_cast<double>(r >> 11) / 9007199254740992.0;
            if (a.empty()) { o.push_back(Value(x)); return; }
            const double lo = a.size() > 1 ? Num(a, 0, "random") : 1, hi = Num(a, a.size() > 1 ? 1 : 0, "random");
            if (hi < lo) throw Error("random: nothing between the two numbers");
            o.push_back(Value(static_cast<std::int64_t>(std::floor(lo + x * (hi - lo + 1)))));
        });
        globals[Id("math")] = Value(m);
        auto s = std::make_shared<Table>();
        put(s, "format", [](Interp&, List& a, List& o) { o.push_back(Value(Format(a))); });
        put(s, "upper", [](Interp&, List& a, List& o) { std::string x = Txt(a, 0, "upper"); for (char& c : x) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); o.push_back(Value(x)); });
        put(s, "lower", [](Interp&, List& a, List& o) { std::string x = Txt(a, 0, "lower"); for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); o.push_back(Value(x)); });
        put(s, "len", [](Interp&, List& a, List& o) { o.push_back(Value(static_cast<std::int64_t>(Txt(a, 0, "len").size()))); });
        put(s, "sub", [](Interp&, List& a, List& o) {
            const std::string x = Txt(a, 0, "sub"); const double n = static_cast<double>(x.size());
            double i = Num(a, 1, "sub", 1), j = Num(a, 2, "sub", -1);
            i = std::max(1.0, i < 0 ? n + i + 1 : i), j = std::min(n, j < 0 ? n + j + 1 : j);
            o.push_back(Value(i > j ? std::string() : x.substr(static_cast<std::size_t>(i) - 1, static_cast<std::size_t>(j - i) + 1)));
        });
        put(s, "rep", [](Interp& in, List& a, List& o) { const std::string x = Txt(a, 0, "rep"); const double n = Num(a, 1, "rep"); if (n * static_cast<double>(x.size()) > 100000) throw Error("rep: too long"); std::string r; for (int i = 0; i < static_cast<int>(n); ++i) r += x; in.Pay(static_cast<long long>(r.size() / 16), 0); o.push_back(Value(r)); });
        put(s, "find", [](Interp&, List& a, List& o) {
            const std::string x = Txt(a, 0, "find"), y = Txt(a, 1, "find"); const double from = std::max(1.0, Num(a, 2, "find", 1));
            const std::size_t p = from > static_cast<double>(x.size()) + 1 ? std::string::npos : x.find(y, static_cast<std::size_t>(from) - 1);
            if (p == std::string::npos) o.push_back(Value()); else o = {Value(static_cast<std::int64_t>(p + 1)), Value(static_cast<std::int64_t>(p + y.size()))};
        });
        globals[Id("string")] = Value(s);
        auto t = std::make_shared<Table>();
        put(t, "insert", [](Interp& in, List& a, List&) {
            Table& x = Tb(a, 0, "table.insert");
            if (a.size() < 3) { x.Set(Value(static_cast<std::int64_t>(x.arr.size() + 1)), Arg(a, 1)); return; }
            const double p = Num(a, 1, "table.insert");
            if (p < 1 || p > static_cast<double>(x.arr.size() + 1)) throw Error("table.insert: that place is outside the table");
            in.Pay(static_cast<long long>(x.arr.size() / 8), 0);
            x.arr.insert(x.arr.begin() + static_cast<std::ptrdiff_t>(p) - 1, a[2]);
        });
        put(t, "remove", [](Interp& in, List& a, List& o) {
            Table& x = Tb(a, 0, "table.remove");
            const double p = Num(a, 1, "table.remove", static_cast<double>(x.arr.size()));
            if (x.arr.empty() || p < 1 || p > static_cast<double>(x.arr.size())) { o.push_back(Value()); return; }
            in.Pay(static_cast<long long>(x.arr.size() / 8), 0);
            const auto it = x.arr.begin() + static_cast<std::ptrdiff_t>(p) - 1;
            o.push_back(*it), x.arr.erase(it);
        });
        put(t, "concat", [](Interp&, List& a, List& o) { Table& x = Tb(a, 0, "table.concat"); const std::string sep = a.size() > 1 ? Txt(a, 1, "table.concat") : ""; std::string r; for (std::size_t i = 0; i < x.arr.size(); ++i) { r += (i ? sep : "") + Text(x.arr[i]); if (r.size() > 1000000) throw Error("table.concat: too long"); } o.push_back(Value(r)); });
        put(t, "sort", [](Interp& in, List& a, List&) {
            Table& x = Tb(a, 0, "table.sort"); const Value f = Arg(a, 1);
            const auto less = [&](const Value& p, const Value& q) { if (f.t != Value::Fn) return in.Bin(OLt, p, q, 0).True(); List g{p, q}, r; in.Call(f, g, r); return !r.empty() && r[0].True(); };
            List v = x.arr, w(v.size());
            for (std::size_t n = 1; n < v.size(); n *= 2) {
                for (std::size_t i = 0; i < v.size(); i += 2 * n) { std::size_t l = i, m = std::min(i + n, v.size()), r = m, e = std::min(i + 2 * n, v.size()), k = i; while (k < e) { in.Pay(1, 0); w[k++] = l < m && (r >= e || !less(v[r], v[l])) ? v[l++] : v[r++]; } }
                v.swap(w);
            }
            x.arr = v;
        });
        globals[Id("table")] = Value(t);
    }
};
}
