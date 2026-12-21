#include <olp/config.h>
#include <fstream>
#include <sstream>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#endif
namespace olp {
#ifdef _WIN32
static std::string toUtf8(const std::wstring& w) { if (w.empty()) return ""; int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
std::wstring widen(const std::string& s) { if (s.empty()) return L""; int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w; }
std::string Config::dir() { wchar_t b[MAX_PATH]; if (SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, b) != S_OK) return "."; return toUtf8(b) + "\\Ol Producciones Broadcast"; }
std::string Config::path() { return dir() + "\\ajustes.json"; }
#else
std::wstring widen(const std::string& s) { std::wstring w; for (unsigned char c : s) w += (wchar_t)c; return w; }
// Linux: la misma carpeta, en el sitio que corresponde ($XDG_CONFIG_HOME u home/.config).
std::string Config::dir() {
  const char* x = getenv("XDG_CONFIG_HOME");
  std::string base = (x && *x) ? std::string(x) : (std::string(getenv("HOME") ? getenv("HOME") : ".") + "/.config");
  std::string d = base + "/Ol Producciones Broadcast";
  mkdir(d.c_str(), 0755);
  return d;
}
std::string Config::path() { return dir() + "/ajustes.json"; }
#endif
static std::vector<std::string> strs(const Json& j) { std::vector<std::string> r; for (auto& x : j.a) r.push_back(x.str()); return r; }
static Json jstrs(const std::vector<std::string>& v) { Json j; j.type = Json::Array; for (auto& s : v) { Json x; x.type = Json::String; x.s = s; j.a.push_back(x); } return j; }
static Json jstr(const std::string& s) { Json x; x.type = Json::String; x.s = s; return x; }
static Json jnum(double n) { Json x; x.type = Json::Number; x.n = n; return x; }
static Json jbool(bool b) { Json x; x.type = Json::Bool; x.b = b; return x; }
Config Config::fromJson(const Json& j) {
  Config c; c.extra = j;
  c.mainList = strs(j.at("MainList")); c.auxList = strs(j.at("AuxList")); c.jingles = strs(j.at("Jingles")); c.pisadores = strs(j.at("Pisadores"));
  c.fuentes = strs(j.at("Fuentes")); c.tonos = strs(j.at("Tonos")); c.intros = strs(j.at("Intros"));
  const Json& od = j.at("OutDev"); const Json& ov = j.at("OutVol"); const Json& om = j.at("OutMute"); const Json& oo = j.at("OutOn");
  const Json& md = j.at("MicDevs"); const Json& mg = j.at("MicGains");
  for (int i = 0; i < 4; i++) {
    if ((int)od.a.size() == 4) c.outDev[i] = od.a[i].str(); if ((int)ov.a.size() == 4) c.outVol[i] = ov.a[i].num(100);
    if ((int)om.a.size() == 4) c.outMute[i] = om.a[i].boolean(); 
    if ((int)oo.a.size() == 4) c.outOn[i] = oo.a[i].boolean(); else c.outOn[i] = c.outDev[i] != "(Ninguna)";  // migración, igual que en C#
    if ((int)md.a.size() == 4) c.micDev[i] = md.a[i].str(); if ((int)mg.a.size() == 4) c.micGain[i] = mg.a[i].num(100);
  }
  c.masterVol = j.at("MasterVol").num(100); c.mainVol = j.at("MainVol").num(100); c.auxVol = j.at("AuxVol").num(100); c.jingleVol = j.at("JingleVol").num(100);
  c.mainFi = j.at("MainFi").type == Json::Number ? j.at("MainFi").n : 2; c.mainFo = j.at("MainFo").type == Json::Number ? j.at("MainFo").n : 3;
  c.auxFi = j.at("AuxFi").type == Json::Number ? j.at("AuxFi").n : 1; c.auxFo = j.at("AuxFo").type == Json::Number ? j.at("AuxFo").n : 2;
  c.mainOv = j.at("MainOv").type == Json::Number ? j.at("MainOv").n : 3; c.auxOv = j.at("AuxOv").n;
  c.mainRepeat = j.at("MainRepeat").type == Json::Bool ? j.at("MainRepeat").b : true; c.auxRepeat = j.at("AuxRepeat").boolean();
  c.duckMic = j.at("DuckMic").type == Json::Bool ? j.at("DuckMic").b : true; c.duckJingle = j.at("DuckJingle").type == Json::Bool ? j.at("DuckJingle").b : true;
  c.duckPct = j.at("DuckPct").num(25); c.recFolder = j.at("RecFolder").str(); c.recFmt = j.at("RecFmt").str(); c.recKbps = j.at("RecKbps").num(128); c.recSplit = j.at("RecSplit").num(0);
  return c;
}
Json Config::toJson() const {
  Json j = extra.type == Json::Object ? extra : Json(); j.type = Json::Object;
  j.o["MainList"] = jstrs(mainList); j.o["AuxList"] = jstrs(auxList); j.o["Jingles"] = jstrs(jingles); j.o["Pisadores"] = jstrs(pisadores);
  j.o["Fuentes"] = jstrs(fuentes); j.o["Tonos"] = jstrs(tonos); j.o["Intros"] = jstrs(intros);
  Json od, ov, om, oo, md, mg; od.type = ov.type = om.type = oo.type = md.type = mg.type = Json::Array;
  for (int i = 0; i < 4; i++) { od.a.push_back(jstr(outDev[i])); ov.a.push_back(jnum(outVol[i])); om.a.push_back(jbool(outMute[i])); oo.a.push_back(jbool(outOn[i])); md.a.push_back(jstr(micDev[i])); mg.a.push_back(jnum(micGain[i])); }
  j.o["OutDev"] = od; j.o["OutVol"] = ov; j.o["OutMute"] = om; j.o["OutOn"] = oo; j.o["MicDevs"] = md; j.o["MicGains"] = mg;
  j.o["MasterVol"] = jnum(masterVol); j.o["MainVol"] = jnum(mainVol); j.o["AuxVol"] = jnum(auxVol); j.o["JingleVol"] = jnum(jingleVol);
  j.o["MainFi"] = jnum(mainFi); j.o["MainFo"] = jnum(mainFo); j.o["AuxFi"] = jnum(auxFi); j.o["AuxFo"] = jnum(auxFo); j.o["MainOv"] = jnum(mainOv); j.o["AuxOv"] = jnum(auxOv);
  j.o["MainRepeat"] = jbool(mainRepeat); j.o["AuxRepeat"] = jbool(auxRepeat); j.o["DuckMic"] = jbool(duckMic); j.o["DuckJingle"] = jbool(duckJingle); j.o["DuckPct"] = jnum(duckPct);
  j.o["RecFolder"] = jstr(recFolder); j.o["RecFmt"] = jstr(recFmt); j.o["RecKbps"] = jnum(recKbps); j.o["RecSplit"] = jnum(recSplit);
  return j;
}
Config Config::load() { std::ifstream f(path(), std::ios::binary); if (!f) return Config(); std::stringstream ss; ss << f.rdbuf(); bool ok; Json j = Json::parse(ss.str(), &ok); if (!ok || j.type != Json::Object) return Config(); return fromJson(j); }
bool Config::save() const {
  dir();  // crea la carpeta si falta
  std::string tmp = path() + ".nuevo";
  { std::ofstream f(tmp, std::ios::binary); if (!f) return false; f << toJson().dump(); }
#ifdef _WIN32
  return MoveFileExA(tmp.c_str(), path().c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
  return std::rename(tmp.c_str(), path().c_str()) == 0;
#endif
}
}
