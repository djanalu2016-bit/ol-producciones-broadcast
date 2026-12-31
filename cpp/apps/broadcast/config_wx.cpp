// Configuración en wxWidgets, dentro de la app real: lee y guarda la misma configuración que usa
// el motor (ajustes-cpp.json). Cinco secciones, cada una armada la primera vez que se elige y cada
// subpestaña igual: no se crea todo de antemano ni se mueve ninguna página después.
#include <wx/wx.h>
#include <wx/notebook.h>
#include <wx/spinctrl.h>
#include <wx/checkbox.h>
#include <wx/textctrl.h>
#include <wx/checklst.h>
#include <wx/combobox.h>
#include <wx/button.h>
#include <wx/display.h>
#include <wx/scrolwin.h>
#include <wx/wrapsizer.h>
#include <wx/stattext.h>
#include <wx/msgdlg.h>
#include <shellapi.h>
#include <windows.h>
#include <mmsystem.h>
#include <functional>
#include <olp/config.h>
#include <olp/gestor_encoders.h>
#include <olp/registro.h>
#include <olp/voz.h>
#include <string>
#include <vector>
#include <algorithm>
#include <ctime>

namespace olp { std::wstring widen(const std::string&); }

namespace {

// Nombres de los dispositivos de sonido del sistema, para poder elegirlos en la lista. Antes la
// lista solo mostraba el que ya estaba guardado, así que no había forma de cambiarlo.
std::vector<std::wstring> nombresEntradaAudio() {
  std::vector<std::wstring> v;
  const UINT n = waveInGetNumDevs();
  for (UINT i = 0; i < n; i++) {
    WAVEINCAPSW c = {};
    if (waveInGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR) v.push_back(c.szPname);
  }
  return v;
}
std::vector<std::wstring> nombresSalidaAudio() {
  std::vector<std::wstring> v;
  const UINT n = waveOutGetNumDevs();
  for (UINT i = 0; i < n; i++) {
    WAVEOUTCAPSW c = {};
    if (waveOutGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR) v.push_back(c.szPname);
  }
  return v;
}

// Un solo cuadro para agregar y para editar una retransmisión: los mismos campos, con los datos
// cargados cuando se edita. Se maneja entero con el teclado: Tab entre campos, Enter acepta y
// Escape cancela, y al abrir el foco queda en el nombre.
void DialogoExclusiones(wxWindow* padre, std::vector<std::string>& reglas);

bool DialogoRetransmision(wxWindow* padre, olp::RetransmisionCfg& r, bool editando, bool* ejecutarAhora) {
  wxDialog dlg(padre, wxID_ANY, editando ? wxString::FromUTF8("Editar retransmisión")
                                         : wxString::FromUTF8("Añadir retransmisión"));
  auto* s = new wxBoxSizer(wxVERTICAL);
  auto campo = [&](const wxString& etiqueta, const wxString& valor, bool esClave) {
    auto* f = new wxBoxSizer(wxHORIZONTAL);
    auto* l = new wxStaticText(&dlg, wxID_ANY, etiqueta);
    l->SetName(etiqueta);
    auto* t = new wxTextCtrl(&dlg, wxID_ANY, valor, wxDefaultPosition, wxSize(380, -1),
                             esClave ? wxTE_PASSWORD : 0);
    t->SetName(etiqueta);
    f->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
    f->Add(t, 1, wxALL, 6);
    s->Add(f, 0, wxEXPAND);
    return t;
  };
  auto filaCombo = [&](const wxString& etiqueta, const std::vector<wxString>& opciones, int elegido) {
    auto* f = new wxBoxSizer(wxHORIZONTAL);
    auto* l = new wxStaticText(&dlg, wxID_ANY, etiqueta);
    l->SetName(etiqueta);
    auto* c = new wxComboBox(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(320, -1), 0, nullptr, wxCB_READONLY);
    c->SetName(etiqueta);
    for (const wxString& o : opciones) c->Append(o);
    c->SetSelection(elegido >= 0 && elegido < (int)opciones.size() ? elegido : 0);
    f->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
    f->Add(c, 1, wxALL, 6);
    s->Add(f, 0, wxEXPAND);
    return c;
  };

  // Mismos campos y mismo orden que el cuadro de referencia.
  auto* tNombre = campo(wxString::FromUTF8("Nombre de la retransmisión:"), wxString::FromUTF8(r.nombre), false);

  auto* fMin = new wxBoxSizer(wxHORIZONTAL);
  auto* lMin = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Tiempo máximo de espera (minutos):"));
  lMin->SetName(wxString::FromUTF8("Tiempo máximo de espera (minutos):"));
  auto* spMin = new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, 0, 1440, r.esperaMin);
  spMin->SetName(wxString::FromUTF8("Tiempo máximo de espera en minutos"));
  fMin->Add(lMin, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fMin->Add(spMin, 0, wxALL, 6);
  s->Add(fMin, 0, wxEXPAND);

  auto* fSeg = new wxBoxSizer(wxHORIZONTAL);
  auto* lSeg = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Tiempo máximo de espera (segundos):"));
  lSeg->SetName(wxString::FromUTF8("Tiempo máximo de espera (segundos):"));
  auto* spSeg = new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, 0, 59, r.esperaSeg);
  spSeg->SetName(wxString::FromUTF8("Tiempo máximo de espera en segundos"));
  fSeg->Add(lSeg, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fSeg->Add(spSeg, 0, wxALL, 6);
  s->Add(fSeg, 0, wxEXPAND);

  auto* ayuda = new wxStaticText(&dlg, wxID_ANY,
      wxString::FromUTF8("Pasado ese tiempo, la retransmisión se descarta y no suena. 0 minutos y 0 segundos: espera sin límite."));
  ayuda->SetName(wxString::FromUTF8("Qué pasa si se pasa el tiempo de espera"));
  s->Add(ayuda, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);

  auto* chkActiva = new wxCheckBox(&dlg, wxID_ANY, wxString::FromUTF8("Retransmisión activa"));
  chkActiva->SetName(wxString::FromUTF8("Retransmisión activa"));
  chkActiva->SetValue(r.activa);
  s->Add(chkActiva, 0, wxALL, 6);

  auto* chkInmediata = new wxCheckBox(&dlg, wxID_ANY, wxString::FromUTF8("Inmediata"));
  chkInmediata->SetName(wxString::FromUTF8("Inmediata"));
  chkInmediata->SetValue(r.inmediata);
  s->Add(chkInmediata, 0, wxALL, 6);

  // El origen decide qué campos se ven: con receptor remoto se elige el receptor; con
  // retransmisión por URL se carga la dirección, la latencia y el detector de silencio.
  auto* cOrigen = filaCombo(wxString::FromUTF8("Origen:"),
                            { wxString::FromUTF8("Receptor remoto"), wxString::FromUTF8("Retransmisión por URL") },
                            r.origen == "URL" ? 1 : 0);

  auto* fReceptor = new wxBoxSizer(wxHORIZONTAL);
  auto* lReceptor = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Receptor remoto:"));
  lReceptor->SetName(wxString::FromUTF8("Receptor remoto:"));
  auto* cReceptor = new wxComboBox(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(320, -1), 0, nullptr, wxCB_READONLY);
  cReceptor->SetName(wxString::FromUTF8("Receptor remoto:"));
  cReceptor->Append(wxString::FromUTF8("1. Recepción remota 1"));
  cReceptor->SetSelection(0);
  fReceptor->Add(lReceptor, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fReceptor->Add(cReceptor, 1, wxALL, 6);
  s->Add(fReceptor, 0, wxEXPAND);

  auto* fUrl = new wxBoxSizer(wxHORIZONTAL);
  auto* lUrl = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Dirección de la retransmisión:"));
  lUrl->SetName(wxString::FromUTF8("Dirección de la retransmisión:"));
  auto* tUrl = new wxTextCtrl(&dlg, wxID_ANY, wxString::FromUTF8(r.url), wxDefaultPosition, wxSize(380, -1));
  tUrl->SetName(wxString::FromUTF8("Dirección de la retransmisión:"));
  fUrl->Add(lUrl, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fUrl->Add(tUrl, 1, wxALL, 6);
  s->Add(fUrl, 0, wxEXPAND);

  auto* fLatencia = new wxBoxSizer(wxHORIZONTAL);
  auto* lLatencia = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Latencia:"));
  lLatencia->SetName(wxString::FromUTF8("Latencia:"));
  auto* cLatencia = new wxComboBox(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(320, -1), 0, nullptr, wxCB_READONLY);
  cLatencia->SetName(wxString::FromUTF8("Latencia:"));
  cLatencia->Append(wxString::FromUTF8("Equilibrada (600 ms)"));
  cLatencia->SetSelection(0);
  fLatencia->Add(lLatencia, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fLatencia->Add(cLatencia, 1, wxALL, 6);
  s->Add(fLatencia, 0, wxEXPAND);

  auto* chkSilencio = new wxCheckBox(&dlg, wxID_ANY, wxString::FromUTF8("Activar detector de silencio en la retransmisión"));
  chkSilencio->SetName(wxString::FromUTF8("Activar detector de silencio en la retransmisión"));
  chkSilencio->SetValue(r.detectorSilencio);
  s->Add(chkSilencio, 0, wxALL, 6);

  auto* nb = new wxNotebook(&dlg, wxID_ANY);
  nb->SetName(wxString::FromUTF8("Pestañas de la retransmisión"));

  auto* pHorarios = new wxPanel(nb);
  auto* sh = new wxBoxSizer(wxVERTICAL);
  auto* aTituloHor = new wxStaticText(pHorarios, wxID_ANY, wxString::FromUTF8("Horarios de la retransmisión"));
  aTituloHor->SetName(wxString::FromUTF8("Horarios de la retransmisión"));
  sh->Add(aTituloHor, 0, wxALL, 6);
  auto* lHorarios = new wxListBox(pHorarios, wxID_ANY, wxDefaultPosition, wxSize(560, 90), 0, nullptr);
  lHorarios->SetName(wxString::FromUTF8("Lista de horarios de la retransmisión"));
  lHorarios->Disable();
  sh->Add(lHorarios, 1, wxEXPAND | wxALL, 6);
  auto* avisoHorarios = new wxStaticText(pHorarios, wxID_ANY,
      wxString::FromUTF8("Los horarios necesitan el planificador nuevo. Todavía no se pueden cargar."));
  avisoHorarios->SetName(wxString::FromUTF8("Aviso de los horarios"));
  sh->Add(avisoHorarios, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  auto* filaHorarios = new wxBoxSizer(wxHORIZONTAL);
  const wchar_t* nombresBotones[] = { L"Añadir horario...", L"Añadir por fecha...", L"Editar horario...", L"Quitar horario" };
  for (const wchar_t* texto : nombresBotones) {
    auto* b = new wxButton(pHorarios, wxID_ANY, wxString(texto));
    b->SetName(wxString(texto));
    b->Disable();
    filaHorarios->Add(b, 0, wxALL, 6);
  }
  sh->Add(filaHorarios, 0, wxALL, 0);
  pHorarios->SetSizer(sh);
  nb->AddPage(pHorarios, wxString::FromUTF8("Horarios"));

  // Pestaña "Fin y tonos", como en el cuadro de referencia.
  auto* pFin = new wxPanel(nb);
  auto* sf = new wxBoxSizer(wxVERTICAL);
  auto* fFin = new wxBoxSizer(wxHORIZONTAL);
  auto* lFin = new wxStaticText(pFin, wxID_ANY, wxString::FromUTF8("Fin de la retransmisión:"));
  lFin->SetName(wxString::FromUTF8("Fin de la retransmisión:"));
  auto* cFin = new wxComboBox(pFin, wxID_ANY, "", wxDefaultPosition, wxSize(340, -1), 0, nullptr, wxCB_READONLY);
  cFin->SetName(wxString::FromUTF8("Fin de la retransmisión:"));
  cFin->Append(wxString::FromUTF8("Con el tono de desconexión de la retransmisión"));
  cFin->SetSelection(0);
  fFin->Add(lFin, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fFin->Add(cFin, 1, wxALL, 6);
  sf->Add(fFin, 0, wxEXPAND);
  auto lineaFin = [&](const wxString& etiqueta, const wxString& valor) {
    auto* f = new wxBoxSizer(wxHORIZONTAL);
    auto* l = new wxStaticText(pFin, wxID_ANY, etiqueta);
    l->SetName(etiqueta);
    auto* t = new wxTextCtrl(pFin, wxID_ANY, valor, wxDefaultPosition, wxSize(240, -1));
    t->SetName(etiqueta);
    // Con el fin por tono de desconexión estas listas no se usan: quedan apagadas.
    t->Disable();
    f->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
    f->Add(t, 0, wxALL, 6);
    sf->Add(f, 0, wxEXPAND);
    return t;
  };
  auto* tFinHoras = lineaFin(wxString::FromUTF8("Horas de 0 a 23, separadas por comas:"), wxString::FromUTF8(r.finHoras));
  auto* tFinMinutos = lineaFin(wxString::FromUTF8("Minutos de 0 a 59, separados por comas:"), wxString::FromUTF8(r.finMinutos));
  auto* tFinSegundos = lineaFin(wxString::FromUTF8("Segundos de 0 a 59, separados por comas:"), wxString::FromUTF8(r.finSegundos));
  auto* chkEsperar = new wxCheckBox(pFin, wxID_ANY, wxString::FromUTF8("Esperar tono de conexión"));
  chkEsperar->SetName(wxString::FromUTF8("Esperar tono de conexión"));
  chkEsperar->SetValue(r.esperarTonoConexion);
  sf->Add(chkEsperar, 0, wxALL, 6);
  auto* chkDetectar = new wxCheckBox(pFin, wxID_ANY, wxString::FromUTF8("Detectar tono de desconexión"));
  chkDetectar->SetName(wxString::FromUTF8("Detectar tono de desconexión"));
  chkDetectar->SetValue(r.detectarTonoDesconexion);
  sf->Add(chkDetectar, 0, wxALL, 6);
  pFin->SetSizer(sf);
  nb->AddPage(pFin, wxString::FromUTF8("Fin y tonos"));

  // Pestaña "Audio": con receptor remoto muestra los seis ajustes del receptor; con
  // retransmisión por URL queda vacía, como en el programa de referencia.
  auto* pAudio = new wxPanel(nb);
  auto* sa = new wxBoxSizer(wxVERTICAL);
  std::vector<wxSizer*> filasAudio;
  auto filaSegundos = [&](const wxString& etiqueta, double valor) {
    auto* f = new wxBoxSizer(wxHORIZONTAL);
    auto* l = new wxStaticText(pAudio, wxID_ANY, etiqueta);
    l->SetName(etiqueta);
    auto* sp = new wxSpinCtrlDouble(pAudio, wxID_ANY, "", wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, 0.0, 60.0, valor, 0.1);
    sp->SetName(etiqueta);
    f->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
    f->Add(sp, 0, wxALL, 6);
    sa->Add(f, 0, wxEXPAND);
    filasAudio.push_back(f);
    return sp;
  };
  auto* spEntrada = filaSegundos(wxString::FromUTF8("Fundido de entrada del receptor (segundos):"), r.audioEntrada);
  auto* spSalida = filaSegundos(wxString::FromUTF8("Fundido de salida del receptor (segundos):"), r.audioSalida);
  auto* spAnterior = filaSegundos(wxString::FromUTF8("Fundido del audio anterior (segundos):"), r.audioAnterior);

  auto* fDetector = new wxBoxSizer(wxHORIZONTAL);
  auto* lDetector = new wxStaticText(pAudio, wxID_ANY, wxString::FromUTF8("Detector de silencio del receptor:"));
  lDetector->SetName(wxString::FromUTF8("Detector de silencio del receptor:"));
  auto* cDetector = new wxComboBox(pAudio, wxID_ANY, "", wxDefaultPosition, wxSize(320, -1), 0, nullptr, wxCB_READONLY);
  cDetector->SetName(wxString::FromUTF8("Detector de silencio del receptor:"));
  cDetector->Append(wxString::FromUTF8("Usar ajuste del receptor"));
  cDetector->SetSelection(0);
  fDetector->Add(lDetector, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fDetector->Add(cDetector, 1, wxALL, 6);
  sa->Add(fDetector, 0, wxEXPAND);
  filasAudio.push_back(fDetector);

  auto* fUmbral = new wxBoxSizer(wxHORIZONTAL);
  auto* lUmbral = new wxStaticText(pAudio, wxID_ANY, wxString::FromUTF8("Umbral de silencio:"));
  lUmbral->SetName(wxString::FromUTF8("Umbral de silencio:"));
  auto* spUmbral = new wxSpinCtrlDouble(pAudio, wxID_ANY, "", wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, -90.0, 0.0, r.umbralSilencio, 0.1);
  spUmbral->SetName(wxString::FromUTF8("Umbral de silencio en dBFS"));
  auto* lUmbralUnidad = new wxStaticText(pAudio, wxID_ANY, wxString::FromUTF8("dBFS"));
  lUmbralUnidad->SetName(wxString::FromUTF8("dBFS"));
  fUmbral->Add(lUmbral, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fUmbral->Add(spUmbral, 0, wxALL, 6);
  fUmbral->Add(lUmbralUnidad, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  sa->Add(fUmbral, 0, wxEXPAND);
  filasAudio.push_back(fUmbral);

  auto* fDuracion = new wxBoxSizer(wxHORIZONTAL);
  auto* lDuracion = new wxStaticText(pAudio, wxID_ANY, wxString::FromUTF8("Duración del silencio:"));
  lDuracion->SetName(wxString::FromUTF8("Duración del silencio:"));
  auto* spDuracion = new wxSpinCtrlDouble(pAudio, wxID_ANY, "", wxDefaultPosition, wxSize(110, -1), wxSP_ARROW_KEYS, 0.0, 60.0, r.duracionSilencio, 0.1);
  spDuracion->SetName(wxString::FromUTF8("Duración del silencio en segundos"));
  auto* lDuracionUnidad = new wxStaticText(pAudio, wxID_ANY, wxString::FromUTF8("segundos"));
  lDuracionUnidad->SetName(wxString::FromUTF8("segundos"));
  fDuracion->Add(lDuracion, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  fDuracion->Add(spDuracion, 0, wxALL, 6);
  fDuracion->Add(lDuracionUnidad, 0, wxALIGN_CENTER_VERTICAL | wxALL, 6);
  sa->Add(fDuracion, 0, wxEXPAND);
  filasAudio.push_back(fDuracion);

  // Con "Usar ajuste del receptor" el umbral y la duración no se tocan a mano.
  spUmbral->Disable();
  spDuracion->Disable();
  cDetector->Bind(wxEVT_COMBOBOX, [cDetector, spUmbral, spDuracion](wxCommandEvent&) {
    const bool aMano = cDetector->GetSelection() != 0;
    spUmbral->Enable(aMano);
    spDuracion->Enable(aMano);
  });
  pAudio->SetSizer(sa);
  nb->AddPage(pAudio, wxString::FromUTF8("Audio"));

  auto aplicarOrigen = [&](int sel) {
    const bool porUrl = sel == 1;
    s->Show(fReceptor, !porUrl);
    s->Show(fUrl, porUrl);
    s->Show(fLatencia, porUrl);
    s->Show(chkSilencio, porUrl);
    for (wxSizer* f : filasAudio) sa->Show(f, !porUrl);
    pAudio->Layout();
    dlg.Layout();
    dlg.Fit();
  };
  cOrigen->Bind(wxEVT_COMBOBOX, [&](wxCommandEvent&) { aplicarOrigen(cOrigen->GetSelection()); });
  aplicarOrigen(cOrigen->GetSelection());


  nb->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [](wxBookCtrlEvent& e) {
    if (e.GetSelection() == 0)
      olp::hablar(nullptr, L"Horarios. Los horarios necesitan el planificador nuevo; todavía no se pueden cargar.");
  });
  s->Add(nb, 1, wxEXPAND | wxALL, 6);

  // La exclusión es un botón que abre su cuadro, como en el de referencia.
  auto* bExcl = new wxButton(&dlg, wxID_ANY, wxString::FromUTF8("Excluir esta retransmisión por fechas..."));
  bExcl->SetName(wxString::FromUTF8("Excluir esta retransmisión por fechas"));
  s->Add(bExcl, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
  bExcl->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    DialogoExclusiones(&dlg, r.exclusiones);
  });

  auto* botones = new wxBoxSizer(wxHORIZONTAL);
  auto* aceptar = new wxButton(&dlg, wxID_OK, wxString::FromUTF8("Aceptar"));
  auto* cancelar = new wxButton(&dlg, wxID_CANCEL, wxString::FromUTF8("Cancelar"));
  aceptar->SetDefault();
  botones->AddStretchSpacer();
  botones->Add(aceptar, 0, wxALL, 6);
  botones->Add(cancelar, 0, wxALL, 6);
  s->Add(botones, 0, wxEXPAND);
  dlg.SetSizerAndFit(s);
  dlg.CentreOnParent();
  dlg.Bind(wxEVT_SHOW, [tNombre](wxShowEvent& e) { if (e.IsShown() && tNombre) tNombre->SetFocus(); });
  tNombre->SetFocus();
  if (dlg.ShowModal() != wxID_OK) return false;
  const wxString nombre = tNombre->GetValue().Trim().Trim(false);
  if (nombre.empty()) {
    olp::hablar(nullptr, L"Falta el nombre de la retransmisión. No se guardó nada.");
    return false;
  }
  r.nombre = std::string(nombre.utf8_str());
  r.esperaMin = spMin->GetValue();
  r.esperaSeg = spSeg->GetValue();
  r.activa = chkActiva->GetValue();
  r.inmediata = chkInmediata->GetValue();
  const bool porUrl = cOrigen->GetSelection() == 1;
  r.origen = porUrl ? "URL" : "Receptor remoto";
  r.receptor = std::string(cReceptor->GetStringSelection().utf8_str());
  if (porUrl) {
    r.url = std::string(tUrl->GetValue().Trim().Trim(false).utf8_str());
    // Usuario y clave ya no se muestran ni se tocan: lo guardado queda como está.
    r.latenciaMs = 600;
    r.detectorSilencio = chkSilencio->GetValue();
  } else {
    r.latenciaMs = 600;
    r.detectorSilencio = false;
  }
  r.finTipo = "tono";
  r.finHoras = std::string(tFinHoras->GetValue().Trim().Trim(false).utf8_str());
  r.finMinutos = std::string(tFinMinutos->GetValue().Trim().Trim(false).utf8_str());
  r.finSegundos = std::string(tFinSegundos->GetValue().Trim().Trim(false).utf8_str());
  r.audioEntrada = spEntrada->GetValue();
  r.audioSalida = spSalida->GetValue();
  r.audioAnterior = spAnterior->GetValue();
  r.detectorReceptor = std::string(cDetector->GetStringSelection().utf8_str());
  r.umbralSilencio = spUmbral->GetValue();
  r.duracionSilencio = spDuracion->GetValue();
  r.esperarTonoConexion = chkEsperar->GetValue();
  r.detectarTonoDesconexion = chkDetectar->GetValue();
  // Inmediata: al aceptar arranca en el acto, sin esperar horario.
  if (ejecutarAhora) *ejecutarAhora = r.inmediata;
  return true;
}

// Reglas de exclusión por fechas de una retransmisión. Se guardan como una línea de texto por
// regla: "dias=1,3;fechas=2026-12-31;horas=9,10;minutos=;motivo=Feriado". Días 1 lunes a 7 domingo.
std::vector<int> numerosDe(const std::string& texto) {
  std::vector<int> v; std::string t;
  for (size_t i = 0; i <= texto.size(); i++) {
    if (i == texto.size() || texto[i] == ',') { if (!t.empty()) { try { v.push_back(std::stoi(t)); } catch (...) {} t.clear(); } }
    else if (texto[i] != ' ') t += texto[i];
  }
  return v;
}
std::string valorDe(const std::string& regla, const std::string& clave) {
  const std::string buscado = clave + "=";
  size_t p = regla.find(buscado);
  if (p == std::string::npos) return "";
  p += buscado.size();
  size_t f = regla.find(';', p);
  return regla.substr(p, f == std::string::npos ? std::string::npos : f - p);
}
// Devuelve true si hoy cae en alguna regla; el motivo sale en `motivo`.
bool excluidaHoy(const std::vector<std::string>& reglas, std::string& motivo) {
  time_t t = time(nullptr);
  struct tm hoy; localtime_s(&hoy, &t);
  char fecha[16]; strftime(fecha, sizeof fecha, "%Y-%m-%d", &hoy);
  const int dia = hoy.tm_wday == 0 ? 7 : hoy.tm_wday;  // 1 lunes ... 7 domingo
  for (const std::string& r : reglas) {
    const std::vector<int> dias = numerosDe(valorDe(r, "dias"));
    const std::vector<int> horas = numerosDe(valorDe(r, "horas"));
    bool vale = dias.empty() ? false : (std::find(dias.begin(), dias.end(), dia) != dias.end());
    const std::string fechas = valorDe(r, "fechas");
    if (!fechas.empty()) {
      const size_t p = fechas.find(fecha);
      vale = p != std::string::npos;
    }
    if (!vale) continue;
    if (!horas.empty() && std::find(horas.begin(), horas.end(), hoy.tm_hour) == horas.end()) continue;
    motivo = valorDe(r, "motivo");
    return true;
  }
  return false;
}

// Cuadro para cargar las reglas de exclusión: lista arriba y campos abajo, todo con teclado.
void DialogoExclusiones(wxWindow* padre, std::vector<std::string>& reglas) {
  wxDialog dlg(padre, wxID_ANY, wxString::FromUTF8("Excluir esta retransmisión por fechas"));
  auto* s = new wxBoxSizer(wxVERTICAL);
  auto* lista = new wxListBox(&dlg, wxID_ANY, wxDefaultPosition, wxSize(560, 140));
  lista->SetName(wxString::FromUTF8("Reglas de exclusión"));
  s->Add(lista, 1, wxEXPAND | wxALL, 6);
  auto llenar = [lista, &reglas]() {
    lista->Clear();
    for (const std::string& r : reglas) lista->Append(wxString::FromUTF8(r));
  };
  llenar();
  auto campo = [&](const wxString& etiqueta, const wxString& valor) {
    auto* f = new wxBoxSizer(wxHORIZONTAL);
    auto* l = new wxStaticText(&dlg, wxID_ANY, etiqueta);
    l->SetName(etiqueta);
    auto* t = new wxTextCtrl(&dlg, wxID_ANY, valor, wxDefaultPosition, wxSize(320, -1));
    t->SetName(etiqueta);
    f->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
    f->Add(t, 1, wxALL, 4);
    s->Add(f, 0, wxEXPAND);
    return t;
  };
  auto* tDias = campo(wxString::FromUTF8("Días de la semana (1 lunes a 7 domingo, separados por coma; vacío = ninguno)"), "");
  auto* tFechas = campo(wxString::FromUTF8("Fechas (AAAA-MM-DD, separadas por coma; vacío = ninguna)"), "");
  auto* tHoras = campo(wxString::FromUTF8("Horas (0 a 23, separadas por coma; vacío = todo el día)"), "");
  auto* tMinutos = campo(wxString::FromUTF8("Minutos (separados por coma; solo si hay una sola fecha)"), "");
  auto* tMotivo = campo(wxString::FromUTF8("Motivo"), "");
  auto* fila = new wxBoxSizer(wxHORIZONTAL);
  auto* agregar = new wxButton(&dlg, wxID_ANY, wxString::FromUTF8("Agregar regla"));
  auto* quitar = new wxButton(&dlg, wxID_ANY, wxString::FromUTF8("Quitar la regla elegida"));
  auto* cerrar = new wxButton(&dlg, wxID_CANCEL, wxString::FromUTF8("Cerrar"));
  fila->Add(agregar, 0, wxALL, 6);
  fila->Add(quitar, 0, wxALL, 6);
  fila->Add(cerrar, 0, wxALL, 6);
  s->Add(fila, 0, wxALIGN_RIGHT);
  dlg.SetSizerAndFit(s);
  dlg.CentreOnParent();
  agregar->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    const wxString dias = tDias->GetValue().Trim().Trim(false);
    const wxString fechas = tFechas->GetValue().Trim().Trim(false);
    if (dias.empty() && fechas.empty()) {
      olp::hablar(nullptr, L"Poné al menos un día de la semana o una fecha.");
      tDias->SetFocus();
      return;
    }
    std::string regla = "dias=" + std::string(dias.utf8_str()) + ";fechas=" + std::string(fechas.utf8_str()) +
                        ";horas=" + std::string(tHoras->GetValue().Trim().Trim(false).utf8_str()) +
                        ";minutos=" + std::string(tMinutos->GetValue().Trim().Trim(false).utf8_str()) +
                        ";motivo=" + std::string(tMotivo->GetValue().Trim().Trim(false).utf8_str());
    reglas.push_back(regla);
    llenar();
    tDias->SetValue(""); tFechas->SetValue(""); tHoras->SetValue(""); tMinutos->SetValue(""); tMotivo->SetValue("");
    tDias->SetFocus();
    olp::hablar(nullptr, L"Regla agregada.");
  });
  quitar->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    const int i = lista->GetSelection();
    if (i == wxNOT_FOUND || (size_t)i >= reglas.size()) { olp::hablar(nullptr, L"Elegí primero una regla de la lista."); return; }
    reglas.erase(reglas.begin() + i);
    llenar();
    olp::hablar(nullptr, L"Regla quitada.");
  });
  dlg.ShowModal();
}

const int NUM_SECCIONES = 5;
const char* const NOMBRE_SECCION[NUM_SECCIONES] = { "Sistema", "Audio", "Red", "Locuciones", "Fundidos" };
const char* const NOMBRE_SUB[NUM_SECCIONES][10] = {
    { "Opciones de inicio y actualización", "Idioma", "Reproductores",
      "Rendimiento y estabilidad", "Registros", "Accesibilidad", "Plugins VST", "", "" },
    { "Entradas", "Salidas", "Ducking", "Efectos del micrófono", "OL Radio Procesor", "Grabador local",
      "", "", "" },
    { "Encoders", "DNS dinámico", "Sincronización de hora", "Puente", "Servidor directo", "", "", "", "" },
    { "Locuciones horarias", "Tocks horarios", "Presentador automático", "Pisadores automáticos",
      "Publicidad", "Informativo", "Promos", "Programas enlatados", "Retransmisiones", "Auto intros" },
    { "", "", "", "", "", "", "", "", "", "" }
};
const char* const AYUDA_SECCION[NUM_SECCIONES] = {
    "Sistema: cómo se abre el programa y cómo se actualiza, el idioma, los avisos de los reproductores, el planificador, el rendimiento, los registros, la accesibilidad y los plugins VST.",
    "Audio: micrófonos y líneas, salidas de sonido, atenuación de la música por voz, efectos del micrófono, el procesador y el grabador local.",
    "Red: los datos de los servidores donde se emite, el DNS dinámico, la sincronización de hora, el puente para salir de CGNAT y el servidor directo para los receptores. "
    "Encoders: la lista tiene un renglón por servidor. Cada renglón dice el estado entre corchetes, la marca de autoconexión si la tiene, el nombre, la calidad y entre paréntesis los datos del servidor. "
    "Todos los encoders de la lista emiten a la vez, y el que se corta vuelve solo cada diez segundos. La casilla de la izquierda elige el renglón sobre el que trabajan los botones. "
    "El servidor integrado emite desde esta misma máquina, sin servidor de afuera, y se carga abajo de la lista con su puerto, su punto de montaje, su calidad y sus oyentes.",
    "Locuciones: locuciones horarias, tocks, presentador automático, pisadores, publicidad, informativo, promos y programas enlatados.",
    "Fundidos: fundidos de entrada y salida, solapamiento entre pistas y corte de silencios."
};

// Todo lo que wxWidgets quiera avisar va al registro y a la voz. Nunca a un cartel: en esta
// ventana un cartel modal invisible es un cuelgue, porque Ana no lo ve y el lector no siempre lo
// anuncia. Y si la comprobación se repite, wx llama a DebugBreak y mata el programa sin decir nada:
// eso es justo el 0x80000003 que apareció en el registro.
void anotarAvisoWx(const wxString& texto)
{
    olp::anotar(std::string("wx: ") + std::string(texto.utf8_string()));
    olp::hablar(nullptr, L"wx: " + texto.ToStdWstring());
}

void alFallarUnaComprobacionDeWx(const wxString& archivo, int linea, const wxString& funcion,
                                 const wxString& condicion, const wxString& mensaje)
{
    anotarAvisoWx(wxString::Format(
        "comprobación de wxWidgets falló en %s:%d (%s): %s %s", archivo, linea,
        funcion, condicion, mensaje));
}

class RegistroWx : public wxLog
{
protected:
    void DoLogRecord(wxLogLevel, const wxString& mensaje, const wxLogRecordInfo&) override
    {
        anotarAvisoWx(mensaje);
    }
};

// Atajos de la ventana principal: van como primera sección del manual único.
const char* const TEXTO_ATAJOS =
    "Control+1 va a la lista Principal. Control+2 va a la lista Auxiliar.\r\n"
    "Con el foco en una lista, Enter o P reproduce esa lista, S la detiene y N pasa a la siguiente pista.\r\n"
    "Control+A agrega archivos a Principal. Control+Mayús+A agrega archivos a Auxiliar.\r\n"
    "Desde cualquier lado: Control+P reproduce Auxiliar, Control+S detiene Auxiliar.\r\n"
    "Control+T conecta o desconecta la emisión. Control+R empieza o termina la grabación. "
    "Control+O abre la Configuración. M abre o cierra el micrófono 1.\r\n"
    "Control+L restablece el medidor de picos y vuelve a habilitar el aviso de saturación.\r\n"
    "Page Up y Page Down desplazan la ventana cuando el contenido no entra en la pantalla.\r\n"
    "F11 dice qué está sonando. F12 dice la fecha de compilación.\r\n";

// Los textos están en UTF-8. Se convierten al usarlos, nunca al declararlos: un wxString global se
// arma antes de que wxWidgets exista, y ahí la conversión no está lista y las tildes salen como
// "Ã³". Por eso las tablas son texto simple y cada uso pasa por acá.
wxString U(const char* texto) { return wxString::FromUTF8(texto); }

// Subpestañas que ya tienen su función. Las demás existen como lugar reservado y, al entrar, el
// programa lo dice en voz alta: para alguien con lector, una pantalla sin controles y con un texto
// mudo es igual a algo roto.
bool subTieneFuncion(int sec, int sub) {
    static const int pares[][2] = {
        {0, 0},
        {1, 0}, {1, 1}, {1, 2}, {1, 5},
        {2, 0}, {2, 3}, {2, 4},
        {3, 0}, {3, 8}
    };
    for (const auto& p : pares) if (p[0] == sec && p[1] == sub) return true;
    return false;
}

void avisarSiPendiente(int sec, int sub) {
    if (sec < 0 || sec >= NUM_SECCIONES) return;
    if (sub < 0 || !NOMBRE_SUB[sec][sub] || !*NOMBRE_SUB[sec][sub]) return;
    if (subTieneFuncion(sec, sub)) return;
    const std::wstring nombre = wxString::FromUTF8(NOMBRE_SUB[sec][sub]).ToStdWstring();
    olp::hablar(nullptr, nombre + L": todavía no está en esta versión.");
    olp::anotar("configuración: aviso de subpestaña pendiente: " + std::string(NOMBRE_SUB[sec][sub]));
}

int cuantasSub(int sec) { int n = 0; while (n < 10 && NOMBRE_SUB[sec][n] && *NOMBRE_SUB[sec][n]) n++; return n; }

// Manual único de la app, como el de Rubén: un solo documento con todo, y F1 lo abre esté donde
// esté. Lo que antes era un botón por sección ahora es una sección más del manual.
// Ficha de cambios: lo que trae cada versión, para consultarlo desde Ayuda. Sin nombres de nadie.
static const char* const TEXTO_CAMBIOS =
    "Cambios de Ol Producciones Broadcaster, versión C++\r\n\r\n"
    "1.0.20\r\n"
    "- Los dos avisos de estado funcionan siempre: Alt+Shift+P antes se descartaba porque llega como tecla de sistema, y con Configuración abierta ninguno de los dos se atendía. Ahora responden en la ventana principal y con Configuración abierta.\r\n"
    "- Si el programa no puede hablar, queda anotado en el registro de arranque por qué: no encontró la biblioteca de NVDA, NVDA no está corriendo, o el aviso se salteó porque otro hilo estaba hablando.\r\n"
    "- Arreglo del cierre: la pestaña de Retransmisiones dejaba un temporizador vivo al cerrar Configuración y el programa se caía al volver a abrirla. Ahora se corta y se borra al cerrar.\r\n"
    "- Alt+Shift+P dice siempre algo de la retransmisión: cuál está en curso y qué suena, o que no hay ninguna. Control+Shift+P hace lo mismo con los demás eventos.\r\n"
    "- Retransmisiones: el cuadro tiene los campos del de referencia, en el mismo orden: nombre, tiempo máximo de espera en minutos y en segundos, casilla de retransmisión activa, casilla Inmediata, origen y receptor remoto.\r\n"
    "- Inmediata: si se marca, al aceptar la retransmisión arranca en el acto, sin esperar horario.\r\n"
    "- El cuadro tiene tres pestañas. Horarios avisa que necesita el planificador nuevo y todavía no se puede cargar. Fin y tonos trae el fin de la retransmisión, las horas, los minutos, los segundos, esperar tono de conexión y detectar tono de desconexión. Audio muestra los fundidos y el detector de silencio del receptor, y queda vacía cuando el origen es por URL.\r\n"
    "- Debajo va el botón Excluir esta retransmisión por fechas, que abre su cuadro, y Aceptar y Cancelar. Fuera del cuadro quedan Agregar, Editar y Quitar.\r\n"
    "- Volumen general con Control y las flechas: arriba o derecha sube de a cinco, abajo o izquierda baja, y el programa dice en voz alta en cuánto quedó.\r\n"
    "- En Configuración, las listas de micrófono y de salida de sonido ahora muestran todos los dispositivos de la computadora, no solo el que ya estaba elegido.\r\n"
    "- La ventana, el manual, las ventanas de configuración y los avisos dicen \"Ol Producciones Broadcaster\", sin la palabra nuevo: este es el programa definitivo.\r\n"
    "- Arreglo del instalador: buscaba el programa con un nombre mal escrito y por eso no lo abría al terminar de instalar. Ahora lo abre bien, y también lo encuentra cuando hay que cerrarlo para instalar.\r\n"
    "- El instalador vuelve a mostrar la licencia, hay que aceptarla para instalar, y deja LICENCIA.txt y LEEME.txt junto al programa.\r\n\r\n"
    "1.0.9\r\n"
    "- Retransmisiones: nueva pestaña en Locuciones. Se agregan, se editan y se quitan emisoras, y se conectan o desconectan desde ahí. El audio de la emisora entra al aire como una fuente más, y el estado y el título de lo que suena se ven en la misma pestaña.\r\n"
    "- Si la emisora se corta, el programa reintenta solo cada cinco segundos.\r\n"
    "- El instalador muestra la licencia y hay que aceptarla antes de instalar.\r\n\r\n"
    "1.0.8\r\n"
    "- Arreglo del cierre al arrancar: la versión escrita adentro del programa había quedado atrás y el actualizador se lanzaba solo en cada inicio.\r\n"
    "- Registro de arranque, locuciones horarias, servidor integrado, sonda de duración, efectos del micrófono, aviso por voz y F12 con la fecha de compilación.\r\n\r\n"
    "Ol Producciones, todos los derechos reservados.\r\n";

wxString textoDelManual()
{
    wxString t = U("Manual de ayuda de Ol Producciones Broadcaster.\r\n"
                   "Se cierra con F1 o con el botón Cerrar.\r\n\r\n");
    t += U("Atajos de la ventana principal\r\n");
    t += U(TEXTO_ATAJOS);
    t += "\r\n";
    for (int i = 0; i < NUM_SECCIONES; i++) {
        t += U(NOMBRE_SECCION[i]);
        t += "\r\n";
        t += U(AYUDA_SECCION[i]);
        t += "\r\n\r\n";
    }
    t += U("Cambios de esta versión\r\n");
    t += U(TEXTO_CAMBIOS);
    return t;
}

// Abre el manual. Si se pasa una sección, el cursor queda al principio de esa sección, así el lector
// arranca a leer ahí y no en el título. Devuelve al toque: se cierra con F1 o con Cerrar.
void mostrarManual(wxWindow* padre, const std::string& seccion)
{
    olp::anotar("manual: abriendo" + (seccion.empty() ? std::string(" desde la ventana principal")
                                                      : " en la sección " + seccion));
    wxDialog dlg(padre, wxID_ANY, U("Manual de ayuda - Ol Producciones Broadcaster"),
                 wxDefaultPosition, wxSize(760, 560), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* raiz = new wxBoxSizer(wxVERTICAL);
    const wxString texto = textoDelManual();
    auto* vista = new wxTextCtrl(&dlg, wxID_ANY, texto, wxDefaultPosition, wxDefaultSize,
                                 wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
    vista->SetName(U("Manual de ayuda"));
    raiz->Add(vista, 1, wxEXPAND | wxALL, 8);
    auto* cerrar = new wxButton(&dlg, wxID_OK, U("Cerrar"));
    cerrar->SetName(U("Cerrar"));
    raiz->Add(cerrar, 0, wxALIGN_RIGHT | wxALL, 8);
    dlg.SetSizer(raiz);
    // El cursor, al principio de la sección que se pidió.
    long donde = 0;
    if (!seccion.empty()) {
        for (int i = 0; i < NUM_SECCIONES; i++) {
            if (seccion == NOMBRE_SECCION[i]) {
                const wxString marca = wxString("\r\n") + U(NOMBRE_SECCION[i]) + "\r\n";
                const int pos = texto.Find(marca);
                if (pos != wxNOT_FOUND) donde = pos + 2;
                break;
            }
        }
    }
    vista->SetInsertionPoint(donde);
    vista->ShowPosition(donde);
    vista->SetFocus();
    // F1 con el manual abierto lo cierra, y Escape también.
    dlg.Bind(wxEVT_CHAR_HOOK, [&dlg](wxKeyEvent& e) {
        if (e.GetKeyCode() == WXK_F1 || e.GetKeyCode() == WXK_ESCAPE) {
            dlg.EndModal(wxID_OK);
            return;
        }
        e.Skip();
    });
    dlg.ShowModal();
    dlg.Destroy();
    olp::anotar("manual: cerrado");
}

int Limitar(int v, int menor, int mayor) { return v < menor ? menor : (v > mayor ? mayor : v); }

void Fila(wxWindow* padre, wxSizer* s, const wxString& etiqueta, wxWindow* control)
{
    auto* fila = new wxBoxSizer(wxHORIZONTAL);
    auto* l = new wxStaticText(padre, wxID_ANY, etiqueta);
    l->SetName(etiqueta);
    fila->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    fila->Add(control, 1, wxEXPAND);
    s->Add(fila, 0, wxEXPAND | wxBOTTOM, 6);
}

class VentanaConfig : public wxDialog
{
public:
    explicit VentanaConfig(wxWindow* padre, olp::Config conf,
                           std::function<std::vector<olp::InfoEncoder>()> estados,
                           std::function<bool(const std::string&, std::string&)> conectarRetrans,
                           std::function<void()> desconectarRetrans,
                           std::function<std::string()> estadoRetrans,
                           std::function<bool(const olp::Config&)> guardarAhora,
                           int secIni = 0, int subIni = 0)
        : wxDialog(padre, wxID_ANY, U("Configuración - Ol Producciones Broadcaster"),
                   wxDefaultPosition, wxSize(1000, 700), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
          conf_(conf), estados_(std::move(estados)), conectarRetrans_(std::move(conectarRetrans)),
          desconectarRetrans_(std::move(desconectarRetrans)), estadoRetrans_(std::move(estadoRetrans)),
          guardarAhora_(std::move(guardarAhora))
    {
        olp::anotar("configuración: diálogo base creado");
        auto* raiz = new wxBoxSizer(wxVERTICAL);
        // Dos listas en vertical, una al lado de la otra, y el contenido a la derecha con todo el
        // ancho que sobra: así lo pidió Rubén (26 dic, 08:24: "los dos niveles en vertical"). No hay
        // cuaderno de pestañas, así que tampoco hay avisos de cambio de página que puedan volver a
        // armar una sección.
        auto* cuerpo = new wxBoxSizer(wxHORIZONTAL);
        listaSecciones_ = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxSize(210, -1));
        listaSecciones_->SetName(U("Secciones de configuración"));
        for (int i = 0; i < NUM_SECCIONES; i++) listaSecciones_->Append(U(NOMBRE_SECCION[i]));
        cuerpo->Add(listaSecciones_, 0, wxEXPAND | wxALL, 6);
        listaSubs_ = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxSize(230, -1));
        listaSubs_->SetName(U("Subpestañas de la sección"));
        cuerpo->Add(listaSubs_, 0, wxEXPAND | wxALL, 6);
        // El contenido va en una ventana con barra de desplazamiento: si una subpestaña es más alta
        // que la ventana, se corre en vez de cortarse por el borde.
        contenido_ = new wxScrolledWindow(this, wxID_ANY);
        contenido_->SetScrollRate(20, 20);
        contenido_->SetName(U("Contenido de la subpestaña"));
        sizerContenido_ = new wxBoxSizer(wxVERTICAL);
        contenido_->SetSizer(sizerContenido_);
        cuerpo->Add(contenido_, 1, wxEXPAND | wxALL, 6);
        raiz->Add(cuerpo, 1, wxEXPAND);
        olp::anotar("configuración: listas en vertical de secciones y subpestañas armadas");

        auto* pie = new wxBoxSizer(wxHORIZONTAL);
        pie->AddStretchSpacer();
        auto* bOk = new wxButton(this, wxID_OK, "Aceptar");
        bOk->SetName("Aceptar");
        auto* bNo = new wxButton(this, wxID_CANCEL, "Cancelar");
        bNo->SetName("Cancelar");
        pie->Add(bOk, 0, wxALL, 6);
        pie->Add(bNo, 0, wxALL, 6);
        raiz->Add(pie, 0, wxEXPAND);
        SetSizer(raiz);
        olp::anotar("configuración: pie con los botones puesto");

        listaSecciones_->Bind(wxEVT_LISTBOX, &VentanaConfig::AlElegirSeccion, this);
        listaSubs_->Bind(wxEVT_LISTBOX, &VentanaConfig::AlElegirSub, this);
        Bind(wxEVT_CHAR_HOOK, &VentanaConfig::AlPulsar, this);

        olp::anotar("configuración: eventos enganchados, armando la primera sección");
        // Se arma con la copia de los ajustes que entró por parámetro: el motor, los medidores y la
        // lista de dispositivos no se leen ni se tocan acá, y nada se aplica hasta Aceptar.
        olp::anotar("configuración: armando con una copia de los ajustes, el motor no se toca");
        const int secAbre = (secIni >= 0 && secIni < NUM_SECCIONES) ? secIni : 0;
        seccion_ = secAbre;
        listaSecciones_->SetSelection(secAbre);
        LlenarSubs(secAbre);
        ArmarSeccion(secAbre);
        const int subAbre = (subIni >= 0 && subIni < 9) ? subIni : 0;
        if (subAbre < cuantasSub(secAbre)) {
            listaSubs_->SetSelection(subAbre);
            ArmarSub(secAbre, subAbre);
            MostrarSub(secAbre, subAbre);
            avisarSiPendiente(secAbre, subAbre);
        } else {
            MostrarSub(secAbre, 0);
        }
        olp::anotar("configuración: primera sección armada");
        // Que nunca quede más grande que la pantalla: si no entra, se desplaza o se recorta, y un
        // botón cortado por el borde deja a Ana sin poder cerrar.
        const wxRect pantalla = wxGetClientDisplayRect();
        SetSize(wxSize(std::min(1000, pantalla.GetWidth() - 20), std::min(700, pantalla.GetHeight() - 40)));
        CentreOnParent();
        olp::anotar("configuración: centrada, poniendo el foco");
        // El foco arranca en la lista de secciones y no salta al contenido: pedido de Rubén.
        listaSecciones_->SetFocus();
        latido_.SetOwner(this, wxID_HIGHEST + 1);
        Bind(wxEVT_TIMER, &VentanaConfig::AlLatir, this, wxID_HIGHEST + 1);
        latido_.Start(500);
        olp::latir();
        olp::anotar("configuración: ventana lista");
    }

    // Efectos del canal de micrófono: cada uno con su casilla y sólo el número que hace falta.
    void ArmarEfectos(wxPanel* p, wxBoxSizer* s)
    {
        const olp::AjustesEfectos& f = conf_.efectosMic;
        cFxPuerta_ = new wxCheckBox(p, wxID_ANY, "Puerta de ruido");
        cFxPuerta_->SetName("Puerta de ruido");
        cFxPuerta_->SetValue(f.puertaActiva);
        s->Add(cFxPuerta_, 0, wxALL, 6);
        tFxPuertaUmbral_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.puertaUmbralDb));
        tFxPuertaUmbral_->SetName("Umbral de la puerta en decibeles, por ejemplo menos 45");
        Fila(p, s, "Umbral en decibeles", tFxPuertaUmbral_);
        tFxPuertaReduccion_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.puertaReduccionDb));
        tFxPuertaReduccion_->SetName(U("Cuánto baja cuando la puerta está cerrada, en decibeles"));
        Fila(p, s, "Baja cerrada en decibeles", tFxPuertaReduccion_);

        cFxChorus_ = new wxCheckBox(p, wxID_ANY, "Chorus");
        cFxChorus_->SetName("Chorus");
        cFxChorus_->SetValue(f.chorusActivo);
        s->Add(cFxChorus_, 0, wxALL, 6);
        tFxChorusMezcla_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.chorusMezcla * 100));
        tFxChorusMezcla_->SetName("Chorus, mezcla en porcentaje");
        Fila(p, s, "Chorus, mezcla en porcentaje", tFxChorusMezcla_);

