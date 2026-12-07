#pragma once
// Ajustes del programa. Mismo archivo y mismos nombres que la versión C# (ajustes.json en %APPDATA%\Ol Producciones Broadcast),
// para poder pasar de una versión a otra sin perder la configuración.
#include <string>
#include <vector>
#include <olp/json.h>
namespace olp {
struct Config {
  std::vector<std::string> mainList, auxList, jingles, pisadores, fuentes, tonos, intros;
  std::string outDev[4] = {"", "(Ninguna)", "(Ninguna)", "(Ninguna)"};
  int outVol[4] = {100, 100, 100, 100};
  bool outOn[4] = {true, false, false, false};
  bool outMute[4] = {false, true, true, true};
  int masterVol = 100;
  std::string micDev[4] = {"", "(Ninguno)", "(Ninguno)", "(Ninguno)"};
  int micGain[4] = {100, 100, 100, 100};
  int mainVol = 100, auxVol = 100, jingleVol = 100;
  double mainFi = 2, mainFo = 3, auxFi = 1, auxFo = 2, mainOv = 3, auxOv = 0;
  bool mainRepeat = true, auxRepeat = false, duckMic = true, duckJingle = true;
  int duckPct = 25;
  std::string recFolder, recFmt;
  int recKbps = 128, recSplit = 0;
  Json extra;  // campos que esta versión aún no interpreta: se conservan al guardar
  static std::string dir();
  static std::string path();
  static Config fromJson(const Json& j);
  Json toJson() const;
  static Config load();
  bool save() const;
};
}
