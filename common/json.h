#pragma once
// Reads the JSON that tsuki.exe and our Gamepad UI write. Small and strict
// enough for that, not a general parser.
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

struct Json {
  enum Kind { Null, Bool, Number, Text, List, Object } kind = Null;
  std::string text; // numbers and true or false too, as they were written
  std::vector<std::pair<std::string, Json>> members; // a list's names are empty

  const Json &operator[](const char *key) const {
    static const Json none;
    for (auto &m : members) if (kind == Object && m.first == key) return m.second;
    return none;
  }
  explicit operator bool() const { return kind != Null; }
  bool on(bool otherwise = false) const { return kind == Bool ? text == "true" : otherwise; }
  int number(int otherwise = 0) const { return kind == Number ? int(std::atof(text.c_str())) : otherwise; }
  uint64_t whole() const { return kind == Number && text[0] != '-' ? std::strtoull(text.c_str(), nullptr, 10) : 0; } // up to 64 bits

  static Json parse(const std::string &s) {
    size_t at = 0;
    Json j;
    if (!j.read(s, at, 0)) return {};
    skip(s, at);
    return at == s.size() ? j : Json();
  }
  static std::string quote(const std::string &s) {
    std::string out = "\"";
    for (const char c : s) {
      if (c == '"' || c == '\\') out += '\\';
      if (static_cast<unsigned char>(c) < 32) { char code[8]; std::snprintf(code, sizeof(code), "\\u%04x", unsigned(c)); out += code; }
      else out += c;
    }
    return out + '"';
  }

private:
  static void skip(const std::string &s, size_t &at) { while (at < s.size() && (s[at] == ' ' || s[at] == '\n' || s[at] == '\r' || s[at] == '\t')) ++at; }
  static bool string(const std::string &s, size_t &at, std::string &out) {
    if (at >= s.size() || s[at] != '"') return false;
    for (++at; at < s.size() && s[at] != '"'; ++at) {
      if (s[at] != '\\') { out += s[at]; continue; }
      if (++at >= s.size()) return false;
      switch (s[at]) {
        case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break; case 'b': case 'f': break;
        case 'u': {
          unsigned c = code(s, at);
          if (c >= 0xd800 && c < 0xdc00 && s.compare(at + 1, 2, "\\u") == 0) { at += 2; c = 0x10000 + ((c - 0xd800) << 10) + ((code(s, at) - 0xdc00) & 0x3ff); }
          append(out, c);
          break;
        }
        default: out += s[at];
      }
    }
    return at < s.size() && s[at++] == '"';
  }
  static unsigned code(const std::string &s, size_t &at) {
    if (s.compare(at + 1, 1, "{") == 0) { // the way Rust writes it, \u{1f600}
      const unsigned c = unsigned(std::strtoul(s.c_str() + at + 2, nullptr, 16));
      at = std::min(s.find('}', at), s.size());
      return c;
    }
    const unsigned c = unsigned(std::strtoul(s.substr(at + 1, 4).c_str(), nullptr, 16)); at += 4; return c; }
  bool read(const std::string &s, size_t &at, int depth) {
    skip(s, at);
    if (at >= s.size() || depth > 32) return false;
    if (s[at] == '"') { kind = Text; return string(s, at, text); }
    if (s[at] == '{' || s[at] == '[') {
      const char end = s[at] == '{' ? '}' : ']';
      kind = s[at++] == '{' ? Object : List;
      skip(s, at);
      if (at < s.size() && s[at] == end) { ++at; return true; }
      for (;;) {
        std::pair<std::string, Json> m;
        skip(s, at);
        if (kind == Object) { if (!string(s, at, m.first)) return false; skip(s, at); if (at >= s.size() || s[at++] != ':') return false; }
        if (!m.second.read(s, at, depth + 1)) return false;
        members.push_back(std::move(m));
        skip(s, at);
        if (at >= s.size()) return false;
        if (s[at] == ',') { ++at; continue; }
        return s[at++] == end;
      }
    }
    const size_t from = at;
    while (at < s.size() && (std::isalnum(static_cast<unsigned char>(s[at])) || s[at] == '-' || s[at] == '+' || s[at] == '.')) ++at;
    text = s.substr(from, at - from);
    kind = text == "true" || text == "false" ? Bool : text == "null" ? Null : Number;
    return !text.empty();
  }

public:
  static void append(std::string &out, unsigned c) { // as UTF-8
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xc0 | c >> 6); out += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += char(0xe0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    else { out += char(0xf0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
  }
};
#ifdef _WIN32
inline std::wstring wide(const std::string &s) {
  std::wstring out(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &out[0], int(out.size()));
  return out;
}
inline std::string narrow(const std::wstring &s) {
  std::string out(size_t(WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr)), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), &out[0], int(out.size()), nullptr, nullptr);
  return out;
}
#else
inline std::wstring wide(const std::string &s) {
  std::wstring out;
  for (size_t at = 0; at < s.size();) {
    const auto first = static_cast<unsigned char>(s[at++]);
    const int more = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : first >= 0xc0 ? 1 : 0;
    unsigned c = more ? first & (0x3f >> more) : first < 0x80 ? first : 0xfffd;
    for (int i = 0; i < more; ++i) {
      if (at >= s.size() || (s[at] & 0xc0) != 0x80) { c = 0xfffd; break; }
      c = c << 6 | (s[at++] & 0x3f);
    }
    out += wchar_t(c);
  }
  return out;
}
inline std::string narrow(const std::wstring &s) {
  std::string out;
  for (const wchar_t c : s) Json::append(out, unsigned(c));
  return out;
}
#endif
