#pragma once
// JSON mínimo propio (original). Lee y escribe el formato de ajustes.json de la versión C#.
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace olp {
struct Json {
  enum Type { Null, Bool, Number, String, Array, Object } type = Null;
  bool b = false; double n = 0; std::string s;
  std::vector<Json> a; std::map<std::string, Json> o;
  static Json parse(const std::string& text, bool* ok = nullptr);
  std::string dump() const;
  const Json& at(const std::string& k) const;
  std::string str(const std::string& def = "") const { return type == String ? s : def; }
  int num(int def = 0) const { return type == Number ? (int)n : def; }
  bool boolean(bool def = false) const { return type == Bool ? b : def; }
};
}
