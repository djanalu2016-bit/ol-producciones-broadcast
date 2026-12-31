#pragma once
// Planificador de la parrilla y presentador automático. Arriba de los núcleos del motor de
// Servicios de Radio (vencimiento de eventos, franjas del presentador, locuciones horarias y reloj
// por SNTP) hay una capa con las cosas que la app necesita a mano: un evento con sus reglas, el
// instante local, qué toca ahora y qué avisos del turno corresponden.
#include <cstdint>
#include <string>
#include <vector>

namespace olp {

// Un instante con lo que pide la parrilla: hora, minuto, segundo, día de la semana (0 = lunes) y
// la fecha como año*10000 + mes*100 + día.
struct Instante {
  int hora = 0, minuto = 0, segundo = 0, diaSemana = 0, ymd = 0;
  static Instante ahora();                 // hora local, ya corregida por el reloj SNTP
  static Instante de(time_t cuando);       // hora local de un instante dado
};

// Cuándo suena un evento: una hora del día y los días de la semana en que vale.
struct Regla {
  int hora = 0, minuto = 0, segundo = 0;
  unsigned char dias = 0x7F;               // bit 0 = lunes ... bit 6 = domingo
};

struct EventoProg {
  std::string nombre;                      // para los avisos hablados
  std::string archivo;                     // qué se pone al aire
  std::vector<Regla> reglas;
  std::vector<int> fechas;                 // si no está vacío, manda la fecha y no el día
  bool deshabilitado = false;
  bool inmediato = false;                  // mira toda la ventana de recuperación
  int prioridad = 0;                       // 1 alta, 0 baja
};

class Planificador {
 public:
  void eventos(const std::vector<EventoProg>& e) { eventos_ = e; }
  const std::vector<EventoProg>& eventos() const { return eventos_; }

  // Índices de los eventos que vencen en alguno de los instantes dados, ya ordenados por prioridad
  // (los de prioridad alta primero, y dentro de cada prioridad en el orden de la parrilla).
  std::vector<int> vencen(const std::vector<Instante>& instantes) const;

 private:
  std::vector<EventoProg> eventos_;
};

// Presentador automático: franjas de cada locutor y avisos del turno.
struct Franja {
  unsigned char dias = 0x7F;               // bit 0 = lunes ... bit 6 = domingo
  int inicioMin = -1, finMin = -1;         // minutos desde medianoche
};

// "HH:MM" a minutos desde medianoche; -1 si no es una hora válida.
int minutosDeHora(const std::string& texto);
// Minutos que faltan para que termine la franja activa; -1 si ninguna está activa.
int minutosQueQuedan(const std::vector<Franja>& franjas, int diaSemana, int minutosDelDia);
bool franjaActiva(const std::vector<Franja>& franjas, int diaSemana, int minutosDelDia);

// Avisos que puede dar el presentador en una pasada del reloj.
enum AvisoPresentador {
  AvisoNinguno = 0,
  AvisoEntradaTurno = 1,
  AvisoAvisoPausa = 2,
  AvisoVueltaPausa = 4,
  AvisoDespedida = 8
};

class RelojPresentador {
 public:
  RelojPresentador();
  ~RelojPresentador();
  RelojPresentador(const RelojPresentador&) = delete;
  RelojPresentador& operator=(const RelojPresentador&) = delete;

  // Una pasada por latido del temporizador. 'dia' es la fecha en texto (por ejemplo 2026-12-26).
  void empezar(const std::string& dia);
  // Procesa un locutor y devuelve la máscara de AvisoPresentador que le toca.
  int latir(const std::string& nombre, bool activo, const std::vector<Franja>& franjas,
            int diaSemana, const std::string& dia, int hora, int minuto, int minutoDePausa);

 private:
  void* reloj_ = nullptr;
};

// Nombres candidatos del archivo de la locución horaria de cada minuto (hXXmYY, en los formatos
// que usa la app). Devuelve la lista vacía si la hora o el minuto no son válidos.
std::vector<std::string> nombresDeLocucionHoraria(int hora, int minuto, bool formato24);

// Reloj por SNTP: corrige el desfase sin tocar la hora de Windows.
bool configurarRelojNtp(bool activo, const std::vector<std::string>& servidores,
                        const std::string& preferido, int cadaSegundos, bool sincronizarAhora);
// Desfase actual en microsegundos y antigüedad de la última muestra. Devuelve falso si nunca hubo.
bool estadoRelojNtp(int64_t& desfaseUs, int64_t& antiguedadSegundos);
std::string servidorRelojNtp();

}  // namespace olp
