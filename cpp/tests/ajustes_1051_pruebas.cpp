// Prueba de la migración completa: un ajustes.json con TODAS las claves de la clase Ajustes de la
// 1.0.51, tal como lo escribe ella. Lo que se comprueba es que no se pierda ninguna clave al leer y
// volver a guardar, que lo que interpretamos quede con el valor correcto, y que la clave del servidor
// no se escriba en texto plano.
// El cifrado se reemplaza por uno de mentira al final, así corre en cualquier máquina.
#include <olp/config.h>
#include <cstdio>
#include <set>
#include <string>
using namespace olp;

static int total = 0, fallos = 0;
#define VERIF(cond, texto) do { total++; if (!(cond)) { fallos++; std::printf("FALLA %s (linea %d)\n", texto, __LINE__); } } while (0)

static std::string conClave(const std::string& texto, const std::string& marcador, const std::string& clave) {
  std::string salida = texto;
  const std::string valor = Config::proteger(clave);
  const std::string token = "PROT(" + marcador + ")";
  for (std::size_t p = salida.find(token); p != std::string::npos; p = salida.find(token, p + valor.size()))
    salida.replace(p, token.size(), valor);
  return salida;
}

// Todas las claves de la clase Ajustes de la 1.0.51, con valores de ejemplo realistas.
static const std::string AJUSTES = R"json({
  "MainList": ["C:\\Musica\\tema1.mp3", "C:\\Musica\\tema2.mp3"],
  "AuxList": ["C:\\Musica\\aux1.mp3"],
  "Jingles": ["C:\\Jingles\\cuna1.mp3"],
  "Events": [
    {"Time":"07:00","Days":127,"Kind":"Cuña","File":"C:\\Cunas\\manana.mp3","Last":"2026-12-09 07:00"},
    {"Time":"12:00","Days":31,"Kind":"Identificacion","File":"C:\\Ids\\mediodia.mp3","Last":""}
  ],
  "HourSpeech": true,
  "HalfHour": false,
  "IdEvery": 3,
  "IdFile": "C:\\Ids\\cada-tres.mp3",
  "OutDev": ["Altavoces (Realtek)", "(Ninguna)", "(Ninguna)", "(Ninguna)"],
  "OutVol": [85, 100, 100, 100],
  "OutOn": [true, false, false, false],
  "OutMute": [false, true, true, true],
  "MasterVol": 90,
  "MicDev": "Micrófono USB",
  "MicGain": 80,
  "DuckMic": true,
  "DuckJingle": false,
  "DuckPct": 30,
  "MainVol": 95,
  "AuxVol": 70,
  "JingleVol": 88,
  "MainFi": 2.5,
  "MainFo": 3.5,
  "AuxFi": 1.5,
  "AuxFo": 2.5,
  "MainRepeat": true,
  "AuxRepeat": false,
  "RecFolder": "C:\\Grabaciones",
  "RecMp3": true,
  "RecFmt": "MP3",
  "RecKbps": 192,
  "RecSplit": 60,
  "RecSinProc": false,
  "EmiSinProc": true,
  "StKind": "Icecast",
  "StHost": "servidor.ejemplo.com",
  "StMount": "/vivo",
  "StUser": "fuente",
  "StPassProt": "PROT(clave-servidor)",
  "StName": "Ol Producciones",
  "StGenre": "Variado",
  "StUrl": "https://olproducciones.com",
  "StPort": 8100,
  "StKbps": 128,
  "StSsl": false,
  "StAuto": true,
  "Fuentes": ["Micrófono 1", "Línea 1"],
  "Tonos": ["440 Hz"],
  "VoiceDuck": true,
  "VoiceDb": -35,
  "Pisadores": ["|", "|", "|"],
  "Opc": {"srvOn": "0", "otraCosa": "1"},
  "Encoders": [
    {"Id":"aaaabbbbccccdddd0000111122223333","Nombre":"Principal","Tipo":"Icecast","Estilo":"Icecast","Host":"uno.ejemplo.com",
     "Monte":"/live","Usuario":"source","ClaveProt":"PROT(clave-uno)","Canales":"Estéreo","Genero":"Cumbia",
     "Url":"https://uno.ejemplo.com","ShoutVer":"1","Puerto":8000,"Kbps":128,"Max":100,"Auto":true,"Dsp":true,
     "Meta":true,"ExigirAuth":false,"Publico":true,"Ssl":false,"Usuarios":["ana|c2Fs|aHVl"],
     "CertRuta":"","CertClaveProt":""},
    {"Id":"11112222333344445555666677778888","Nombre":"Integrado","Tipo":"Servidor integrado","Estilo":"Shoutcast",
     "Host":"","Monte":"/stream","Usuario":"source","ClaveProt":"","Canales":"Mono","Genero":"Variado",
     "Url":"https://olproducciones.com","ShoutVer":"1","Puerto":8000,"Kbps":96,"Max":50,"Auto":false,"Dsp":false,
     "Meta":true,"ExigirAuth":true,"Publico":false,"Ssl":true,"Usuarios":["beto|c2FsMg|aHVlMg","carla|c2FsMw|aHVlMw"],
     "CertRuta":"C:\\certificados\\servidor.pfx","CertClaveProt":"PROT(clave-cert)"}
  ],
  "Intros": ["C:\\Intros\\intro1.mp3"],
  "IntrosOn": true,
  "UpdMin": 15,
  "UpdV": 3,
  "UpdCanal": "Estable",
  "CanalDesarrollo": false,
  "Vst": [{"Cadena":"master","Ruta":"C:\\vst\\compresor.dll","Bypass":false}],
  "Locutores": [{"Nombre":"Ana","Activo":true,"HoraInicio":"06:00","HoraFin":"12:00","MinutoPausa":30,
     "PresCarpeta":"C:\\Pres","PresTodas":true,"PresN":3,"PresNivel":30,"MensCarpeta":"C:\\Mens","MensN":3,
     "MensAzar":true,"MensFondos":"C:\\Fondos","MensFunEnt":2,"MensFunSal":2,"MensNivel":30,
     "IntroCarpeta":"C:\\Intro","IntroNivel":30,"PausaCarpeta":"C:\\Pausa","PausaNivel":30,
     "VueltaCarpeta":"C:\\Vuelta","VueltaNivel":30,"DespCarpeta":"C:\\Desp","DespNivel":30}],
  "MainOv": 3,
  "AuxOv": 0,
  "SinVoz": false,
  "MicDevs": ["Micrófono USB", "(Ninguno)", "(Ninguno)", "(Ninguno)"],
  "MicGains": [80, 100, 100, 100],
  "SilOn": true,
  "SilDb": -55,
  "SilSecs": 15,
  "SilFile": "",
  "Clave": "clave-servidor"
})json";

