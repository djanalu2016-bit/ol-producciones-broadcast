#include <olp/json.h>
#include <cstdio>
#include <cstdlib>
namespace olp {
namespace {
struct P {
  const std::string& t; size_t i = 0; bool ok = true;
  explicit P(const std::string& s) : t(s) {}
  void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) i++; }
  static void utf8(std::string& out, unsigned c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
    else { out += (char)(0xF0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 63)); out += (char)(0x80 | ((c >> 6) & 63)); out += (char)(0x80 | (c & 63)); }
  }
  std::string str() {
    std::string r; i++;
    while (i < t.size() && t[i] != '"') {
      if (t[i] == '\\' && i + 1 < t.size()) {
        char c = t[++i];
        switch (c) {
          case 'n': r += '\n'; break; case 't': r += '\t'; break; case 'r': r += '\r'; break;
          case 'b': r += '\b'; break; case 'f': r += '\f'; break;
          case 'u': { unsigned v = (unsigned)strtoul(t.substr(i + 1, 4).c_str(), nullptr, 16); i += 4;
            if (v >= 0xD800 && v < 0xDC00 && t.compare(i + 1, 2, "\\u") == 0) { unsigned w = (unsigned)strtoul(t.substr(i + 3, 4).c_str(), nullptr, 16); v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); i += 6; }
            utf8(r, v); break; }
          default: r += c;
        }
        i++;
      } else r += t[i++];
    }
    if (i >= t.size()) ok = false; else i++;
    return r;
  }
  Json val() {
    Json j; ws();
    if (i >= t.size()) { ok = false; return j; }
    char c = t[i];
    if (c == '{') {
      j.type = Json::Object; i++; ws();
      if (i < t.size() && t[i] == '}') { i++; return j; }
      while (ok && i < t.size()) {
        ws(); if (t[i] != '"') { ok = false; break; }
        std::string k = str(); ws();
        if (i >= t.size() || t[i] != ':') { ok = false; break; }
        i++; j.o[k] = val(); ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == '}') { i++; break; }
        ok = false;
      }
    } else if (c == '[') {
      j.type = Json::Array; i++; ws();
      if (i < t.size() && t[i] == ']') { i++; return j; }
      while (ok && i < t.size()) {
        j.a.push_back(val()); ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == ']') { i++; break; }
        ok = false;
      }
    } else if (c == '"') { j.type = Json::String; j.s = str(); }
    else if (t.compare(i, 4, "true") == 0) { j.type = Json::Bool; j.b = true; i += 4; }
    else if (t.compare(i, 5, "false") == 0) { j.type = Json::Bool; i += 5; }
    else if (t.compare(i, 4, "null") == 0) { i += 4; }
    else { char* e; j.n = strtod(t.c_str() + i, &e); if (e == t.c_str() + i) ok = false; j.type = Json::Number; i = (size_t)(e - t.c_str()); }
    return j;
  }
};
void esc(std::string& out, const std::string& s) {
  out += '"';
  for (unsigned char c : s) {
    switch (c) { case '"': out += "\\\""; break; case '\\': out += "\\\\"; break; case '\n': out += "\\n"; break; case '\r': out += "\\r"; break; case '\t': out += "\\t"; break;
      default: if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; } else out += (char)c; }
  }
  out += '"';
}
void put(std::string& out, const Json& j) {
  switch (j.type) {
    case Json::Null: out += "null"; break;
    case Json::Bool: out += j.b ? "true" : "false"; break;
    case Json::Number: { char b[40]; if (j.n == (long long)j.n) snprintf(b, sizeof b, "%lld", (long long)j.n); else snprintf(b, sizeof b, "%.17g", j.n); out += b; break; }
    case Json::String: esc(out, j.s); break;
    case Json::Array: out += '['; for (size_t k = 0; k < j.a.size(); k++) { if (k) out += ','; put(out, j.a[k]); } out += ']'; break;
    case Json::Object: { out += '{'; bool f = true; for (auto& kv : j.o) { if (!f) out += ','; f = false; esc(out, kv.first); out += ':'; put(out, kv.second); } out += '}'; break; }
  }
}
}
Json Json::parse(const std::string& text, bool* ok) { P p(text); Json j = p.val(); if (ok) *ok = p.ok; return j; }
std::string Json::dump() const { std::string s; put(s, *this); return s; }
const Json& Json::at(const std::string& k) const { static const Json nul; auto it = o.find(k); return it == o.end() ? nul : it->second; }
}
