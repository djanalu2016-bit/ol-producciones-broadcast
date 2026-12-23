// Pruebas del mapeo del ajustes.json: nombres de campo de la 1.0.51, migración de los codificadores,
// y que la clave del servidor no quede en texto plano. Corre en cualquier máquina: el cifrado se
// reemplaza por uno de mentira al final de este archivo (en Windows lo hace DPAPI, en config.cpp).
#include <olp/config.h>
#include <cstdio>
#include <string>
#include <algorithm>
using namespace olp;

static int total = 0, fallos = 0;
#define VERIF(cond, texto) do { total++; if (!(cond)) { fallos++; std::printf("FALLA %s (linea %d)\n", texto, __LINE__); } } while (0)

static std::string conClaves(const std::string& texto, const std::string& marcador, const std::string& clave) {
  std::string salida = texto;
  const std::string valor = Config::proteger(clave);
  const std::string token = "PROT(" + marcador + ")";
  for (std::size_t p = salida.find(token); p != std::string::npos; p = salida.find(token, p + valor.size()))
    salida.replace(p, token.size(), valor);
  return salida;
}

static bool contiene(const std::string& donde, const std::string& que) { return donde.find(que) != std::string::npos; }

// Ajustes con la forma que escribe la 1.0.51: claves St*, "Clave" en texto plano, Encoders vacío,
// Locutores con un locutor, y claves que esta versión todavía no interpreta.
static const std::string AJUSTES_1051 = R"json({
  "MainList": ["C:\\Musica\\uno.mp3"],
  "AuxList": [],
  "Jingles": ["C:\\Jingles\\id.mp3"],
  "Pisadores": ["|", "|"],
  "Fuentes": ["Micrófono"],
  "Tonos": [],
  "Intros": [],
  "OutDev": ["Altavoces", "(Ninguna)", "(Ninguna)", "(Ninguna)"],
  "OutVol": [80, 100, 100, 100],
  "OutOn": [true, false, false, false],
  "OutMute": [false, true, true, true],
  "MicDevs": ["Micrófono", "(Ninguno)", "(Ninguno)", "(Ninguno)"],
  "MicGains": [90, 100, 100, 100],
  "MasterVol": 75,
  "RecMp3": false,
  "RecFolder": "C:\\Grabaciones",
  "StKind": "Shoutcast v2",
  "StHost": "radio.ejemplo.com",
  "StMount": "/en vivo",
  "StUser": "locutor",
  "StPassProt": "PROT(clave-del-servidor)",
  "StName": "Ol Producciones Radio",
  "StGenre": "Variado",
  "StUrl": "https://olproducciones.com",
  "StPort": 8123,
  "StKbps": 96,
  "StSsl": true,
  "StAuto": true,
  "Clave": "clave-del-servidor",
  "Encoders": [],
  "Locutores": [{
    "Nombre": "Ana", "Activo": true, "HoraInicio": "06:00", "HoraFin": "12:00", "MinutoPausa": 30,
    "PresCarpeta": "C:\\Pres", "PresTodas": false, "PresN": 4, "PresNivel": 40,
    "MensCarpeta": "C:\\Mens", "MensN": 2, "MensAzar": false, "MensFondos": "C:\\Fondos",
    "MensFunEnt": 3, "MensFunSal": 5, "MensNivel": 35,
    "IntroCarpeta": "C:\\Intro", "IntroNivel": 30, "PausaCarpeta": "C:\\Pausa", "PausaNivel": 30,
    "VueltaCarpeta": "C:\\Vuelta", "VueltaNivel": 30, "DespCarpeta": "C:\\Desp", "DespNivel": 30
  }],
  "Opc": { "srvOn": "0", "otra": "x" },
  "Vst": [{ "Cadena": "master", "Ruta": "C:\\vst.dll", "Bypass": false }],
  "SilOn": true,
  "SilDb": -55
})json";