        cFxFlanger_ = new wxCheckBox(p, wxID_ANY, "Flanger");
        cFxFlanger_->SetName("Flanger");
        cFxFlanger_->SetValue(f.flangerActivo);
        s->Add(cFxFlanger_, 0, wxALL, 6);
        tFxFlangerMezcla_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.flangerMezcla * 100));
        tFxFlangerMezcla_->SetName("Flanger, mezcla en porcentaje");
        Fila(p, s, "Flanger, mezcla en porcentaje", tFxFlangerMezcla_);

        cFxDelay_ = new wxCheckBox(p, wxID_ANY, "Delay");
        cFxDelay_->SetName("Delay");
        cFxDelay_->SetValue(f.delayActivo);
        s->Add(cFxDelay_, 0, wxALL, 6);
        tFxDelayMezcla_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.delayMezcla * 100));
        tFxDelayMezcla_->SetName("Delay, mezcla en porcentaje");
        Fila(p, s, "Delay, mezcla en porcentaje", tFxDelayMezcla_);
        tFxDelayFeedback_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.delayRealimentacion * 100));
        tFxDelayFeedback_->SetName("Delay, repeticiones en porcentaje");
        Fila(p, s, "Delay, repeticiones en porcentaje", tFxDelayFeedback_);

        cFxReverb_ = new wxCheckBox(p, wxID_ANY, "Reverb");
        cFxReverb_->SetName("Reverb");
        cFxReverb_->SetValue(f.reverbActiva);
        s->Add(cFxReverb_, 0, wxALL, 6);
        tFxReverbMezcla_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.reverbMezcla * 100));
        tFxReverbMezcla_->SetName("Reverb, mezcla en porcentaje");
        Fila(p, s, "Reverb, mezcla en porcentaje", tFxReverbMezcla_);
        tFxReverbDecaimiento_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%.0f", f.reverbDecaimiento * 100));
        tFxReverbDecaimiento_->SetName("Reverb, cola en porcentaje");
        Fila(p, s, "Reverb, cola en porcentaje", tFxReverbDecaimiento_);
    }

    // Lo que se cargó en los controles se pasa a la configuración al aceptar.
    // Pone el foco donde el lector lo anuncia: las pestañas de sección.
    void EnfocarPrimero()
    {
        if (listaSecciones_) { listaSecciones_->SetFocus(); return; }
        wxWindow* primero = GetChildren().GetFirst() ? GetChildren().GetFirst()->GetData() : nullptr;
        if (primero) primero->SetFocus();
    }

    void Recoger()
    {
        if (tKbps_) conf_.recKbps = wxAtoi(tKbps_->GetValue());
        if (tCarpeta_) conf_.recFolder = std::string(tCarpeta_->GetValue().utf8_str());
        if (cHoraPunto_) conf_.hourSpeech = cHoraPunto_->GetValue();
        if (cHoraMedia_) conf_.halfHour = cHoraMedia_->GetValue();
        if (tHoraCarpeta_) conf_.hourFolder = std::string(tHoraCarpeta_->GetValue().utf8_str());
        if (tHoraVolumen_) conf_.hourVolume = Limitar(wxAtoi(tHoraVolumen_->GetValue()), 0, 150);
        if (cTipo_) conf_.stKind = std::string(cTipo_->GetStringSelection().utf8_str());
        if (cIntAuto_) conf_.stAuto = cIntAuto_->GetValue();
        if (tMaxOyentes_) { int v = wxAtoi(tMaxOyentes_->GetValue()); conf_.stMaxOyentes = v < 0 ? 0 : v; }
        if (tServidor_) conf_.stHost = std::string(tServidor_->GetValue().utf8_str());
        if (tPuerto_) conf_.stPort = wxAtoi(tPuerto_->GetValue());
        if (tMonte_) conf_.stMount = std::string(tMonte_->GetValue().utf8_str());
        if (tUsuario_) conf_.stUser = std::string(tUsuario_->GetValue().utf8_str());
        if (tClave_ && !tClave_->GetValue().IsEmpty()) conf_.ponerStPass(std::string(tClave_->GetValue().utf8_str()));
        if (cDuckMic_) conf_.duckMic = cDuckMic_->GetValue();
        if (cDuckJin_) conf_.duckJingle = cDuckJin_->GetValue();
        if (tDuckPct_) { int v = wxAtoi(tDuckPct_->GetValue()); if (v < 0) v = 0; if (v > 100) v = 100; conf_.duckPct = v; }
        if (cDirecto_) conf_.directoUsar = cDirecto_->GetValue();
        if (tDPuerto_) { int v = wxAtoi(tDPuerto_->GetValue()); if (v > 0 && v < 65536) conf_.directoPuerto = v; }
        if (tDUsuario_) conf_.directoUsuario = std::string(tDUsuario_->GetValue().utf8_str());
        if (tDClave_ && !tDClave_->GetValue().IsEmpty()) conf_.ponerDirectoClave(std::string(tDClave_->GetValue().utf8_str()));
        if (tDBitrates_) conf_.directoBitrates = std::string(tDBitrates_->GetValue().utf8_str());
        if (tDCert_) conf_.directoCert = std::string(tDCert_->GetValue().utf8_str());
        if (tDCertClave_) conf_.directoCertClave = std::string(tDCertClave_->GetValue().utf8_str());
        if (cPuente_) conf_.puenteUsar = cPuente_->GetValue();
        if (tPServidor_) conf_.puenteServidor = std::string(tPServidor_->GetValue().utf8_str());
        if (tPPuerto_) { int v = wxAtoi(tPPuerto_->GetValue()); if (v > 0 && v < 65536) conf_.puentePuerto = v; }
        if (tPEstacion_) conf_.puenteEstacion = std::string(tPEstacion_->GetValue().utf8_str());
        if (tPClave_ && !tPClave_->GetValue().IsEmpty()) conf_.ponerPuenteClave(std::string(tPClave_->GetValue().utf8_str()));
        if (tPDestino_) conf_.puenteDestino = std::string(tPDestino_->GetValue().utf8_str());
        if (cFxPuerta_) conf_.efectosMic.puertaActiva = cFxPuerta_->GetValue();
        if (tFxPuertaUmbral_) conf_.efectosMic.puertaUmbralDb = Limitar(wxAtoi(tFxPuertaUmbral_->GetValue()), -90, 0);
        if (tFxPuertaReduccion_) conf_.efectosMic.puertaReduccionDb = Limitar(wxAtoi(tFxPuertaReduccion_->GetValue()), -90, 0);
        if (cFxChorus_) conf_.efectosMic.chorusActivo = cFxChorus_->GetValue();
        if (tFxChorusMezcla_) conf_.efectosMic.chorusMezcla = Limitar(wxAtoi(tFxChorusMezcla_->GetValue()), 0, 100) / 100.0;
        if (cFxFlanger_) conf_.efectosMic.flangerActivo = cFxFlanger_->GetValue();
        if (tFxFlangerMezcla_) conf_.efectosMic.flangerMezcla = Limitar(wxAtoi(tFxFlangerMezcla_->GetValue()), 0, 100) / 100.0;
        if (cFxDelay_) conf_.efectosMic.delayActivo = cFxDelay_->GetValue();
        if (tFxDelayMezcla_) conf_.efectosMic.delayMezcla = Limitar(wxAtoi(tFxDelayMezcla_->GetValue()), 0, 100) / 100.0;
        if (tFxDelayFeedback_) conf_.efectosMic.delayRealimentacion = Limitar(wxAtoi(tFxDelayFeedback_->GetValue()), 0, 90) / 100.0;
        if (cFxReverb_) conf_.efectosMic.reverbActiva = cFxReverb_->GetValue();
        if (tFxReverbMezcla_) conf_.efectosMic.reverbMezcla = Limitar(wxAtoi(tFxReverbMezcla_->GetValue()), 0, 100) / 100.0;
        if (tFxReverbDecaimiento_) conf_.efectosMic.reverbDecaimiento = Limitar(wxAtoi(tFxReverbDecaimiento_->GetValue()), 0, 100) / 100.0;
        if (cMicro_) conf_.micDev[0] = cMicro_->GetSelection() <= 0 ? "" : std::string(cMicro_->GetStringSelection().utf8_str());
        if (cSalida_) conf_.outDev[0] = cSalida_->GetSelection() <= 0 ? "" : std::string(cSalida_->GetStringSelection().utf8_str());
    }
    const olp::Config& config() const { return conf_; }

