using System.Text;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using NAudio.Wave;

namespace OLProducciones.Broadcast
{
    partial class MainForm
    {
        bool salir; NotifyIcon ni; string finMarca = "";

        // ---------- valores sueltos guardados en ajustes.json ----------
        string G(string k, string d) { string v; return cfg != null && cfg.Opc.TryGetValue(k, out v) ? v : d; }
        int GI(string k, int d) { int v; return int.TryParse(G(k, ""), out v) ? v : d; }
        bool GB(string k, bool d) { string v = G(k, ""); return v.Length == 0 ? d : v == "1"; }
        void S(string k, string v) { cfg.Opc[k] = v; cfg.Guardar(); ApplyOpc(); }

        static float Coef(int ms) { return (float)(1 - Math.Exp(-60.0 / Math.Max(20, ms))); }
        void ApplyOpc()
        {
            if (eng == null) return;
            eng.AutoLevel = GI("duckAutoNivel", 30) / 100f;
            eng.FallM = Coef(GI("duckManBaja", 80)); eng.RiseM = Coef(GI("duckManSube", 150));
            eng.FallA = Coef(GI("duckAutoBaja", 100)); eng.RiseA = Coef(GI("duckAutoSube", 500));
            for (int q = 0; q < 4; q++) { eng.Mics[q].Pre = (float)Math.Pow(10, GI("mic" + (q + 1) + "Pre", 0) / 20.0); eng.Sources.PreLinea[q] = (float)Math.Pow(10, GI("lin" + (q + 1) + "Pre", 0) / 20.0); eng.EncExcl[q] = !GB("mic" + (q + 1) + "Enc", true); eng.EncExcl[4 + q] = !GB("lin" + (q + 1) + "Enc", true); if (q == 0) { eng.EncExcl[8] = !GB("encDel", true); eng.EncExcl[9] = !GB("encRev", true); } var mq = eng.Mics[q]; string P = "mic" + (q + 1); mq.DspOn = GB(P + "Dsp", false); mq.GateOn = GB(P + "GateOn", false); mq.GateThr = -GI(P + "GateThr", 45); mq.GateRel = GI(P + "GateRel", 200);
                mq.DelOn = GB(P + "DelOn", false); mq.AjustarEco(GI(P + "DelMs", 300)); mq.DelFb = GI(P + "DelFb", 30) / 100f; mq.DelMix = GI(P + "DelMix", 30) / 100f; mq.ChoOn = GB(P + "ChoOn", false); mq.ChoDepth = GI(P + "ChoDepth", 50) / 100f; mq.ChoRate = GI(P + "ChoRate", 8) / 10f; mq.ChoMix = GI(P + "ChoMix", 50) / 100f; mq.FlaOn = GB(P + "FlaOn", false); mq.FlaDepth = GI(P + "FlaDepth", 50) / 100f; mq.FlaRate = GI(P + "FlaRate", 3) / 10f; mq.FlaMix = GI(P + "FlaMix", 50) / 100f; mq.RevOn = GB(P + "RevOn", false); mq.RevSize = GI(P + "RevSize", 50) / 100f; mq.RevMix = GI(P + "RevMix", 25) / 100f;
                for (int k = 0; k < 10; k++) eng.Ruta[q, k] = !GB("ruta" + q + "_" + k, true); }
            for (int q = 0; q < 4; q++)
            {
                var fx = eng.Sources.Fx[q]; string P = "lin" + (q + 1); fx.DspOn = GB(P + "Dsp", false); fx.GateOn = GB(P + "GateOn", false); fx.GateThr = -GI(P + "GateThr", 45); fx.GateRel = GI(P + "GateRel", 200);
                fx.DelOn = GB(P + "DelOn", false); fx.AjustarEco(GI(P + "DelMs", 300)); fx.DelFb = GI(P + "DelFb", 30) / 100f; fx.DelMix = GI(P + "DelMix", 30) / 100f; fx.RevOn = GB(P + "RevOn", false); fx.RevSize = GI(P + "RevSize", 50) / 100f; fx.RevMix = GI(P + "RevMix", 25) / 100f;
                fx.ChoOn = GB(P + "ChoOn", false); fx.ChoDepth = GI(P + "ChoDepth", 50) / 100f; fx.ChoRate = GI(P + "ChoRate", 8) / 10f; fx.ChoMix = GI(P + "ChoMix", 50) / 100f; fx.FlaOn = GB(P + "FlaOn", false); fx.FlaDepth = GI(P + "FlaDepth", 50) / 100f; fx.FlaRate = GI(P + "FlaRate", 3) / 10f; fx.FlaMix = GI(P + "FlaMix", 50) / 100f;
            }
            { var pk = PresetsProcesador.Claves; var pv = PresetsProcesador.Valores[0]; var eqg = new double[5]; for (int i = 0; i < 5; i++) eqg[i] = GI(pk[i], pv[i]); eng.Proc.Configurar(eqg, GI("paThr", pv[5]), GI("paRatio", pv[6]), GI("paAtk", pv[7]), GI("paRel", pv[8]), GI("paMk", pv[9]), GI("paCeil", pv[10])); eng.Proc.On = GB("paOn", false); }
            string modo = G("tonosModo", "DTMF"); if (eng.tapD != null) { eng.tapD.On = modo != "MF"; eng.tapM.On = modo != "DTMF"; }
            eng.Dtmf.UmbralAmplitud = GI("tonosUmbral", 20) / 1000.0; eng.Mf.UmbralAmplitud = GI("tonosUmbral", 20) / 1000.0 * 1.5; eng.Dtmf.BloquesParaConfirmar = eng.Mf.BloquesParaConfirmar = GI("tonosBloques", 2); eng.Dtmf.DominanciaMinima = eng.Mf.DominanciaMinima = GI("tonosDom", 20) / 10.0;
            Deck.SilThr = GB("omitirSil", false) ? GI("umbralSil", 50) : -1f;
            Deck.Regla = path => { string dir = Path.GetFileName(Path.GetDirectoryName(path) ?? ""); foreach (var r in G("fundCarp", "").Split(new[] { '\n' }, StringSplitOptions.RemoveEmptyEntries)) { var x = r.Split('|'); double a1, a2, a3; if (x.Length >= 4 && string.Equals(x[0], dir, StringComparison.OrdinalIgnoreCase) && double.TryParse(x[1], out a1) && double.TryParse(x[2], out a2) && double.TryParse(x[3], out a3)) return new[] { a1, a2, a3 }; } return null; };
            Deck.Curve = G("curva", "Lineal") == "Equipotencia" ? 1 : G("curva", "Lineal") == "Logarítmica" ? 2 : 0;
            try { System.Diagnostics.Process.GetCurrentProcess().PriorityClass = GB("prioAlta", false) ? System.Diagnostics.ProcessPriorityClass.AboveNormal : System.Diagnostics.ProcessPriorityClass.Normal; } catch { }
        }
        void IniciarOpc()
        {
            ApplyOpc(); foreach (var c in cfg.Encoders) if (c.Auto) EncStart(c);
            if (GB("iniciarMin", false)) ABandeja();
            if (GB("iniciarLista", false)) eng.Main.PlayOrResume();
        }
        void ABandeja()
        {
            if (ni == null)
            {
                ni = new NotifyIcon { Icon = Icon, Text = "Ol Producciones Broadcast" };
                var cm = new ContextMenuStrip(); cm.Items.Add("Abrir Ol Producciones Broadcast", null, (o, e) => Restaurar()); cm.Items.Add("Salir", null, (o, e) => { salir = true; Close(); });
                ni.ContextMenuStrip = cm; ni.DoubleClick += (o, e) => Restaurar();
            }
            ni.Visible = true; Hide(); Aviso("El programa sigue funcionando en la bandeja del sistema. Haz doble clic en su icono para abrirlo.", true);
        }
        void Restaurar() { Show(); WindowState = FormWindowState.Normal; Activate(); if (ni != null) ni.Visible = false; Aviso("Ventana abierta.", true); }
        protected override void OnResize(EventArgs e) { base.OnResize(e); if (cfg != null && WindowState == FormWindowState.Minimized && GB("minBandeja", false)) ABandeja(); }

