// Lectura y escritura del ajustes.json. Nada de Windows en este archivo: así se puede probar el
// mapeo de los nombres de campo en cualquier máquina, y el cifrado queda del lado de config.cpp.
#include <olp/config.h>
#include <cstdio>
#include <cstdlib>
#include <random>
namespace olp {
namespace {
Json jstr(const std::string& s) { Json x; x.type = Json::String; x.s = s; return x; }
Json jnum(double n) { Json x; x.type = Json::Number; x.n = n; return x; }
Json jbool(bool b) { Json x; x.type = Json::Bool; x.b = b; return x; }
Json jstrs(const std::vector<std::string>& v) { Json j; j.type = Json::Array; for (const std::string& s : v) j.a.push_back(jstr(s)); return j; }
std::vector<std::string> strs(const Json& j) { std::vector<std::string> r; for (const Json& x : j.a) r.push_back(x.str()); return r; }
std::string siNoVacio(const std::string& valor, const std::string& porDefecto) { return valor.empty() ? porDefecto : valor; }

// Identificador nuevo con la misma forma que Guid.NewGuid().ToString("N") de la 1.0.51: 32 hex.
std::string nuevoId() {
  static std::mt19937_64 azar{std::random_device{}()};
  static const char* hex = "0123456789abcdef";
  std::string id(32, '0');
  const unsigned long long a = azar(), b = azar();
  for (int i = 0; i < 16; i++) { id[i] = hex[(a >> (4 * (15 - i))) & 15]; id[16 + i] = hex[(b >> (4 * (15 - i))) & 15]; }
  return id;
}

// La 1.0.51 normaliza los tipos de Shoutcast al cargar: "Shoutcast 1" y "Shoutcast 2" pasan a
// "Shoutcast" y la versión queda en ShoutVer. Si no, ShoutVer siempre es "1".
void normalizarShoutcast(EncoderCfg& ec) {
  if (ec.tipo == "Shoutcast 1") { ec.tipo = "Shoutcast"; ec.shoutVer = "1"; }
  else if (ec.tipo == "Shoutcast 2") { ec.tipo = "Shoutcast"; ec.shoutVer = "2"; }
  if (ec.shoutVer != "2") ec.shoutVer = "1";
}

RetransmisionCfg retransmisionDesdeJson(const Json& l) {
  RetransmisionCfg r;
  r.nombre = siNoVacio(l.at("Nombre").str(), "Nueva retransmisión");
  r.url = l.at("Url").str();
  r.usuario = l.at("Usuario").str();
  r.claveProt = l.at("ClaveProt").str();
  for (const Json& e : l.at("Exclusiones").a) r.exclusiones.push_back(e.str());
  r.activa = l.at("Activa").type == Json::Bool ? l.at("Activa").b : true;
  r.inmediata = l.at("Inmediata").type == Json::Bool && l.at("Inmediata").b;
  r.esperaMin = l.at("EsperaMin").type == Json::Number ? l.at("EsperaMin").num(10) : 10;
  r.esperaSeg = l.at("EsperaSeg").type == Json::Number ? l.at("EsperaSeg").num(0) : 0;
  r.origen = siNoVacio(l.at("Origen").str(), "Receptor remoto");
  r.receptor = siNoVacio(l.at("Receptor").str(), "1. Recepción remota 1");
  r.latenciaMs = l.at("LatenciaMs").type == Json::Number ? l.at("LatenciaMs").num(600) : 600;
  r.detectorSilencio = l.at("DetectorSilencio").type == Json::Bool && l.at("DetectorSilencio").b;
  r.finTipo = siNoVacio(l.at("FinTipo").str(), "tono");
  r.finHoras = l.at("FinHoras").str();
  r.finMinutos = l.at("FinMinutos").str();
  r.finSegundos = l.at("FinSegundos").str();
  r.esperarTonoConexion = l.at("EsperarTonoConexion").type == Json::Bool && l.at("EsperarTonoConexion").b;
  r.detectarTonoDesconexion = l.at("DetectarTonoDesconexion").type == Json::Bool && l.at("DetectarTonoDesconexion").b;
  r.audioEntrada = l.at("AudioEntrada").type == Json::Number ? l.at("AudioEntrada").n : 0.0;
  r.audioSalida = l.at("AudioSalida").type == Json::Number ? l.at("AudioSalida").n : 0.0;
  r.audioAnterior = l.at("AudioAnterior").type == Json::Number ? l.at("AudioAnterior").n : 0.0;
  r.detectorReceptor = siNoVacio(l.at("DetectorReceptor").str(), "Usar ajuste del receptor");
  r.umbralSilencio = l.at("UmbralSilencio").type == Json::Number ? l.at("UmbralSilencio").n : -55.0;
  r.duracionSilencio = l.at("DuracionSilencio").type == Json::Number ? l.at("DuracionSilencio").n : 2.0;
  return r;
}

Json retransmisionAJson(const RetransmisionCfg& r) {
  Json l; l.type = Json::Object;
  l.o["Nombre"] = jstr(r.nombre);
  l.o["Url"] = jstr(r.url);
  l.o["Usuario"] = jstr(r.usuario);
  l.o["ClaveProt"] = jstr(r.claveProt);
  Json ex; ex.type = Json::Array; for (const std::string& e : r.exclusiones) ex.a.push_back(jstr(e));
  l.o["Exclusiones"] = ex;
  l.o["Activa"] = jbool(r.activa);
  l.o["Inmediata"] = jbool(r.inmediata);
  { Json n; n.type = Json::Number; n.n = r.esperaMin; l.o["EsperaMin"] = n; }
  { Json n; n.type = Json::Number; n.n = r.esperaSeg; l.o["EsperaSeg"] = n; }
  l.o["Origen"] = jstr(r.origen);
  l.o["Receptor"] = jstr(r.receptor);
  { Json n; n.type = Json::Number; n.n = r.latenciaMs; l.o["LatenciaMs"] = n; }
  l.o["DetectorSilencio"] = jbool(r.detectorSilencio);
  l.o["FinTipo"] = jstr(r.finTipo);
  l.o["FinHoras"] = jstr(r.finHoras);
  l.o["FinMinutos"] = jstr(r.finMinutos);
  l.o["FinSegundos"] = jstr(r.finSegundos);
  l.o["EsperarTonoConexion"] = jbool(r.esperarTonoConexion);
  l.o["DetectarTonoDesconexion"] = jbool(r.detectarTonoDesconexion);
  { Json n; n.type = Json::Number; n.n = r.audioEntrada; l.o["AudioEntrada"] = n; }
  { Json n; n.type = Json::Number; n.n = r.audioSalida; l.o["AudioSalida"] = n; }
  { Json n; n.type = Json::Number; n.n = r.audioAnterior; l.o["AudioAnterior"] = n; }
  l.o["DetectorReceptor"] = jstr(r.detectorReceptor);
  { Json n; n.type = Json::Number; n.n = r.umbralSilencio; l.o["UmbralSilencio"] = n; }
  { Json n; n.type = Json::Number; n.n = r.duracionSilencio; l.o["DuracionSilencio"] = n; }
  return l;
}

EncoderCfg encoderDesdeJson(const Json& l) {
  EncoderCfg ec;
  ec.id = l.at("Id").str();
  ec.nombre = siNoVacio(l.at("Nombre").str(), "Nuevo Encoder");
  ec.tipo = siNoVacio(l.at("Tipo").str(), "Servidor integrado");
  ec.estilo = siNoVacio(l.at("Estilo").str(), "Icecast");
  ec.host = l.at("Host").str();
  ec.monte = siNoVacio(l.at("Monte").str(), "/live");
  ec.usuario = siNoVacio(l.at("Usuario").str(), "source");
  ec.claveProt = l.at("ClaveProt").str();
  ec.canales = siNoVacio(l.at("Canales").str(), "Estéreo");
  ec.genero = siNoVacio(l.at("Genero").str(), "Variado");
  ec.url = siNoVacio(l.at("Url").str(), "https://olproducciones.com");
  ec.shoutVer = siNoVacio(l.at("ShoutVer").str(), "1");
  ec.puerto = l.at("Puerto").type == Json::Number ? l.at("Puerto").num(8000) : 8000;
  ec.kbps = l.at("Kbps").type == Json::Number ? l.at("Kbps").num(128) : 128;
  ec.max = l.at("Max").type == Json::Number ? l.at("Max").num(100) : 100;
  ec.autoConectar = l.at("Auto").boolean(false);
  ec.dsp = l.at("Dsp").type == Json::Bool ? l.at("Dsp").b : true;
  ec.meta = l.at("Meta").type == Json::Bool ? l.at("Meta").b : true;
  ec.exigirAuth = l.at("ExigirAuth").boolean(false);
  ec.publico = l.at("Publico").type == Json::Bool ? l.at("Publico").b : true;
  ec.ssl = l.at("Ssl").boolean(false);
  ec.usuarios = strs(l.at("Usuarios"));
  ec.certRuta = l.at("CertRuta").str();
  ec.certClaveProt = l.at("CertClaveProt").str();
  normalizarShoutcast(ec);
  if (ec.id.empty()) ec.id = nuevoId();   // la 1.0.51 lo genera al crear el codificador
  return ec;
}

Json encoderAJson(const EncoderCfg& ec) {
  Json l; l.type = Json::Object;
  l.o["Id"] = jstr(ec.id);
  l.o["Nombre"] = jstr(ec.nombre);
  l.o["Tipo"] = jstr(ec.tipo);
  l.o["Estilo"] = jstr(ec.estilo);
  l.o["Host"] = jstr(ec.host);
  l.o["Monte"] = jstr(ec.monte);
  l.o["Usuario"] = jstr(ec.usuario);
  l.o["ClaveProt"] = jstr(ec.claveProt);
  l.o["Canales"] = jstr(ec.canales);
  l.o["Genero"] = jstr(ec.genero);
  l.o["Url"] = jstr(ec.url);
  l.o["ShoutVer"] = jstr(ec.shoutVer);
  l.o["Puerto"] = jnum(ec.puerto);
  l.o["Kbps"] = jnum(ec.kbps);
  l.o["Max"] = jnum(ec.max);
  l.o["Auto"] = jbool(ec.autoConectar);
  l.o["Dsp"] = jbool(ec.dsp);
  l.o["Meta"] = jbool(ec.meta);
  l.o["ExigirAuth"] = jbool(ec.exigirAuth);
  l.o["Publico"] = jbool(ec.publico);
  l.o["Ssl"] = jbool(ec.ssl);
  l.o["Usuarios"] = jstrs(ec.usuarios);
  l.o["CertRuta"] = jstr(ec.certRuta);
  l.o["CertClaveProt"] = jstr(ec.certClaveProt);
  return l;
}
}  // namespace

std::string EncoderCfg::clave() const { return Config::desproteger(claveProt); }
std::string RetransmisionCfg::clave() const { return Config::desproteger(claveProt); }
void RetransmisionCfg::ponerClave(const std::string& texto) { claveProt = Config::proteger(texto); }
void EncoderCfg::ponerClave(const std::string& texto) { claveProt = Config::proteger(texto); }
std::string EncoderCfg::certClave() const { return Config::desproteger(certClaveProt); }
void EncoderCfg::ponerCertClave(const std::string& texto) { certClaveProt = Config::proteger(texto); }
std::string Config::stPass() const { return Config::desproteger(stPassProt); }
void Config::ponerStPass(const std::string& texto) { stPassProt = Config::proteger(texto); }

Config Config::fromJson(const Json& j) {
  Config c; c.extra = j;
  c.mainList = strs(j.at("MainList")); c.auxList = strs(j.at("AuxList")); c.jingles = strs(j.at("Jingles")); c.pisadores = strs(j.at("Pisadores"));
  c.fuentes = strs(j.at("Fuentes")); c.tonos = strs(j.at("Tonos")); c.intros = strs(j.at("Intros"));
  const Json& od = j.at("OutDev"); const Json& ov = j.at("OutVol"); const Json& om = j.at("OutMute"); const Json& oo = j.at("OutOn");
  const Json& md = j.at("MicDevs"); const Json& mg = j.at("MicGains");
  for (int i = 0; i < 4; i++) {
    if ((int)od.a.size() == 4) c.outDev[i] = od.a[i].str();
    if ((int)ov.a.size() == 4) c.outVol[i] = ov.a[i].num(100);
    if ((int)om.a.size() == 4) c.outMute[i] = om.a[i].boolean();
    if ((int)oo.a.size() == 4) c.outOn[i] = oo.a[i].boolean(); else c.outOn[i] = c.outDev[i] != "(Ninguna)";  // migración, igual que en C#
    if ((int)md.a.size() == 4) c.micDev[i] = md.a[i].str();
    if ((int)mg.a.size() == 4) c.micGain[i] = mg.a[i].num(100);
  }
  c.masterVol = j.at("MasterVol").num(100); c.mainVol = j.at("MainVol").num(100); c.auxVol = j.at("AuxVol").num(100); c.jingleVol = j.at("JingleVol").num(100);
  c.mainFi = j.at("MainFi").type == Json::Number ? j.at("MainFi").n : 2; c.mainFo = j.at("MainFo").type == Json::Number ? j.at("MainFo").n : 3;
  c.auxFi = j.at("AuxFi").type == Json::Number ? j.at("AuxFi").n : 1; c.auxFo = j.at("AuxFo").type == Json::Number ? j.at("AuxFo").n : 2;
  c.mainOv = j.at("MainOv").type == Json::Number ? j.at("MainOv").n : 3; c.auxOv = j.at("AuxOv").n;
  c.mainRepeat = j.at("MainRepeat").type == Json::Bool ? j.at("MainRepeat").b : true; c.auxRepeat = j.at("AuxRepeat").boolean();
  c.duckMic = j.at("DuckMic").type == Json::Bool ? j.at("DuckMic").b : true; c.duckJingle = j.at("DuckJingle").type == Json::Bool ? j.at("DuckJingle").b : true;
  c.duckPct = j.at("DuckPct").num(25); c.recFolder = j.at("RecFolder").str(); c.recFmt = j.at("RecFmt").str(); c.recKbps = j.at("RecKbps").num(128); c.recSplit = j.at("RecSplit").num(0);
  if (c.recFmt.empty()) c.recFmt = j.at("RecMp3").type == Json::Bool && !j.at("RecMp3").b ? "WAV" : "MP3";  // igual que Arreglar() de la 1.0.51
  for (const Json& l : j.at("Locutores").a) {
    LocutorCfg lo;
    lo.nombre = l.at("Nombre").str(); lo.activo = l.at("Activo").type == Json::Bool ? l.at("Activo").b : true;
    lo.horaInicio = l.at("HoraInicio").str("06:00"); lo.horaFin = l.at("HoraFin").str("12:00");
    lo.minutoPausa = l.at("MinutoPausa").num(30);
    lo.presCarpeta = l.at("PresCarpeta").str(); lo.presTodas = l.at("PresTodas").type == Json::Bool ? l.at("PresTodas").b : true;
    lo.presN = l.at("PresN").num(3); lo.presNivel = l.at("PresNivel").num(30);
    lo.mensCarpeta = l.at("MensCarpeta").str(); lo.mensN = l.at("MensN").num(3);
    lo.mensAzar = l.at("MensAzar").type == Json::Bool ? l.at("MensAzar").b : true;
    lo.mensFondos = l.at("MensFondos").str(); lo.mensFunEnt = l.at("MensFunEnt").num(2);
    lo.mensFunSal = l.at("MensFunSal").num(2); lo.mensNivel = l.at("MensNivel").num(30);
    lo.introCarpeta = l.at("IntroCarpeta").str(); lo.introNivel = l.at("IntroNivel").num(30);
    lo.pausaCarpeta = l.at("PausaCarpeta").str(); lo.pausaNivel = l.at("PausaNivel").num(30);
    lo.vueltaCarpeta = l.at("VueltaCarpeta").str(); lo.vueltaNivel = l.at("VueltaNivel").num(30);
    lo.despCarpeta = l.at("DespCarpeta").str(); lo.despNivel = l.at("DespNivel").num(30);
    c.locutores.push_back(lo);
  }

  // Detector de silencio. Nuestras versiones anteriores guardaban SilOn, SilDb y SilSecs como
  // texto en las claves sueltas: si vienen así, se toman de ahí.
  c.silOn = j.at("SilOn").type == Json::Bool ? j.at("SilOn").b : true;
  c.silDb = j.at("SilDb").type == Json::Number ? (int)j.at("SilDb").num(-55) : -55;
  c.silSecs = j.at("SilSecs").type == Json::Number ? (int)j.at("SilSecs").num(15) : 15;
  c.silFile = j.at("SilFile").str();
  if (c.extra.at("SilOn").type == Json::String) c.silOn = c.extra.at("SilOn").str() != "0";
  if (c.extra.at("SilDb").type == Json::String) {
    const int v = atoi(c.extra.at("SilDb").str().c_str());
    if (v >= -90 && v <= -10) c.silDb = v;
  }
  if (c.extra.at("SilSecs").type == Json::String) {
    const int v = atoi(c.extra.at("SilSecs").str().c_str());
    if (v >= 3 && v <= 600) c.silSecs = v;
  }
  if (c.silDb < -90) c.silDb = -90;
  if (c.silDb > -10) c.silDb = -10;
  if (c.silSecs < 3) c.silSecs = 3;
  if (c.silSecs > 600) c.silSecs = 600;

  // Actualizaciones.
  c.updMin = j.at("UpdMin").type == Json::Number ? j.at("UpdMin").num(5) : 5;
  c.updV = j.at("UpdV").type == Json::Number ? j.at("UpdV").num(0) : 0;
  c.updCanal = siNoVacio(j.at("UpdCanal").str(), "Estable");
  c.canalDesarrollo = j.at("CanalDesarrollo").boolean(true);
  c.recSinProc = j.at("RecSinProc").boolean(true);
  c.emiSinProc = j.at("EmiSinProc").boolean(true);

  // Identificaciones automáticas (claves de la 1.0.51).
  c.hourSpeech = j.at("HourSpeech").boolean(false);
  c.halfHour = j.at("HalfHour").boolean(false);
  c.hourFolder = j.at("HourFolder").str();
  c.hourVolume = j.at("HourVolume").type == Json::Number ? (int)j.at("HourVolume").num(100) : 100;
  c.parrillaVolumen = j.at("ParrillaVolumen").type == Json::Number ? (int)j.at("ParrillaVolumen").num(100) : 100;
  {
    const Json& lista = j.at("Parrilla");
    if (lista.type == Json::Array) {
      for (const Json& o : lista.a) {
        EventoParrillaCfg e;
        e.nombre = o.at("Nombre").str();
        e.archivo = o.at("Archivo").str();
        e.hora = (int)o.at("Hora").num(0);
        e.minuto = (int)o.at("Minuto").num(0);
        e.segundo = (int)o.at("Segundo").num(0);
        e.dias = (unsigned char)(int)o.at("Dias").num(0x7F);
        e.prioridad = (int)o.at("Prioridad").num(0);
        e.activo = o.at("Activo").boolean(true);
        c.parrilla.push_back(e);
      }
    }
  }
  c.idEvery = j.at("IdEvery").type == Json::Number ? j.at("IdEvery").num(0) : 0;
  c.idFile = j.at("IdFile").str();

  // Servidor de emisión (claves St*).
  c.stKind = siNoVacio(j.at("StKind").str(), "Icecast");
  c.stMaxOyentes = j.at("StMaxOyentes").type == Json::Number ? (int)j.at("StMaxOyentes").num(100) : 100;
  c.stHost = j.at("StHost").str();
  c.puenteUsar = j.at("PuenteUsar").type == Json::Bool && j.at("PuenteUsar").b;
  c.puenteServidor = j.at("PuenteServidor").str();
  c.puentePuerto = j.at("PuentePuerto").type == Json::Number ? (int)j.at("PuentePuerto").num(7800) : 7800;
  c.puenteEstacion = j.at("PuenteEstacion").str();
  c.puenteDestino = j.at("PuenteDestino").str();
  if (c.puenteDestino.empty()) c.puenteDestino = "127.0.0.1:9000";
  c.puenteClaveProt = j.at("PuenteClaveProt").str();
  c.directoUsar = j.at("DirectoUsar").type == Json::Bool && j.at("DirectoUsar").b;
  c.directoPuerto = j.at("DirectoPuerto").type == Json::Number ? (int)j.at("DirectoPuerto").num(9000) : 9000;
  if (j.at("DirectoUsuario").type == Json::String && !j.at("DirectoUsuario").str().empty())
    c.directoUsuario = j.at("DirectoUsuario").str();
  c.directoClaveProt = j.at("DirectoClaveProt").str();
  if (j.at("DirectoBitrates").type == Json::String && !j.at("DirectoBitrates").str().empty())
    c.directoBitrates = j.at("DirectoBitrates").str();
  c.directoCert = j.at("DirectoCert").str();
  c.directoCertClave = j.at("DirectoCertClave").str();
  // Efectos del micrófono (Fx*).
  {
    AjustesEfectos& f = c.efectosMic;
    f.puertaActiva = j.at("FxPuerta").boolean(false);
    f.puertaUmbralDb = j.at("FxPuertaUmbral").type == Json::Number ? j.at("FxPuertaUmbral").num(-45.0) : -45.0;
    f.puertaReduccionDb = j.at("FxPuertaReduccion").type == Json::Number ? j.at("FxPuertaReduccion").num(-60.0) : -60.0;
    f.chorusActivo = j.at("FxChorus").boolean(false);
    f.chorusMezcla = j.at("FxChorusMezcla").type == Json::Number ? j.at("FxChorusMezcla").num(0.35) : 0.35;
    f.flangerActivo = j.at("FxFlanger").boolean(false);
    f.flangerMezcla = j.at("FxFlangerMezcla").type == Json::Number ? j.at("FxFlangerMezcla").num(0.4) : 0.4;
    f.delayActivo = j.at("FxDelay").boolean(false);
    f.delayMezcla = j.at("FxDelayMezcla").type == Json::Number ? j.at("FxDelayMezcla").num(0.25) : 0.25;
    f.delayRealimentacion = j.at("FxDelayFeedback").type == Json::Number ? j.at("FxDelayFeedback").num(0.3) : 0.3;
    f.reverbActiva = j.at("FxReverb").boolean(false);
    f.reverbMezcla = j.at("FxReverbMezcla").type == Json::Number ? j.at("FxReverbMezcla").num(0.2) : 0.2;
    f.reverbDecaimiento = j.at("FxReverbDecaimiento").type == Json::Number ? j.at("FxReverbDecaimiento").num(0.5) : 0.5;
  }
  c.stMount = siNoVacio(j.at("StMount").str(), "/stream");
  c.stUser = siNoVacio(j.at("StUser").str(), "source");
  c.stPassProt = j.at("StPassProt").str();
  c.stName = siNoVacio(j.at("StName").str(), "Ol Producciones");
  c.stGenre = siNoVacio(j.at("StGenre").str(), "Variado");
  c.stUrl = siNoVacio(j.at("StUrl").str(), "https://olproducciones.com");
  c.stPort = j.at("StPort").type == Json::Number ? j.at("StPort").num(8000) : 8000;
  c.stKbps = j.at("StKbps").type == Json::Number ? j.at("StKbps").num(128) : 128;
  c.stSsl = j.at("StSsl").boolean(false);
  c.stAuto = j.at("StAuto").boolean(false);

  // La 1.0.51 también deja la clave del servidor en texto plano bajo "Clave" (propiedad calculada
  // que su serializador vuelca). Si está, se cifra y no se vuelve a escribir en claro.
  const std::string enClaro = j.at("Clave").str();
  if (!enClaro.empty()) {
    if (!Config::desproteger(c.stPassProt).empty()) {
      c.claveEnClaroMigrada = true;                       // ya había una cifrada válida: se descarta el texto plano
    } else {
      const std::string cifrada = Config::proteger(enClaro);
      if (!cifrada.empty()) { c.stPassProt = cifrada; c.claveEnClaroMigrada = true; }
      else c.claveSinCifrar = enClaro;                    // no se pudo cifrar: se conserva para no perder la clave
    }
  }

  // Codificadores.
  for (const Json& l : j.at("Encoders").a) c.encoders.push_back(encoderDesdeJson(l));
  for (const Json& l : j.at("Retransmisiones").a) c.retransmisiones.push_back(retransmisionDesdeJson(l));

  // Migración de la 1.0.51: si no hay codificadores, el servidor viejo se convierte en uno, y si el
  // servidor integrado estaba encendido en Opc["srvOn"] también aparece.
  if (c.encoders.empty()) {
    if (!c.stHost.empty()) {
      EncoderCfg ec;
      ec.nombre = c.stName;
      ec.tipo = c.stKind == "Icecast" ? "Icecast" : (c.stKind == "Shoutcast v2" ? "Shoutcast 2" : "Shoutcast 1");
      ec.host = c.stHost; ec.puerto = c.stPort; ec.monte = c.stMount; ec.usuario = c.stUser;
      ec.claveProt = c.stPassProt; ec.kbps = c.stKbps; ec.autoConectar = c.stAuto; ec.ssl = c.stSsl;
      ec.genero = c.stGenre; ec.url = c.stUrl;
      normalizarShoutcast(ec);
      if (ec.id.empty()) ec.id = nuevoId();
      c.encoders.push_back(ec);
    }
    if (j.at("Opc").at("srvOn").str() == "1") {
      EncoderCfg ec;
      ec.nombre = "Servidor integrado";
      ec.tipo = "Servidor integrado";
      ec.autoConectar = true;
      ec.id = nuevoId();
      c.encoders.push_back(ec);
    }
  }
  // El arreglo de la 1.0.51 va al final, cuando ya se leyeron todos los campos: así manda sobre lo
  // que diga el archivo viejo. La búsqueda no puede ser más seguida que cada 5 minutos, el formato
  // pasa a la versión 2 y grabar y emitir quedan sin procesar.
  if (c.updV < 2) {
    if (c.updV < 1 && c.updMin > 5) c.updMin = 5;
    c.updV = 2;
    c.emiSinProc = true;
    c.recSinProc = true;
  }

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
  j.o["SilOn"] = jbool(silOn); j.o["SilDb"] = jnum(silDb); j.o["SilSecs"] = jnum(silSecs); j.o["SilFile"] = jstr(silFile);
  j.o["UpdMin"] = jnum(updMin); j.o["UpdV"] = jnum(updV);
  j.o["UpdCanal"] = jstr(updCanal); j.o["CanalDesarrollo"] = jbool(canalDesarrollo);
  j.o["RecSinProc"] = jbool(recSinProc); j.o["EmiSinProc"] = jbool(emiSinProc);
  j.o["HourSpeech"] = jbool(hourSpeech); j.o["HalfHour"] = jbool(halfHour);
  j.o["HourFolder"] = jstr(hourFolder);
  j.o["HourVolume"] = jnum(hourVolume);
  j.o["ParrillaVolumen"] = jnum(parrillaVolumen);
  {
    Json lista; lista.type = Json::Array;
    for (const EventoParrillaCfg& e : parrilla) {
      Json o; o.type = Json::Object;
      o.o["Nombre"] = jstr(e.nombre);
      o.o["Archivo"] = jstr(e.archivo);
      o.o["Hora"] = jnum(e.hora);
      o.o["Minuto"] = jnum(e.minuto);
      o.o["Segundo"] = jnum(e.segundo);
      o.o["Dias"] = jnum((int)e.dias);
      o.o["Prioridad"] = jnum(e.prioridad);
      o.o["Activo"] = jbool(e.activo);
      lista.a.push_back(o);
    }
    j.o["Parrilla"] = lista;
  }
  j.o["IdEvery"] = jnum(idEvery); j.o["IdFile"] = jstr(idFile);
  j.o["PuenteUsar"] = jbool(puenteUsar);
  j.o["PuenteServidor"] = jstr(puenteServidor);
  j.o["PuentePuerto"] = jnum(puentePuerto);
  j.o["PuenteEstacion"] = jstr(puenteEstacion);
  j.o["PuenteDestino"] = jstr(puenteDestino);
  j.o["PuenteClaveProt"] = jstr(puenteClaveProt);
  j.o["DirectoUsar"] = jbool(directoUsar);
  j.o["DirectoPuerto"] = jnum(directoPuerto);
  j.o["DirectoUsuario"] = jstr(directoUsuario);
  j.o["DirectoClaveProt"] = jstr(directoClaveProt);
  j.o["DirectoBitrates"] = jstr(directoBitrates);
  j.o["DirectoCert"] = jstr(directoCert);
  j.o["DirectoCertClave"] = jstr(directoCertClave);
  j.o["FxPuerta"] = jbool(efectosMic.puertaActiva);
  j.o["FxPuertaUmbral"] = jnum(efectosMic.puertaUmbralDb);
  j.o["FxPuertaReduccion"] = jnum(efectosMic.puertaReduccionDb);
  j.o["FxChorus"] = jbool(efectosMic.chorusActivo);
  j.o["FxChorusMezcla"] = jnum(efectosMic.chorusMezcla);
  j.o["FxFlanger"] = jbool(efectosMic.flangerActivo);
  j.o["FxFlangerMezcla"] = jnum(efectosMic.flangerMezcla);
  j.o["FxDelay"] = jbool(efectosMic.delayActivo);
  j.o["FxDelayMezcla"] = jnum(efectosMic.delayMezcla);
  j.o["FxDelayFeedback"] = jnum(efectosMic.delayRealimentacion);
  j.o["FxReverb"] = jbool(efectosMic.reverbActiva);
  j.o["FxReverbMezcla"] = jnum(efectosMic.reverbMezcla);
  j.o["FxReverbDecaimiento"] = jnum(efectosMic.reverbDecaimiento);
  j.o["StKind"] = jstr(stKind); j.o["StHost"] = jstr(stHost); j.o["StMount"] = jstr(stMount); j.o["StUser"] = jstr(stUser);
  j.o["StPassProt"] = jstr(stPassProt); j.o["StName"] = jstr(stName); j.o["StGenre"] = jstr(stGenre); j.o["StUrl"] = jstr(stUrl);
  j.o["StPort"] = jnum(stPort); j.o["StKbps"] = jnum(stKbps);
  j.o["StMaxOyentes"] = jnum(stMaxOyentes); j.o["StSsl"] = jbool(stSsl); j.o["StAuto"] = jbool(stAuto);
  if (claveSinCifrar.empty()) j.o.erase("Clave");   // la clave nunca se escribe en texto plano
  else j.o["Clave"] = jstr(claveSinCifrar);
  Json locs; locs.type = Json::Array;
  for (const LocutorCfg& lo : locutores) {
    Json l; l.type = Json::Object;
    l.o["Nombre"] = jstr(lo.nombre); l.o["Activo"] = jbool(lo.activo);
    l.o["HoraInicio"] = jstr(lo.horaInicio); l.o["HoraFin"] = jstr(lo.horaFin);
    l.o["MinutoPausa"] = jnum(lo.minutoPausa);
    l.o["PresCarpeta"] = jstr(lo.presCarpeta); l.o["PresTodas"] = jbool(lo.presTodas);
    l.o["PresN"] = jnum(lo.presN); l.o["PresNivel"] = jnum(lo.presNivel);
    l.o["MensCarpeta"] = jstr(lo.mensCarpeta); l.o["MensN"] = jnum(lo.mensN);
    l.o["MensAzar"] = jbool(lo.mensAzar); l.o["MensFondos"] = jstr(lo.mensFondos);
    l.o["MensFunEnt"] = jnum(lo.mensFunEnt); l.o["MensFunSal"] = jnum(lo.mensFunSal);
    l.o["MensNivel"] = jnum(lo.mensNivel);
    l.o["IntroCarpeta"] = jstr(lo.introCarpeta); l.o["IntroNivel"] = jnum(lo.introNivel);
    l.o["PausaCarpeta"] = jstr(lo.pausaCarpeta); l.o["PausaNivel"] = jnum(lo.pausaNivel);
    l.o["VueltaCarpeta"] = jstr(lo.vueltaCarpeta); l.o["VueltaNivel"] = jnum(lo.vueltaNivel);
    l.o["DespCarpeta"] = jstr(lo.despCarpeta); l.o["DespNivel"] = jnum(lo.despNivel);
    locs.a.push_back(l);
  }
  j.o["Locutores"] = locs;
  Json encs; encs.type = Json::Array;
  for (const EncoderCfg& ec : encoders) encs.a.push_back(encoderAJson(ec));
  j.o["Encoders"] = encs;
  Json rets; rets.type = Json::Array; for (const RetransmisionCfg& r : retransmisiones) rets.a.push_back(retransmisionAJson(r)); j.o["Retransmisiones"] = rets;
  return j;
}
}