private:
    olp::Config conf_;
    wxListBox* listaSecciones_ = nullptr;
    wxListBox* listaSubs_ = nullptr;
    wxScrolledWindow* contenido_ = nullptr;
    wxBoxSizer* sizerContenido_ = nullptr;
    wxPanel* pagSub_[NUM_SECCIONES][10] = { { nullptr } };
    bool armada_[NUM_SECCIONES] = { false };
    bool subArmada_[NUM_SECCIONES][10] = { { false } };
    int seccion_ = 0;
    wxTimer latido_;

    wxTextCtrl* tKbps_ = nullptr; wxTextCtrl* tCarpeta_ = nullptr;
    wxCheckBox* cHoraPunto_ = nullptr; wxCheckBox* cHoraMedia_ = nullptr;
    wxTextCtrl* tHoraCarpeta_ = nullptr; wxTextCtrl* tHoraVolumen_ = nullptr;
    wxComboBox* cTipo_ = nullptr; wxTextCtrl* tMaxOyentes_ = nullptr;
    wxCheckBox* cIntAuto_ = nullptr;
    wxTextCtrl* tServidor_ = nullptr; wxTextCtrl* tPuerto_ = nullptr; wxTextCtrl* tMonte_ = nullptr;
    wxTextCtrl* tUsuario_ = nullptr; wxTextCtrl* tClave_ = nullptr;
    wxCheckBox* cDuckMic_ = nullptr; wxCheckBox* cDuckJin_ = nullptr; wxTextCtrl* tDuckPct_ = nullptr;
    wxComboBox* cMicro_ = nullptr; wxComboBox* cSalida_ = nullptr;
    wxCheckBox* cFxPuerta_ = nullptr; wxTextCtrl* tFxPuertaUmbral_ = nullptr; wxTextCtrl* tFxPuertaReduccion_ = nullptr;
    wxCheckBox* cFxChorus_ = nullptr; wxTextCtrl* tFxChorusMezcla_ = nullptr;
    wxCheckBox* cFxFlanger_ = nullptr; wxTextCtrl* tFxFlangerMezcla_ = nullptr;
    wxCheckBox* cFxDelay_ = nullptr; wxTextCtrl* tFxDelayMezcla_ = nullptr; wxTextCtrl* tFxDelayFeedback_ = nullptr;
    wxCheckBox* cFxReverb_ = nullptr; wxTextCtrl* tFxReverbMezcla_ = nullptr; wxTextCtrl* tFxReverbDecaimiento_ = nullptr;
    wxCheckBox* cDirecto_ = nullptr;
    wxTextCtrl* tDPuerto_ = nullptr; wxTextCtrl* tDUsuario_ = nullptr; wxTextCtrl* tDClave_ = nullptr;
    wxTextCtrl* tDBitrates_ = nullptr; wxTextCtrl* tDCert_ = nullptr; wxTextCtrl* tDCertClave_ = nullptr;
    wxCheckBox* cPuente_ = nullptr;
    // La lista de encoders de afuera: la lista, los botones y los datos del que se está editando.
    wxCheckListBox* lEncoders_ = nullptr;
    wxListBox* lRetrans_ = nullptr;
    std::function<bool(const std::string&, std::string&)> conectarRetrans_;
    std::function<void()> desconectarRetrans_;
    std::function<std::string()> estadoRetrans_;
    wxTimer* tRetrans_ = nullptr;