        bool Excluido(DateTime t)
        {
            int dow = ((int)t.DayOfWeek + 6) % 7; var m = t.TimeOfDay;
            foreach (var e in G("locExc", "").Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var x = e.Split('|'); TimeSpan a, b; if (x.Length != 3 || x[0].Length != 7 || x[0][dow] != '1' || !TimeSpan.TryParse(x[1], out a) || !TimeSpan.TryParse(x[2], out b)) continue;
                if (a <= b ? (m >= a && m < b) : (m >= a || m < b)) return true;
            }
            return false;
        }
        static string ExcTexto(string e)
        {
            var x = e.Split('|'); string[] dn = { "lun", "mar", "mié", "jue", "vie", "sáb", "dom" }; var d = new List<string>(); for (int i = 0; i < 7 && x.Length == 3; i++) if (x[0].Length == 7 && x[0][i] == '1') d.Add(dn[i]);
            return x.Length == 3 ? string.Join(", ", d) + " de " + x[1] + " a " + x[2] : e;
        }
        void ExclusionesDlg(Form owner)
        {
            var lista = new List<string>(G("locExc", "").Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries));
            using (var f = Dlg("Gestionar exclusiones", 640, 460))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                p.Controls.Add(new Label { Text = "En estos días y horas no se emiten locuciones horarias ni toks.", AutoSize = true });
                var lb = new ListBox { Width = 580, Height = 180, IntegralHeight = false, AccessibleName = "Exclusiones. Insertar añade, Suprimir elimina" }; p.Controls.Add(lb);
                Action fill = () => { int s = lb.SelectedIndex; lb.Items.Clear(); foreach (var e in lista) lb.Items.Add(ExcTexto(e)); if (lb.Items.Count > 0) lb.SelectedIndex = Math.Max(0, Math.Min(s, lb.Items.Count - 1)); S("locExc", string.Join(";", lista)); };
                Action add = () =>
                {
                    using (var g = Dlg("Añadir exclusión", 520, 420))
                    {
                        var q = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, Padding = new Padding(8) }; g.Controls.Add(q);
                        string[] dn = { "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo" }; var cks = new CheckBox[7];
                        for (int i = 0; i < 7; i++) { cks[i] = new CheckBox { Text = dn[i], AutoSize = true, Checked = i < 5, AccessibleName = dn[i] }; q.Controls.Add(cks[i]); }
                        q.Controls.Add(new Label { Text = "Desde la hora (formato 24 horas)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var d = new DateTimePicker { Format = DateTimePickerFormat.Custom, CustomFormat = "HH:mm", ShowUpDown = true, Value = DateTime.Today.AddHours(22), AccessibleName = "Desde la hora" }; q.Controls.Add(d);
                        q.Controls.Add(new Label { Text = "Hasta la hora", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var h = new DateTimePicker { Format = DateTimePickerFormat.Custom, CustomFormat = "HH:mm", ShowUpDown = true, Value = DateTime.Today.AddHours(6), AccessibleName = "Hasta la hora" }; q.Controls.Add(h);
                        var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, AccessibleName = "Cancelar" }; var rw = Row(); rw.Controls.Add(ok); rw.Controls.Add(no); q.Controls.Add(rw); g.AcceptButton = ok; g.CancelButton = no;
                        if (g.ShowDialog(f) == DialogResult.OK) { string m = ""; foreach (var c in cks) m += c.Checked ? "1" : "0"; if (m == "0000000") { Aviso("Elige al menos un día.", true); return; } lista.Add(m + "|" + d.Value.ToString("HH:mm") + "|" + h.Value.ToString("HH:mm")); fill(); lb.SelectedIndex = lista.Count - 1; }
                    }
                };
                Action del = () => { int s = lb.SelectedIndex; if (s >= 0 && MessageBox.Show(f, "¿Eliminar esta exclusión?", "Eliminar exclusión", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes) { lista.RemoveAt(s); fill(); } };
                lb.KeyDown += (o, e) => { if (e.KeyCode == Keys.Insert) { add(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Delete) { del(); e.SuppressKeyPress = true; } };
                var r = Row(); r.Controls.Add(B("&Añadir exclusión", (o, e) => add())); r.Controls.Add(B("&Eliminar exclusión", (o, e) => del())); p.Controls.Add(r);
                var cl = B("&Cerrar", (o, e) => f.Close()); p.Controls.Add(cl); f.CancelButton = cl; fill(); f.Shown += (o, e) => lb.Focus(); f.ShowDialog(owner);
            }
        }
        string lastLoc = "", lastTok = ""; readonly HashSet<string> avisados = new HashSet<string>();
        void HorariasYAvisos()
        {
            if (cfg == null) return; var now = DateTime.Now;
            if (GB("locOn", false) && now.Second <= 3 && !Excluido(now))
            {
                string k = now.ToString("yyyyMMddHHmm");
                if (k != lastLoc)
                {
                    foreach (var s in G("locMin", "0").Split(',')) { int mn; if (int.TryParse(s.Trim(), out mn) && mn == now.Minute) { lastLoc = k; string f = ArchivoHora(now); if (f.Length > 0) { var tk = Toks.Ruta(G("tokHora", "Sin tok")); if (tk != null) eng.Jingle.Enqueue(tk); eng.Jingle.Enqueue(f); } else Aviso("No se encontró la locución de las " + now.ToString("HH:mm") + " en la carpeta de locuciones.", true); } }
                }
            }
            if (now.Second >= 55 && now.Second <= 57 && !Excluido(now.AddSeconds(5)) && ((now.Minute == 29 && GB("tok29", false)) || (now.Minute == 59 && GB("tok59", false))))
            {
                string k = now.ToString("yyyyMMddHHmm"); string f = G("tokFile", ""); if (!File.Exists(f)) { string tn = G("tokHora", "Sin tok"); f = Toks.Ruta(tn == "Sin tok" ? "Cinco pitidos" : tn) ?? ""; } if (k != lastTok && File.Exists(f)) { lastTok = k; eng.Overlay.Stop(); eng.Overlay.Volume = GI("tokVol", 100) / 100f; eng.Overlay.Enqueue(f); }
            }
            bool ev = GB("evOn", false), pub = GB("pubOn", false);
            if (pub)
            {
                int n = Math.Max(1, Math.Min(4, GI("pubN", 1))), pre = GI("pubPMin", 0) * 60 + GI("pubPSeg", 30), iv = GI("pubIMin", 0) * 60 + GI("pubISeg", 30);
                for (int q = 0; q < n; q++)
                {
                    int mm = GI("pubM" + q, new[] { 25, 30, 15, 45 }[q]); var ini = new DateTime(now.Year, now.Month, now.Day, now.Hour, 0, 0).AddMinutes(mm); if (ini <= now) continue;
                    double secs = (ini - now).TotalSeconds; if (secs > pre) continue;
                    string key = ini.ToString("yyyyMMddHHmm") + "|pub" + q; DateTime u;
                    if (ultAv.TryGetValue(key, out u)) { if (iv <= 0 || (now - u).TotalSeconds < iv) continue; }
                    if (ultAv.Count > 500) ultAv.Clear(); ultAv[key] = now;
                    string modo = G("pubModo", "Lector de pantalla"); int r = (int)Math.Round(secs);
                    if (modo != "Pitidos") Aviso("Pauta publicitaria " + (q + 1) + " a las " + ini.ToString("HH:mm") + ", dura " + GI("pubD" + q, 4) + " minutos, empieza en " + (r >= 60 ? (r / 60) + " min " + (r % 60) + " s" : r + " s") + ".", true);
                    if (modo != "Lector de pantalla") Pitido(GI("pubVol", 50));
                }
            }
            if (ev)
            {
                int dow = ((int)now.DayOfWeek + 6) % 7; if (avisados.Count > 500) avisados.Clear();
                for (int i = 0; i < cfg.Events.Count; i++)
                {
                    var x = cfg.Events[i]; TimeSpan ts; if ((x.Days & (1 << dow)) == 0 || !TimeSpan.TryParse(x.Time, out ts)) continue;
                    double secs = (now.Date + ts - now).TotalSeconds; if (secs <= 0) continue;
                    if (secs <= GI("evMin", 0) * 60 + GI("evSeg", 30)) AvisarRep(now, i, secs, "", G("evModo", "Lector de pantalla"));
                }
            }
        }
        readonly Dictionary<string, DateTime> ultAv = new Dictionary<string, DateTime>();
        void AvisarRep(DateTime now, int i, double secs, string msg, string modo)
        {
            string key = now.ToString("yyyyMMdd") + "|" + i + "|ev|" + cfg.Events[i].Time; int iv = GI("evIMin", 0) * 60 + GI("evISeg", 0);
            DateTime u; if (ultAv.TryGetValue(key, out u)) { if (iv <= 0 || (now - u).TotalSeconds < iv) return; }
            if (ultAv.Count > 500) ultAv.Clear(); ultAv[key] = now;
            int r = (int)Math.Round(secs); string t = r >= 60 ? (r / 60) + " min " + (r % 60) + " s" : r + " s";
            if (modo != "Pitidos") Aviso("Próximo evento a las " + cfg.Events[i].Time + ", " + cfg.Events[i].Kind + ", dentro de " + t + ".", true); if (modo != "Lector de pantalla") Pitido(GI("evVol", 50));
        }
        static void Pitido(int vol)
        {
            try
            {
                int sr = 22050, n = sr * 3 / 10; var b = new byte[44 + n * 2]; Action<int, int> w = (o, v) => { b[o] = (byte)v; b[o + 1] = (byte)(v >> 8); };
                Encoding.ASCII.GetBytes("RIFF").CopyTo(b, 0); BitConverter.GetBytes(36 + n * 2).CopyTo(b, 4); Encoding.ASCII.GetBytes("WAVEfmt ").CopyTo(b, 8); BitConverter.GetBytes(16).CopyTo(b, 16); w(20, 1); w(22, 1); BitConverter.GetBytes(sr).CopyTo(b, 24); BitConverter.GetBytes(sr * 2).CopyTo(b, 28); w(32, 2); w(34, 16); Encoding.ASCII.GetBytes("data").CopyTo(b, 36); BitConverter.GetBytes(n * 2).CopyTo(b, 40);
                for (int k = 0; k < n; k++) { double env = Math.Min(1, Math.Min(k, n - k) / 200.0); int v = (int)(Math.Sin(2 * Math.PI * 880 * k / sr) * 32000 * Math.Max(0, Math.Min(100, vol)) / 100.0 * env); w(44 + k * 2, v); }
                new System.Media.SoundPlayer(new MemoryStream(b)).Play();
            }
            catch { }
        }
        string ultPk = ""; DateTime ultPkT = DateTime.MinValue; int satPrev;
        void AvisoPicos()
        {
            float th = (float)Math.Pow(10, double.Parse(G("pkUmb", "-1 dBFS").Split(' ')[0].Replace(',', '.'), System.Globalization.CultureInfo.InvariantCulture) / 20.0); eng.LimTh = th; eng.Limitar = GB("pkLim", false);
            if (!GB("pkAv", false)) { satPrev = eng.Saturados; return; }
            if (eng.Saturados != satPrev && (DateTime.Now - ultPkT).TotalSeconds >= 3) { satPrev = eng.Saturados; ultPkT = DateTime.Now; Aviso("Pico. Nivel por encima del umbral.", true); }
        }
        void Avisar(DateTime now, int i, string t, string msg, string modo)
        {
            string key = now.ToString("yyyyMMdd") + "|" + i + "|" + t + "|" + cfg.Events[i].Time; if (!avisados.Add(key)) return;
            if (modo != "Pitidos") Aviso(msg, true); if (modo != "Lector de pantalla") Pitido(GI("pubVol", GI("evVol", 50)));
        }

        // ---------- aviso de fin de canción ----------
        void AvisoFin()
        {
            if (cfg == null || !GB("finOn", false) || !eng.Main.Active || !eng.Main.Playing) return;
            double left = eng.Main.Length - eng.Main.Position; int lead = GI("finSeg", 5);
            string marca = eng.Main.CurrentPath + "|" + (int)eng.Main.Length;
            if (left > 0 && left <= lead && marca != finMarca)
            {
                finMarca = marca; string modo = G("finModo", "Lector de pantalla");
                if (modo != "Pitidos") Aviso("Faltan " + (int)Math.Ceiling(left) + " segundos para que termine la canción.", true);
                if (modo != "Lector de pantalla") Pitido(GI("finVol", 50));
            }
        }

        // ---------- preescucha ----------
        WaveOutEvent preOut; AudioFileReader preRd;
        void PreStop() { try { if (preOut != null) preOut.Dispose(); if (preRd != null) preRd.Dispose(); } catch { } preOut = null; preRd = null; }
        void Preescuchar(Deck d, ListBox lb)
        {
            if (preOut != null) { PreStop(); Aviso("Preescucha detenida.", true); return; }
            if (!GB("preOn", true)) { Aviso("La preescucha está desactivada en Configuración.", true); return; }
            string dev = G("preDev", ""); int n = -1; for (int i = 0; i < WaveOut.DeviceCount; i++) if (WaveOut.GetCapabilities(i).ProductName == dev) n = i;
            if (dev.Length == 0 || n < 0) { Aviso("Elige primero el dispositivo de preescucha en Configuración, sección Preescucha.", true); return; }
            int s = lb == null ? -1 : lb.SelectedIndex; if (s < 0 || s >= d.Items.Count) { Aviso("Elige una pista en la lista para preescucharla.", true); return; }
            try
            {
                preRd = new AudioFileReader(d.Items[s]) { Volume = GI("preVol", 50) / 100f };
                preOut = new WaveOutEvent { DeviceNumber = n }; preOut.Init(preRd); preOut.PlaybackStopped += (o, e) => { PreStop(); };
                preOut.Play(); Aviso("Preescucha: " + Path.GetFileNameWithoutExtension(d.Items[s]) + ". Pulsa W para detener.", true);
            }
            catch { PreStop(); Aviso("No se pudo preescuchar esa pista.", true); }
        }

        // ---------- constructores de controles ----------
        FlowLayoutPanel Pan(Control host) { var f = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; host.Controls.Add(f); return f; }
        void OChk(Control p, string k, string t, bool d) { var c = new CheckBox { Text = t, AutoSize = true, Checked = GB(k, d), Margin = new Padding(3, 8, 3, 3), AccessibleName = t }; c.CheckedChanged += (o, e) => S(k, c.Checked ? "1" : "0"); p.Controls.Add(c); }
        void ONum(Control p, string k, string t, int min, int max, int d)
        { p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var n = new NumericUpDown { Minimum = min, Maximum = max, Value = Math.Max(min, Math.Min(max, GI(k, d))), Width = 160, AccessibleName = t }; n.ValueChanged += (o, e) => S(k, ((int)n.Value).ToString()); p.Controls.Add(n); }
        void OCmb(Control p, string k, string t, string[] items, string d)
        { p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var c = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 380, AccessibleName = t }; c.Items.AddRange(items); int i = Array.IndexOf(items, G(k, d)); c.SelectedIndex = i < 0 ? 0 : i; c.SelectedIndexChanged += (o, e) => S(k, c.SelectedItem.ToString()); p.Controls.Add(c); }
        void ODir(Control p, string k, string t)
        {
            p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var r = Row(); var tb = new TextBox { Width = 420, Text = G(k, k == "locCarpeta" ? CarpetaLoc() : ""), AccessibleName = t }; tb.Leave += (o, e) => S(k, tb.Text.Trim()); r.Controls.Add(tb);
            r.Controls.Add(B("E&xaminar " + t.ToLower().Replace("&", ""), (o, e) => { using (var d = new FolderBrowserDialog()) if (d.ShowDialog(this) == DialogResult.OK) { tb.Text = d.SelectedPath; S(k, d.SelectedPath); } })); p.Controls.Add(r);
        }
        void OFileSel(Control p, string k, string t)
        {
            p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var r = Row(); var tb = new TextBox { Width = 420, Text = G(k, ""), AccessibleName = t }; tb.Leave += (o, e) => S(k, tb.Text.Trim()); r.Controls.Add(tb);
            r.Controls.Add(B("E&xaminar archivo", (o, e) => { using (var d = new OpenFileDialog { Filter = Filtro }) if (d.ShowDialog(this) == DialogResult.OK) { tb.Text = d.FileName; S(k, d.FileName); } })); p.Controls.Add(r);
        }
        void ONota(Control p, string t) { p.Controls.Add(new Label { Text = t, MaximumSize = new Size(640, 0), AutoSize = true, Margin = new Padding(3, 10, 3, 6) }); }
        // numérico que controla otro control ya existente en las secciones
        void OLink(Control p, string t, NumericUpDown real, decimal min, decimal max, int dec = 0, decimal step = 1)
        { p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var n = new NumericUpDown { Minimum = min, Maximum = max, DecimalPlaces = dec, Increment = step, Value = Math.Max(min, Math.Min(max, real.Value)), Width = 160, AccessibleName = t }; n.ValueChanged += (o, e) => real.Value = n.Value; p.Controls.Add(n); }
        void OLinkChk(Control p, string t, CheckBox real) { var c = new CheckBox { Text = t, AutoSize = true, Checked = real.Checked, Margin = new Padding(3, 8, 3, 3), AccessibleName = t }; c.CheckedChanged += (o, e) => real.Checked = c.Checked; p.Controls.Add(c); }
        void OIr(Control p, Form dlg, string texto, string seccion) { p.Controls.Add(B(texto, (o, e) => { GoTabD(dlg, seccion); })); }
        TabControl Sub(TabPage host, string nombre) { var t = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = nombre }; host.Controls.Add(t); return t; }
        FlowLayoutPanel SubP(TabControl t, string nombre) { var tp = new TabPage(nombre) { AccessibleName = nombre }; t.TabPages.Add(tp); return Pan(tp); }
        TabPage Top(TabControl tc, string nombre) { var tp = new TabPage(nombre) { AccessibleName = nombre }; tc.TabPages.Add(tp); return tp; }
        string[] Dispositivos(bool entrada) { var l = new List<string> { "Sin dispositivo" }; int n = entrada ? WaveIn.DeviceCount : WaveOut.DeviceCount; for (int i = 0; i < n; i++) l.Add(entrada ? WaveIn.GetCapabilities(i).ProductName : WaveOut.GetCapabilities(i).ProductName); return l.ToArray(); }