int main() {
  bool ok = false;
  const std::string texto = conClaves(AJUSTES_1051, "clave-del-servidor", "clave-del-servidor");
  Json j = Json::parse(texto, &ok);
  VERIF(ok, "el ajustes.json de prueba se lee");
  Config c = Config::fromJson(j);

  // 1. Servidor St* con los mismos nombres.
  VERIF(c.stHost == "radio.ejemplo.com", "StHost");
  VERIF(c.stPort == 8123, "StPort");
  VERIF(c.stKbps == 96, "StKbps");
  VERIF(c.stSsl && c.stAuto, "StSsl y StAuto");
  VERIF(c.stMount == "/en vivo", "StMount con espacio");
  VERIF(c.stName == "Ol Producciones Radio", "StName");

  // 2. La clave del servidor: cifrada, se descifra bien y el texto plano se descarta.
  VERIF(c.claveEnClaroMigrada, "se detectó la clave en texto plano");
  VERIF(c.claveSinCifrar.empty(), "no queda clave sin cifrar");
  VERIF(c.stPass() == "clave-del-servidor", "la clave del servidor se descifra");
  VERIF(c.stPassProt != "clave-del-servidor", "no se guarda el texto plano en StPassProt");

  // 3. Migración: el servidor viejo pasa a ser un codificador, como en la 1.0.51.
  VERIF(c.encoders.size() == 1, "queda un codificador migrado");
  const EncoderCfg& e0 = c.encoders[0];
  VERIF(e0.nombre == "Ol Producciones Radio", "el codificador migrado toma StName");
  VERIF(e0.tipo == "Shoutcast" && e0.shoutVer == "2", "Shoutcast v2 se normaliza a Shoutcast con version 2");
  VERIF(e0.host == "radio.ejemplo.com" && e0.puerto == 8123, "host y puerto del codificador");
  VERIF(e0.claveProt == c.stPassProt, "el codificador hereda la clave cifrada del servidor");
  VERIF(e0.clave() == "clave-del-servidor", "la clave del codificador se descifra");
  VERIF(e0.autoConectar && e0.ssl, "Auto y Ssl del codificador");
  VERIF(e0.id.size() == 32, "el codificador migrado recibe un identificador de 32 caracteres");
  VERIF(e0.id.find_first_not_of("0123456789abcdef") == std::string::npos, "el identificador es hexadecimal");

  // 4. Locutores (lo del mojón 19 sigue leyéndose).
  VERIF(c.locutores.size() == 1, "un locutor");
  VERIF(c.locutores[0].mensFunEnt == 3 && c.locutores[0].mensFunSal == 5, "MensFunEnt y MensFunSal");
  VERIF(!c.locutores[0].presTodas && c.locutores[0].presN == 4, "PresTodas y PresN");

  // 5. RecFmt sale de RecMp3 cuando falta, como en Arreglar() de la 1.0.51.
  VERIF(c.recFmt == "WAV", "RecFmt queda en WAV porque RecMp3 es falso");

  // 6. Al guardar: nada de clave en texto plano y no se pierde lo que no interpretamos.
  const std::string guardado = c.toJson().dump();
  VERIF(!contiene(guardado, "clave-del-servidor"), "el texto plano de la clave no aparece al guardar");
  VERIF(!contiene(guardado, "\"Clave\""), "no se escribe la clave Clave en texto plano");
  VERIF(contiene(guardado, "\"StPassProt\""), "sí se escribe StPassProt");
  VERIF(contiene(guardado, "\"Opc\""), "se conserva Opc");
  VERIF(contiene(guardado, "\"Vst\""), "se conserva Vst");
  VERIF(contiene(guardado, "\"SilDb\""), "se conserva SilDb");
  VERIF(contiene(guardado, "\"MainList\""), "se conserva MainList");
  VERIF(contiene(guardado, "\"Encoders\""), "se escriben los codificadores");

  // 7. Ida y vuelta: lo guardado se vuelve a leer igual.
  bool ok2 = false;
  Json j2 = Json::parse(guardado, &ok2);
  VERIF(ok2, "lo guardado se puede volver a leer");
  Config c2 = Config::fromJson(j2);
  VERIF(c2.stPass() == "clave-del-servidor", "la clave sobrevive la ida y vuelta");
  VERIF(c2.encoders.size() == 1 && c2.encoders[0].id == e0.id, "el codificador y su identificador se conservan");
  VERIF(c2.encoders[0].clave() == "clave-del-servidor", "la clave del codificador sobrevive la ida y vuelta");
  VERIF(!c2.claveEnClaroMigrada, "la segunda lectura ya no encuentra texto plano");
  VERIF(c2.stHost == c.stHost && c2.stPort == c.stPort, "los datos del servidor se conservan");
  VERIF(c2.locutores.size() == 1 && c2.locutores[0].mensFunSal == 5, "el locutor se conserva");

  // 8. Codificadores ya escritos: se respetan tal cual, con sus 24 campos.
  const char* dosCodificadores = R"json({
    "StHost": "", "Opc": { "srvOn": "0" },
    "Encoders": [
      { "Id": "aaaabbbbccccdddd0000111122223333", "Nombre": "Principal", "Tipo": "Shoutcast 2", "Estilo": "Icecast",
        "Host": "uno.ejemplo.com", "Monte": "/vivo", "Usuario": "source", "ClaveProt": "PROT(uno)", "Canales": "Estéreo",
        "Genero": "Cumbia", "Url": "https://uno", "ShoutVer": "2", "Puerto": 8000, "Kbps": 128, "Max": 50,
        "Auto": true, "Dsp": false, "Meta": false, "ExigirAuth": true, "Publico": false, "Ssl": true,
        "Usuarios": ["ana", "beto"], "CertRuta": "C:\\cert.pem", "CertClaveProt": "PROT(cert)" },
      { "Id": "11112222333344445555666677778888", "Nombre": "Respaldo", "Tipo": "Shoutcast 1", "Host": "dos.ejemplo.com",
        "ClaveProt": "PROT(dos)", "Puerto": 8010 }
    ]
  })json";
  bool ok3 = false;
  std::string texto3 = conClaves(dosCodificadores, "uno", "uno");
  texto3 = conClaves(texto3, "dos", "dos");
  texto3 = conClaves(texto3, "cert", "cert");
  Config c3 = Config::fromJson(Json::parse(texto3, &ok3));
  VERIF(ok3, "el archivo con dos codificadores se lee");
  VERIF(c3.encoders.size() == 2, "se leen los dos codificadores");
  const EncoderCfg& a = c3.encoders[0];
  VERIF(a.id == "aaaabbbbccccdddd0000111122223333", "se respeta el identificador existente");
  VERIF(a.tipo == "Shoutcast" && a.shoutVer == "2", "Shoutcast 2 se normaliza");
  VERIF(c3.encoders[1].shoutVer == "1", "Shoutcast 1 queda en version 1");
  VERIF(a.canales == "Estéreo" && a.genero == "Cumbia", "Canales y Genero");
  VERIF(a.max == 50 && !a.dsp && !a.meta && a.exigirAuth && !a.publico && a.ssl, "los indicadores del codificador");
  VERIF(a.usuarios.size() == 2 && a.usuarios[1] == "beto", "la lista de usuarios");
  VERIF(a.certRuta == "C:\\cert.pem" && a.certClaveProt == Config::proteger("cert"), "el certificado y su clave cifrada");
  VERIF(a.clave() == "uno" && c3.encoders[1].clave() == "dos", "las claves de los dos codificadores se descifran");
  VERIF(c3.encoders[1].kbps == 128 && c3.encoders[1].monte == "/live", "los valores por defecto del segundo codificador");
  const std::string guardado3 = c3.toJson().dump();
  VERIF(!contiene(guardado3, "\"Clave\""), "sin clave en claro tampoco con codificadores");
  VERIF(contiene(guardado3, Config::proteger("uno")), "la clave cifrada del codificador se escribe tal cual");

  // 9. Servidor integrado encendido en Opc y sin servidor viejo: aparece como codificador.
  const char* integrado = R"json({ "StHost": "", "Opc": { "srvOn": "1" }, "Encoders": [] })json";
  bool ok4 = false;
  Config c4 = Config::fromJson(Json::parse(integrado, &ok4));
  VERIF(ok4, "el archivo del servidor integrado se lee");
  VERIF(c4.encoders.size() == 1, "aparece el servidor integrado como codificador");
  VERIF(c4.encoders[0].nombre == "Servidor integrado" && c4.encoders[0].autoConectar, "el integrado queda en Auto");

  // 10. Poner y borrar la clave de un codificador.
  EncoderCfg ec;
  ec.ponerClave("secreta");
  VERIF(ec.clave() == "secreta", "ponerClave y clave");
  VERIF(ec.claveProt != "secreta", "ponerClave no guarda el texto plano");
  ec.ponerClave("");
  VERIF(ec.claveProt.empty() && ec.clave().empty(), "ponerClave vacío borra la clave");

  // 11. Un archivo que no existe o no tiene la clave: todo por defecto y sin romper.
  bool ok5 = false;
  Config c5 = Config::fromJson(Json::parse("{}", &ok5));
  VERIF(ok5, "un archivo vacío se lee");
  VERIF(c5.encoders.empty(), "sin codificadores si no hay nada que migrar");
  VERIF(c5.stPass().empty(), "sin clave de servidor");
  VERIF(c5.stKind == "Icecast" && c5.stPort == 8000 && c5.stUser == "source", "valores por defecto del servidor");

  std::printf("%d pruebas, %d fallidas\n", total, fallos);
  return fallos == 0 ? 0 : 1;
}

// Cifrado de mentira para poder probar en cualquier máquina: se invierte el texto y se le pone una
// marca. En Windows lo reemplaza DPAPI (config.cpp). Nunca deja la clave legible en el archivo.
namespace olp {
std::string Config::proteger(const std::string& texto) {
  if (texto.empty()) return "";
  std::string alReves(texto.rbegin(), texto.rend());
  return "PROT(" + alReves + ")";
}
std::string Config::desproteger(const std::string& guardado) {
  if (guardado.size() < 7 || guardado.compare(0, 5, "PROT(") != 0) return "";
  std::string cuerpo = guardado.substr(5, guardado.size() - 6);
  return std::string(cuerpo.rbegin(), cuerpo.rend());
}
}
