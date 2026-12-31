#pragma once
// Ajustes del programa. Mismo archivo y mismos nombres que la versión C# (ajustes.json en %APPDATA%\Ol Producciones Broadcast),
// para poder pasar de una versión a otra sin perder la configuración.
#include <string>
#include <vector>
#include <olp/json.h>
#include <olp/efectos_canal.h>
namespace olp {
// Un locutor del presentador automático. Los nombres de los campos son los mismos que los de la
// clase LocutorCfg de la version C# de la 1.0.51, para que el archivo de ajustes sea el mismo y la
// configuracion de una version se pueda abrir con la otra.
struct LocutorCfg {
  std::string nombre, horaInicio = "06:00", horaFin = "12:00";
  bool activo = true;
  int minutoPausa = 30;
  std::string presCarpeta;                 // locuciones con el nombre de la cancion
  bool presTodas = true;
  int presN = 3, presNivel = 30;
  std::string mensCarpeta, mensFondos;      // mensajes y su musica de fondo
  int mensN = 3, mensFunEnt = 2, mensFunSal = 2, mensNivel = 30;
  bool mensAzar = true;
  std::string introCarpeta, pausaCarpeta, vueltaCarpeta, despCarpeta;
  int introNivel = 30, pausaNivel = 30, vueltaNivel = 30, despNivel = 30;
};

// Un codificador de la pestaña Encoders. Nombres de campo iguales a los de EncoderCfg de la 1.0.51.
// La clave nunca se guarda en texto plano: va cifrada con DPAPI del usuario de Windows, en base64,
// dentro de claveProt (la 1.0.51 hace lo mismo con ClaveProt).
struct EncoderCfg {
  std::string id, nombre = "Nuevo Encoder", tipo = "Servidor integrado", estilo = "Icecast";
  std::string host, monte = "/live", usuario = "source";
  std::string claveProt;                    // clave del codificador, cifrada
  std::string canales = "Estéreo", genero = "Variado", url = "https://olproducciones.com";
  std::string shoutVer = "1";
  int puerto = 8000, kbps = 128, max = 100;
  bool autoConectar = false;                // clave "Auto" del archivo
  bool dsp = true, meta = true, exigirAuth = false, publico = true, ssl = false;
  std::vector<std::string> usuarios;
  std::string certRuta, certClaveProt;
  // Descifra claveProt. Devuelve vacío si no hay clave o si Windows no puede descifrarla.
  std::string clave() const;
  // Cifra y guarda la clave. Con texto vacío borra la que hubiera.
  void ponerClave(const std::string& texto);
  // Lo mismo para la contraseña del certificado .pfx del servidor integrado.
  std::string certClave() const;
  void ponerCertClave(const std::string& texto);
};

// Un evento de la parrilla: un archivo que suena solo a una hora, en los días elegidos.
struct EventoParrillaCfg {
  std::string nombre, archivo;
  int hora = 0, minuto = 0, segundo = 0;
  unsigned char dias = 0x7F;     // bit 0 = lunes ... bit 6 = domingo
  int prioridad = 0;             // 1 alta, 0 baja
  bool activo = true;
};

// Una retransmisión: otra emisora que se escucha por internet y se mete en el aire.
// Se guarda con nombre, para que en la pestaña se elija por nombre y no por la dirección.
struct RetransmisionCfg {
  std::string nombre, url, usuario;
  // Exclusión por fechas: cada línea es una regla "dias=1,3;fechas=2026-12-31;horas=9,10;
  // minutos=;motivo=...". Días 1 lunes a 7 domingo. Mismo criterio que el programa de referencia.
  std::vector<std::string> exclusiones;
  // Mismos campos que el cuadro de referencia.
  bool activa = true;                       // casilla "Retransmisión activa"
  bool inmediata = false;                   // casilla "Inmediata": arranca al aceptar
  int esperaMin = 10;                       // tiempo máximo de espera, minutos
  int esperaSeg = 0;                        // tiempo máximo de espera, segundos
  std::string origen = "Receptor remoto";   // desplegable Origen: "Receptor remoto" o "URL"
  std::string receptor = "1. Recepción remota 1";  // desplegable Receptor remoto
  int latenciaMs = 600;                     // desplegable Latencia (Equilibrada, 600 ms)
  bool detectorSilencio = false;            // casilla del detector de silencio
  // Pestaña "Fin y tonos".
  std::string finTipo = "tono";             // "Con el tono de desconexión de la retransmisión"
  std::string finHoras, finMinutos, finSegundos;   // listas separadas por comas
  bool esperarTonoConexion = false;
  bool detectarTonoDesconexion = false;
  // Pestaña "Audio", solo con Origen = Receptor remoto.
  double audioEntrada = 0.0, audioSalida = 0.0, audioAnterior = 0.0;
  std::string detectorReceptor = "Usar ajuste del receptor";
  double umbralSilencio = -55.0;
  double duracionSilencio = 2.0;
  std::string claveProt;                    // clave del servidor, cifrada como las demás

