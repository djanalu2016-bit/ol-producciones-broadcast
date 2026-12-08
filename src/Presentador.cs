using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    // Presentador automático: locutores grabados en carpetas (sin voz sintética).
    // Habla por el canal "Locutor" del motor, bajando la música al porcentaje elegido.
    partial class MainForm
    {
        ListBox lbLoc;
        readonly Dictionary<string, int> presCta = new Dictionary<string, int>(), mensCta = new Dictionary<string, int>(), mensIdx = new Dictionary<string, int>();
        readonly HashSet<string> presHechos = new HashSet<string>();
        readonly Random presAzar = new Random();
        bool fondoOn, fondoBajando; float fondoVol, fondoObjetivo = 0.4f; int fondoPasoSal = 2;

        // ---------- motor ----------
        LocutorCfg LocutorDeTurno()
        {
            if (cfg == null) return null; var ahora = DateTime.Now.TimeOfDay;
            foreach (var l in cfg.Locutores)
            {
                if (l == null || !l.Activo) continue; TimeSpan ini, fin;
                if (!TimeSpan.TryParse(l.HoraInicio, out ini)) ini = new TimeSpan(6, 0, 0);
                if (!TimeSpan.TryParse(l.HoraFin, out fin)) fin = new TimeSpan(12, 0, 0);
                if (fin > ini ? (ahora >= ini && ahora < fin) : (ahora >= ini || ahora < fin)) return l;
            }
            return null;
        }
        List<string> AudiosDe(string carpeta)
        {
            var l = new List<string>(); if (string.IsNullOrEmpty(carpeta) || !Directory.Exists(carpeta)) return l;
            try { foreach (var f in Directory.GetFiles(carpeta)) if (Array.IndexOf(ExtAudio, Path.GetExtension(f).ToLowerInvariant()) >= 0) l.Add(f); } catch { }
            l.Sort(StringComparer.CurrentCultureIgnoreCase); return l;
        }
        string Elegir(string carpeta, string clave, bool azar)
        {
            var l = AudiosDe(carpeta); if (l.Count == 0) return null;
            if (azar) return l[presAzar.Next(l.Count)];
            int i; mensIdx.TryGetValue(clave, out i); mensIdx[clave] = i + 1; return l[i % l.Count];
        }
        void Hablar(string f, int nivel, bool conFondo)
        {
            if (f == null || !File.Exists(f)) return;
            if (!conFondo && fondoOn) fondoBajando = true;
            eng.VozDuck = true; eng.VozLevel = Math.Max(0, Math.Min(100, nivel)) / 100f; eng.Voz.Enqueue(f);
            Aviso("Presentador automático: " + Path.GetFileNameWithoutExtension(f), false);
        }
        void MensajeConFondo(string f, LocutorCfg lo)
        {
            Hablar(f, lo.MensNivel, true);
            var fondos = AudiosDe(lo.MensFondos); if (fondos.Count == 0) return;
            eng.Fondo.Stop(); fondoVol = 0f; eng.Fondo.Volume = 0f; eng.Fondo.Enqueue(fondos[presAzar.Next(fondos.Count)]);
            fondoOn = true; fondoBajando = false; fondoVol = 0f; fondoPasoSal = Math.Max(1, lo.MensFunSal);
        }
        // Al empezar una canción en Principal
        void PresCancion(Deck d)
        {
            if (d != eng.Main || cfg == null || cfg.Locutores.Count == 0) return;
            var lo = LocutorDeTurno(); if (lo == null) return;
            string path = d.CurrentPath; if (string.IsNullOrEmpty(path)) return;
            string name = Path.GetFileNameWithoutExtension(path);
            if (!string.IsNullOrEmpty(lo.PresCarpeta))
            {
                int c; presCta.TryGetValue(lo.Nombre, out c); c++; presCta[lo.Nombre] = c;
                if (lo.PresTodas || (c - 1) % Math.Max(1, lo.PresN) == 0)
                {
                    string f = null; foreach (var a in AudiosDe(lo.PresCarpeta)) if (string.Equals(Path.GetFileNameWithoutExtension(a), name, StringComparison.OrdinalIgnoreCase)) { f = a; break; }
                    if (f != null) Hablar(f, lo.PresNivel, false); // si no hay locución con el nombre de la canción, suena sola
                }
            }
            if (!string.IsNullOrEmpty(lo.MensCarpeta))
            {
                int m; mensCta.TryGetValue(lo.Nombre, out m); m++; mensCta[lo.Nombre] = m;
                if (m % Math.Max(1, lo.MensN) == 0) { string f = Elegir(lo.MensCarpeta, lo.Nombre + "m", lo.MensAzar); if (f != null) MensajeConFondo(f, lo); }
            }
        }
        // Eventos de hora: intro de turno, aviso y vuelta de pausa, despedida. Se llama cada segundo.
        void PresentadorTick()
        {
            if (fondoOn)
            {
                if (fondoBajando || !eng.Voz.Active)
                {
                    fondoBajando = true; fondoVol -= 1f / Math.Max(1, fondoPasoSal);
                    if (fondoVol <= 0.02f) { eng.Fondo.Stop(); eng.Fondo.Volume = 0.4f; fondoOn = false; fondoBajando = false; }
                    else eng.Fondo.Volume = fondoVol;
                }
                else if (fondoVol < fondoObjetivo) { fondoVol = Math.Min(fondoObjetivo, fondoVol + 0.5f); eng.Fondo.Volume = fondoVol; }
            }
            var lo = LocutorDeTurno(); if (lo == null) return; var now = DateTime.Now; if (now.Second > 3) return;
            if (presHechos.Count > 500) presHechos.Clear();
            string dia = now.ToString("yyyyMMdd"), hm = now.ToString("HH:mm");
            string ini = lo.HoraInicio; TimeSpan ts;
            if (hm == ini && presHechos.Add(dia + "intro" + lo.Nombre)) Hablar(Elegir(lo.IntroCarpeta, lo.Nombre + "i", true), lo.IntroNivel, false);
            if (now.Minute == (lo.MinutoPausa + 58) % 60 && presHechos.Add(dia + hm + "pausa" + lo.Nombre))
            {
                Hablar(Elegir(lo.PausaCarpeta, lo.Nombre + "p", true), lo.PausaNivel, false);
                // última pausa del turno: despedida
                if (!TimeSpan.TryParse(lo.HoraFin, out ts)) ts = new TimeSpan(12, 0, 0);
                int hp = lo.MinutoPausa >= 2 ? now.Hour : (now.Hour + 1) % 24;
                var pausa = new DateTime(now.Year, now.Month, now.Day, hp % 24, 0, 0).AddMinutes(lo.MinutoPausa);
                var fin = now.Date + ts;
                if (pausa <= fin && pausa.AddHours(1) > fin) Hablar(Elegir(lo.DespCarpeta, lo.Nombre + "d", true), lo.DespNivel, false);
            }
            if ((now.Minute == 0 || now.Minute == 30) && presHechos.Add(dia + hm + "vuelta" + lo.Nombre)) Hablar(Elegir(lo.VueltaCarpeta, lo.Nombre + "v", true), lo.VueltaNivel, false);
        }

        // ---------- lista de locutores (apartado de Locuciones) ----------
        void RefillLoc()
        {
            if (lbLoc == null) return; int s = lbLoc.SelectedIndex; lbLoc.Items.Clear();
            foreach (var l in cfg.Locutores) lbLoc.Items.Add((l.Activo ? "[ACTIVO] " : "[DESACTIVADO] ") + l.Nombre);
            if (lbLoc.Items.Count > 0) lbLoc.SelectedIndex = Math.Max(0, Math.Min(lbLoc.Items.Count - 1, s < 0 ? 0 : s));
        }
        int LocSel() { return lbLoc == null ? -1 : lbLoc.SelectedIndex; }
        void LocToggle()
        {
            int s = LocSel(); if (s < 0 || s >= cfg.Locutores.Count) return;
            cfg.Locutores[s].Activo = !cfg.Locutores[s].Activo; cfg.Guardar(); RefillLoc(); lbLoc.SelectedIndex = s;
            Aviso(cfg.Locutores[s].Nombre + (cfg.Locutores[s].Activo ? " activado." : " desactivado."), true);
        }
        void LocAdd(IWin32Window owner)
        {
            string nom = Pedir(owner, "Nombre del locutor", "");
            if (string.IsNullOrWhiteSpace(nom)) return;
            var lo = new LocutorCfg { Nombre = nom.Trim() };
            if (!LocutorDlg(owner, lo)) return;
            cfg.Locutores.Add(lo); cfg.Guardar(); RefillLoc(); lbLoc.SelectedIndex = cfg.Locutores.Count - 1;
            Aviso("Locutor añadido: " + lo.Nombre + ".", true);
        }
        void LocEdit(IWin32Window owner)
        {
            int s = LocSel(); if (s < 0 || s >= cfg.Locutores.Count) { Aviso("Elige un locutor de la lista.", true); return; }
            var copia = new System.Web.Script.Serialization.JavaScriptSerializer().Deserialize<LocutorCfg>(new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(cfg.Locutores[s]));
            if (!LocutorDlg(owner, copia)) return;
            cfg.Locutores[s] = copia; cfg.Guardar(); RefillLoc(); lbLoc.SelectedIndex = s;
            Aviso("Locutor guardado: " + copia.Nombre + ".", true);
        }
        void LocDel(IWin32Window owner)
        {
            int s = LocSel(); if (s < 0 || s >= cfg.Locutores.Count) { Aviso("Elige un locutor de la lista.", true); return; }
            string nom = cfg.Locutores[s].Nombre;
            if (MessageBox.Show(owner, "¿Eliminar al locutor " + nom + "? Sus carpetas de grabaciones no se borran.", "Eliminar locutor", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
            cfg.Locutores.RemoveAt(s); cfg.Guardar(); RefillLoc(); Aviso("Locutor eliminado: " + nom + ".", true);
        }

        // ---------- diálogo de edición de un locutor ----------
        bool LocutorDlg(IWin32Window owner, LocutorCfg lo)
        {
            using (var f = Dlg("Locutor: " + (lo.Nombre.Length > 0 ? lo.Nombre : "nuevo"), 880, 620))
            {
                var tc = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Opciones del locutor " + lo.Nombre };
                Func<string, FlowLayoutPanel> pag = nom => { var tp = new TabPage(nom) { AccessibleName = nom }; tc.TabPages.Add(tp); var fl = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; tp.Controls.Add(fl); return fl; };
                Action<Control, string> nota = (pp, t) => pp.Controls.Add(new Label { Text = t, MaximumSize = new Size(680, 0), AutoSize = true, Margin = new Padding(3, 10, 3, 6) });
                Func<Control, string, string, TextBox> dir = (pp, t, val) => { pp.Controls.Add(L(t)); var r = Row(); var tb = new TextBox { Width = 440, Text = val, AccessibleName = t }; r.Controls.Add(tb); r.Controls.Add(B("E&xaminar carpeta", (o, e) => { using (var d = new FolderBrowserDialog()) if (d.ShowDialog(f) == DialogResult.OK) tb.Text = d.SelectedPath; })); pp.Controls.Add(r); return tb; };
                Func<Control, string, int, Desliz> desl = (pp, t, val) => { pp.Controls.Add(L(t)); var n = new Desliz { Minimum = 0, Maximum = 100, SmallChange = 1, LargeChange = 10, TickFrequency = 10, Width = 320, Height = 45, AccessibleName = t, TabStop = true, Value = Math.Max(0, Math.Min(100, val)) }; pp.Controls.Add(n); return n; };
                Func<Control, string, int, int, int, NumericUpDown> num = (pp, t, mn, mx, val) => { pp.Controls.Add(L(t)); var n = new NumericUpDown { Minimum = mn, Maximum = mx, Value = Math.Max(mn, Math.Min(mx, val)), Width = 160, AccessibleName = t }; pp.Controls.Add(n); return n; };
                // Presentación de canciones
                var pg = pag("Presentación de canciones");
                nota(pg, "Al empezar una canción suena la grabación de esta carpeta que tenga el mismo nombre que la canción. Si no hay ninguna, la canción suena sola.");
                var tbPres = dir(pg, "Carpeta de presentaciones de canciones", lo.PresCarpeta);
                pg.Controls.Add(L("Cuándo presentar"));
                var cbPres = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 380, AccessibleName = "Cuándo presentar" }; cbPres.Items.AddRange(new object[] { "Todas las canciones", "Una de cada varias canciones" }); cbPres.SelectedIndex = lo.PresTodas ? 0 : 1; pg.Controls.Add(cbPres);
                var nPresN = num(pg, "Presentar una de cada cuántas canciones", 2, 50, lo.PresN);
                var dPres = desl(pg, "Volumen de la música mientras habla, porcentaje", lo.PresNivel);
                // Horarios
                pg = pag("Horarios");
                nota(pg, "Franja en la que este locutor está al aire, todos los días. Si la hora de fin es menor que la de inicio, la franja cruza la medianoche.");
                TimeSpan tsi, tsf; if (!TimeSpan.TryParse(lo.HoraInicio, out tsi)) tsi = new TimeSpan(6, 0, 0); if (!TimeSpan.TryParse(lo.HoraFin, out tsf)) tsf = new TimeSpan(12, 0, 0);
                var nIniH = num(pg, "Inicio del turno, hora", 0, 23, tsi.Hours); var nIniM = num(pg, "Inicio del turno, minutos", 0, 59, tsi.Minutes);
                var nFinH = num(pg, "Fin del turno, hora", 0, 23, tsf.Hours); var nFinM = num(pg, "Fin del turno, minutos", 0, 59, tsf.Minutes);
                var nPausa = num(pg, "Minuto de la pausa comercial en cada hora", 0, 59, lo.MinutoPausa);
                nota(pg, "El aviso de pausa suena dos minutos antes de ese minuto. La vuelta de la pausa suena en punto y a y media, dentro del turno. La despedida suena en la última pausa antes de terminar el turno.");
                // Mensajes interactivos
                pg = pag("Mensajes interactivos");
                nota(pg, "Mensajes grabados que suenan cada cierto número de canciones. Con carpeta de fondos, el fondo empieza con fundido de entrada y termina con fundido de salida al acabar el mensaje.");
                var tbMens = dir(pg, "Carpeta de mensajes", lo.MensCarpeta);
                var nMensN = num(pg, "Un mensaje cada cuántas canciones", 1, 50, lo.MensN);
                var ckAzar = new CheckBox { Text = "Elegir los mensajes al azar (desmarcado: en orden)", AutoSize = true, Checked = lo.MensAzar, Margin = new Padding(3, 8, 3, 3), AccessibleName = "Elegir los mensajes al azar, desmarcado en orden" }; pg.Controls.Add(ckAzar);
                var tbFondos = dir(pg, "Carpeta de fondos musicales, opcional", lo.MensFondos);
                var nFE = num(pg, "Fundido de entrada del fondo, segundos", 0, 30, lo.MensFunEnt);
                var nFS = num(pg, "Fundido de salida del fondo, segundos", 0, 30, lo.MensFunSal);
                var dMens = desl(pg, "Volumen de la música mientras habla, porcentaje", lo.MensNivel);
                // Intro de turno
                pg = pag("Intro de turno");
                nota(pg, "Suena una grabación de la carpeta, al azar, al empezar la franja horaria del locutor.");
                var tbIntro = dir(pg, "Carpeta de intro de turno", lo.IntroCarpeta);
                var dIntro = desl(pg, "Volumen de la música mientras habla, porcentaje", lo.IntroNivel);
                // Vamos a la pausa comercial
                pg = pag("Vamos a la pausa comercial");
                nota(pg, "Suena una grabación de la carpeta, al azar, dos minutos antes del minuto de pausa configurado en Horarios.");
                var tbPausa = dir(pg, "Carpeta del aviso de pausa comercial", lo.PausaCarpeta);
                var dPausa = desl(pg, "Volumen de la música mientras habla, porcentaje", lo.PausaNivel);
                // Vuelta de la pausa
                pg = pag("Vuelta de la pausa");
                nota(pg, "Suena una grabación de la carpeta, al azar, en punto y a y media, dentro de la franja horaria.");
                var tbVuelta = dir(pg, "Carpeta de vuelta de la pausa", lo.VueltaCarpeta);
                var dVuelta = desl(pg, "Volumen de la música mientras habla, porcentaje", lo.VueltaNivel);
                // Despedida
                pg = pag("Despedida");
                nota(pg, "Suena una grabación de la carpeta, al azar, en la última pausa antes de terminar la franja horaria.");
                var tbDesp = dir(pg, "Carpeta de despedida", lo.DespCarpeta);
                var dDesp = desl(pg, "Volumen de la música mientras habla, porcentaje", lo.DespNivel);
                // Aceptar / Cancelar
                var bot = new Panel { Dock = DockStyle.Bottom, Height = 56 };
                var bAc = new Button { Text = "&Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, Left = 8, Top = 8, AccessibleName = "Aceptar" };
                var bCa = new Button { Text = "&Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, Left = 160, Top = 8, AccessibleName = "Cancelar" };
                bot.Controls.Add(bAc); bot.Controls.Add(bCa); f.AcceptButton = bAc; f.CancelButton = bCa;
                f.Controls.Add(tc); f.Controls.Add(bot); bot.BringToFront();
                if (f.ShowDialog(owner) != DialogResult.OK) return false;
                lo.PresCarpeta = tbPres.Text.Trim(); lo.PresTodas = cbPres.SelectedIndex == 0; lo.PresN = (int)nPresN.Value; lo.PresNivel = (int)dPres.Value;
                lo.HoraInicio = ((int)nIniH.Value).ToString("00") + ":" + ((int)nIniM.Value).ToString("00"); lo.HoraFin = ((int)nFinH.Value).ToString("00") + ":" + ((int)nFinM.Value).ToString("00"); lo.MinutoPausa = (int)nPausa.Value;
                lo.MensCarpeta = tbMens.Text.Trim(); lo.MensN = (int)nMensN.Value; lo.MensAzar = ckAzar.Checked; lo.MensFondos = tbFondos.Text.Trim(); lo.MensFunEnt = (int)nFE.Value; lo.MensFunSal = (int)nFS.Value; lo.MensNivel = (int)dMens.Value;
                lo.IntroCarpeta = tbIntro.Text.Trim(); lo.IntroNivel = (int)dIntro.Value;
                lo.PausaCarpeta = tbPausa.Text.Trim(); lo.PausaNivel = (int)dPausa.Value;
                lo.VueltaCarpeta = tbVuelta.Text.Trim(); lo.VueltaNivel = (int)dVuelta.Value;
                lo.DespCarpeta = tbDesp.Text.Trim(); lo.DespNivel = (int)dDesp.Value;
                return true;
            }
        }
    }
}