public:
    // El temporizador de la pestaña de retransmisiones es nuestro: si no se corta y se borra al
    // cerrar la ventana, sigue vivo y late contra una ventana que ya no existe, y el programa se
    // cae. Por eso se corta acá, pase lo que pase.
    void CortarTemporizadores() { if (tRetrans_) { tRetrans_->Stop(); } }
    ~VentanaConfig() override
    {
        if (tRetrans_) { tRetrans_->Stop(); delete tRetrans_; tRetrans_ = nullptr; }
    }
    wxStaticText* aEstadoRetrans_ = nullptr;
    wxPanel* formEnc_ = nullptr;
    wxPanel* panelRemoto_ = nullptr;
    wxPanel* panelOyentes_ = nullptr;
    wxTextCtrl* tEncOyentes_ = nullptr;
    std::function<bool(const olp::Config&)> guardarAhora_;
    wxButton* bEncAgregar_ = nullptr; wxButton* bEncEditar_ = nullptr; wxButton* bEncQuitar_ = nullptr;
    wxButton* bEncGuardar_ = nullptr; wxButton* bEncCancelar_ = nullptr;
    wxTextCtrl* tEncNombre_ = nullptr; wxComboBox* cEncEstilo_ = nullptr; wxTextCtrl* tEncServidor_ = nullptr;
    wxTextCtrl* tEncPuerto_ = nullptr; wxTextCtrl* tEncMonte_ = nullptr; wxTextCtrl* tEncUsuario_ = nullptr;
    wxTextCtrl* tEncClave_ = nullptr; wxTextCtrl* tEncKbps_ = nullptr; wxComboBox* cEncCanales_ = nullptr;
    wxCheckBox* cEncAuto_ = nullptr;
    int editando_ = -1;          // -2 alta nueva, -1 nada, 0 o más: índice en la lista
    int tic_ = 0;
    std::function<std::vector<olp::InfoEncoder>()> estados_;

    wxTextCtrl* tPServidor_ = nullptr; wxTextCtrl* tPPuerto_ = nullptr;
    wxTextCtrl* tPEstacion_ = nullptr; wxTextCtrl* tPClave_ = nullptr; wxTextCtrl* tPDestino_ = nullptr;

    // Mientras la Configuración está abierta su propio bucle atiende mensajes, y el de la ventana
    // principal está esperando adentro del modal. Este latido le dice al vigilante que la interfaz
    // está viva: así no confunde una Configuración abierta y sana con un cuelgue, y si de verdad se
    // cuelga acá, los latidos se cortan y el vigilante lo anota con la pila.
    void AlLatir(wxTimerEvent&)
    {
        olp::latir();
        if (++tic_ % 4 == 0) RefrescarEstadosEncoders();   // cada 2 segundos
    }

    void AlPulsar(wxKeyEvent& e)
    {
        if (e.GetKeyCode() == WXK_F1) { mostrarManual(this, std::string(NOMBRE_SECCION[seccion_])); return; }
        e.Skip();
    }
    // Se elige otra sección: se llena la lista de subpestañas, se arma la sección si es la primera
    // vez y se muestra la primera subpestaña. El foco se queda en la lista de secciones.
    void AlElegirSeccion(wxCommandEvent&)
    {
        const int n = listaSecciones_->GetSelection();
        if (n == wxNOT_FOUND || n < 0 || n >= NUM_SECCIONES) return;
        seccion_ = n;
        ArmarSeccion(n);
        LlenarSubs(n);
        MostrarSub(n, 0);
        listaSecciones_->SetFocus();
    }

    // Se elige otra subpestaña: se arma si hace falta y se muestra. El foco se queda en su lista.
    void AlElegirSub(wxCommandEvent&)
    {
        const int j = listaSubs_->GetSelection();
        if (j == wxNOT_FOUND || j < 0) return;
        ArmarSub(seccion_, j);
        MostrarSub(seccion_, j);
        avisarSiPendiente(seccion_, j);
        listaSubs_->SetFocus();
    }

    // La lista de subpestañas se llena con las de la sección elegida. Si la sección no tiene
    // ninguna, la lista queda vacía y el panel de la derecha muestra el aviso de pendiente.
    void LlenarSubs(int sec)
    {
        listaSubs_->Clear();
        const int n = cuantasSub(sec);
        for (int j = 0; j < n; j++) listaSubs_->Append(U(NOMBRE_SUB[sec][j]));
        if (n > 0) listaSubs_->SetSelection(0);
    }

    // Muestra un solo panel: el de la subpestaña elegida. Los demás se ocultan.
    void MostrarSub(int sec, int sub)
    {
        for (int s = 0; s < NUM_SECCIONES; s++)
            for (int j = 0; j < 9; j++)
                if (pagSub_[s][j]) pagSub_[s][j]->Show(s == sec && j == sub);
        if (pagSub_[sec][sub]) {
            pagSub_[sec][sub]->Layout();
            sizerContenido_->Layout();
            contenido_->Layout();
        }
    }

    void ArmarSub(int sec, int sub)
    {
        if (subArmada_[sec][sub] || !pagSub_[sec][sub]) return;
        olp::anotar("configuración: armando subpestaña " + std::to_string(sec) + "/" + std::to_string(sub));
        wxPanel* p = pagSub_[sec][sub];
        auto* s = new wxBoxSizer(wxVERTICAL);
        if (sec == 0 && sub == 0) {
            auto* c = new wxCheckBox(p, wxID_ANY, "Abrir el programa al encender Windows");
            c->SetName("Abrir el programa al encender Windows");
            s->Add(c, 0, wxALL, 6);
            auto* b1 = new wxButton(p, wxID_ANY, "Crear copia de seguridad");
            b1->SetName("Crear copia de seguridad");
            s->Add(b1, 0, wxALL, 6);
            auto* b2 = new wxButton(p, wxID_ANY, "Restaurar copia de seguridad");
            b2->SetName("Restaurar copia de seguridad");
            s->Add(b2, 0, wxALL, 6);
        } else if (sec == 3 && sub == 0) {
            cHoraPunto_ = new wxCheckBox(p, wxID_ANY, "Decir la hora en punto");
            cHoraPunto_->SetName("Decir la hora en punto");
            cHoraPunto_->SetValue(conf_.hourSpeech);
            s->Add(cHoraPunto_, 0, wxALL, 6);
            cHoraMedia_ = new wxCheckBox(p, wxID_ANY, U("Decirla también y media"));
            cHoraMedia_->SetName(U("Decirla también y media"));
            cHoraMedia_->SetValue(conf_.halfHour);
            s->Add(cHoraMedia_, 0, wxALL, 6);
            tHoraCarpeta_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.hourFolder));
            tHoraCarpeta_->SetName("Carpeta de las locuciones horarias");
            Fila(p, s, "Carpeta de las locuciones horarias", tHoraCarpeta_);
            tHoraVolumen_ = new wxTextCtrl(p, wxID_ANY, "100");
            tHoraVolumen_->SetName(U("Volumen de la locución, porcentaje"));
            Fila(p, s, U("Volumen de la locución, porcentaje"), tHoraVolumen_);
            auto* a = new wxStaticText(p, wxID_ANY, U("Los archivos se llaman h09m00.mp3, h09m30.mp3, y así."));
            a->SetName(U("Cómo se llaman los archivos de las locuciones horarias"));
            s->Add(a, 0, wxALL, 6);
        } else if (sec == 3 && sub == 8) {
            // Retransmisiones: otras emisoras que se escuchan por internet y entran al aire.
            // Por ahora se guardan y se editan; el audio en vivo se engancha en el motor.
            auto* a = new wxStaticText(p, wxID_ANY, U("Las retransmisiones por receptores remotos se emiten desde aquí, no desde el Planificador. Acepta Configuración para guardar."));
            a->SetName(U("Qué es una retransmisión"));
            s->Add(a, 0, wxALL, 6);
            auto* aTitulo = new wxStaticText(p, wxID_ANY, U("Retransmisiones configuradas"));
            aTitulo->SetName(U("Retransmisiones configuradas"));
            s->Add(aTitulo, 0, wxLEFT | wxRIGHT, 6);
            lRetrans_ = new wxListBox(p, wxID_ANY, wxDefaultPosition, wxSize(-1, 160), 0, nullptr);
            lRetrans_->SetName(U("Retransmisiones configuradas"));
            s->Add(lRetrans_, 0, wxEXPAND | wxALL, 6);
            auto* fila = new wxBoxSizer(wxHORIZONTAL);
            auto* bAgregar = new wxButton(p, wxID_ANY, "Agregar");
            bAgregar->SetName(U("Agregar una retransmisión"));
            auto* bEditar = new wxButton(p, wxID_ANY, "Editar");
            bEditar->SetName(U("Editar la retransmisión elegida"));
            auto* bQuitar = new wxButton(p, wxID_ANY, "Quitar");
            bQuitar->SetName(U("Quitar la retransmisión elegida"));
            fila->Add(bAgregar, 0, wxALL, 6);
            fila->Add(bEditar, 0, wxALL, 6);
            fila->Add(bQuitar, 0, wxALL, 6);
            s->Add(fila, 0, wxALL, 0);
            auto llenar = [this]() {
                if (!lRetrans_) return;
                lRetrans_->Clear();
                for (size_t i = 0; i < conf_.retransmisiones.size(); i++) {
                    const auto& r = conf_.retransmisiones[i];
                    // Renglón resumen, como el del programa de referencia: nombre, URL y, cuando
                    // haya horarios, los días, la hora y con qué termina.
                    std::string renglon = r.nombre + ".";
                    renglon += r.url.empty() ? std::string(" Sin dirección todavía.") : (" URL: " + r.url + ".");
                    lRetrans_->Append(wxString::FromUTF8(renglon));
                }
            };
            llenar();
            // Arranca la retransmisión elegida. Habla el resultado; ya no hay línea de estado.
            auto ejecutar = [this](size_t i) {
                if (!conectarRetrans_ || i >= conf_.retransmisiones.size()) return;
                const olp::RetransmisionCfg& r = conf_.retransmisiones[i];
                if (r.url.empty()) {
                    olp::hablar(nullptr, L"Esa retransmisión no tiene dirección.");
                    return;
                }
                std::string motivo;
                if (excluidaHoy(r.exclusiones, motivo)) {
                    olp::hablar(nullptr, L"Hoy esta retransmisión está excluida" + (motivo.empty() ? std::wstring(L".") : L": " + olp::widen(motivo)));
                    return;
                }
                std::string error;
                if (conectarRetrans_(r.url, error)) olp::hablar(nullptr, L"Conectando con " + olp::widen(r.nombre) + L".");
                else olp::hablar(nullptr, L"No se pudo conectar: " + olp::widen(error));
            };
            bAgregar->Bind(wxEVT_BUTTON, [this, llenar, ejecutar](wxCommandEvent&) {
                olp::RetransmisionCfg r;
                bool ejecutarAhora = false;
                if (!DialogoRetransmision(this, r, false, &ejecutarAhora)) return;
                conf_.retransmisiones.push_back(r);
                llenar();
                const size_t nuevo = conf_.retransmisiones.size() - 1;
                if (lRetrans_) lRetrans_->SetSelection((int)nuevo);
                if (guardarAhora_ && !guardarAhora_(conf_)) {
                    olp::hablar(nullptr, L"No se pudo guardar la retransmisión. Revisá el registro de arranque para ver el motivo.");
                } else {
                    olp::hablar(nullptr, L"Retransmisión guardada: " + olp::widen(r.nombre));
                }
                if (ejecutarAhora) ejecutar(nuevo);
            });
            bEditar->Bind(wxEVT_BUTTON, [this, llenar, ejecutar](wxCommandEvent&) {
                if (!lRetrans_) return;
                const int i = lRetrans_->GetSelection();
                if (i == wxNOT_FOUND || i < 0 || (size_t)i >= conf_.retransmisiones.size()) {
                    olp::hablar(nullptr, L"Elige primero una retransmisión de la lista y volvé a tocar Editar.");
                    return;
                }
                olp::RetransmisionCfg r = conf_.retransmisiones[i];
                bool ejecutarAhora = false;
                if (!DialogoRetransmision(this, r, true, &ejecutarAhora)) return;
                conf_.retransmisiones[i] = r;
                llenar();
                if (lRetrans_) lRetrans_->SetSelection(i);
                if (guardarAhora_ && !guardarAhora_(conf_)) {
                    olp::hablar(nullptr, L"No se pudo guardar la retransmisión. Revisá el registro de arranque para ver el motivo.");
                } else {
                    olp::hablar(nullptr, L"Retransmisión guardada: " + olp::widen(r.nombre));
                }
                if (ejecutarAhora) ejecutar((size_t)i);
            });
            bQuitar->Bind(wxEVT_BUTTON, [this, llenar](wxCommandEvent&) {
                if (!lRetrans_) return;
                const int i = lRetrans_->GetSelection();
                if (i == wxNOT_FOUND || i < 0 || (size_t)i >= conf_.retransmisiones.size()) {
                    olp::hablar(nullptr, L"Elige primero una retransmisión de la lista.");
                    return;
                }
                const std::string nombre = conf_.retransmisiones[i].nombre;
                conf_.retransmisiones.erase(conf_.retransmisiones.begin() + i);
                llenar();
                if (lRetrans_ && !conf_.retransmisiones.empty())
                    lRetrans_->SetSelection(std::min<int>(i, (int)conf_.retransmisiones.size() - 1));
                olp::hablar(nullptr, L"Retransmisión quitada: " + olp::widen(nombre));
            });
        } else if (sec == 1 && sub == 0) {
            cMicro_ = new wxComboBox(p, wxID_ANY, "(el que elige Windows)");
            cMicro_->SetName(U("Micrófono"));
            cMicro_->Append("(el que elige Windows)");
            {
                int elegido = 0;
                const std::wstring guardado = olp::widen(conf_.micDev[0]);
                for (const auto& n : nombresEntradaAudio()) {
                    cMicro_->Append(wxString(n.c_str()));
                    if (!guardado.empty() && n == guardado) elegido = (int)cMicro_->GetCount() - 1;
                }
                if (!guardado.empty() && elegido == 0) {
                    cMicro_->Append(conf_.micDev[0]);
                    elegido = (int)cMicro_->GetCount() - 1;
                }
                cMicro_->SetSelection(elegido);
            }
            Fila(p, s, U("Micrófono"), cMicro_);
        } else if (sec == 1 && sub == 1) {
            cSalida_ = new wxComboBox(p, wxID_ANY, "(el que elige Windows)");
            cSalida_->SetName("Salida de sonido");
            cSalida_->Append("(el que elige Windows)");
            {
                int elegido = 0;
                const std::wstring guardado = olp::widen(conf_.outDev[0]);
                for (const auto& n : nombresSalidaAudio()) {
                    cSalida_->Append(wxString(n.c_str()));
                    if (!guardado.empty() && n == guardado) elegido = (int)cSalida_->GetCount() - 1;
                }
                if (!guardado.empty() && elegido == 0) {
                    cSalida_->Append(conf_.outDev[0]);
                    elegido = (int)cSalida_->GetCount() - 1;
                }
                cSalida_->SetSelection(elegido);
            }
            Fila(p, s, "Salida de sonido", cSalida_);
        } else if (sec == 1 && sub == 2) {
            cDuckMic_ = new wxCheckBox(p, wxID_ANY, U("Bajar la música cuando alguien habla por el micrófono"));
            cDuckMic_->SetName(U("Bajar la música cuando alguien habla por el micrófono"));
            cDuckMic_->SetValue(conf_.duckMic);
            s->Add(cDuckMic_, 0, wxALL, 6);
            cDuckJin_ = new wxCheckBox(p, wxID_ANY, U("Bajar la música mientras suena un jingle"));
            cDuckJin_->SetName(U("Bajar la música mientras suena un jingle"));
            cDuckJin_->SetValue(conf_.duckJingle);
            s->Add(cDuckJin_, 0, wxALL, 6);
            tDuckPct_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%d", conf_.duckPct));
            tDuckPct_->SetName(U("Nivel de la música con el atenuador activo, porcentaje"));
            Fila(p, s, U("Nivel de la música con el atenuador activo, porcentaje"), tDuckPct_);
        } else if (sec == 1 && sub == 5) {
            tKbps_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%d", conf_.recKbps));
            tKbps_->SetName(U("Calidad de la grabación en kilobits por segundo"));
            Fila(p, s, U("Calidad de la grabación en kilobits por segundo"), tKbps_);
            tCarpeta_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.recFolder));
            tCarpeta_->SetName("Carpeta donde se graba");
            Fila(p, s, "Carpeta donde se graba", tCarpeta_);
        } else if (sec == 2 && sub == 4) {
            cDirecto_ = new wxCheckBox(p, wxID_ANY, "Servir el audio a los receptores");
            cDirecto_->SetName("Servir el audio a los receptores");
            cDirecto_->SetValue(conf_.directoUsar);
            s->Add(cDirecto_, 0, wxALL, 6);
            tDPuerto_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%d", conf_.directoPuerto));
            tDPuerto_->SetName("Puerto del servidor directo");
            Fila(p, s, "Puerto del servidor directo", tDPuerto_);
            tDUsuario_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.directoUsuario));
            tDUsuario_->SetName("Usuario de los receptores");
            Fila(p, s, "Usuario de los receptores", tDUsuario_);
            tDClave_ = new wxTextCtrl(p, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD);
            tDClave_->SetName("Clave de los receptores");
            Fila(p, s, "Clave de los receptores", tDClave_);
            tDBitrates_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.directoBitrates));
            tDBitrates_->SetName("Bitrates que se publican");
            Fila(p, s, "Bitrates que se publican", tDBitrates_);
            tDCert_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.directoCert));
            tDCert_->SetName("Certificado para el TLS");
            Fila(p, s, "Certificado para el TLS", tDCert_);
            tDCertClave_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.directoCertClave));
            tDCertClave_->SetName("Archivo de la clave del certificado");
            Fila(p, s, "Archivo de la clave del certificado", tDCertClave_);
        } else if (sec == 2 && sub == 3) {
            cPuente_ = new wxCheckBox(p, wxID_ANY, "Usar el puente");
            cPuente_->SetName("Usar el puente");
            cPuente_->SetValue(conf_.puenteUsar);
            s->Add(cPuente_, 0, wxALL, 6);
            tPServidor_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.puenteServidor));
            tPServidor_->SetName("Servidor del puente");
            Fila(p, s, "Servidor del puente", tPServidor_);
            tPPuerto_ = new wxTextCtrl(p, wxID_ANY, wxString::Format("%d", conf_.puentePuerto));
            tPPuerto_->SetName("Puerto del puente");
            Fila(p, s, "Puerto del puente", tPPuerto_);
            tPEstacion_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.puenteEstacion));
            tPEstacion_->SetName(U("Nombre de la estación en el puente"));
            Fila(p, s, U("Nombre de la estación en el puente"), tPEstacion_);
            tPClave_ = new wxTextCtrl(p, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD);
            tPClave_->SetName("Clave del puente");
            Fila(p, s, "Clave del puente", tPClave_);
            tPDestino_ = new wxTextCtrl(p, wxID_ANY, wxString::FromUTF8(conf_.puenteDestino));
            tPDestino_->SetName(U("A dónde abrir los canales"));
            Fila(p, s, U("A dónde abrir los canales"), tPDestino_);
        } else if (sec == 2 && sub == 0) {
            lEncoders_ = new wxCheckListBox(p, wxID_ANY, wxDefaultPosition, wxSize(-1, 120), 0,
                                            nullptr, wxHSCROLL);
            lEncoders_->SetName(U("Encoders configurados"));
            s->Add(lEncoders_, 0, wxEXPAND | wxALL, 6);
            LlenarListaEncoders(FilasLista() > 0 ? 0 : -1);
            lEncoders_->Bind(wxEVT_CHECKLISTBOX, &VentanaConfig::AlMarcarEncoder, this);

            auto* filaBotones = new wxWrapSizer(wxHORIZONTAL);
            bEncAgregar_ = new wxButton(p, wxID_ANY, "Agregar encoder");
            bEncAgregar_->SetName("Agregar encoder");
            bEncEditar_ = new wxButton(p, wxID_ANY, U("Editar el encoder elegido"));
            bEncEditar_->SetName(U("Editar el encoder elegido"));
            bEncQuitar_ = new wxButton(p, wxID_ANY, U("Quitar el encoder elegido"));
            bEncQuitar_->SetName(U("Quitar el encoder elegido"));
            filaBotones->Add(bEncAgregar_, 0, wxALL, 4);
            filaBotones->Add(bEncEditar_, 0, wxALL, 4);
            filaBotones->Add(bEncQuitar_, 0, wxALL, 4);
            s->Add(filaBotones, 0, wxALL, 2);
            bEncAgregar_->Bind(wxEVT_BUTTON, &VentanaConfig::AlAgregarEncoder, this);
            bEncEditar_->Bind(wxEVT_BUTTON, &VentanaConfig::AlEditarEncoder, this);
            bEncQuitar_->Bind(wxEVT_BUTTON, &VentanaConfig::AlQuitarEncoder, this);

            // El formulario vive en su propio panel y arranca escondido: la página muestra la
            // lista y los tres botones, y el formulario aparece sólo al agregar o al editar.
            formEnc_ = new wxPanel(p);
            formEnc_->SetName(U("Datos del encoder"));
            auto* sf = new wxBoxSizer(wxVERTICAL);
            tEncNombre_ = new wxTextCtrl(formEnc_, wxID_ANY);
            tEncNombre_->SetName("Nombre del encoder");
            Fila(formEnc_, sf, "Nombre", tEncNombre_);
            cEncEstilo_ = new wxComboBox(formEnc_, wxID_ANY);
            cEncEstilo_->SetName("Tipo de servidor del encoder");
            cEncEstilo_->Append("Icecast");
            cEncEstilo_->Append("Shoutcast");
            cEncEstilo_->Append("Servidor integrado");
            Fila(formEnc_, sf, "Tipo de servidor", cEncEstilo_);
            cEncEstilo_->Bind(wxEVT_COMBOBOX, &VentanaConfig::AlCambiarTipoEncoder, this);
            // Lo que sólo existe cuando el encoder es de un servidor de afuera.
            panelRemoto_ = new wxPanel(formEnc_);
            panelRemoto_->SetName(U("Datos del servidor de afuera"));
            auto* sr = new wxBoxSizer(wxVERTICAL);
            tEncServidor_ = new wxTextCtrl(panelRemoto_, wxID_ANY);
            tEncServidor_->SetName("Servidor del encoder");
            Fila(panelRemoto_, sr, "Servidor", tEncServidor_);
            tEncUsuario_ = new wxTextCtrl(panelRemoto_, wxID_ANY);
            tEncUsuario_->SetName("Usuario del encoder");
            Fila(panelRemoto_, sr, "Usuario", tEncUsuario_);
            tEncClave_ = new wxTextCtrl(panelRemoto_, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD);
            tEncClave_->SetName(U("Contraseña del encoder"));
            Fila(panelRemoto_, sr, U("Contraseña"), tEncClave_);
            panelRemoto_->SetSizer(sr);
            sf->Add(panelRemoto_, 0, wxEXPAND);
            tEncPuerto_ = new wxTextCtrl(formEnc_, wxID_ANY);
            tEncPuerto_->SetName("Puerto del encoder");
            Fila(formEnc_, sf, "Puerto", tEncPuerto_);
            tEncMonte_ = new wxTextCtrl(formEnc_, wxID_ANY);
            tEncMonte_->SetName("Punto de montaje del encoder");
            Fila(formEnc_, sf, "Punto de montaje", tEncMonte_);
            // Lo que sólo existe cuando el encoder es el servidor integrado de esta máquina.
            panelOyentes_ = new wxPanel(formEnc_);
            panelOyentes_->SetName(U("Oyentes del servidor integrado"));
            auto* so = new wxBoxSizer(wxVERTICAL);
            tEncOyentes_ = new wxTextCtrl(panelOyentes_, wxID_ANY);
            tEncOyentes_->SetName("Oyentes a la vez con el servidor integrado");
            Fila(panelOyentes_, so, U("Oyentes a la vez"), tEncOyentes_);
            panelOyentes_->SetSizer(so);
            sf->Add(panelOyentes_, 0, wxEXPAND);
            tEncKbps_ = new wxTextCtrl(formEnc_, wxID_ANY);
            tEncKbps_->SetName(U("Calidad del encoder en kilobits por segundo"));
            Fila(formEnc_, sf, U("Calidad en kbps"), tEncKbps_);
            cEncCanales_ = new wxComboBox(formEnc_, wxID_ANY);
            cEncCanales_->SetName(U("Canales del encoder"));
            cEncCanales_->Append(U("Estéreo"));
            cEncCanales_->Append("Mono");
            Fila(formEnc_, sf, U("Canales"), cEncCanales_);
            cEncAuto_ = new wxCheckBox(formEnc_, wxID_ANY, U("Reconectar solo cuando se corte"));
            cEncAuto_->SetName(U("Reconectar solo cuando se corte"));
            sf->Add(cEncAuto_, 0, wxALL, 6);
            auto* filaGuardar = new wxWrapSizer(wxHORIZONTAL);
            bEncGuardar_ = new wxButton(formEnc_, wxID_ANY, U("Guardar el encoder"));
            bEncGuardar_->SetName(U("Guardar el encoder"));
            bEncCancelar_ = new wxButton(formEnc_, wxID_ANY, U("Cancelar la edición del encoder"));
            bEncCancelar_->SetName(U("Cancelar la edición del encoder"));
            filaGuardar->Add(bEncGuardar_, 0, wxALL, 4);
            filaGuardar->Add(bEncCancelar_, 0, wxALL, 4);
            sf->Add(filaGuardar, 0, wxALL, 2);
            formEnc_->SetSizer(sf);
            s->Add(formEnc_, 0, wxEXPAND);
            bEncGuardar_->Bind(wxEVT_BUTTON, &VentanaConfig::AlGuardarEncoder, this);
            bEncCancelar_->Bind(wxEVT_BUTTON, &VentanaConfig::AlCancelarEncoder, this);
            formEnc_->Hide();
            HabilidadEdicion(false);


        } else {
            auto* l = new wxStaticText(p, wxID_ANY, U("Pendiente: esta subpestaña ya tiene su lugar, pero la función todavía no está en el programa."));
            l->SetName("Pendiente");
            s->Add(l, 0, wxALL, 8);
        }
        p->SetSizer(s);
        p->Layout();
        p->Fit();
        if (contenido_) contenido_->FitInside();
        subArmada_[sec][sub] = true;
    }

    // ---- La lista de encoders ----
    // El renglón se lee como en el programa de él, de una sola vez y en este orden:
    //   [ESTADO] [Autoconectar] Nombre - MP3 128 kbps (Shoutcast v1 host:puerto)
    // El estado va primero, en mayúsculas y entre corchetes; la casilla de la izquierda es la de
    // selección del renglón, y la de autoconectar es aparte, adentro del texto.
    static std::string Mayusculas(std::string t)
    {
        for (char& c : t) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        return t;
    }

    int FilasLista() const { return (int)conf_.encoders.size(); }
    int IndiceDeFila(int fila) const { return fila; }
    int FilaDeIndice(int indice) const { return indice; }

    std::string EstadoDeLaLista(const std::string& id)
    {
        if (estados_) {
            for (const auto& e : estados_()) {
                if (e.id != id) continue;
                if (e.estado == olp::EstadoEncoder::Error)
                    return "CON ERROR: " + (e.detalle.empty() ? std::string("no se pudo conectar") : e.detalle);
                return Mayusculas(e.estadoTexto());
            }
        }
        return "DESCONECTADO";
    }

    std::string TextoFila(int fila)
    {
        if (fila < 0 || fila >= FilasLista()) return std::string();
        const olp::EncoderCfg& c = conf_.encoders[(size_t)fila];
        const bool integrado = c.tipo == "Servidor integrado";
        std::string texto = "[" + EstadoDeLaLista(integrado ? "integrado" : c.id) + "] ";
        if (c.autoConectar) texto += "[Autoconectar] ";
        texto += (c.nombre.empty() ? std::string("Encoder sin nombre") : c.nombre);
        texto += " - MP3 " + std::to_string(c.kbps > 0 ? c.kbps : 128) + " kbps";
        const std::string puerto = std::to_string(c.puerto > 0 ? c.puerto : 8000);
        if (integrado) {
            texto += " (Servidor Integrado :" + puerto;
            texto += (c.monte.empty() ? std::string("/live") : c.monte);
            texto += " | Máx: " + std::to_string(c.max > 0 ? c.max : 0);
            if (c.publico) texto += " | Pública";
            texto += ")";
        } else if (c.estilo == "Shoutcast" || c.estilo == "Shoutcast 1") {
            texto += " (Shoutcast v1 " + (c.host.empty() ? std::string("sin servidor") : c.host) + ":" + puerto + ")";
        } else {
            texto += " (Icecast " + (c.host.empty() ? std::string("sin servidor") : c.host) + ":" + puerto;
            texto += (c.monte.empty() ? std::string("/live") : c.monte);
            if (c.publico) texto += " | Pública";
            texto += ")";
        }
        return texto;
    }

    void LlenarListaEncoders(int filaElegir)
    {
        if (!lEncoders_) return;
        lEncoders_->Clear();
        for (int f = 0; f < FilasLista(); ++f)
            lEncoders_->Append(wxString::FromUTF8(TextoFila(f)));
        const int filas = FilasLista();
        if (filaElegir >= 0 && filaElegir < filas) lEncoders_->SetSelection(filaElegir);
        else if (filas > 0) lEncoders_->SetSelection(filas - 1);
    }

    // El estado cambia solo (se cortó, volvió): se reescribe el renglón sin mover el foco.
    void RefrescarEstadosEncoders()
    {
        if (!lEncoders_ || !lEncoders_->IsShownOnScreen()) return;
        if (editando_ != -1) return;
        for (int f = 0; f < FilasLista() && f < (int)lEncoders_->GetCount(); ++f) {
            const wxString nuevo = wxString::FromUTF8(TextoFila(f));
            if (lEncoders_->GetString((unsigned)f) != nuevo) lEncoders_->SetString((unsigned)f, nuevo);
        }
    }

    // El renglón elegido: el que tiene la casilla marcada y, si no hay ninguno, el seleccionado.
    int Elegido()
    {
        if (!lEncoders_) return -1;
        for (unsigned f = 0; f < lEncoders_->GetCount(); ++f)
            if (lEncoders_->IsChecked(f)) return (int)f;
        return lEncoders_->GetSelection();
    }

    void AlMarcarEncoder(wxCommandEvent&)
    {
        const int f = Elegido();
        if (f >= 0 && lEncoders_) lEncoders_->SetSelection(f);
    }

    // En el formulario, el tipo elegido decide qué datos se piden: los de un servidor de afuera o
    // los del servidor integrado de esta misma máquina.
    void MostrarSegunTipo(int tipo)
    {
        if (panelRemoto_) panelRemoto_->Show(tipo != 2);
        if (panelOyentes_) panelOyentes_->Show(tipo == 2);
        if (formEnc_) {
            formEnc_->Layout();
            if (formEnc_->GetParent()) formEnc_->GetParent()->Layout();
            if (contenido_) contenido_->FitInside();
        }
    }

    void AlCambiarTipoEncoder(wxCommandEvent&)
    {
        MostrarSegunTipo(cEncEstilo_ ? cEncEstilo_->GetSelection() : 0);
    }

    void HabilidadEdicion(bool activa)
    {
        if (formEnc_) {
            formEnc_->Show(activa);
            if (contenido_) {
                contenido_->Layout();
                contenido_->FitInside();
                if (activa && formEnc_->GetParent()) formEnc_->GetParent()->Layout();
            }
        }
        wxWindow* campos[] = { tEncNombre_, cEncEstilo_, tEncServidor_, tEncPuerto_, tEncMonte_,
                               tEncUsuario_, tEncClave_, tEncKbps_, cEncCanales_, cEncAuto_,
                               bEncGuardar_, bEncCancelar_ };
        for (wxWindow* w : campos) if (w) w->Enable(activa);
        if (bEncAgregar_) bEncAgregar_->Enable(!activa);
        if (bEncEditar_) bEncEditar_->Enable(!activa);
        if (bEncQuitar_) bEncQuitar_->Enable(!activa);
        if (lEncoders_) lEncoders_->Enable(!activa);
    }

    void EmpezarEdicion(int indice)
    {
        editando_ = indice;
        HabilidadEdicion(true);
        olp::EncoderCfg c;
        if (indice >= 0 && indice < (int)conf_.encoders.size()) c = conf_.encoders[(size_t)indice];
        else c.nombre = "Encoder " + std::to_string(conf_.encoders.size() + 1);
        tEncNombre_->SetValue(wxString::FromUTF8(c.nombre));
        const bool integrado = c.tipo == "Servidor integrado";
        cEncEstilo_->SetSelection(integrado ? 2 : (c.estilo == "Shoutcast" ? 1 : 0));
        tEncServidor_->SetValue(wxString::FromUTF8(c.host));
        tEncPuerto_->SetValue(wxString::Format("%d", c.puerto > 0 ? c.puerto : 8000));
        tEncMonte_->SetValue(wxString::FromUTF8(c.monte.empty() ? "/live" : c.monte));
        tEncUsuario_->SetValue(wxString::FromUTF8(c.usuario.empty() ? "source" : c.usuario));
        tEncClave_->SetValue("");
        tEncKbps_->SetValue(wxString::Format("%d", c.kbps > 0 ? c.kbps : 128));
        cEncCanales_->SetSelection(c.canales == "Mono" ? 1 : 0);
        cEncAuto_->SetValue(c.autoConectar);
        if (tEncOyentes_) tEncOyentes_->SetValue(wxString::Format("%d", c.max > 0 ? c.max : 100));
        MostrarSegunTipo(cEncEstilo_->GetSelection());
        tEncNombre_->SetFocus();
    }

    void AlAgregarEncoder(wxCommandEvent&) { EmpezarEdicion(-2); }
    void AlEditarEncoder(wxCommandEvent&)
    {
        const int f = Elegido();
        if (f < 0) { olp::hablar(nullptr, L"Primero elegí un encoder de la lista."); return; }
        EmpezarEdicion(IndiceDeFila(f));
    }
    void AlCancelarEncoder(wxCommandEvent&)
    {
        editando_ = -1;
        HabilidadEdicion(false);
        if (lEncoders_) lEncoders_->SetFocus();
    }
    void AlQuitarEncoder(wxCommandEvent&)
    {
        const int f = Elegido();
        if (f < 0) { olp::hablar(nullptr, L"Primero elegí un encoder de la lista."); return; }
        const int i = IndiceDeFila(f);
        if (i < 0 || i >= (int)conf_.encoders.size()) return;
        const std::string nombre = conf_.encoders[(size_t)i].nombre;
        conf_.encoders.erase(conf_.encoders.begin() + i);
        LlenarListaEncoders(f < FilasLista() ? f : FilasLista() - 1);
        if (lEncoders_) lEncoders_->SetFocus();
        olp::hablar(nullptr, L"Quitado: " + olp::widen(nombre));
    }
    void AlGuardarEncoder(wxCommandEvent&)
    {
        if (editando_ == -1) return;
        std::string nombre = std::string(tEncNombre_->GetValue().utf8_str());
        std::string host = std::string(tEncServidor_->GetValue().utf8_str());
        const bool esIntegrado = cEncEstilo_->GetSelection() == 2;
        if (nombre.empty()) nombre = "Encoder " + std::to_string(conf_.encoders.size() + 1);
        if (host.empty() && !esIntegrado) { olp::hablar(nullptr, L"Falta el servidor del encoder."); tEncServidor_->SetFocus(); return; }
        olp::EncoderCfg c;
        if (editando_ >= 0 && editando_ < (int)conf_.encoders.size()) c = conf_.encoders[(size_t)editando_];
        if (c.id.empty()) c.id = "enc-" + std::to_string(conf_.encoders.size() + 1) + "-" +
                                 std::to_string((long)wxGetLocalTime());
        c.nombre = nombre;
        const int tipo = cEncEstilo_->GetSelection();
        c.tipo = tipo == 2 ? "Servidor integrado" : "Icecast";
        c.estilo = tipo == 1 ? "Shoutcast" : "Icecast";
        c.host = tipo == 2 ? std::string() : host;
        const int puerto = wxAtoi(tEncPuerto_->GetValue());
        c.puerto = (puerto > 0 && puerto < 65536) ? puerto : 8000;
        c.monte = std::string(tEncMonte_->GetValue().utf8_str());
        if (c.monte.empty()) c.monte = "/live";
        c.usuario = std::string(tEncUsuario_->GetValue().utf8_str());
        if (c.usuario.empty()) c.usuario = "source";
        if (!tEncClave_->GetValue().IsEmpty()) c.ponerClave(std::string(tEncClave_->GetValue().utf8_str()));
        const int kbps = wxAtoi(tEncKbps_->GetValue());
        c.kbps = (kbps >= 32 && kbps <= 320) ? kbps : 128;
        c.canales = cEncCanales_->GetSelection() == 1 ? "Mono" : "Estéreo";
        if (tipo == 2 && tEncOyentes_) {
            const int oyentes = wxAtoi(tEncOyentes_->GetValue());
            c.max = oyentes > 0 ? oyentes : 100;
        }
        c.autoConectar = cEncAuto_->GetValue();
        if (editando_ >= 0 && editando_ < (int)conf_.encoders.size()) conf_.encoders[(size_t)editando_] = c;
        else conf_.encoders.push_back(c);
        const int quedo = editando_ >= 0 ? editando_ : (int)conf_.encoders.size() - 1;
        editando_ = -1;
        HabilidadEdicion(false);
        LlenarListaEncoders(FilaDeIndice(quedo));
        if (lEncoders_) lEncoders_->SetFocus();
        olp::hablar(nullptr, L"Guardado: " + olp::widen(c.nombre));
    }

    void ArmarSeccion(int sec)
    {
        if (sec < 0 || sec >= NUM_SECCIONES || armada_[sec]) return;
        // Se marca ANTES de armar: si algo de lo que se arma dispara un aviso que vuelve acá, esta
        // sección ya está en curso y no se vuelve a empezar.
        armada_[sec] = true;
        const int n = cuantasSub(sec);
        if (n == 0) {
            auto* p = new wxPanel(contenido_);
            p->SetName(U(NOMBRE_SECCION[sec]));
            auto* s = new wxBoxSizer(wxVERTICAL);
            auto* l = new wxStaticText(p, wxID_ANY,
                                       U("Pendiente: esta sección ya tiene su lugar, pero la función todavía no está en el programa."));
            l->SetName("Pendiente");
            s->Add(l, 0, wxALL, 8);
            p->SetSizer(s);
            pagSub_[sec][0] = p;
            sizerContenido_->Add(p, 1, wxEXPAND);
            p->Hide();
            olp::anotar("configuración: sección sin subpestañas, con aviso de pendiente");
            return;
        }
        for (int j = 0; j < n; j++) {
            auto* p = new wxPanel(contenido_);
            p->SetName(U(NOMBRE_SUB[sec][j]));
            pagSub_[sec][j] = p;
            sizerContenido_->Add(p, 1, wxEXPAND);
            p->Hide();
        }
        olp::anotar("configuración: paneles de las subpestañas agregados, " + std::to_string(n));
        ArmarSub(sec, 0);
        olp::anotar("configuración: sección armada");
    }
};