  std::string clave() const;
  void ponerClave(const std::string& texto);
};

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
  // Grabar y emitir sin procesar (claves de la 1.0.51): con verdadero, la grabación y la emisión
  // llevan la mezcla tal cual, sin volumen general ni limitador. Las dos vienen en verdadero.
  bool recSinProc = true, emiSinProc = true;
  // Detector de silencio (claves de la 1.0.51): avisar si la emisión se queda en silencio, con el
  // umbral en decibeles y los segundos, y un archivo de emergencia que suena solo si pasa.
  bool silOn = true;
  int silDb = -55, silSecs = 15;
  std::string silFile;
  // Actualizaciones (claves de la 1.0.51): cada cuántos minutos se busca (0 no busca), la versión
  // del formato de ajustes y el canal, que es "Estable" o "Estable y desarrollo".
  int updMin = 5, updV = 0;
  std::string updCanal = "Estable";
  bool canalDesarrollo = true;
  std::vector<LocutorCfg> locutores;  // clave "Locutores" del ajustes.json
  // Identificaciones automáticas (claves de la 1.0.51). Decir la hora en punto, decirla también y
  // media, y una identificación grabada de la emisora cada tantos minutos (0 apaga).
  bool hourSpeech = false, halfHour = false;
  // Carpeta donde están las locuciones horarias (h09m00.mp3, h09m30.mp3, ...).
  std::string hourFolder;
  int hourVolume = 100;              // volumen de la locución horaria, en porcentaje
  // Parrilla: los eventos que suenan solos a su hora. La ventana la llena desde la sección
  // Locuciones; el motor la revisa una vez por segundo.
  std::vector<EventoParrillaCfg> parrilla;
  int parrillaVolumen = 100;
  int idEvery = 0;
  std::string idFile;
  // Servidor de emisión (claves St* del ajustes.json de la 1.0.51). La clave va cifrada en stPassProt.
  std::string stKind = "Icecast", stHost, stMount = "/stream", stUser = "source", stPassProt;
  std::string stName = "Ol Producciones", stGenre = "Variado", stUrl = "https://olproducciones.com";
  int stPort = 8000, stKbps = 128;
  // Servidor integrado: cuántos oyentes se aceptan a la vez (0 es sin límite). Con el tipo
  // "Servidor integrado" la radio emite desde esta misma máquina, sin servidor de afuera.
  int stMaxOyentes = 100;
  bool stSsl = false, stAuto = false;

  // Puente para salir de CGNAT. Es nuestro, no viene de la app de Rubén: la estación abre una
  // conexión de salida hacia el servidor del puente y los oyentes entran por ahí. La clave va
  // cifrada igual que las demás.
  bool puenteUsar = false;
  std::string puenteServidor, puenteEstacion, puenteDestino = "127.0.0.1:9000", puenteClaveProt;
  int puentePuerto = 7800;
  std::string puenteClave() const { return desproteger(puenteClaveProt); }
  void ponerPuenteClave(const std::string& texto) { puenteClaveProt = proteger(texto); }

  // Servidor directo de audio remoto: publica el aire para que los receptores se conecten sin
  // pasar por un servidor de streaming. Los receptores entran con usuario y clave.
  bool directoUsar = false;
  int directoPuerto = 9000;
  std::string directoUsuario = "receptor", directoClaveProt;
  std::string directoBitrates = "64,96,128";
  std::string directoCert, directoCertClave;   // dos archivos PEM: certificado y clave
  std::string directoClave() const { return desproteger(directoClaveProt); }
  void ponerDirectoClave(const std::string& texto) { directoClaveProt = proteger(texto); }

  // Efectos del canal de micrófono (puerta de ruido, chorus, flanger, delay y reverb). Son los
  // mismos que trae el motor de Servicios de Radio, por canal de micrófono o línea.
  AjustesEfectos efectosMic;

  std::vector<EncoderCfg> encoders;                // clave "Encoders" del ajustes.json
  std::vector<RetransmisionCfg> retransmisiones;   // clave "Retransmisiones" del ajustes.json
  Json extra;  // campos que esta versión aún no interpreta: se conservan al guardar
  // La 1.0.51 escribe además la clave del servidor en texto plano bajo la clave "Clave" (es una
  // propiedad calculada de su clase Ajustes y su serializador la vuelca). Al leerla se cifra y no se
  // vuelve a escribir en claro. Estos dos indicadores dicen qué pasó, para poder avisar.
  bool claveEnClaroMigrada = false;   // se encontró en claro y se cifró
  std::string claveSinCifrar;         // se encontró en claro y no se pudo cifrar: se conserva tal cual
  static std::string dir();
  static std::string path();
  // Cifra y descifra como la 1.0.51: DPAPI del usuario actual de Windows, sin entropía, en base64.
  // Sirve para las claves de los codificadores y del servidor, que nunca van en texto plano.
  // Devuelve vacío si el texto está vacío o si Windows no puede cifrarlo.
  static std::string proteger(const std::string& texto);
  static std::string desproteger(const std::string& guardado);
  std::string stPass() const;
  void ponerStPass(const std::string& texto);
  static Config fromJson(const Json& j);
  Json toJson() const;
  static Config load();
  bool save() const;
  // Guarda en otra ruta (la versión de prueba del C++ escribe su propio archivo para no tocar
  // el ajustes.json de la versión C# que está al aire).
  bool saveComo(const std::string& ruta) const;
};
}
