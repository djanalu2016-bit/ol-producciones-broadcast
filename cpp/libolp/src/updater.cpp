#include <olp/updater.h>
#include <olp/json.h>
#include <cstdlib>
namespace olp {
Manifest parseManifest(const std::string& t) {
  Manifest m; bool ok = false; Json j = Json::parse(t, &ok);
  if (!ok || j.type != Json::Object) return m;
  m.version = j.at("versionName").str(); m.url = j.at("installer_url").str(); m.sha256 = j.at("sha256").str(); m.notas = j.at("notas").str();
  m.ok = !m.version.empty() && !m.url.empty() && m.sha256.size() == 64;
  return m;
}
static int part(const std::string& s, size_t& i) { int v = 0; while (i < s.size() && s[i] >= '0' && s[i] <= '9') v = v * 10 + (s[i++] - '0'); if (i < s.size() && s[i] == '.') i++; return v; }
int compareVersions(const std::string& a, const std::string& b) {
  size_t i = 0, k = 0;
  while (i < a.size() || k < b.size()) { int x = part(a, i), y = part(b, k); if (x != y) return x < y ? -1 : 1; }
  return 0;
}
}