bool wxListo = false;
std::wstring g_compilacion;

// Avisa en voz alta y en un cartel: si algo falla, Ana se entera en el momento y no queda la duda.
void avisarFallo(HWND duenio, const std::wstring& motivo)
{
    olp::hablar(duenio, motivo);
    MessageBoxW(duenio, motivo.c_str(), L"Ol Producciones Broadcaster", MB_OK | MB_ICONERROR);
}

// Arranca wxWidgets una sola vez, con la línea de comandos real del programa.
bool arrancarWx()
{
    if (wxListo) return true;
    wxApp::SetInstance(new wxApp());
    int argc = 0;
    wchar_t** argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    const bool bien = wxEntryStart(argc, argv);
    if (argv) ::LocalFree(argv);
    if (!bien) return false;
    // Los textos del programa están en UTF-8. Sin esto, wxWidgets los lee con la codificación del
    // sistema y las tildes y las eñes salen como "Ã³" y "Ã±", que es lo que el lector termina
    // deletreando.
    wxConvCurrent = &wxConvUTF8;
    // Desde acá, wxWidgets no puede abrir ningún cartel por su cuenta.
    wxSetAssertHandler(alFallarUnaComprobacionDeWx);
    wxLog::SetActiveTarget(new RegistroWx());
    wxListo = true;
    return true;
}

}  // namespace