        // ---------- ventana de ajustes: pestañas por orden alfabético ----------
        void OpenSettings() { OpenSettings(null); }
        void OpenSettings(string selTab)
        {
            using (var dlg = new Form { Text = "Configuración - Ol Producciones Broadcast", AccessibleName = "Configuración", StartPosition = FormStartPosition.CenterParent, Size = new Size(900, 640), Font = Font, KeyPreview = true, ShowInTaskbar = false })
            {
                var tc = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Secciones de configuración" };
                var movidos = new List<Tuple<Control, Control, Control>>();
                Func<string, TabPage> aj = n => tabsX.TabPages.Cast<TabPage>().First(x => x.Text == n);
                Action<TabControl, string, Control[], bool, bool> traer = (st, nom, cs, primero, envolver) =>
                {
                    var np = new TabPage(nom) { AccessibleName = nom, AutoScroll = true }; Control dest = np;
                    if (envolver) { var fl = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true }; np.Controls.Add(fl); dest = fl; }
                    foreach (var c in cs) { movidos.Add(Tuple.Create(c, c.Parent, dest)); dest.Controls.Add(c); }
                    if (primero) st.TabPages.Insert(0, np); else st.TabPages.Add(np);
                };
                string[] modos = { "Lector de pantalla", "Pitidos", "Ambos" };
                // Accesibilidad
                var t = Sub(Top(tc, "Accesibilidad"), "Accesibilidad");
                var p = SubP(t, "Fin de canción"); OChk(p, "finOn", "Activar aviso de fin de canción", false); ONum(p, "finSeg", "Antelación, en segundos", 1, 60, 5); OCmb(p, "finModo", "Modo de aviso", modos, "Lector de pantalla");
                ONum(p, "finVol", "Volumen de pitidos, porcentaje", 0, 100, 50);
                p = SubP(t, "Próximo evento"); OChk(p, "evOn", "Activar aviso del próximo evento programado", false); ONum(p, "evVol", "Volumen de pitidos, porcentaje", 0, 100, 50); ONum(p, "evMin", "Antelación del próximo evento, minutos", 0, 59, 0); ONum(p, "evSeg", "Antelación del próximo evento, segundos", 0, 59, 30); ONum(p, "evIMin", "Intervalo de avisos del próximo evento, minutos", 0, 59, 0); ONum(p, "evISeg", "Intervalo de avisos del próximo evento, segundos (0 avisa una sola vez)", 0, 59, 0); OCmb(p, "evModo", "Modo de aviso", modos, "Lector de pantalla");
                ONota(p, "Avisa antes de cualquier evento de la programación.");
                p = SubP(t, "Pautas publicitarias"); OChk(p, "pubOn", "Activar avisos de pautas publicitarias", false); OCmb(p, "pubModo", "Modo de aviso", modos, "Lector de pantalla"); ONum(p, "pubVol", "Volumen de pitidos, porcentaje", 0, 100, 50);
                ONum(p, "pubN", "Pautas por hora, de 1 a 4", 1, 4, 1); var nCtl = p.Controls[p.Controls.Count - 1] as NumericUpDown; var pubCtl = new List<Control>[4];
                int[] pm = { 25, 30, 15, 45 }, pd = { 5, 4, 4, 4 };
                for (int q = 0; q < 4; q++) { pubCtl[q] = new List<Control>(); int c0 = p.Controls.Count; ONum(p, "pubM" + q, "Minuto de inicio de la pauta " + (q + 1), 0, 59, pm[q]); ONum(p, "pubD" + q, "Duración de la pauta " + (q + 1) + ", minutos", 1, 59, pd[q]); for (int z = c0; z < p.Controls.Count; z++) pubCtl[q].Add(p.Controls[z]); }
                ONum(p, "pubPMin", "Preaviso de pauta, minutos", 0, 59, 0); ONum(p, "pubPSeg", "Preaviso de pauta, segundos", 0, 59, 30); ONum(p, "pubIMin", "Intervalo de avisos de pauta, minutos", 0, 59, 0); ONum(p, "pubISeg", "Intervalo de avisos de pauta, segundos (0 avisa una sola vez)", 0, 59, 30);
                Action pubVis = () => { int n = GI("pubN", 1); for (int q = 0; q < 4; q++) foreach (var cc in pubCtl[q]) cc.Enabled = q < n; };
                if (nCtl != null) nCtl.ValueChanged += (o, e) => pubVis(); pubVis();
                ONota(p, "Los avisos se repiten cada intervalo desde el preaviso hasta que empieza la pauta. Sólo se usan las pautas habilitadas según Pautas por hora.");
                // AutoIntros
                var tIa = Sub(Top(tc, "Intros automáticos"), "Intros automáticos"); p = SubP(tIa, "Activación"); var ai = new CheckBox { Text = "Activar intros automáticos", Checked = cfg.IntrosOn, AutoSize = true, AccessibleName = "Activar intros automáticos" }; ai.CheckedChanged += (o, e) => { cfg.IntrosOn = ai.Checked; cfg.Guardar(); if (introOn != null) introOn.Checked = ai.Checked; }; p.Controls.Add(ai);
                traer(tIa, "Lista de intros", aj("Intros automáticos").Controls.Cast<Control>().ToArray(), false, false);
                // Ducking
                p = Pan(Top(tc, "Ducking")); ONota(p, "Pulsa M para activar o desactivar el atenuador de voz.");
                OLink(p, "Nivel de la música con atenuador activo, porcentaje", duckPct, 0, 100);
                ONum(p, "duckManBaja", "Manual: tiempo de bajada, en milisegundos", 20, 5000, 80); ONum(p, "duckManSube", "Manual: tiempo de subida, en milisegundos", 20, 5000, 150);
                OLinkChk(p, "Activar atenuación automática por voz", voiceChk); OLink(p, "Automática: umbral de voz, en dBFS", voiceDb, -80, 0);
                ONum(p, "duckAutoNivel", "Automática: nivel de la música, porcentaje", 0, 100, 30); ONum(p, "duckAutoBaja", "Automática: tiempo de bajada, en milisegundos", 20, 5000, 100); ONum(p, "duckAutoSube", "Automática: tiempo de subida, en milisegundos", 20, 5000, 500);
                ONota(p, "Detectar voz por micrófono o línea: por ahora el atenuador escucha los micrófonos abiertos y las entradas remotas que tengan marcada la opción de bajar la música.");
                // Encoders
                EncodersTab(Top(tc, "Encoders"), dlg);
                // Fundidos
                t = Sub(Top(tc, "Fundidos"), "Fundidos"); p = SubP(t, "Reproductor principal");
                OLink(p, "Fundido de entrada, en segundos", mainFi, 0, 20, 1, 0.5m); OLink(p, "Fundido de salida, en segundos", mainFo, 0, 20, 1, 0.5m); OLink(p, "Solapamiento, en segundos", mainOv, 0, 20, 1, 0.5m);
                OCmb(p, "curva", "Tipo de curva de fundido", new[] { "Lineal", "Equipotencia", "Logarítmica" }, "Lineal");
                OChk(p, "omitirSil", "Omitir silencios al principio y al final de las pistas", false); ONum(p, "umbralSil", "Umbral de silencio, en dBFS negativos", 20, 90, 50);
                ONota(p, "Los fundidos cruzados (solapamiento mayor que 0) usan siempre curva de equipotencia, para que el volumen no se hunda ni suba en el cruce; la curva elegida aquí vale para los fundidos de entrada y de salida sin solapamiento.");
                ONota(p, "Omitir silencios recorta el silencio del principio y del final de cada pista, buscando en los primeros y últimos 30 segundos. Los fundidos por carpeta valen por el nombre de la carpeta de la pista. El Auxiliar tiene sus fundidos en su sección.");
                p.Controls.Add(B("Fundidos personalizados por &carpetas", (o, e) => FundidosCarpetas(dlg)));
                // Grabador
                t = Sub(Top(tc, "Grabación"), "Grabación"); p = SubP(t, "Archivo y formato");
                p.Controls.Add(new Label { Text = "Carpeta de grabación", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var rf = Row(); var tf = new TextBox { Width = 420, Text = recFolder.Text, AccessibleName = "Carpeta de grabación" }; tf.TextChanged += (o, e) => recFolder.Text = tf.Text; rf.Controls.Add(tf);
                rf.Controls.Add(B("E&xaminar carpeta", (o, e) => { using (var d = new FolderBrowserDialog()) if (d.ShowDialog(dlg) == DialogResult.OK) tf.Text = d.SelectedPath; })); p.Controls.Add(rf);
                p.Controls.Add(new Label { Text = "Formato de grabación", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var cf = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Formato de grabación" }; foreach (var x in recFmt.Items) cf.Items.Add(x); cf.SelectedIndex = Math.Max(0, recFmt.SelectedIndex); cf.SelectedIndexChanged += (o, e) => recFmt.SelectedIndex = cf.SelectedIndex; p.Controls.Add(cf);
                p.Controls.Add(new Label { Text = "Calidad en kilobits por segundo (WAV y FLAC no la usan)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var cq = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Calidad de grabación en kilobits por segundo" }; foreach (var x in recCal.Items) cq.Items.Add(x); cq.SelectedIndex = Math.Max(0, recCal.SelectedIndex); cq.SelectedIndexChanged += (o, e) => recCal.SelectedIndex = cq.SelectedIndex; p.Controls.Add(cq);
                OLinkChk(p, "Grabar con o sin procesamiento", recProc); ONota(p, "Marcada: la grabación sale igual que en la salida principal, con el volumen general y los limitadores. Desmarcada: sale la mezcla limpia, sin volumen general ni limitadores; si pasa de 0 dBFS se corta.");
                p = SubP(t, "División de archivos"); OLinkChk(p, "Dividir la grabación en archivos", recDiv); OLink(p, "Minutos de cada archivo, de 1 a 600", recSplit, 1, 600);
                // Líneas de entrada
                t = Sub(Top(tc, "Entradas remotas"), "Entradas remotas"); traer(t, "Fuentes y retransmisión", aj("Entradas remotas").Controls.Cast<Control>().ToArray(), true, false);
                p = SubP(t, "Tonos DTMF");
                ONota(p, "Los tonos DTMF son las teclas de teléfono. Cuando una tecla llega por una entrada remota, suena el jingle asignado a esa tecla.");
                OCmb(p, "tonosModo", "Qué tonos detectar", new[] { "DTMF", "MF", "DTMF y MF" }, "DTMF");
                ONum(p, "tonosUmbral", "Sensibilidad: nivel mínimo del tono, en milésimas (menos es más sensible)", 5, 300, 20);
                ONum(p, "tonosBloques", "Bloques seguidos para confirmar una tecla (cada bloque son 25 milisegundos)", 1, 10, 2);
                ONum(p, "tonosDom", "Dominancia mínima, en décimas (más alto rechaza más voz y ruido)", 10, 100, 20);
                foreach (var c0 in tonosCtl) { movidos.Add(Tuple.Create(c0, c0.Parent, (Control)p)); p.Controls.Add(c0); }
                for (int q = 1; q <= 4; q++) { p = SubP(t, "Línea " + q); ONota(p, "Línea de entrada " + q + ", Control más Mayúsculas más " + (q + 4) + "."); ONum(p, "lin" + q + "Pre", "Preamplificación, en dB", -20, 40, 0); OChk(p, "lin" + q + "Dsp", "Aplicar procesador de canal (compuerta, delay, reverb, coro y flanger)", false); OChk(p, "lin" + q + "Enc", "Enviar línea " + q + " a los encoders", true);
                    int ll = q; p.Controls.Add(B("Ajustar &compuerta de la línea " + q, (o, e) => EfectoDlg(dlg, "Compuerta de la línea " + ll, "lin" + ll + "Gate", 0))); p.Controls.Add(B("Ajustar &delay de la línea " + q, (o, e) => EfectoDlg(dlg, "Delay de la línea " + ll, "lin" + ll + "Del", 1))); p.Controls.Add(B("Ajustar &reverb de la línea " + q, (o, e) => EfectoDlg(dlg, "Reverb de la línea " + ll, "lin" + ll + "Rev", 2)));
                    p.Controls.Add(B("Ajustar c&oro de la línea " + q, (o, e) => EfectoDlg(dlg, "Coro de la línea " + ll, "lin" + ll + "Cho", 3))); p.Controls.Add(B("Ajustar &flanger de la línea " + q, (o, e) => EfectoDlg(dlg, "Flanger de la línea " + ll, "lin" + ll + "Fla", 4)));
                    p.Controls.Add(B("Configurar detector &DTMF y MF", (o, e) => TonosDlg(dlg))); }
                // Locuciones horarias
                p = Pan(Top(tc, "Locuciones horarias")); ODir(p, "locCarpeta", "Carpeta de locuciones (hXXmYY.mp3)"); OChk(p, "locOn", "Activar locuciones horarias automáticas", false);
                OCmb(p, "tokHora", "Tok horario antes de la locución", Toks.Nombres, "Sin tok"); OCmb(p, "locFmt", "Formato de locución horaria", new[] { "24 horas", "12 horas" }, "24 horas");
                p.Controls.Add(new Label { Text = "Minutos de las locuciones automáticas, separados por comas (por ejemplo 0,30)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var tmn = new TextBox { Width = 200, Text = G("locMin", "0"), AccessibleName = "Minutos de las locuciones automáticas" }; tmn.Leave += (o, e) => S("locMin", tmn.Text.Trim()); p.Controls.Add(tmn);
                OChk(p, "tok29", "Emitir toks a los 29:55", false); OChk(p, "tok59", "Emitir toks a los 59:55", false); OFileSel(p, "tokFile", "Archivo de toks horarios"); ONum(p, "tokVol", "Volumen de toks, porcentaje", 0, 150, 100);
                p.Controls.Add(B("&Gestionar exclusiones", (o, e) => ExclusionesDlg(dlg)));
                p.Controls.Add(B("&Probar la locución de la hora actual", (o, e) => SpeakTime()));
                ONota(p, "Puedes usar tus propias locuciones: elige tu carpeta y pon en ella un audio por cada hora y minuto, llamado hHHmMM, por ejemplo h07m30 para las 7:30, en mp3, wav, m4a, aac, wma o flac. Si no cambias la carpeta, se usan las voces que trae el programa. La tecla H dice la hora con estas mismas locuciones y el mismo formato de 12 o 24 horas; si no hay archivo para esa hora, la dice el lector de pantalla.");
                ONota(p, "La locución de las 14:30, por ejemplo, es el archivo h14m30.mp3 de la carpeta. Con formato de 12 horas, las 14:30 usan h02m30.mp3. Suena por el canal de jingles, por encima de la música.");
                // Micrófonos
                t = Sub(Top(tc, "Micrófonos"), "Micrófonos"); traer(t, "Abrir y cerrar", new Control[] { ctlMicLin }, true, true); traer(t, "Dispositivos", aj("Micrófonos").Controls.Cast<Control>().ToArray(), true, false);
                for (int q = 1; q <= 4; q++) { p = SubP(t, "Micrófono " + q); ONum(p, "mic" + q + "Pre", "Preamplificación, en dB", -20, 40, 0); OChk(p, "mic" + q + "Dsp", "Aplicar procesador de canal (compuerta, delay, reverb, coro y flanger)", false); OChk(p, "mic" + q + "Enc", "Enviar micrófono " + q + " a los encoders", true);
                    int qq = q; p.Controls.Add(B("Ajustar &compuerta del micrófono " + q, (o, e) => EfectoDlg(dlg, "Compuerta del micrófono " + qq, "mic" + qq + "Gate", 0))); p.Controls.Add(B("Ajustar &delay del micrófono " + q, (o, e) => EfectoDlg(dlg, "Delay del micrófono " + qq, "mic" + qq + "Del", 1))); p.Controls.Add(B("Ajustar &reverb del micrófono " + q, (o, e) => EfectoDlg(dlg, "Reverb del micrófono " + qq, "mic" + qq + "Rev", 2)));
                    p.Controls.Add(B("Ajustar c&oro del micrófono " + q, (o, e) => EfectoDlg(dlg, "Coro del micrófono " + qq, "mic" + qq + "Cho", 3))); p.Controls.Add(B("Ajustar &flanger del micrófono " + q, (o, e) => EfectoDlg(dlg, "Flanger del micrófono " + qq, "mic" + qq + "Fla", 4))); }
                // Preescucha
                var tPl = Sub(Top(tc, "Picos"), "Picos"); p = SubP(tPl, "Monitor de picos"); ONota(p, "Vigila el nivel de la mezcla principal. Los picos se leen con tu lector de pantalla y puedes activar una protección que baja el nivel para que no pase del umbral.");
                OChk(p, "pkAv", "Avisar de picos con el lector de pantalla", false);
                OCmb(p, "pkUmb", "Umbral de aviso", new[] { "-6 dBFS", "-3 dBFS", "-2 dBFS", "-1 dBFS", "-0,5 dBFS" }, "-1 dBFS");
                OChk(p, "pkLim", "Protección automática: limitar la salida al umbral", false);
                Func<string, TextBox> ro = nm => { p.Controls.Add(new Label { Text = nm, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var tb = new TextBox { ReadOnly = true, Width = 360, AccessibleName = nm }; p.Controls.Add(tb); return tb; };
                var tIn = ro("Pico de entrada"); var tOut = ro("Pico de salida"); var tMx = ro("Pico máximo de salida"); var tSa = ro("Bloques saturados");
                Func<float, string> dbs = x => x < 0.0001f ? "Silencio" : (20 * Math.Log10(x)).ToString("0.0") + " dBFS";
                var rr = Row(); rr.Controls.Add(B("&Restablecer picos", (o, e) => { eng.ResetPicos(); Aviso("Picos restablecidos.", true); })); rr.Controls.Add(B("&Consultar niveles", (o, e) => Aviso("Entrada " + dbs(eng.PkIn) + ". Salida " + dbs(eng.PkOut) + ". Máximo " + dbs(eng.PkMax) + ". Bloques saturados " + eng.Saturados + ".", true))); p.Controls.Add(rr);
                var pkT = new System.Windows.Forms.Timer { Interval = 300 }; pkT.Tick += (o, e) => { if (tIn.IsDisposed) { pkT.Stop(); return; } tIn.Text = dbs(eng.PkIn); tOut.Text = dbs(eng.PkOut); tMx.Text = dbs(eng.PkMax); tSa.Text = eng.Saturados.ToString(); }; pkT.Start();
                p = SubP(tPl, "Picos de encoders"); ONota(p, "Nivel de lo que se envía a cada encoder, después de su volumen y de elegir si lleva el procesado de emisión.");
                p.Controls.Add(new Label { Text = "Encoder", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var cE = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 400, AccessibleName = "Encoder" }; foreach (var c in cfg.Encoders) cE.Items.Add(c.Nombre); if (cE.Items.Count > 0) cE.SelectedIndex = 0; p.Controls.Add(cE);
                Func<string, TextBox> ro2 = nm => { p.Controls.Add(new Label { Text = nm, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var tb = new TextBox { ReadOnly = true, Width = 360, AccessibleName = nm }; p.Controls.Add(tb); return tb; };
                var eR = ro2("Ruta de audio"); var eP = ro2("Pico PCM antes de codificar"); var eM = ro2("Pico máximo enviado"); var eS = ro2("Bloques saturados");
                Func<float, string> db2 = x => x < 0.0001f ? "Silencio" : (20 * Math.Log10(x)).ToString("0.0") + " dBFS";
                Func<Enc> eSel = () => cE.SelectedIndex >= 0 && cE.SelectedIndex < cfg.Encoders.Count ? eng.EncGet(cfg.Encoders[cE.SelectedIndex].Id) : null;
                var r2 = Row(); r2.Controls.Add(B("&Restablecer picos del encoder", (o, e) => { var x = eSel(); if (x != null) { x.PkMax = 0; x.Sat = 0; } Aviso("Picos del encoder restablecidos.", true); })); r2.Controls.Add(B("&Consultar niveles del encoder", (o, e) => { var x = eSel(); Aviso(x == null ? "Ese encoder no ha emitido todavía." : "Pico " + db2(x.Pk) + ". Máximo " + db2(x.PkMax) + ". Bloques saturados " + x.Sat + ".", true); })); p.Controls.Add(r2);
                var pk2 = new System.Windows.Forms.Timer { Interval = 300 }; pk2.Tick += (o, e) => { if (eR.IsDisposed) { pk2.Stop(); return; } var x = eSel(); eR.Text = cE.SelectedIndex >= 0 ? (cfg.Encoders[cE.SelectedIndex].Dsp ? "Procesada" : "Mezcla completa") : ""; eP.Text = x == null ? "Sin señal activa" : db2(x.Pk); eM.Text = x == null ? "Silencio" : db2(x.PkMax); eS.Text = x == null ? "0" : x.Sat.ToString(); }; pk2.Start();
                p = Pan(Top(tc, "Preescucha")); OChk(p, "preOn", "Activar dispositivo de preescucha", true); OCmb(p, "preDev", "Dispositivo de preescucha", Dispositivos(false), "Sin dispositivo"); ONum(p, "preVol", "Volumen de preescucha, porcentaje", 0, 100, 50);
                p = Pan(Top(tc, "Procesador de audio")); ONota(p, "Procesador propio de la mezcla de salida: ecualizador de cinco bandas, compresor y limitador final. Solo afecta a lo que lleva procesamiento: la salida de audio y, si lo has marcado, la emisión y la grabación con procesamiento. Está apagado por defecto.");
                OChk(p, "paOn", "Activar el procesador de audio", false);
                var paN = new Dictionary<string, NumericUpDown>(); bool paBusy = false;
                Action<string, string, int, int> pn = (k, t2, mn, mx) => { var pv0 = PresetsProcesador.Valores[0]; int d0 = pv0[Array.IndexOf(PresetsProcesador.Claves, k)]; p.Controls.Add(new Label { Text = t2, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var n = new NumericUpDown { Minimum = mn, Maximum = mx, Value = Math.Max(mn, Math.Min(mx, GI(k, d0))), Width = 160, AccessibleName = t2 }; n.ValueChanged += (o, e) => { if (paBusy) return; S(k, ((int)n.Value).ToString()); }; p.Controls.Add(n); paN[k] = n; };
                p.Controls.Add(new Label { Text = "Preset", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var paC = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 380, AccessibleName = "Preset" }; paC.Items.AddRange(PresetsProcesador.Nombres); int pi0 = Array.IndexOf(PresetsProcesador.Nombres, G("paPreset", PresetsProcesador.Nombres[0])); paC.SelectedIndex = pi0 < 0 ? 0 : pi0; p.Controls.Add(paC);
                p.Controls.Add(B("&Aplicar el preset elegido", (o, e) => { int ix = paC.SelectedIndex; var v = PresetsProcesador.Valores[ix]; paBusy = true; for (int i = 0; i < v.Length; i++) { var n = paN[PresetsProcesador.Claves[i]]; n.Value = Math.Max(n.Minimum, Math.Min(n.Maximum, v[i])); cfg.Opc[PresetsProcesador.Claves[i]] = v[i].ToString(); } paBusy = false; S("paPreset", PresetsProcesador.Nombres[ix]); Aviso("Preset aplicado: " + PresetsProcesador.Nombres[ix] + ".", true); }));
                ONota(p, "Ecualizador. Cada banda sube o baja entre menos 12 y 12 decibelios.");
                for (int i = 0; i < 5; i++) pn("paEq" + i, "Ecualizador, " + ProcesadorAudio.NombresBandas[i] + ", en dB", -12, 12);
                ONota(p, "Compresor.");
                pn("paThr", "Compresor, umbral, en dB", -40, 0); pn("paRatio", "Compresor, relación, a 1", 1, 20); pn("paAtk", "Compresor, ataque, en milisegundos", 1, 200); pn("paRel", "Compresor, liberación, en milisegundos", 10, 2000); pn("paMk", "Compresor, ganancia de salida, en dB", 0, 18);
                ONota(p, "Limitador final.");
                pn("paCeil", "Limitador, techo, en dB", -12, 0);
                p.Controls.Add(B("&Consultar reducción actual", (o, e) => Aviso("Compresor: " + eng.Proc.GrComp.ToString("0.0") + " dB de reducción, máximo " + eng.Proc.MaxGrComp.ToString("0.0") + ". Limitador: " + eng.Proc.GrLim.ToString("0.0") + " dB, máximo " + eng.Proc.MaxGrLim.ToString("0.0") + ". Procesador " + (eng.Proc.On ? "activado." : "desactivado."), true)));
                p.Controls.Add(B("&Restablecer máximos", (o, e) => { eng.Proc.ResetMax(); Aviso("Máximos restablecidos.", true); }));
                ONota(p, "Con una pista elegida en la lista de Principal o Auxiliar, pulsa W para preescucharla por este dispositivo, y W otra vez para detener.");
                // Sistema
                t = Sub(Top(tc, "Salidas de audio"), "Salidas de audio");
                { var dp = new TabPage("Dispositivos") { AccessibleName = "Dispositivos" }; t.TabPages.Add(dp); var st = Sub(dp, "Salidas");
                  var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, FlowDirection = FlowDirection.LeftToRight, WrapContents = true }; dp.Controls.Add(top);
                  top.Controls.Add(new Label { Text = "Volumen general de la emisión, de 0 a 100", AutoSize = true, Margin = new Padding(3, 8, 3, 3) }); movidos.Add(Tuple.Create((Control)master, master.Parent, (Control)top)); top.Controls.Add(master);
                  top.Controls.Add(B("&Actualizar dispositivos", (o, e) => ActualizarDispositivos()));
                  string[] nsal = { "Master 1", "Master 2", "Monitor 1", "Monitor 2" };
                  for (int q = 0; q < 4; q++) traer(st, nsal[q], new Control[] { outOn[q], new Label { Text = "Dispositivo", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }, outDev[q], new Label { Text = "Volumen (%)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }, outVol[q], outMute[q] }, false, true); }
                var rtp = new TabPage("Enrutado") { AccessibleName = "Enrutado" }; t.TabPages.Add(rtp); var rt = Sub(rtp, "Enrutado");
                string[] sal = { "Master 1", "Master 2", "Monitor 1", "Monitor 2" };
                for (int q = 0; q < 4; q++)
                {
                    p = SubP(rt, sal[q]); ONota(p, "Qué entra en " + sal[q] + ". La música, los jingles, los pisadores y los intros siempre entran.");
                    for (int k = 0; k < 10; k++) { string nom2 = k < 4 ? "Micrófono " + (k + 1) : k < 8 ? "Línea de entrada " + (k - 3) : k == 8 ? "Delay" : "Reverb"; OChk(p, "ruta" + q + "_" + k, "Incluir " + nom2 + " en " + sal[q], true); }
                    OChk(p, "ruta" + q + "_vst", "Incluir VST en " + sal[q] + " (los plugins llegan en la segunda fase)", true);
                }
                t = Sub(Top(tc, "Sistema"), "Sistema");
                p = SubP(t, "Opciones de inicio y actualización");
                OChk(p, "prioAlta", "Dar al programa prioridad alta sobre otros programas (rendimiento y estabilidad)", false); ONota(p, "Rendimiento y estabilidad: si el audio se corta en un equipo lento, activa la prioridad alta y cierra otros programas.");
                var voz = new CheckBox { Text = "Avisos con voz: lector de pantalla si hay uno, voz de respaldo si no", Checked = !cfg.SinVoz, AutoSize = true, AccessibleName = "Avisos con voz: lector de pantalla si hay uno, voz de respaldo si no" }; voz.CheckedChanged += (o, e) => { cfg.SinVoz = !voz.Checked; cfg.Guardar(); }; p.Controls.Add(voz);
                OChk(p, "minBandeja", "Minimizar a la bandeja del sistema", false); OCmb(p, "cierre", "Al cerrar la ventana o pulsar Alt más F4", new[] { "Cerrar el programa", "Minimizar a la bandeja del sistema" }, "Cerrar el programa");
                var wc = new CheckBox { Text = "Iniciar automáticamente con Windows", AutoSize = true, Checked = GB("conWindows", false), AccessibleName = "Iniciar automáticamente con Windows" };
                wc.CheckedChanged += (o, e) => { S("conWindows", wc.Checked ? "1" : "0"); try { using (var rk = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Run", true)) { if (wc.Checked) rk.SetValue("OlProduccionesBroadcast", "\"" + Application.ExecutablePath + "\""); else rk.DeleteValue("OlProduccionesBroadcast", false); } } catch { Aviso("No se pudo cambiar el inicio con Windows.", true); } }; p.Controls.Add(wc);
                OChk(p, "iniciarMin", "Iniciar el programa minimizado en la bandeja", false); OChk(p, "iniciarLista", "Iniciar automáticamente la lista principal al abrir el programa", false);
                p.Controls.Add(new Label { Text = "Cada cuánto buscar actualizaciones", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var iv = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 360, AccessibleName = "Cada cuánto buscar actualizaciones" };
                int[] mins = { 5, 15, 30, 60, 120, 360, 720, 1440, 0 }; string[] nom = { "Cada 5 minutos", "Cada 15 minutos", "Cada 30 minutos", "Cada hora", "Cada 2 horas", "Cada 6 horas", "Cada 12 horas", "Cada día", "Solo a mano" };
                iv.Items.AddRange(nom); int sel = Array.IndexOf(mins, cfg.UpdMin); iv.SelectedIndex = sel < 0 ? 0 : sel;
                iv.SelectedIndexChanged += (o, e) => { cfg.UpdMin = mins[iv.SelectedIndex]; cfg.Guardar(); SetUpdInterval(); Aviso("Se buscarán actualizaciones: " + nom[iv.SelectedIndex].ToLower() + ".", true); }; p.Controls.Add(iv);
                var cd = new CheckBox { Text = "Activar canal de desarrollo (usuarios avanzados)", Checked = cfg.CanalDesarrollo, AutoSize = true, AccessibleName = "Activar canal de desarrollo, usuarios avanzados" };
                cd.CheckedChanged += (o, e) => { cfg.CanalDesarrollo = cd.Checked; Actualizador.Desarrollo = cd.Checked; cfg.Guardar(); }; p.Controls.Add(cd);
                ONota(p, "Con el canal de desarrollo activado, el programa también recibe las versiones de prueba cuando existen, antes que el canal estable. Si no hay ninguna, sigue con el estable. Versión instalada: " + Actualizador.Texto() + ".");
                p.Controls.Add(B("&Buscar actualización ahora", (o, e) => UpdateDialog()));
                p.Controls.Add(B("Crear copia de &seguridad", (o, e) => CopiaSeg(dlg, true))); p.Controls.Add(B("&Restaurar copia de seguridad", (o, e) => CopiaSeg(dlg, false)));
                p.Controls.Add(B("Abrir la carpeta de &configuración", (o, e) => { try { Directory.CreateDirectory(Ajustes.Dir); System.Diagnostics.Process.Start(Ajustes.Dir); } catch { } }));
                traer(t, "Registro de avisos", aj("Registro").Controls.Cast<Control>().ToArray(), false, false);
                
                var cerrar = new Panel { Dock = DockStyle.Bottom, Height = 56 };
                var bAc = new Button { Text = "&Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, Left = 8, Top = 8, AccessibleName = "Aceptar. Guarda la configuración y cierra la ventana" };
                var bCa = new Button { Text = "&Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, Left = 160, Top = 8, AccessibleName = "Cancelar. Descarta los cambios y cierra la ventana" };
                cerrar.Controls.Add(bAc); cerrar.Controls.Add(bCa); dlg.AcceptButton = bAc; dlg.CancelButton = bCa;
                ApplyAll(); cfg.Guardar(); string copia = null; try { copia = File.ReadAllText(Ajustes.RutaAjustes, Encoding.UTF8); } catch { }
                // Páginas que antes estaban en la ventana principal o en las secciones: ahora viven aquí.
                var propios = new List<TabPage>(); var ajenas = new List<TabPage>();
                Action<string, Control[]> nueva = (nom, cs) => { var tp = new TabPage(nom) { AccessibleName = nom }; foreach (var c in cs) { tp.Controls.Add(c); } propios.Add(tp); tc.TabPages.Add(tp); };
                                                foreach (TabPage tp in tabsX.TabPages.Cast<TabPage>().Where(x => x.Text != "Intros automáticos" && x.Text != "Entradas remotas" && x.Text != "Micrófonos" && x.Text != "Salidas de audio" && x.Text != "Grabación" && x.Text != "Registro").ToList()) { tabsX.TabPages.Remove(tp); ajenas.Add(tp); tc.TabPages.Add(tp); }
                var orden = tc.TabPages.Cast<TabPage>().OrderBy(x => x.Text, StringComparer.CurrentCultureIgnoreCase).ToList();
                tc.TabPages.Clear(); foreach (var tp in orden) tc.TabPages.Add(tp);
                cfgTc = tc;
                dlg.FormClosing += (o, e) => { AplicarSalidas(); cfgTc = null; foreach (var m in movidos) { m.Item3.Controls.Remove(m.Item1); if (m.Item2 != null) m.Item2.Controls.Add(m.Item1); } foreach (var tp in propios) { tc.TabPages.Remove(tp); tp.Controls.Clear(); } foreach (var tp in ajenas) { tc.TabPages.Remove(tp); tabsX.TabPages.Add(tp); } };
                dlg.Controls.Add(tc); dlg.Controls.Add(cerrar);
                dlg.KeyDown += (o, e) => { if (e.Control && e.KeyCode == Keys.K) { e.SuppressKeyPress = true; OpenPisadores(); } };
                Aviso("Configuración. Pestañas por orden alfabético, empezando por Accesibilidad.", true);
                dlg.Shown += (o, e) => { if (selTab != null) foreach (TabPage tp in tc.TabPages) if (tp.Text == selTab) tc.SelectedTab = tp; tc.Focus(); };
                var res = dlg.ShowDialog(this);
                if (res != DialogResult.OK && copia != null)
                {
                    // Cancelar: se vuelve a lo que había al abrir. Los encoders conectados se conservan tal cual.
                    try
                    {
                        File.WriteAllText(Ajustes.RutaAjustes, copia, Encoding.UTF8);
                        var enc = cfg.Encoders; var vieja = Ajustes.Cargar(); vieja.Encoders = enc; cfg = vieja;
                        loading = true; LoadIntoControls(); loading = false; ApplyAll(); ApplyOutputs(); ApplyMic(); cfg.Guardar();
                    }
                    catch { loading = false; }
                    Aviso("Configuración cancelada. No se guardó ningún cambio.", true);
                }
                else Aviso("Configuración guardada.", true);
            }
        }

        void TonosDlg(Form owner)
        {
            using (var f = Dlg("Detector DTMF y MF", 600, 460))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                OCmb(p, "tonosModo", "Qué tonos detectar", new[] { "DTMF", "MF", "DTMF y MF" }, "DTMF");
                ONum(p, "tonosUmbral", "Sensibilidad: nivel mínimo del tono, en milésimas (menos es más sensible)", 5, 300, 20);
                ONum(p, "tonosBloques", "Bloques seguidos para confirmar una tecla (cada bloque son 25 milisegundos)", 1, 10, 2);
                ONum(p, "tonosDom", "Dominancia mínima, en décimas (más alto rechaza más voz y ruido)", 10, 100, 20);
                ONota(p, "DTMF son las teclas de teléfono, 0 a 9, asterisco, almohadilla y A a D. MF son los tonos de multifrecuencia, 0 a 9, K y S. Se detectan en la mezcla de las entradas remotas y disparan las sintonías asignadas a esa tecla en la sección Entradas remotas. K y S no se pueden asignar todavía.");
                var c = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, AccessibleName = "Aceptar" }; p.Controls.Add(c); f.AcceptButton = c; f.CancelButton = c;
                f.Shown += (o, e) => p.Controls[0].Focus(); f.ShowDialog(owner);
            }
        }
        void EfectoDlg(Form owner, string titulo, string P, int tipo)
        {
            using (var f = Dlg(titulo, 560, 440))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                OChk(p, P + "On", "Activar " + titulo.ToLower(), false);
                if (tipo == 0) { ONum(p, P + "Thr", "Umbral de la compuerta, en dB negativos", 10, 90, 45); ONum(p, P + "Rel", "Tiempo de cierre, en milisegundos", 10, 2000, 200); }
                else if (tipo == 1) { ONum(p, P + "Ms", "Tiempo del eco, en milisegundos", 20, 2000, 300); ONum(p, P + "Fb", "Repeticiones, porcentaje", 0, 90, 30); ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 30); }
                else if (tipo >= 3) { ONum(p, P + "Depth", "Profundidad, porcentaje", 0, 100, 50); ONum(p, P + "Rate", "Velocidad, en décimas de hercio", 1, 100, tipo == 3 ? 8 : 3); ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 50); }
                else { ONum(p, P + "Size", "Tamaño de la sala, porcentaje", 0, 100, 50); ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 25); }
                ONota(p, "El efecto solo suena si el micrófono tiene marcado Aplicar procesador de canal.");
                var c = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, AccessibleName = "Aceptar" }; p.Controls.Add(c); f.AcceptButton = c; f.CancelButton = c;
                f.Shown += (o, e) => p.Controls[0].Focus(); f.ShowDialog(owner);
            }
        }
        void CopiaSeg(Form owner, bool crear)
        {
            try
            {
                string src = Path.Combine(Ajustes.Dir, "ajustes.json");
                if (crear)
                {
                    cfg.Guardar();
                    using (var d = new SaveFileDialog { Filter = "Copia de seguridad|*.json", FileName = "Ol Producciones Broadcast copia " + DateTime.Now.ToString("yyyy-MM-dd") + ".json" })
                        if (d.ShowDialog(owner) == DialogResult.OK) { File.Copy(src, d.FileName, true); Aviso("Copia de seguridad creada.", true); }
                }
                else
                {
                    using (var d = new OpenFileDialog { Filter = "Copia de seguridad|*.json" })
                        if (d.ShowDialog(owner) == DialogResult.OK)
                        {
                            if (MessageBox.Show(owner, "se reemplazarán toda la configuración por los de la copia y el programa se cerrará. Al abrirlo de nuevo estarán cargados. ¿Continuar?", "Restaurar copia", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                            File.Copy(d.FileName, src, true); Aviso("Copia restaurada. El programa se cierra; ábrelo de nuevo.", true); cfgBloqueada = true; salir = true; Close();
                        }
                }
            }
            catch { Aviso("No se pudo completar la copia de seguridad.", true); }
        }
        bool cfgBloqueada;

        // ---------- servidores y oyentes (servidor integrado, ajustes) ----------
        // ---------- fundidos personalizados por carpetas ----------
        // Regla: carpeta|entrada|salida|solapamiento (guardadas en Opc, clave "fundCarp", separadas por salto)
        void FundidosCarpetas(Form owner)
        {
            using (var f = Dlg("Fundidos personalizados por carpetas", 700, 520))
            {
                var lb = new ListBox { Left = 12, Top = 12, Width = 660, Height = 260, IntegralHeight = false, AccessibleName = "Fundidos por carpeta. Insertar añade, Suprimir elimina" };
                var rules = new List<string>(G("fundCarp", "").Split(new[] { '\n' }, StringSplitOptions.RemoveEmptyEntries));
                Action fill = () => { int s = lb.SelectedIndex; lb.Items.Clear(); foreach (var r in rules) { var x = r.Split('|'); lb.Items.Add("Carpeta " + x[0] + ": entrada " + x[1] + " s, salida " + x[2] + " s, solapamiento " + x[3] + " s"); } if (lb.Items.Count > 0) lb.SelectedIndex = Math.Max(0, Math.Min(s, lb.Items.Count - 1)); };
                Action save = () => S("fundCarp", string.Join("\n", rules));
                var nombre = new TextBox { Left = 12, Top = 300, Width = 300, AccessibleName = "Nombre de la carpeta" };
                var nf = new NumericUpDown { Left = 330, Top = 300, Width = 80, Maximum = 20, DecimalPlaces = 1, Increment = 0.5m, AccessibleName = "Fundido de entrada, segundos" };
                var no = new NumericUpDown { Left = 420, Top = 300, Width = 80, Maximum = 20, DecimalPlaces = 1, Increment = 0.5m, Value = 3, AccessibleName = "Fundido de salida, segundos" };
                var so = new NumericUpDown { Left = 510, Top = 300, Width = 80, Maximum = 20, DecimalPlaces = 1, Increment = 0.5m, Value = 3, AccessibleName = "Solapamiento, segundos" };
                var add = new Button { Text = "&Añadir carpeta", Left = 12, Top = 350, Width = 150, Height = 40, AccessibleName = "Añadir carpeta" };
                add.Click += (o, e) => { if (nombre.Text.Trim().Length == 0) { Aviso("Escribe el nombre de la carpeta.", true); return; } rules.Add(nombre.Text.Trim().Replace("|", " ").Replace("\n", " ") + "|" + nf.Value + "|" + no.Value + "|" + so.Value); save(); fill(); Aviso("Carpeta añadida.", true); };
                var del = new Button { Text = "&Eliminar carpeta", Left = 172, Top = 350, Width = 150, Height = 40, AccessibleName = "Eliminar carpeta" };
                del.Click += (o, e) => { int s = lb.SelectedIndex; if (s >= 0) { rules.RemoveAt(s); save(); fill(); Aviso("Carpeta eliminada.", true); } };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 410, Width = 150, Height = 40, AccessibleName = "Aceptar" };
                f.Controls.AddRange(new Control[] { lb, new Label { Text = "Carpeta, entrada, salida y solapamiento, en segundos", Left = 12, Top = 278, AutoSize = true }, nombre, nf, no, so, add, del, ok }); f.AcceptButton = ok; f.CancelButton = ok;
                lb.KeyDown += (o, e) => { if (e.KeyCode == Keys.Delete) { del.PerformClick(); e.SuppressKeyPress = true; } };
                fill(); f.ShowDialog(owner);
            }
        }
    }
}
