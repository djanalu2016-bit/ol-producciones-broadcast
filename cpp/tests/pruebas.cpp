// Pruebas de lógica pura. Devuelven 0 si todo pasa.
#include <olp/audio_engine.h>
#include <olp/json.h>
#include <olp/updater.h>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#endif
static int fallos = 0;
#define VERIF(c) do { if (!(c)) { fallos++; } } while (0)
#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
#else
int main() {
#endif
  VERIF(olp::compareVersions("1.0.10", "1.0.9") > 0);
  VERIF(olp::compareVersions("1.0.9", "1.0.9") == 0);
  VERIF(olp::compareVersions("1.0.8", "1.1.0") < 0);
  auto m = olp::parseManifest("{\"versionName\":\"1.0.11\",\"installer_url\":\"https://x/y.exe\",\"sha256\":\"0123456789012345678901234567890123456789012345678901234567890123\",\"notas\":\"n\"}");
  VERIF(m.ok && olp::hayActualizacion("1.0.10", m) && !olp::hayActualizacion("1.0.11", m));
  bool ok; auto j = olp::Json::parse("{\"a\":[1,2,{\"b\":\"\\u00e1\"}],\"c\":true}", &ok);
  VERIF(ok && j.at("a").a.size() == 3 && j.at("a").a[2].at("b").str() == "\xc3\xa1" && j.at("c").boolean());
  VERIF(olp::Json::parse(j.dump(), &ok).dump() == j.dump());
  float a[4] = {0.5f, 0.5f, -0.5f, 0.5f}, b[4] = {0.8f, 0.8f, 0.8f, 0.8f}, o[4];
  olp::mezclar({{a, 2, 1.0f}, {b, 2, 1.0f}}, o, 2);
  VERIF(o[0] == 1.0f && std::fabs(o[2] - 0.3f) < 1e-5f);
  VERIF(olp::gananciaDePorcentaje(50) == 0.25f && olp::gananciaConDucking(true, 25) == 0.25f);
  VERIF(olp::picoDbfs(a, 4) < -5.9f && olp::picoDbfs(a, 4) > -6.1f);
  return fallos;
}
