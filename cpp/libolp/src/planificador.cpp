#include <olp/planificador.h>

#include <ctime>
#include <cstddef>
#include <cstdint>

#include "programacion_interna.h"

namespace olp {
namespace {
extern "C" {
int32_t srb_events_due(const uint8_t* disabled, const uint8_t* immediate, const uint8_t* has_dates,
                       int32_t n_events, const void* rules, int32_t n_rules, const void* dates,
                       int32_t n_dates, const void* stamps, int32_t n_stamps, int32_t* out_indices,
                       int32_t out_capacity);
int32_t srb_events_order(const int32_t* priorities, int32_t n, int32_t* out_order);
int srb_presenter_parse_hhmm(const char* text);
int srb_presenter_schedule_active(const void* slots, int32_t count, int32_t weekday, int32_t minutes);
int srb_presenter_schedule_remaining(const void* slots, int32_t count, int32_t weekday, int32_t minutes);
void* srb_presenter_clock_new();
void srb_presenter_clock_free(void* clock);
void srb_presenter_clock_begin(void* clock, const char* day);
int srb_presenter_clock_tick(void* clock, const char* name, int enabled, const void* slots,
                             int32_t count, int32_t weekday, const char* day, int32_t hour,
                             int32_t minute, int32_t pause_minute);
int srb_hourly_names(int hour, int minute, int format24, char* out, int name_cap, int max_names);
int srb_clock_ntp_configure_servers(int enabled, const char* hosts, const char* preferred,
                                    int interval_seconds, int sync_now);
int srb_clock_ntp_active_server(char* out, int capacity);
int srb_clock_ntp_status(int64_t* offset_us, int64_t* sample_age_seconds);
int64_t srb_clock_utc_us();
}

// Las franjas se pasan al núcleo tal como las espera: máscara de días, inicio y fin en minutos.
struct FranjaNucleo {
  uint32_t days_mask;
  int32_t start_min;
  int32_t end_min;
};

std::vector<FranjaNucleo> aNucleo(const std::vector<Franja>& franjas) {
  std::vector<FranjaNucleo> salida;
  salida.reserve(franjas.size());
  for (const Franja& f : franjas) {
    FranjaNucleo n;
    n.days_mask = f.dias;
    n.start_min = f.inicioMin;
    n.end_min = f.finMin;
    salida.push_back(n);
  }
  return salida;
}

Instante desdeTimeT(time_t cuando) {
  Instante i;
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &cuando);
#else
  localtime_r(&cuando, &local);
#endif
  i.hora = local.tm_hour;
  i.minuto = local.tm_min;
  i.segundo = local.tm_sec;
  // tm_wday de C: 0 = domingo. La parrilla usa 0 = lunes.
  i.diaSemana = (local.tm_wday + 6) % 7;
  i.ymd = (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
  return i;
}
}  // namespace

Instante Instante::ahora() {
  // La hora local sale del reloj del sistema ya corregido con el desfase del SNTP.
  const int64_t microsegundos = srb_clock_utc_us();
  return desdeTimeT((time_t)(microsegundos / 1000000));
}

Instante Instante::de(time_t cuando) { return desdeTimeT(cuando); }

std::vector<int> Planificador::vencen(const std::vector<Instante>& instantes) const {
  std::vector<int> salida;
  if (eventos_.empty() || instantes.empty()) return salida;

  const int32_t n = (int32_t)eventos_.size();
  std::vector<uint8_t> deshabilitados((size_t)n, 0), inmediatos((size_t)n, 0), conFechas((size_t)n, 0);
  std::vector<int32_t> prioridades((size_t)n, 0);
  std::vector<srbsession::SrbRuleC> reglas;
  std::vector<srbsession::SrbDateC> fechas;
  std::vector<srbsession::SrbStampC> marcas;
  for (int32_t i = 0; i < n; i++) {
    const EventoProg& e = eventos_[(size_t)i];
    deshabilitados[(size_t)i] = e.deshabilitado ? 1 : 0;
    inmediatos[(size_t)i] = e.inmediato ? 1 : 0;
    conFechas[(size_t)i] = e.fechas.empty() ? 0 : 1;
    prioridades[(size_t)i] = e.prioridad;
    for (const Regla& r : e.reglas) {
      srbsession::SrbRuleC rc;
      rc.event_index = i;
      rc.hour = r.hora;
      rc.minute = r.minuto;
      rc.second = r.segundo;
      rc.days_mask = r.dias;
      reglas.push_back(rc);
    }
    for (int f : e.fechas) {
      srbsession::SrbDateC fc;
      fc.event_index = i;
      fc.ymd = f;
      fechas.push_back(fc);
    }
  }
  for (const Instante& i : instantes) {
    srbsession::SrbStampC m;
    m.hour = i.hora;
    m.minute = i.minuto;
    m.second = i.segundo;
    m.weekday = i.diaSemana;
    m.ymd = i.ymd;
    marcas.push_back(m);
  }

  std::vector<int32_t> vencidos((size_t)n, -1);
  const int32_t cuantos = srb_events_due(deshabilitados.data(), inmediatos.data(), conFechas.data(), n,
                                         reglas.data(), (int32_t)reglas.size(), fechas.data(),
                                         (int32_t)fechas.size(), marcas.data(), (int32_t)marcas.size(),
                                         vencidos.data(), (int32_t)vencidos.size());
  if (cuantos <= 0) return salida;
  vencidos.resize((size_t)cuantos);

  // Orden por prioridad: los de prioridad alta primero, y dentro de cada uno el orden de la parrilla.
  std::vector<int32_t> orden((size_t)cuantos, 0);
  std::vector<int32_t> prios((size_t)cuantos, 0);
  for (int32_t k = 0; k < cuantos; k++) prios[(size_t)k] = prioridades[(size_t)vencidos[(size_t)k]];
  if (srb_events_order(prios.data(), cuantos, orden.data()) != cuantos) return salida;
  salida.reserve((size_t)cuantos);
  for (int32_t k = 0; k < cuantos; k++) salida.push_back(vencidos[(size_t)orden[(size_t)k]]);
  return salida;
}

int minutosDeHora(const std::string& texto) { return srb_presenter_parse_hhmm(texto.c_str()); }

bool franjaActiva(const std::vector<Franja>& franjas, int diaSemana, int minutosDelDia) {
  const std::vector<FranjaNucleo> nucleo = aNucleo(franjas);
  return srb_presenter_schedule_active(nucleo.data(), (int32_t)nucleo.size(), diaSemana,
                                       minutosDelDia) != 0;
}

int minutosQueQuedan(const std::vector<Franja>& franjas, int diaSemana, int minutosDelDia) {
  const std::vector<FranjaNucleo> nucleo = aNucleo(franjas);
  return srb_presenter_schedule_remaining(nucleo.data(), (int32_t)nucleo.size(), diaSemana,
                                          minutosDelDia);
}

RelojPresentador::RelojPresentador() : reloj_(srb_presenter_clock_new()) {}

RelojPresentador::~RelojPresentador() {
  if (reloj_) srb_presenter_clock_free(reloj_);
}

void RelojPresentador::empezar(const std::string& dia) {
  if (reloj_) srb_presenter_clock_begin(reloj_, dia.c_str());
}

int RelojPresentador::latir(const std::string& nombre, bool activo, const std::vector<Franja>& franjas,
                            int diaSemana, const std::string& dia, int hora, int minuto,
                            int minutoDePausa) {
  if (!reloj_) return AvisoNinguno;
  const std::vector<FranjaNucleo> nucleo = aNucleo(franjas);
  return srb_presenter_clock_tick(reloj_, nombre.c_str(), activo ? 1 : 0, nucleo.data(),
                                  (int32_t)nucleo.size(), diaSemana, dia.c_str(), hora, minuto,
                                  minutoDePausa);
}

std::vector<std::string> nombresDeLocucionHoraria(int hora, int minuto, bool formato24) {
  std::vector<std::string> nombres;
  const int kMaximos = 24, kLargo = 64;  // hasta tres horas por ocho extensiones
  std::vector<char> buffer((size_t)kMaximos * kLargo, '\0');
  const int cuantos = srb_hourly_names(hora, minuto, formato24 ? 1 : 0, buffer.data(), kLargo, kMaximos);
  if (cuantos <= 0) return nombres;
  for (int i = 0; i < cuantos; i++) {
    const char* nombre = buffer.data() + (size_t)i * kLargo;
    if (*nombre) nombres.emplace_back(nombre);
  }
  return nombres;
}

bool configurarRelojNtp(bool activo, const std::vector<std::string>& servidores,
                        const std::string& preferido, int cadaSegundos, bool sincronizarAhora) {
  std::string lista;
  for (const std::string& s : servidores) {
    if (!lista.empty()) lista.push_back(',');
    lista += s;
  }
  return srb_clock_ntp_configure_servers(activo ? 1 : 0, lista.c_str(), preferido.c_str(), cadaSegundos,
                                         sincronizarAhora ? 1 : 0) != 0;
}

bool estadoRelojNtp(int64_t& desfaseUs, int64_t& antiguedadSegundos) {
  int64_t desfase = 0, edad = 0;
  if (srb_clock_ntp_status(&desfase, &edad) == 0) return false;
  desfaseUs = desfase;
  antiguedadSegundos = edad;
  return true;
}

std::string servidorRelojNtp() {
  char buffer[256] = {0};
  const int largo = srb_clock_ntp_active_server(buffer, (int)sizeof(buffer));
  return largo > 0 ? std::string(buffer, (size_t)largo) : std::string();
}

}  // namespace olp