int main() {
  const std::string texto = conClave(conClave(AJUSTES, "clave-servidor", "clave-servidor"),
                                     "clave-uno", "clave-uno");
  bool ok = false;
  const Json original = Json::parse(texto, &ok);
  VERIF(ok, "el archivo completo se lee");
  Config c = Config::fromJson(original);

  // 1. Lo que interpretamos, con el valor que traía el archivo.
  VERIF(c.mainList.size() == 2 && c.auxList.size() == 1 && c.jingles.size() == 1, "las listas");
  VERIF(c.masterVol == 90 && c.mainVol == 95 && c.auxVol == 70 && c.jingleVol == 88, "los volúmenes");
  VERIF(c.mainFi == 2.5 && c.mainFo == 3.5 && c.auxFi == 1.5 && c.auxFo == 2.5, "los fundidos con decimales");
  VERIF(c.duckPct == 30 && !c.duckJingle && c.duckMic, "el atenuador");
  VERIF(c.recKbps == 192 && c.recSplit == 60 && c.recFmt == "MP3", "la grabación");
  VERIF(c.micGain[0] == 80 && c.micDev[0] == "Micrófono USB", "el micrófono 1");
  VERIF(c.stHost == "servidor.ejemplo.com" && c.stPort == 8100 && c.stAuto, "el servidor");
  VERIF(c.stPass() == "clave-servidor", "la clave del servidor se descifra");
  VERIF(c.encoders.size() == 2, "los dos codificadores");
  VERIF(c.encoders[0].nombre == "Principal" && c.encoders[0].clave() == "clave-uno", "el primero y su clave");
  VERIF(c.encoders[0].usuarios.size() == 1, "el usuario de oyentes del primero");
  VERIF(c.encoders[1].tipo == "Servidor integrado" && c.encoders[1].max == 50, "el integrado y su máximo");
  VERIF(c.encoders[1].usuarios.size() == 2 && c.encoders[1].exigirAuth && c.encoders[1].ssl, "los usuarios y el HTTPS del integrado");
  VERIF(c.encoders[1].certRuta == "C:\\certificados\\servidor.pfx" && !c.encoders[1].certClaveProt.empty(), "el certificado del integrado");
  VERIF(c.encoders[1].canales == "Mono" && c.encoders[1].kbps == 96, "canales y calidad del integrado");
  VERIF(c.locutores.size() == 1 && c.locutores[0].nombre == "Ana", "el locutor");
  // Identificaciones automáticas: las cuatro claves de la 1.0.51 entran en campos propios.
  VERIF(!c.recSinProc && c.emiSinProc, "la grabación procesada y la emisión sin procesar");
  VERIF(c.updMin == 15 && c.updV == 3, "la busqueda de actualizaciones cada 15 minutos, formato 3");
  VERIF(c.updCanal == "Estable" && !c.canalDesarrollo, "el canal estable");
  VERIF(c.hourSpeech && !c.halfHour, "decir la hora en punto sí y y media no");
  VERIF(c.idEvery == 3, "la identificación cada tres minutos");
  VERIF(c.idFile == "C:\\Ids\\cada-tres.mp3", "el archivo de la identificación");
  // Detector de silencio: las cuatro claves de la 1.0.51 entran en campos propios.
  VERIF(c.silOn && c.silDb == -55 && c.silSecs == 15 && c.silFile.empty(),
        "el detector de silencio, con el archivo de emergencia vacío como en la 1.0.51");

  // 2. Al guardar no se pierde ninguna clave de la 1.0.51.
  const Json guardado = c.toJson();
  std::set<std::string> antes, despues;
  for (const auto& kv : original.o) antes.insert(kv.first);
  for (const auto& kv : guardado.o) despues.insert(kv.first);
  // La unica que se deja de escribir es "Clave", que es el texto plano de la contrasena: eso es
  // justamente lo que no queremos que quede en el archivo.
  int faltan = 0;
  for (const std::string& k : antes) {
    if (despues.count(k) != 0) continue;
    if (k == "Clave") continue;
    faltan++;
    std::printf("  falta la clave %s\n", k.c_str());
  }
  VERIF(faltan == 0, "no falta ninguna clave de la 1.0.51 salvo la de texto plano");
  VERIF(antes.count("Clave") == 1 && despues.count("Clave") == 0, "solo se deja de escribir Clave, y a proposito");
  int sobran = 0;
  for (const std::string& k : despues) if (antes.count(k) == 0) { sobran++; std::printf("  clave nueva %s\n", k.c_str()); }
  VERIF(sobran == 0, "no se agregan claves ajenas");

  // 3. Las claves que todavía no interpretamos quedan igual que estaban.
  const std::string salida = guardado.dump();
  for (const char* clave : {"HourSpeech", "HalfHour", "IdEvery", "IdFile", "RecSinProc", "EmiSinProc",
                            "VoiceDuck", "VoiceDb", "IntrosOn", "UpdMin", "UpdV", "UpdCanal",
                            "CanalDesarrollo", "SinVoz", "SilOn", "SilDb", "SilSecs", "SilFile",
                            "Vst", "Opc", "Tonos", "Fuentes", "Events"}) {
    VERIF(salida.find(std::string("\"") + clave + "\"") != std::string::npos,
          (std::string("se conserva ") + clave).c_str());
  }
  VERIF(guardado.at("UpdMin").num(0) == 15 && guardado.at("IdEvery").num(0) == 3, "los valores de esas claves");
  VERIF(guardado.at("Opc").at("srvOn").str() == "0", "Opc queda igual");
  VERIF(guardado.at("Events").a.size() == 2, "la programación queda igual");

  // 4. La clave del servidor no se escribe en texto plano.
  VERIF(salida.find("clave-servidor") == std::string::npos, "la clave del servidor no aparece en texto plano");
  VERIF(salida.find("\"Clave\"") == std::string::npos, "no se escribe la clave Clave");
  VERIF(guardado.at("StPassProt").str() == c.stPassProt, "StPassProt va cifrada");

  // 5. Segundo viaje: leer lo guardado y volver a guardarlo da lo mismo.
  bool ok2 = false;
  const Json segundo = Json::parse(salida, &ok2);
  VERIF(ok2, "lo guardado se vuelve a leer");
  Config c2 = Config::fromJson(segundo);
  VERIF(c2.stPass() == "clave-servidor" && c2.encoders.size() == 2, "la segunda lectura conserva todo");
  VERIF(c2.encoders[1].usuarios.size() == 2 && c2.encoders[1].certRuta == c.encoders[1].certRuta, "y el integrado también");
  VERIF(c2.hourSpeech && !c2.halfHour && c2.idEvery == 3 && c2.idFile == c.idFile, "y las identificaciones automáticas");
  VERIF(c2.recSinProc == c.recSinProc && c2.emiSinProc == c.emiSinProc, "y grabar y emitir sin procesar");
  VERIF(c2.silOn == c.silOn && c2.silDb == c.silDb && c2.silSecs == c.silSecs && c2.silFile == c.silFile,
        "y el detector de silencio");
  const std::string salida2 = c2.toJson().dump();
  VERIF(salida2 == salida, "guardar dos veces da exactamente lo mismo");
  VERIF(!c2.claveEnClaroMigrada, "la segunda lectura ya no ve texto plano");

  // 6. Detector de silencio: la forma vieja en texto, los límites y los valores por defecto.
  {
    bool okV = false;
    const Json viejo = Json::parse("{\"MainList\": [], \"SilOn\": \"0\", \"SilDb\": \"-70\", \"SilSecs\": \"40\"}", &okV);
    VERIF(okV, "se lee un archivo viejo con el silencio en texto");
    const Config cv = Config::fromJson(viejo);
    VERIF(!cv.silOn && cv.silDb == -70 && cv.silSecs == 40, "el silencio guardado en texto se respeta");
    VERIF(cv.toJson().at("SilOn").type == Json::Bool, "al guardar pasa a booleano, como la 1.0.51");

    bool okL = false;
    const Json limite = Json::parse("{\"MainList\": [], \"SilDb\": -200, \"SilSecs\": 0}", &okL);
    const Config cl = Config::fromJson(limite);
    VERIF(cl.silDb == -90 && cl.silSecs == 3, "el umbral y los segundos quedan dentro de los límites");

    bool okA = false;
    const Json conArchivo = Json::parse("{\"MainList\": [], \"SilFile\": \"C:\\\\Alertas\\\\silencio.mp3\"}", &okA);
    const Config ca = Config::fromJson(conArchivo);
    VERIF(ca.silFile == "C:\\Alertas\\silencio.mp3" && ca.toJson().at("SilFile").str() == ca.silFile,
          "el archivo de emergencia va y vuelve igual");

    const Config cf;
    VERIF(cf.silOn && cf.silDb == -55 && cf.silSecs == 15 && cf.silFile.empty(),
          "los valores por defecto son los de la 1.0.51");
  }

  // 6. Un archivo sin las cuatro claves deja los valores de fábrica, sin inventar nada.
  {
    bool ok3 = false;
    const Json vacio = Json::parse("{\"MainList\": []}", &ok3);
    VERIF(ok3, "un archivo mínimo se lee");
    Config c3 = Config::fromJson(vacio);
    VERIF(!c3.hourSpeech && !c3.halfHour && c3.idEvery == 0 && c3.idFile.empty(),
          "sin las claves, las identificaciones quedan apagadas");
    VERIF(c3.recSinProc && c3.emiSinProc, "sin las claves, grabar y emitir van sin procesar, como la 1.0.51");
  }

  // 7. El arreglo de la 1.0.51 al abrir un archivo viejo: la busqueda no puede ser mas seguida que
  // cada 5 minutos, el formato pasa a la version 2 y grabar y emitir quedan sin procesar.
  {
    bool ok4 = false;
    const Json viejo = Json::parse("{\"MainList\": [], \"UpdMin\": 30, \"RecSinProc\": false, \"EmiSinProc\": false}", &ok4);
    VERIF(ok4, "un archivo viejo se lee");
    Config c4 = Config::fromJson(viejo);
    VERIF(c4.updMin == 5, "la busqueda pasa a cada 5 minutos");
    VERIF(c4.updV == 2, "el formato de ajustes queda en la version 2");
    VERIF(c4.recSinProc && c4.emiSinProc, "grabar y emitir vuelven a ir sin procesar");
    bool ok5 = false;
    const Json uno = Json::parse("{\"MainList\": [], \"UpdMin\": 30, \"UpdV\": 1}", &ok5);
    VERIF(ok5, "un archivo de formato 1 se lee");
    Config c5 = Config::fromJson(uno);
    VERIF(c5.updMin == 30 && c5.updV == 2, "del formato 1 solo cambia la version, el intervalo se respeta");
  }

  std::printf("%d pruebas, %d fallidas\n", total, fallos);
  return fallos == 0 ? 0 : 1;
}

// Cifrado de mentira para probar en cualquier máquina; en Windows lo hace DPAPI.
namespace olp {
std::string Config::proteger(const std::string& texto) {
  if (texto.empty()) return "";
  return "PROT(" + std::string(texto.rbegin(), texto.rend()) + ")";
}
std::string Config::desproteger(const std::string& guardado) {
  if (guardado.size() < 7 || guardado.compare(0, 5, "PROT(") != 0) return "";
  const std::string cuerpo = guardado.substr(5, guardado.size() - 6);
  return std::string(cuerpo.rbegin(), cuerpo.rend());
}
}