// Abre la Configuración en wxWidgets dentro de la app. Devuelve la configuración aceptada, o la
// misma que entró si se canceló.
void configuracionCompilacion(const std::wstring& texto)
{
    g_compilacion = texto;
}

// El manual abierto desde la ventana principal (que es Win32, no wx): arranca en los atajos.
// Historial de cambios: la ficha de cambios sola, en su propia ventana. Va en Ayuda y no se mueve
// de ahí.
void mostrarCambiosWx(void* hwndPadre) {
    olp::anotar("menú: abriendo el historial de cambios");
    if (!arrancarWx()) { avisarFallo((HWND)hwndPadre, L"No se pudo abrir el historial de cambios."); return; }
    wxDialog dlg(nullptr, wxID_ANY, U("Historial de cambios - Ol Producciones Broadcaster"),
                 wxDefaultPosition, wxSize(760, 560), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* raiz = new wxBoxSizer(wxVERTICAL);
    auto* vista = new wxTextCtrl(&dlg, wxID_ANY, U(TEXTO_CAMBIOS), wxDefaultPosition, wxDefaultSize,
                                 wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
    vista->SetName(U("Historial de cambios"));
    raiz->Add(vista, 1, wxEXPAND | wxALL, 8);
    auto* cerrar = new wxButton(&dlg, wxID_OK, U("Cerrar"));
    cerrar->SetName(U("Cerrar"));
    raiz->Add(cerrar, 0, wxALIGN_RIGHT | wxALL, 8);
    dlg.SetSizer(raiz);
    vista->SetInsertionPoint(0);
    dlg.ShowModal();
    olp::anotar("menú: historial de cambios cerrado");
}

void mostrarManualWx(void* hwndPadre, const std::wstring& seccion)
{
    (void)hwndPadre;
    try {
        if (!arrancarWx()) {
            olp::anotar("manual: wxWidgets no arrancó");
            return;
        }
        mostrarManual(nullptr, std::string(seccion.begin(), seccion.end()));
    } catch (...) {
        olp::anotar("manual: falló sin decir por qué");
    }
}

olp::Config abrirConfiguracionWx(void* hwndPadre, olp::Config actual,
                                 std::function<std::vector<olp::InfoEncoder>()> estados,
                                 std::function<bool(const std::string&, std::string&)> conectarRetrans,
                                 std::function<void()> desconectarRetrans,
                                 std::function<std::string()> estadoRetrans,
                                 std::function<bool(const olp::Config&)> guardarAhora,
                                 int secIni, int subIni)
{
    HWND duenio = (HWND)hwndPadre;
    try {
        olp::anotar("configuración: preparando wxWidgets");
        if (!arrancarWx()) {
            olp::anotar("configuración: wxWidgets no arrancó");
            avisarFallo(duenio, L"No se pudo preparar la ventana de Configuración.");
            return actual;
        }
        olp::anotar("configuración: creando la ventana");
        VentanaConfig* dlg = new VentanaConfig(nullptr, actual, std::move(estados),
                                               std::move(conectarRetrans), std::move(desconectarRetrans),
                                               std::move(estadoRetrans), guardarAhora, secIni, subIni);
        olp::anotar("configuración: ventana creada");
        if (!g_compilacion.empty())
            dlg->SetTitle(U("Configuración - Ol Producciones Broadcaster - compilación del ") +
                          wxString(g_compilacion));
        { const wxRect pantalla = wxGetClientDisplayRect();
          dlg->SetSize(0, 0, std::min(1000, pantalla.GetWidth() - 20), std::min(700, pantalla.GetHeight() - 40)); }
        dlg->CentreOnScreen();
        // No se muestra antes del modal: ShowModal ya la muestra, y mostrarla antes deja la ventana
        // en un estado de modalidad a medias que es justo donde se colgaba.
        dlg->Raise();
        ::SetForegroundWindow((HWND)dlg->GetHWND());
        ::BringWindowToTop((HWND)dlg->GetHWND());
        // El foco va a las pestañas: así el lector anuncia la ventana y en qué sección está parado.
        dlg->EnfocarPrimero();
        olp::anotar("configuración: abriendo el modal");
        const int r = dlg->ShowModal();
        dlg->CortarTemporizadores();
        olp::anotar("configuración: el modal se cerró");
        olp::Config salida = actual;
        if (r == wxID_OK) { dlg->Recoger(); salida = dlg->config(); }
        dlg->Destroy();
        olp::anotar("configuración: ventana destruida");
        return salida;
    } catch (const std::exception& e) {
        olp::anotar(std::string("configuración: falló: ") + e.what());
        avisarFallo(duenio, L"La Configuración falló: " + wxString(e.what()).ToStdWstring());
    } catch (...) {
        avisarFallo(duenio, L"La Configuración falló sin decir por qué.");
    }
    return actual;
}
