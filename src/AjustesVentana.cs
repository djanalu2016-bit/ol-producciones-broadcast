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
        // Defaults de enrutado según las capturas de Ana: qué entra en cada salida cuando nunca se ha tocado.
        static bool RutaDef(int q, int k)
        {
            if (q == 0) return k == 3 || k == 4 || k == 7 || k == 8 || k == 9; // Master 1: Mic 4, Línea 1, Línea 4, Delay, Reverb
            if (q == 1) return true;                                            // Master 2: todo excepto VST
            if (q == 2) return k == 3 || (k >= 4 && k <= 7);                    // Monitor 1: Mic 4 y Líneas 1 a 4
            return k == 0 || k == 3 || k == 7;                                  // Monitor 2: Mic 1, Mic 4 y Línea 4
        }
        static bool RutaVstDef(int q) { return q == 0 || q == 3; }              // VST en Master 1 y Monitor 2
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
            eng.DuckHoldMs = GI("duckVozRet", 1500); eng.PresBaja = Coef(GI("duckPresBaja", 1000)); eng.PresSube = Coef(GI("duckPresSube", 2000));
            for (int i = 0; i < eng.DuckMic.Length; i++) eng.DuckMic[i] = GB("duckMic" + i, true);
            eng.Agc.Activo = GB("agcOn", false); eng.Agc.ObjetivoDb = -GI("agcObj", 18); eng.Agc.RealceMaxDb = GI("agcMax", 12); eng.Agc.RespuestaSeg = Math.Max(1, GI("agcResp", 3));
            eng.Comp.Activo = GB("compOn", false); int[] umb = { 14, 16, 18, 20 };
            for (int b2 = 0; b2 < 4; b2++) { eng.Comp.UmbralDb[b2] = -GI("compThr" + b2, umb[b2]); eng.Comp.Relacion[b2] = Math.Max(1f, GI("compRel" + b2, 10) / 10f); }
            eng.Comp.Ajustar();
            // La segunda cadena (salidas que dejan el AGC afuera) lleva los mismos ajustes que la principal.
            eng.CompB.Activo = eng.Comp.Activo; for (int b2 = 0; b2 < 4; b2++) { eng.CompB.UmbralDb[b2] = eng.Comp.UmbralDb[b2]; eng.CompB.Relacion[b2] = eng.Comp.Relacion[b2]; } eng.CompB.Ajustar();
            if (GB("recProcOn", false) || GB("recAgcOn", false)) { if (recProc != null) recProc.Checked = true; }
            eng.Eq.Activo = GB("eqOn", false); eng.Eq.Ajustar(GI("eqGraves", 0), GI("eqCuerpo", 0), GI("eqMedios", 0), GI("eqAgudos", 0));
            eng.Eq.Salida = (float)Math.Pow(10, GI("eqSalida", 0) / 20.0);
            eng.EqB.Activo = eng.Eq.Activo; eng.EqB.Ajustar(GI("eqGraves", 0), GI("eqCuerpo", 0), GI("eqMedios", 0), GI("eqAgudos", 0)); eng.EqB.Salida = eng.Eq.Salida;
            for (int q = 0; q < 4; q++) { eng.Mics[q].Pre = (float)Math.Pow(10, GI("mic" + (q + 1) + "Pre", 0) / 20.0); eng.Sources.PreLinea[q] = (float)Math.Pow(10, GI("lin" + (q + 1) + "Pre", 0) / 20.0); eng.EncExcl[q] = !GB("mic" + (q + 1) + "Enc", true); eng.EncExcl[4 + q] = !GB("lin" + (q + 1) + "Enc", true); if (q == 0) { eng.EncExcl[8] = !GB("encDel", true); eng.EncExcl[9] = !GB("encRev", true); } var mq = eng.Mics[q]; string P = "mic" + (q + 1); mq.DspOn = GB(P + "Dsp", true); mq.GateOn = GB(P + "GateOn", false); mq.GateThr = -GI(P + "GateThr", 45); mq.GateRel = GI(P + "GateRel", 200);
                mq.DelOn = GB(P + "DelOn", false); mq.AjustarEco(GI(P + "DelMsL", GI(P + "DelMs", 300)), GI(P + "DelMsR", GI(P + "DelMs", 300))); mq.DelFb = GI(P + "DelFb", 30) / 100f; mq.DelMix = GI(P + "DelMix", 30) / 100f; mq.RevOn = GB(P + "RevOn", false); mq.RevSize = GI(P + "RevSize", 50) / 100f; mq.RevMix = GI(P + "RevMix", 25) / 100f;
                mq.ChoOn = GB(P + "ChoOn", false); mq.ChoVel = GI(P + "ChoVel", 8) / 10f; mq.ChoProf = GI(P + "ChoProf", 10); mq.ChoMix = GI(P + "ChoMix", 30) / 100f; mq.FlaOn = GB(P + "FlaOn", false); mq.FlaVel = GI(P + "FlaVel", 5) / 10f; mq.FlaProf = GI(P + "FlaProf", 3); mq.FlaFb = GI(P + "FlaFb", 40) / 100f; mq.FlaMix = GI(P + "FlaMix", 40) / 100f;
                mq.GateAtt = GI(P + "GateAtt", 3); mq.GateHold = GI(P + "GateHold", 0); mq.GateRed = -GI(P + "GateRed", 80);
                mq.ChoAncho = GI(P + "ChoAncho", 0); mq.FlaAncho = GI(P + "FlaAncho", 0);
                mq.RevPre = GI(P + "RevPre", 0); mq.RevDecay = GI(P + "RevDecay", 0); mq.RevDamp = GI(P + "RevDamp", 25) / 100f; mq.RevAncho = GI(P + "RevAncho", 0) / 100f;
                for (int k = 0; k < 10; k++) eng.Ruta[q, k] = !GB("ruta" + q + "_" + k, RutaDef(q, k)); eng.OutProc[q] = GB("outProc" + q, true); eng.OutAgc[q] = GB("outAgc" + q, true); }
            for (int q = 0; q < 4; q++)
            {
                var fx = eng.Sources.Fx[q]; string P = "lin" + (q + 1); fx.DspOn = GB(P + "Dsp", false); fx.GateOn = GB(P + "GateOn", false); fx.GateThr = -GI(P + "GateThr", 45); fx.GateRel = GI(P + "GateRel", 200);
                fx.DelOn = GB(P + "DelOn", false); fx.AjustarEco(GI(P + "DelMsL", GI(P + "DelMs", 300)), GI(P + "DelMsR", GI(P + "DelMs", 300))); fx.DelFb = GI(P + "DelFb", 30) / 100f; fx.DelMix = GI(P + "DelMix", 30) / 100f; fx.RevOn = GB(P + "RevOn", false); fx.RevSize = GI(P + "RevSize", 50) / 100f; fx.RevMix = GI(P + "RevMix", 25) / 100f;
                fx.ChoOn = GB(P + "ChoOn", false); fx.ChoVel = GI(P + "ChoVel", 8) / 10f; fx.ChoProf = GI(P + "ChoProf", 10); fx.ChoMix = GI(P + "ChoMix", 30) / 100f; fx.FlaOn = GB(P + "FlaOn", false); fx.FlaVel = GI(P + "FlaVel", 5) / 10f; fx.FlaProf = GI(P + "FlaProf", 3); fx.FlaFb = GI(P + "FlaFb", 40) / 100f; fx.FlaMix = GI(P + "FlaMix", 40) / 100f;
                fx.GateAtt = GI(P + "GateAtt", 3); fx.GateHold = GI(P + "GateHold", 0); fx.GateRed = -GI(P + "GateRed", 80);
                fx.ChoAncho = GI(P + "ChoAncho", 0); fx.FlaAncho = GI(P + "FlaAncho", 0);
                fx.RevPre = GI(P + "RevPre", 0); fx.RevDecay = GI(P + "RevDecay", 0); fx.RevDamp = GI(P + "RevDamp", 25) / 100f; fx.RevAncho = GI(P + "RevAncho", 0) / 100f;
                eng.Sources.GainLinea[q] = GI(P + "Gan", 100) / 100f;
                            }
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
                ni = new NotifyIcon { Icon = Icon, Text = "Ol Producciones Broadcaster" };
                var cm = new ContextMenuStrip(); cm.Items.Add("Abrir Ol Producciones Broadcaster", null, (o, e) => Restaurar()); cm.Items.Add("Salir", null, (o, e) => { salir = true; Close(); });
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
            PresentadorTick();
            if (cfg == null) return; var now = AhoraCorregida();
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
            bool avG = GB("pkAv", false), avE = GB("pkEncAv", false); if (!avG && !avE) { satPrev = eng.Saturados; return; }
            if (eng.Saturados != satPrev && (DateTime.Now - ultPkT).TotalSeconds >= 3) { satPrev = eng.Saturados; ultPkT = DateTime.Now; Aviso(avG ? "Pico. Nivel por encima del umbral." : "Pico en la señal de los encoders. Nivel por encima del umbral.", true); }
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
        void ODes(Control p, string k, string t, int min, int max, int d)
        { p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var n = new Desliz { Minimum = min, Maximum = max, SmallChange = 1, LargeChange = 10, TickFrequency = 10, Width = 320, Height = 45, AccessibleName = t, TabStop = true }; n.Value = GI(k, d); n.ValueChanged += (o, e) => S(k, ((int)n.Value).ToString()); p.Controls.Add(n); }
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
        static string DuracionTexto(string ruta)
        {
            try
            {
                if (string.IsNullOrEmpty(ruta) || !File.Exists(ruta)) return "";
                using (var r = new NAudio.Wave.AudioFileReader(ruta)) { var t = r.TotalTime; return t.TotalMinutes >= 1 ? ((int)t.TotalMinutes) + " min " + t.Seconds + " s" : t.Seconds + " s"; }
            }
            catch { return ""; }
        }
        string[] PedirMedia(Form duenio, string titulo, string nombre, string ruta)
        {
            using (var d = new Form { Text = titulo, Width = 760, Height = 260, StartPosition = FormStartPosition.CenterParent, AccessibleName = titulo, Font = Font })
            {
                var fl = Pan(d);
                fl.Controls.Add(new Label { Text = "Nombre", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var tn = new TextBox { Width = 620, Text = nombre, AccessibleName = "Nombre" }; fl.Controls.Add(tn);
                fl.Controls.Add(new Label { Text = "Archivo", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var rf = Row(); var ta = new TextBox { Width = 520, Text = ruta, AccessibleName = "Archivo" }; rf.Controls.Add(ta);
                rf.Controls.Add(B("E&xaminar", (o, e) => { using (var od = new OpenFileDialog { Filter = Filtro }) if (od.ShowDialog(d) == DialogResult.OK) { ta.Text = od.FileName; if (tn.Text.Trim().Length == 0) tn.Text = Path.GetFileNameWithoutExtension(od.FileName); } }));
                fl.Controls.Add(rf);
                var rb = Row(); rb.Controls.Add(B("&Aceptar", (o, e) => { d.DialogResult = DialogResult.OK; d.Close(); })); rb.Controls.Add(B("&Cancelar", (o, e) => { d.DialogResult = DialogResult.Cancel; d.Close(); })); fl.Controls.Add(rb);
                if (d.ShowDialog(duenio) != DialogResult.OK) return null;
                string r0 = ta.Text.Trim(); if (r0.Length == 0) return null;
                string n0 = tn.Text.Trim(); if (n0.Length == 0) n0 = Path.GetFileNameWithoutExtension(r0);
                return new string[] { n0, r0 };
            }
        }
        static string DirRss { get { return Path.Combine(Ajustes.Dir, "episodios"); } }
        static List<string[]> LeerFeed(string url)
        {
            var lista = new List<string[]>();
            var rq = (System.Net.HttpWebRequest)System.Net.WebRequest.Create(url);
            rq.UserAgent = "OlProduccionesBroadcast-RSS"; rq.Timeout = 20000; rq.ReadWriteTimeout = 20000;
            string xml;
            using (var rs = rq.GetResponse()) using (var st = rs.GetResponseStream()) using (var sr = new StreamReader(st, Encoding.UTF8)) xml = sr.ReadToEnd();
            if (xml.Length > 4 * 1024 * 1024) throw new Exception("el feed es demasiado grande");
            var doc = new System.Xml.XmlDocument(); doc.XmlResolver = null; doc.LoadXml(xml);
            foreach (System.Xml.XmlNode it in doc.SelectNodes("//*[local-name()='item' or local-name()='entry']"))
            {
                string titulo = "", audio = "", dur = "";
                var tn = it.SelectSingleNode("*[local-name()='title']"); if (tn != null) titulo = tn.InnerText.Trim();
                var en = it.SelectSingleNode("*[local-name()='enclosure']"); if (en != null) { var a = en.Attributes["url"]; if (a != null) audio = a.Value; }
                if (audio.Length == 0)
                {
                    var ln = it.SelectSingleNode("*[local-name()='link']");
                    if (ln != null) { var h = ln.Attributes["href"]; if (h != null) { string v = h.Value.ToLowerInvariant(); if (v.EndsWith(".mp3") || v.EndsWith(".m4a") || v.EndsWith(".ogg") || v.EndsWith(".aac")) audio = h.Value; } }
                }
                var dn = it.SelectSingleNode("*[local-name()='duration']"); if (dn != null) dur = dn.InnerText.Trim();
                if (audio.Length > 0) lista.Add(new string[] { titulo.Length > 0 ? titulo : "Sin título", audio, dur });
            }
            return lista;
        }
        static string BajarEpisodio(string titulo, string audio)
        {
            Directory.CreateDirectory(DirRss);
            string ext = ".mp3";
            try { string e0 = Path.GetExtension(new Uri(audio).AbsolutePath); if (e0.Length > 0 && e0.Length <= 5) ext = e0; } catch { }
            var limpio = new StringBuilder(); foreach (char c in titulo) limpio.Append(char.IsLetterOrDigit(c) ? c : '_');
            string nom = limpio.ToString(); if (nom.Length > 60) nom = nom.Substring(0, 60); if (nom.Length == 0) nom = "episodio";
            string ruta = Path.Combine(DirRss, nom + ext);
            var rq = (System.Net.HttpWebRequest)System.Net.WebRequest.Create(audio);
            rq.UserAgent = "OlProduccionesBroadcast-RSS"; rq.Timeout = 60000; rq.ReadWriteTimeout = 60000;
            using (var rs = rq.GetResponse()) using (var st = rs.GetResponseStream()) using (var fs = File.Create(ruta)) st.CopyTo(fs);
            if (new FileInfo(ruta).Length < 1024) { try { File.Delete(ruta); } catch { } throw new Exception("la descarga quedó vacía"); }
            return ruta;
        }
        static int BorrarCacheRss()
        {
            int n = 0;
            try { if (Directory.Exists(DirRss)) foreach (var f in Directory.GetFiles(DirRss)) { try { File.Delete(f); n++; } catch { } } } catch { }
            return n;
        }
        // Los episodios descargados se guardan siete días; después se borran solos.
        static void LimpiarCacheRss()
        {
            try
            {
                if (!Directory.Exists(DirRss)) return;
                foreach (var f in Directory.GetFiles(DirRss))
                    try { if ((DateTime.Now - File.GetLastWriteTime(f)).TotalDays > 7) File.Delete(f); } catch { }
            }
            catch { }
        }
        static string TextoFranja(string v)
        {
            var p = (v ?? "").Split('|'); if (p.Length < 4) return v ?? "";
            string[] nom = { "lun", "mar", "mié", "jue", "vie", "sáb", "dom" };
            string ds = "";
            for (int k = 0; k < 7; k++) if (p[1].Contains((k + 1).ToString())) ds += (ds.Length > 0 ? ", " : "") + nom[k];
            if (ds.Length == 0) ds = "sin días";
            return (p[0].Length > 0 ? p[0] : "Franja") + ": " + ds + ", de " + p[2] + " a " + p[3];
        }
        string EstadoProcesador()
        {
            bool son = GB("sonor", false), eq = GB("eqOn", false), co = GB("compOn", false), ag = GB("agcOn", false);
            if (!son && !eq && !co && !ag) return "Procesador Ol Producciones: apagado. El audio sale sin procesar.";
            var partes = new List<string>(); if (son) partes.Add("sonoridad"); if (eq) partes.Add("ecualizador"); if (co) partes.Add("compresor multibanda"); if (ag) partes.Add("AGC");
            return "Procesador Ol Producciones: encendido, con " + string.Join(", ", partes.ToArray()) + ".";
        }
        static void AnotarAjustes(Exception e)
        {
            if (e == null) return;
            try { Directory.CreateDirectory(Ajustes.Dir); File.AppendAllText(Path.Combine(Ajustes.Dir, "errores.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + "  Configuración: " + e + "\r\n\r\n", Encoding.UTF8); } catch { }
        }
        static void AnotarAjustes(string seccion, Exception e)
        {
            if (e == null) return;
            try { Directory.CreateDirectory(Ajustes.Dir); File.AppendAllText(Path.Combine(Ajustes.Dir, "errores.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + "  Configuración, sección " + seccion + ": " + e + "\r\n\r\n", Encoding.UTF8); } catch { }
        }
        void OpenSettings() { OpenSettings(null); }
        void OpenSettings(string selTab)
        {
            using (var dlg = new Form { Text = "Configuración - Ol Producciones Broadcaster", AccessibleName = "Configuración", StartPosition = FormStartPosition.CenterParent, Size = new Size(900, 640), Font = Font, KeyPreview = true, ShowInTaskbar = false })
            {
                var tc = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Secciones de configuración" };
                var movidos = new List<Tuple<Control, Control, Control>>();
                // Las cinco secciones se crean vacías, en orden, antes de llenar ninguna.
                var tSis = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Sistema" };
                var tAudio = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Audio" };
                var tRed = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Red" };
                var tLoc = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Locuciones" };
                var tFun = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Fundidos" };
                Action<string, TabControl> Seccion = (nom, ctl) => { var tp = new TabPage(nom) { AccessibleName = nom }; tp.Controls.Add(ctl); tc.TabPages.Add(tp); };
                Seccion("Sistema", tSis); Seccion("Audio", tAudio); Seccion("Red", tRed); Seccion("Locuciones", tLoc); Seccion("Fundidos", tFun);
                Func<TabControl, string, TabPage> Pag = (padre, nom) => { var tp = new TabPage(nom) { AccessibleName = nom }; padre.TabPages.Add(tp); return tp; };
                Func<TabControl, string, TabControl> SubSeccion = (padre, nom) => { var tp = Pag(padre, nom); var t2 = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = nom }; tp.Controls.Add(t2); return t2; };
                Action<TabControl, string> Pendiente = (destino, nom) => { var tp = Pag(destino, nom); var fl = Pan(tp); ONota(fl, "Pendiente: esta pestaña ya tiene su lugar en el mapa, pero la función todavía no está en la app. Se completa en una próxima tanda."); };
                var tEnt = SubSeccion(tAudio, "Entradas");
                var tSal = SubSeccion(tAudio, "Salidas");
                var tpDuck = Pag(tAudio, "Ducking");
                var tProc = SubSeccion(tAudio, "Procesador Ol Producciones");
                var tGra = SubSeccion(tAudio, "Grabador local");
                FlowLayoutPanel p = null; TabControl t = null; TabControl tAcc = null; TabPage tpDuck2 = null; Label lEstProc = null;
                Func<string, TabPage> aj = n => tabsX.TabPages.Cast<TabPage>().First(x => x.Text == n);
                Action<TabControl, string, Control[], bool, bool> traer = (st, nom, cs, primero, envolver) =>
                {
                    var np = new TabPage(nom) { AccessibleName = nom, AutoScroll = true }; Control dest = np;
                    if (envolver) { var fl = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true }; np.Controls.Add(fl); dest = fl; }
                    foreach (var c in cs) { movidos.Add(Tuple.Create(c, c.Parent, dest)); dest.Controls.Add(c); }
                    if (primero) st.TabPages.Insert(0, np); else st.TabPages.Add(np);
                };
                // Cada sección se construye protegida: si una falla, queda anotada y las demás siguen.
                try
                {
                string[] modos = { "Lector de pantalla", "Pitidos", "Ambos" };
                // Accesibilidad (grupo dentro de Sistema)
                tAcc = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Accesibilidad" };
                p = SubP(tAcc, "Fin de canción"); OChk(p, "finOn", "Activar aviso de fin de canción", false); ONum(p, "finSeg", "Antelación, en segundos", 1, 60, 5); OCmb(p, "finModo", "Modo de aviso", modos, "Lector de pantalla");
                ONum(p, "finVol", "Volumen de pitidos, porcentaje", 0, 100, 50);
                p = SubP(tAcc, "Próximo evento"); OChk(p, "evOn", "Activar aviso del próximo evento programado", false); ONum(p, "evVol", "Volumen de pitidos, porcentaje", 0, 100, 50); ONum(p, "evMin", "Antelación del próximo evento, minutos", 0, 59, 0); ONum(p, "evSeg", "Antelación del próximo evento, segundos", 0, 59, 30); ONum(p, "evIMin", "Intervalo de avisos del próximo evento, minutos", 0, 59, 0); ONum(p, "evISeg", "Intervalo de avisos del próximo evento, segundos (0 avisa una sola vez)", 0, 59, 0); OCmb(p, "evModo", "Modo de aviso", modos, "Lector de pantalla");
                ONota(p, "Avisa antes de cualquier evento de la programación.");
                p = SubP(tAcc, "Pautas publicitarias"); OChk(p, "pubOn", "Activar avisos de pautas publicitarias", false); OCmb(p, "pubModo", "Modo de aviso", modos, "Lector de pantalla"); ONum(p, "pubVol", "Volumen de pitidos, porcentaje", 0, 100, 50);
                ONum(p, "pubN", "Pautas por hora, de 1 a 4", 1, 4, 1); var nCtl = p.Controls[p.Controls.Count - 1] as NumericUpDown; var pubCtl = new List<Control>[4];
                int[] pm = { 25, 30, 15, 45 }, pd = { 5, 4, 4, 4 };
                for (int q = 0; q < 4; q++) { pubCtl[q] = new List<Control>(); int c0 = p.Controls.Count; ONum(p, "pubM" + q, "Minuto de inicio de la pauta " + (q + 1), 0, 59, pm[q]); ONum(p, "pubD" + q, "Duración de la pauta " + (q + 1) + ", minutos", 1, 59, pd[q]); for (int z = c0; z < p.Controls.Count; z++) pubCtl[q].Add(p.Controls[z]); }
                ONum(p, "pubPMin", "Preaviso de pauta, minutos", 0, 59, 0); ONum(p, "pubPSeg", "Preaviso de pauta, segundos", 0, 59, 30); ONum(p, "pubIMin", "Intervalo de avisos de pauta, minutos", 0, 59, 0); ONum(p, "pubISeg", "Intervalo de avisos de pauta, segundos (0 avisa una sola vez)", 0, 59, 30);
                Action pubVis = () => { int n = GI("pubN", 1); for (int q = 0; q < 4; q++) foreach (var cc in pubCtl[q]) cc.Enabled = q < n; };
                if (nCtl != null) nCtl.ValueChanged += (o, e) => pubVis(); pubVis();
                ONota(p, "Los avisos se repiten cada intervalo desde el preaviso hasta que empieza la pauta. Sólo se usan las pautas habilitadas según Pautas por hora.");
                // Avisos nuevos de accesibilidad: cada uno se puede apagar desde su sub-pestaña.
                p = SubP(tAcc, "Avisos del reproductor");
                OChk(p, "anunTitulo", "Avisar por el lector el título al empezar cada pista", false);
                OChk(p, "anunFinLista", "Avisar cuando se termina la lista de reproducción", false);
                OChk(p, "anunRestante", "Permitir que Control más Mayúsculas más F diga cuánto falta de la pista actual", true);
                ONota(p, "Con Control más Mayúsculas más F, el lector dice el nombre de la pista y cuánto falta. Si esta casilla está desmarcada, la tecla no dice nada.");
                p = SubP(tAcc, "Avisos de la emisión");
                OChk(p, "anunAireCaido", "Avisar cuando el aire queda caído treinta segundos", false);
                ONota(p, "Los avisos de conexión y de pérdida de conexión de cada encoder ya existen y ya se dicen por el lector; no se repiten acá.");
                p = SubP(tAcc, "Avisos de tiempo");
                OChk(p, "anunCuarto", "Avisar cada cuarto de hora", false);
                OChk(p, "teclaHora", "Permitir que la tecla H diga la hora", true);
                ONota(p, "La tecla H dice la hora con las locuciones horarias, si están configuradas, o con el lector si no hay archivo para esa hora.");
                } catch (Exception exLoc) { AnotarAjustes("Locuciones", exLoc); }
                try {
                p = SubP(tLoc, "Intros automáticos");
                foreach (var cI in aj("Intros automáticos").Controls.Cast<Control>().ToArray()) { movidos.Add(Tuple.Create(cI, cI.Parent, (Control)p)); p.Controls.Add(cI); }
                // Presentador automático
                p = SubP(tLoc, "Presentador automático"); ONota(p, "Locutores grabados que hablan por encima de la música: presentan canciones, mandan mensajes y marcan las pausas. En la lista, Espacio activa o desactiva al locutor elegido y Entrar lo edita.");
                lbLoc = new ListBox { Width = 700, Height = 180, IntegralHeight = false, AccessibleName = "Locutores del presentador automático. Espacio activa o desactiva, Entrar edita" }; p.Controls.Add(lbLoc);
                lbLoc.KeyDown += (o, e) => { if (e.KeyCode == Keys.Space) { LocToggle(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Return) { LocEdit(dlg); e.SuppressKeyPress = true; } };
                var rLoc = Row(); p.Controls.Add(rLoc);
                rLoc.Controls.Add(B("&Añadir locutor", (o, e) => LocAdd(dlg))); rLoc.Controls.Add(B("&Editar locutor", (o, e) => LocEdit(dlg))); rLoc.Controls.Add(B("E&liminar locutor", (o, e) => LocDel(dlg)));
                RefillLoc();
                // Ducking (grupo dentro de Sistema)
                } catch (Exception exDuck) { AnotarAjustes("Ducking", exDuck); }
                try {
                tpDuck2 = tpDuck; p = Pan(tpDuck2); ONota(p, "Pulsa M para activar o desactivar el atenuador de voz.");
                OLink(p, "Nivel de la música con atenuador activo, porcentaje", duckPct, 0, 100);
                ONum(p, "duckManBaja", "Manual: tiempo de bajada, en milisegundos", 20, 5000, 80); ONum(p, "duckManSube", "Manual: tiempo de subida, en milisegundos", 20, 5000, 150);
                OLinkChk(p, "Activar atenuación automática por voz", voiceChk); OLink(p, "Automática: umbral de voz, en dBFS", voiceDb, -80, 0);
                OLinkChk(p, "Bajar la música mientras el micrófono está al aire", duckMic);
                ONum(p, "duckAutoNivel", "Automática: nivel de la música, porcentaje", 0, 100, 30); ONum(p, "duckAutoBaja", "Automática: tiempo de bajada, en milisegundos", 20, 5000, 100); ONum(p, "duckAutoSube", "Automática: tiempo de subida, en milisegundos", 20, 5000, 500);
                ONum(p, "duckVozRet", "Automática: espera sin voz, en milisegundos (cuánto sigue baja la música después de que se calla la voz)", 0, 5000, 1500);
                ONum(p, "duckPresBaja", "Por presentador: tiempo de bajada, en milisegundos", 20, 5000, 1000); ONum(p, "duckPresSube", "Por presentador: tiempo de subida, en milisegundos", 20, 5000, 2000);
                for (int i = 0; i < 4; i++) { int q = i; var chk = new CheckBox { Text = "Detectar voz en Micrófono " + (i + 1), AutoSize = true, Checked = GB("duckMic" + i, true), AccessibleName = "Detectar voz en Micrófono " + (i + 1), Margin = new Padding(3, 2, 3, 2) };
                    chk.CheckedChanged += (o, e) => { S("duckMic" + q, chk.Checked ? "1" : "0"); eng.DuckMic[q] = chk.Checked; }; p.Controls.Add(chk); }
                foreach (var f in eng.Sources.Fuentes) { var er = f as EntradaRemota; if (er == null) continue; var chl = new CheckBox { Text = "Detectar voz en " + er.Nombre, AutoSize = true, Checked = er.Ducking, AccessibleName = "Detectar voz en " + er.Nombre, Margin = new Padding(3, 2, 3, 2) };
                    var erl = er; chl.CheckedChanged += (o, e) => erl.Ducking = chl.Checked; p.Controls.Add(chl); }
                // Encoders
                } catch (Exception exEnc) { AnotarAjustes("Encoders", exEnc); }
                try {
                EncodersTab(Pag(tRed, "Encoders"), dlg);
                // Fundidos
                } catch (Exception exFun) { AnotarAjustes("Fundidos", exFun); }
                try {
                t = tFun; p = SubP(t, "Reproductor principal"); var pFun = p;
                OChk(pFun, "fadeOn", "Activar Fundidos", true);
                ONota(pFun, "Con el interruptor apagado, los fundidos no se aplican, pero los valores que ya están configurados quedan guardados tal como están. Al volver a encenderlo, vuelven a funcionar con esos mismos valores.");
                OLink(p, "Fundido de entrada, en segundos", mainFi, 0, 20, 1, 0.5m); OLink(p, "Fundido de salida, en segundos", mainFo, 0, 20, 1, 0.5m); OLink(p, "Solapamiento, en segundos", mainOv, 0, 20, 1, 0.5m);
                OCmb(p, "curva", "Tipo de curva de fundido", new[] { "Lineal", "Equipotencia", "Logarítmica" }, "Lineal");
                OChk(p, "omitirSil", "Omitir silencios al principio y al final de las pistas", false); ONum(p, "umbralSil", "Umbral de silencio, en dBFS negativos", 20, 90, 50);
                ONota(p, "Los fundidos cruzados (solapamiento mayor que 0) usan siempre curva de equipotencia, para que el volumen no se hunda ni suba en el cruce; la curva elegida aquí vale para los fundidos de entrada y de salida sin solapamiento.");
                ONota(p, "Omitir silencios recorta el silencio del principio y del final de cada pista, buscando en los primeros y últimos 30 segundos. Los fundidos por carpeta valen por el nombre de la carpeta de la pista. El Auxiliar tiene sus fundidos en su sección.");
                OChk(p, "fadeStop", "Fundir la salida al detener la música (baja el volumen en vez de cortar de golpe)", false);
                p = SubP(tProc, "Sonoridad");
                lEstProc = new Label { AutoSize = true, AccessibleName = "Estado del Procesador Ol Producciones", Text = EstadoProcesador(), Margin = new Padding(3, 10, 3, 2) };
                p.Controls.Add(lEstProc);
                OChk(p, "sonor", "Normalizar la sonoridad del aire a menos 14 LUFS, con un solo limitador y sin control automático de ganancia", false);
                { var ckS = p.Controls[p.Controls.Count - 1] as CheckBox; if (ckS != null) ckS.CheckedChanged += (o, e) => { if (lEstProc != null) lEstProc.Text = EstadoProcesador(); Aviso(EstadoProcesador(), true); }; }
                OCmb(p, "sonorLufs", "Objetivo de sonoridad, en LUFS", new[] { "-14 LUFS", "-16 LUFS", "-18 LUFS", "-20 LUFS", "-23 LUFS" }, "-14 LUFS");
                OCmb(p, "sonorTp", "Pico real máximo, en dBTP", new[] { "-1,5 dBTP", "-1 dBTP", "-2 dBTP", "-3 dBTP" }, "-1,5 dBTP");
                ONota(p, "La sonoridad se corrige despacio, midiendo el promedio de los últimos 60 segundos con el pesaje de la norma ITU-R BS.1770, así que una canción más baja o más alta no cambia el volumen del aire. El limitador de pico real trabaja entre muestras, con ataque inmediato y liberación lenta: es el único limitador de la cadena. No hay compresor ni control automático de ganancia. Con la casilla marcada, la corrección está activa desde el arranque, igual que en la versión anterior.");
                pFun.Controls.Add(B("Fundidos personalizados por &carpetas", (o, e) => FundidosCarpetas(dlg)));
                ONota(pFun, "Los fundidos por URL de feed RSS van en la pestaña Feeds RSS, cuando esté esa función.");
                // Feeds RSS: solo audio, tipo podcast. El episodio se baja a una carpeta y se agrega a la lista principal.
                { var tpRss = Pag(tFun, "Feeds RSS"); var pr = Pan(tpRss);
                  ONota(pr, "Sirve solo para feeds de audio, del tipo podcast: no funciona con feeds de video ni con flujos continuos. Hace falta internet para bajar el episodio; si la descarga falla, el episodio no queda en la lista y se avisa. Los episodios descargados se guardan en una carpeta aparte y se borran solos a los siete días.");
                  var lbFeeds = new ListBox { Width = 720, Height = 110, IntegralHeight = false, AccessibleName = "Feeds RSS guardados" }; pr.Controls.Add(lbFeeds);
                  var lbEnt = new ListBox { Width = 720, Height = 200, IntegralHeight = false, AccessibleName = "Episodios del feed elegido" }; pr.Controls.Add(lbEnt);
                  var lRssEst = new Label { Text = "Elige un feed y pulsa Ver episodios.", AutoSize = true, AccessibleName = "Estado de los feeds", Margin = new Padding(3, 10, 3, 2) }; pr.Controls.Add(lRssEst);
                  Func<int, string> urlFeed = i => G("rss" + i, "");
                  Action verFeeds = () => { lbFeeds.Items.Clear(); int n = GI("rssCant", 0); for (int i = 0; i < n; i++) { string u = urlFeed(i); if (u.Length > 0) lbFeeds.Items.Add(u); } };
                  var entradas = new List<string[]>();
                  Action<string> cargarEntradas = url =>
                  {
                      lRssEst.Text = "Bajando el feed...";
                      System.Threading.ThreadPool.QueueUserWorkItem(_ =>
                      {
                          string err = null; var lista = new List<string[]>();
                          try { lista = LeerFeed(url); } catch (Exception ex) { err = ex.Message; }
                          dlg.BeginInvoke((Action)(() =>
                          {
                              entradas.Clear(); lbEnt.Items.Clear();
                              if (err != null) { lRssEst.Text = "No se pudo leer el feed: " + err; return; }
                              if (lista.Count == 0) { lRssEst.Text = "El feed no tiene episodios de audio."; return; }
                              entradas.AddRange(lista);
                              foreach (var e0 in lista) lbEnt.Items.Add(e0[0] + (e0[2].Length > 0 ? "  (" + e0[2] + ")" : ""));
                              lRssEst.Text = lista.Count + " episodios encontrados.";
                          }));
                      });
                  };
                  var rF = Row();
                  rF.Controls.Add(B("&Agregar feed", (o, e) =>
                  {
                      using (var d2 = new Form { Text = "Agregar feed RSS", Width = 760, Height = 200, StartPosition = FormStartPosition.CenterParent, AccessibleName = "Agregar feed RSS", Font = Font })
                      {
                          var fl = Pan(d2);
                          fl.Controls.Add(new Label { Text = "Dirección del feed (empieza con http)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                          var t0 = new TextBox { Width = 660, AccessibleName = "Dirección del feed" }; fl.Controls.Add(t0);
                          var rb2 = Row(); rb2.Controls.Add(B("&Aceptar", (o2, e2) => { d2.DialogResult = DialogResult.OK; d2.Close(); })); rb2.Controls.Add(B("&Cancelar", (o2, e2) => { d2.DialogResult = DialogResult.Cancel; d2.Close(); })); fl.Controls.Add(rb2);
                          if (d2.ShowDialog(dlg) != DialogResult.OK) return;
                          string u = t0.Text.Trim(); if (!u.StartsWith("http")) { Aviso("La dirección tiene que empezar con http.", false); return; }
                          int n = GI("rssCant", 0); S("rss" + n, u); S("rssCant", (n + 1).ToString()); verFeeds(); Aviso("Feed agregado.", true);
                      }
                  }));
                  rF.Controls.Add(B("&Quitar feed", (o, e) =>
                  {
                      int i = lbFeeds.SelectedIndex; if (i < 0) { Aviso("Elige primero un feed de la lista.", false); return; }
                      int n = GI("rssCant", 0); var lista = new List<string>(); for (int k = 0; k < n; k++) { string u = urlFeed(k); if (u.Length > 0) lista.Add(u); }
                      if (i < lista.Count) lista.RemoveAt(i);
                      S("rssCant", lista.Count.ToString()); for (int k = 0; k < lista.Count; k++) S("rss" + k, lista[k]); verFeeds(); lbEnt.Items.Clear(); entradas.Clear(); Aviso("Feed quitado.", true);
                  }));
                  rF.Controls.Add(B("&Ver episodios", (o, e) => { int i = lbFeeds.SelectedIndex; if (i < 0) { Aviso("Elige primero un feed de la lista.", false); return; } cargarEntradas(lbFeeds.Items[i].ToString()); }));
                  pr.Controls.Add(rF);
                  var rE = Row();
                  rE.Controls.Add(B("&Agregar el episodio a la lista principal", (o, e) =>
                  {
                      int i = lbEnt.SelectedIndex; if (i < 0 || i >= entradas.Count) { Aviso("Elige primero un episodio.", false); return; }
                      var ep = entradas[i]; string titulo = ep[0], audio = ep[1];
                      if (audio.Length == 0) { Aviso("Ese episodio no trae un archivo de audio.", false); return; }
                      lRssEst.Text = "Bajando el episodio...";
                      System.Threading.ThreadPool.QueueUserWorkItem(_ =>
                      {
                          string ruta = null; string err = null;
                          try { ruta = BajarEpisodio(titulo, audio); } catch (Exception ex) { err = ex.Message; }
                          dlg.BeginInvoke((Action)(() =>
                          {
                              if (ruta == null) { lRssEst.Text = "No se pudo bajar el episodio: " + err + ". No se agregó a la lista."; Aviso("No se pudo bajar el episodio. No se agregó a la lista.", true); return; }
                              eng.Main.Items.Add(ruta);
                              if (lbMain != null) lbMain.Items.Add(Path.GetFileName(ruta));
                              cfg.MainList = new List<string>(eng.Main.Items); cfg.Guardar();
                              lRssEst.Text = "Episodio agregado a la lista principal: " + titulo;
                              Aviso("Episodio agregado a la lista principal.", true);
                          }));
                      });
                  }));
                  rE.Controls.Add(B("&Borrar los episodios descargados", (o, e) => { int n = BorrarCacheRss(); Aviso("Episodios descargados borrados: " + n + ".", true); }));
                  pr.Controls.Add(rE);
                  ONota(pr, "Los fundidos por feed van a venir después, en esta misma pestaña.");
                  verFeeds(); }
                // Detector de silencio: vive dentro de Fundidos y solo vigila las retransmisiones (petición de Ana)
                traer(t, "Detector de silencio", aj("Detector de silencio").Controls.Cast<Control>().ToArray(), true, false);
                // Grabador
                } catch (Exception exGra) { AnotarAjustes("Grabador local", exGra); }
                try {
                t = tGra; p = SubP(t, "Archivo y formato");
                p.Controls.Add(new Label { Text = "Carpeta de grabación", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var rf = Row(); var tf = new TextBox { Width = 420, Text = recFolder.Text, AccessibleName = "Carpeta de grabación" }; tf.TextChanged += (o, e) => recFolder.Text = tf.Text; rf.Controls.Add(tf);
                rf.Controls.Add(B("E&xaminar carpeta", (o, e) => { using (var d = new FolderBrowserDialog()) if (d.ShowDialog(dlg) == DialogResult.OK) tf.Text = d.SelectedPath; })); p.Controls.Add(rf);
                p.Controls.Add(new Label { Text = "Formato de grabación", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var cf = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Formato de grabación" }; foreach (var x in recFmt.Items) cf.Items.Add(x); cf.SelectedIndex = Math.Max(0, recFmt.SelectedIndex); cf.SelectedIndexChanged += (o, e) => recFmt.SelectedIndex = cf.SelectedIndex; p.Controls.Add(cf);
                p.Controls.Add(new Label { Text = "Calidad en kilobits por segundo (WAV y FLAC no la usan)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var cq = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Calidad de grabación en kilobits por segundo" }; foreach (var x in recCal.Items) cq.Items.Add(x); cq.SelectedIndex = Math.Max(0, recCal.SelectedIndex); cq.SelectedIndexChanged += (o, e) => recCal.SelectedIndex = cq.SelectedIndex; p.Controls.Add(cq);
                OLinkChk(p, "Grabar con o sin procesamiento", recProc); ONota(p, "Marcada: la grabación sale igual que en la salida principal, con el volumen general y los limitadores. Desmarcada: sale la mezcla limpia, sin volumen general ni limitadores; si pasa de 0 dBFS se corta.");
                p = SubP(t, "Procesamiento");
                OChk(p, "recVst", "Grabar con VST", false); OChk(p, "recProcOn", "Grabar con el Procesador Ol Producciones", false); OChk(p, "recAgcOn", "Grabar con AGC", false);
                ONota(p, "Para grabar sin estos efectos, deja las casillas desmarcadas. Marcar el procesador o el AGC hace que la grabación salga con el procesamiento, igual que el aire. La casilla de VST queda guardada, pero la grabación con VST todavía no está conectada: se completa en una próxima tanda.");
                p = SubP(t, "División y horarios");
                OLinkChk(p, "Dividir grabaciones en bloques de tiempo continuos", recDiv); OLink(p, "Intervalo de archivo, en minutos, de 1 a 600", recSplit, 1, 600);
                ONota(p, "En WAV, divide las grabaciones largas para no superar el límite de un archivo. La grabación continúa entre archivos.");
                OChk(p, "recAuto", "Activar grabación automática", false);
                ONota(p, "Graba la mezcla local por franja horaria, sin depender del Planificador. Las franjas superpuestas se graban juntas, en un solo archivo. Una grabación manual no se corta al terminar la franja, y una franja nunca corta lo que esté sonando.");
                var lbFranjas = new ListBox { Width = 760, Height = 180, IntegralHeight = false, AccessibleName = "Franjas de grabación automática" }; p.Controls.Add(lbFranjas);
                Action verFranjas = () =>
                {
                    lbFranjas.Items.Clear();
                    int n = GI("franjaCant", 0);
                    for (int i = 0; i < n; i++) { string v = G("franja" + i, ""); if (v.Length == 0) continue; lbFranjas.Items.Add(TextoFranja(v)); }
                };
                Func<int, string, string, string> pedirFranja = (indice, nombre, valor) =>
                {
                    using (var d2 = new Form { Text = "Franja de grabación", Width = 620, Height = 420, StartPosition = FormStartPosition.CenterParent, AccessibleName = "Franja de grabación", Font = Font })
                    {
                        var fl = Pan(d2);
                        fl.Controls.Add(new Label { Text = "Nombre de la franja", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                        var tn = new TextBox { Width = 460, Text = nombre, AccessibleName = "Nombre de la franja" }; fl.Controls.Add(tn);
                        fl.Controls.Add(new Label { Text = "Días", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                        var rd = Row(); var dias = new CheckBox[7]; string[] nomDias = { "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo" };
                        for (int k = 0; k < 7; k++) { dias[k] = new CheckBox { Text = nomDias[k], AutoSize = true, AccessibleName = nomDias[k], Margin = new Padding(3, 3, 8, 3) }; rd.Controls.Add(dias[k]); }
                        fl.Controls.Add(rd);
                        string[] partes = (valor ?? "").Split('|');
                        if (partes.Length >= 4) { for (int k = 0; k < 7; k++) dias[k].Checked = partes[1].Contains((k + 1).ToString()); }
                        else for (int k = 0; k < 7; k++) dias[k].Checked = true;
                        var rh = Row();
                        rh.Controls.Add(new Label { Text = "Desde (HH:MM)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                        var td1 = new TextBox { Width = 80, Text = partes.Length >= 4 ? partes[2] : "08:00", AccessibleName = "Desde, hora y minutos" }; rh.Controls.Add(td1);
                        rh.Controls.Add(new Label { Text = "Hasta (HH:MM)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                        var td2 = new TextBox { Width = 80, Text = partes.Length >= 4 ? partes[3] : "09:00", AccessibleName = "Hasta, hora y minutos" }; rh.Controls.Add(td2);
                        fl.Controls.Add(rh);
                        ONota(fl, "Si la hora de fin es menor que la de inicio, la franja pasa de un día para el otro.");
                        var rb = Row(); rb.Controls.Add(B("&Aceptar", (o2, e2) => { d2.DialogResult = DialogResult.OK; d2.Close(); })); rb.Controls.Add(B("&Cancelar", (o2, e2) => { d2.DialogResult = DialogResult.Cancel; d2.Close(); })); fl.Controls.Add(rb);
                        if (d2.ShowDialog(dlg) != DialogResult.OK) return null;
                        string ds = ""; for (int k = 0; k < 7; k++) if (dias[k].Checked) ds += (k + 1).ToString();
                        if (ds.Length == 0) ds = "1234567";
                        TimeSpan t1, t2; if (!TimeSpan.TryParse(td1.Text.Trim(), out t1) || !TimeSpan.TryParse(td2.Text.Trim(), out t2)) return null;
                        return tn.Text.Trim() + "|" + ds + "|" + t1.ToString(@"hh\:mm") + "|" + t2.ToString(@"hh\:mm");
                    }
                };
                var rFranjas = Row();
                rFranjas.Controls.Add(B("&Añadir horario", (o, e) => { string v = pedirFranja(-1, "", ""); if (v == null) return; int n = GI("franjaCant", 0); S("franja" + n, v); S("franjaCant", (n + 1).ToString()); verFranjas(); Aviso("Horario de grabación agregado.", true); }));
                rFranjas.Controls.Add(B("&Editar horario", (o, e) => { int i = lbFranjas.SelectedIndex; if (i < 0) { Aviso("Elige primero un horario de la lista.", false); return; } string v = G("franja" + i, ""); var pp2 = v.Split('|'); string nv = pedirFranja(i, pp2.Length > 0 ? pp2[0] : "", v); if (nv == null) return; S("franja" + i, nv); verFranjas(); Aviso("Horario de grabación modificado.", true); }));
                rFranjas.Controls.Add(B("&Quitar horario", (o, e) => { int i = lbFranjas.SelectedIndex; if (i < 0) { Aviso("Elige primero un horario de la lista.", false); return; } int n = GI("franjaCant", 0); var lista = new List<string>(); for (int k = 0; k < n; k++) { string v = G("franja" + k, ""); if (v.Length > 0) lista.Add(v); } if (i < lista.Count) lista.RemoveAt(i); S("franjaCant", lista.Count.ToString()); for (int k = 0; k < lista.Count; k++) S("franja" + k, lista[k]); verFranjas(); Aviso("Horario de grabación quitado.", true); }));
                p.Controls.Add(rFranjas);
                verFranjas();
                ONota(p, "Pendiente: la grabación automática por franjas horarias, sin depender del Planificador, todavía no está en la app. La casilla queda guardada para cuando la función esté lista.");
                // Entradas: sub-pestañas Micrófonos y Líneas de Entrada, como en las capturas
                } catch (Exception exEnt) { AnotarAjustes("Entradas", exEnt); }
                try {
                var tpMi = new TabPage("Micrófonos") { AccessibleName = "Micrófonos" }; tEnt.TabPages.Add(tpMi);
                var tpER = new TabPage("Líneas de Entrada") { AccessibleName = "Líneas de Entrada" }; tEnt.TabPages.Add(tpER);
                // Micrófonos: una pestaña por micrófono, campos en el orden de la captura
                var tMic = Sub(tpMi, "Micrófonos");
                for (int q = 1; q <= 4; q++)
                {
                    p = SubP(tMic, "Micrófono " + q);
                    var f0 = micDevs[q - 1].Parent; int iDev = f0.Controls.IndexOf(micDevs[q - 1]); var labDev = iDev > 0 ? f0.Controls[iDev - 1] as Label : null;
                    if (labDev != null) { labDev.Text = "Entrada de Audio:"; labDev.AutoSize = true; labDev.Margin = new Padding(3, 10, 3, 2); movidos.Add(Tuple.Create((Control)labDev, (Control)f0, (Control)p)); p.Controls.Add(labDev); }
                    movidos.Add(Tuple.Create((Control)micDevs[q - 1], (Control)f0, (Control)p)); p.Controls.Add(micDevs[q - 1]);
                    var r0 = micGains[q - 1].Parent; Label labGain = null; foreach (Control c0 in r0.Controls) { labGain = c0 as Label; if (labGain != null) break; }
                    if (labGain != null) { labGain.Text = "Ganancia (%):"; labGain.AutoSize = true; labGain.Margin = new Padding(3, 10, 3, 2); movidos.Add(Tuple.Create((Control)labGain, (Control)r0, (Control)p)); p.Controls.Add(labGain); }
                    movidos.Add(Tuple.Create((Control)micGains[q - 1], (Control)r0, (Control)p)); p.Controls.Add(micGains[q - 1]);
                    OChk(p, "mic" + q + "Dsp", "Aplicar procesador DSP de canal (Gate, Delay, Reverb, Chorus, Flanger)", true);
                    OChk(p, "mic" + q + "Enc", "Enviar micrófono " + q + " a los encoders", true);
                    ODes(p, "mic" + q + "Pre", "Preamplificación (dB)", -24, 24, 0);
                    var re2 = Row(); re2.Controls.Add(new Label { Text = "Efectos dedicados:", AutoSize = true, Margin = new Padding(3, 10, 3, 3) });
                    int qq = q;
                    re2.Controls.Add(B("Ajustar &Gate Mic " + q + "...", (o, e) => EfectoDlg(dlg, "Gate Mic " + qq, "mic" + qq + "Gate", 0)));
                    re2.Controls.Add(B("Ajustar &Delay Mic " + q + "...", (o, e) => EfectoDlg(dlg, "Delay Mic " + qq, "mic" + qq + "Del", 1)));
                    re2.Controls.Add(B("Ajustar &Reverb Mic " + q + "...", (o, e) => EfectoDlg(dlg, "Reverb Mic " + qq, "mic" + qq + "Rev", 2)));
                    re2.Controls.Add(B("Ajustar &Chorus Mic " + q + "...", (o, e) => EfectoDlg(dlg, "Chorus Mic " + qq, "mic" + qq + "Cho", 3)));
                    re2.Controls.Add(B("Ajustar &Flanger Mic " + q + "...", (o, e) => EfectoDlg(dlg, "Flanger Mic " + qq, "mic" + qq + "Fla", 4)));
                    p.Controls.Add(re2);
                    movidos.Add(Tuple.Create((Control)micOpens[q - 1], (Control)r0, (Control)p)); p.Controls.Add(micOpens[q - 1]);
                }
                traer(tMic, "Abrir y cerrar", new Control[] { ctlMicLin }, true, true);
                { var pBot = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, FlowDirection = FlowDirection.LeftToRight }; var bAct = B("&Actualizar dispositivos de audio", (o, e) => ActualizarDispositivos()); bAct.Width = 700; pBot.Controls.Add(bAct); tpMi.Controls.Add(pBot); }
                // Líneas de Entrada: una pestaña por línea, campos en el orden de la captura
                t = Sub(tpER, "Líneas de Entrada");
                for (int q = 1; q <= 4; q++)
                {
                    p = SubP(t, "Línea " + q);
                    ONota(p, "Línea de Entrada " + q + ", Control más Mayúsculas más " + (q + 4) + ".");
                    p.Controls.Add(new Label { Text = "Entrada de Audio:", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                    var cmb = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 520, AccessibleName = "Entrada de Audio de la línea " + q };
                    LinDevItems(cmb); int idv = cmb.Items.IndexOf(G("linDev" + q, "Sin dispositivo")); cmb.SelectedIndex = idv >= 0 ? idv : 0;
                    int ql = q; cmb.SelectedIndexChanged += (o, e) => { S("linDev" + ql, Convert.ToString(cmb.SelectedItem)); AplicarLineas(); };
                    linDevCmb[q - 1] = cmb; p.Controls.Add(cmb);
                    ODes(p, "lin" + q + "Gan", "Ganancia (%)", 0, 150, 100);
                    OChk(p, "lin" + q + "Dsp", "Aplicar procesador DSP de canal (Gate, Delay, Reverb, Chorus, Flanger)", false);
                    OChk(p, "lin" + q + "Enc", "Enviar línea " + q + " a los encoders", true);
                    ODes(p, "lin" + q + "Pre", "Preamplificación (dB)", -24, 24, 0);
                    var rl2 = Row(); rl2.Controls.Add(new Label { Text = "Efectos dedicados:", AutoSize = true, Margin = new Padding(3, 10, 3, 3) });
                    int ql2 = q;
                    rl2.Controls.Add(B("Ajustar &Gate Línea " + q + "...", (o, e) => EfectoDlg(dlg, "Gate Línea " + ql2, "lin" + ql2 + "Gate", 0)));
                    rl2.Controls.Add(B("Ajustar &Delay Línea " + q + "...", (o, e) => EfectoDlg(dlg, "Delay Línea " + ql2, "lin" + ql2 + "Del", 1)));
                    rl2.Controls.Add(B("Ajustar &Reverb Línea " + q + "...", (o, e) => EfectoDlg(dlg, "Reverb Línea " + ql2, "lin" + ql2 + "Rev", 2)));
                    rl2.Controls.Add(B("Ajustar &Chorus Línea " + q + "...", (o, e) => EfectoDlg(dlg, "Chorus Línea " + ql2, "lin" + ql2 + "Cho", 3)));
                    rl2.Controls.Add(B("Ajustar &Flanger Línea " + q + "...", (o, e) => EfectoDlg(dlg, "Flanger Línea " + ql2, "lin" + ql2 + "Fla", 4)));
                    p.Controls.Add(rl2);
                    var bDtmf = B("Configurar detector &DTMF y MF", (o, e) => TonosDlg(dlg)); bDtmf.Width = 700; p.Controls.Add(bDtmf);
                }
                { var pBot2 = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, FlowDirection = FlowDirection.LeftToRight }; var bA2 = B("Actualizar &dispositivos de audio", (o, e) => ActualizarDispositivos()); bA2.Width = 700; pBot2.Controls.Add(bA2); tpER.Controls.Add(pBot2); }
                traer(t, "Fuentes y retransmisión", aj("Entradas remotas").Controls.Cast<Control>().ToArray(), true, false);
                p = SubP(t, "Tonos DTMF");
                ONota(p, "Los tonos DTMF son las teclas de teléfono. Cuando una tecla llega por una entrada remota, suena el jingle asignado a esa tecla.");
                OCmb(p, "tonosModo", "Qué tonos detectar", new[] { "DTMF", "MF", "DTMF y MF" }, "DTMF");
                ONum(p, "tonosUmbral", "Sensibilidad: nivel mínimo del tono, en milésimas (menos es más sensible)", 5, 300, 20);
                ONum(p, "tonosBloques", "Bloques seguidos para confirmar una tecla (cada bloque son 25 milisegundos)", 1, 10, 2);
                ONum(p, "tonosDom", "Dominancia mínima, en décimas (más alto rechaza más voz y ruido)", 10, 100, 20);
                foreach (var c0 in tonosCtl) { movidos.Add(Tuple.Create(c0, c0.Parent, (Control)p)); p.Controls.Add(c0); }
                // Toks horarios y locuciones horarias (dentro de Locuciones)
                p = SubP(tLoc, "Toks horarios"); OChk(p, "tok29", "Emitir toks a los 29:55", false); OChk(p, "tok59", "Emitir toks a los 59:55", false); OFileSel(p, "tokFile", "Archivo de toks horarios"); ONum(p, "tokVol", "Volumen de toks, porcentaje", 0, 150, 100);
                p = SubP(tLoc, "Locuciones horarias"); ODir(p, "locCarpeta", "Carpeta de locuciones (hXXmYY.mp3)"); OChk(p, "locOn", "Activar locuciones horarias automáticas", false);
                OCmb(p, "tokHora", "Tok horario antes de la locución", Toks.Nombres, "Sin tok"); OCmb(p, "locFmt", "Formato de locución horaria", new[] { "24 horas", "12 horas" }, "24 horas");
                p.Controls.Add(new Label { Text = "Minutos de las locuciones automáticas, separados por comas (por ejemplo 0,30)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var tmn = new TextBox { Width = 200, Text = G("locMin", "0"), AccessibleName = "Minutos de las locuciones automáticas" }; tmn.Leave += (o, e) => S("locMin", tmn.Text.Trim()); p.Controls.Add(tmn);
                p.Controls.Add(B("&Gestionar exclusiones", (o, e) => ExclusionesDlg(dlg)));
                p.Controls.Add(B("&Probar la locución de la hora actual", (o, e) => SpeakTime()));
                ONota(p, "Puedes usar tus propias locuciones: elige tu carpeta y pon en ella un audio por cada hora y minuto, llamado hHHmMM, por ejemplo h07m30 para las 7:30, en mp3, wav, m4a, aac, wma o flac. Si no cambias la carpeta, se usan las voces que trae el programa. La tecla H dice la hora con estas mismas locuciones y el mismo formato de 12 o 24 horas; si no hay archivo para esa hora, la dice el lector de pantalla.");
                ONota(p, "La locución de las 14:30, por ejemplo, es el archivo h14m30.mp3 de la carpeta. Con formato de 12 horas, las 14:30 usan h02m30.mp3. Suena por el canal de jingles, por encima de la música.");
                // Preescucha
                p = Pan(Pag(tSal, "Preescucha")); OChk(p, "preOn", "Activar dispositivo de preescucha", true); OCmb(p, "preDev", "Dispositivo de preescucha", Dispositivos(false), "Sin dispositivo"); ODes(p, "preVol", "Volumen de preescucha en porcentaje", 0, 100, 50);
                ONota(p, "Con una pista elegida en la lista de Principal o Auxiliar, pulsa W para preescucharla por este dispositivo, y W otra vez para detener.");
                // Sistema
                } catch (Exception exSal) { AnotarAjustes("Salidas", exSal); }
                try {
                t = tSal;
                { var dp = new TabPage("Dispositivos") { AccessibleName = "Dispositivos" }; t.TabPages.Add(dp); var st = Sub(dp, "Salidas");
                  var top = new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, FlowDirection = FlowDirection.LeftToRight, WrapContents = true }; dp.Controls.Add(top);
                  top.Controls.Add(new Label { Text = "Volumen general en porcentaje (flechas)", AutoSize = true, Margin = new Padding(3, 8, 3, 3) }); movidos.Add(Tuple.Create((Control)master, master.Parent, (Control)top)); top.Controls.Add(master);
                  string[] nsal = { "Master 1", "Master 2", "Monitor 1", "Monitor 2" };
                  for (int q = 0; q < 4; q++) { var cs = new List<Control> { outOn[q], new Label { Text = "Dispositivo", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }, outDev[q], new Label { Text = "Volumen en porcentaje", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }, outVol[q] }; if (q < 2) cs.Add(outMute[q]); traer(st, nsal[q], cs.ToArray(), false, true); }
                  { var tpAct = new TabPage("Actualizar dispositivos") { AccessibleName = "Actualizar dispositivos" }; st.TabPages.Add(tpAct); var pAct = Pan(tpAct); pAct.Controls.Add(B("&Actualizar dispositivos de audio", (o, e) => ActualizarDispositivos())); } }
                var rtp = new TabPage("Enrutado") { AccessibleName = "Enrutado" }; t.TabPages.Add(rtp); var rt = Sub(rtp, "Enrutado");
                string[] sal = { "Master 1", "Master 2", "Monitor 1", "Monitor 2" };
                for (int q = 0; q < 4; q++)
                {
                    p = SubP(rt, sal[q]); ONota(p, "Qué entra en " + sal[q] + ". La música, los jingles, los pisadores y los intros siempre entran.");
                    for (int k = 0; k < 10; k++) { string nom2 = k < 4 ? "Micrófono " + (k + 1) : k < 8 ? "Línea de entrada " + (k - 3) : k == 8 ? "Delay" : "Reverb"; OChk(p, "ruta" + q + "_" + k, "Incluir " + nom2 + " en " + sal[q], RutaDef(q, k)); }
                    OChk(p, "ruta" + q + "_vst", "Incluir VST en " + sal[q], RutaVstDef(q));
                    OChk(p, "outProc" + q, "Incluir el Procesador Ol Producciones en " + sal[q], true);
                    OChk(p, "outAgc" + q, "Incluir AGC en " + sal[q], true);
                    ONota(p, "Con las dos casillas marcadas, esta salida suena como siempre. Si sacás el procesador, esta salida lleva la mezcla sin AGC, sin compresor, sin ecualizador y sin sonoridad, pero con el volumen general y los mismos limitadores. Si sacás solo el AGC, lleva el procesador sin la corrección de nivel del AGC.");
                    OChk(p, "soloFx" + q, "Solo efectos en " + sal[q] + ": llevar únicamente delay y reverb, sin la mezcla seca", false);
                }
                // Preescucha va al final, como en la referencia: Dispositivos, Enrutado, Preescucha.
                try { var pre = t.TabPages.Cast<TabPage>().FirstOrDefault(x => x.Text == "Preescucha"); if (pre != null) { t.TabPages.Remove(pre); t.TabPages.Add(pre); } } catch { }
                } catch (Exception exSis) { AnotarAjustes("Sistema", exSis); }
                try {
                t = tSis;
                p = SubP(t, "Opciones de inicio y actualización");
                var voz = new CheckBox { Text = "Avisos hablados por el lector de pantalla", Checked = !cfg.SinVoz, AutoSize = true, AccessibleName = "Avisos hablados por el lector de pantalla" }; voz.CheckedChanged += (o, e) => { cfg.SinVoz = !voz.Checked; cfg.Guardar(); }; p.Controls.Add(voz);
                { var lec = new Label { AutoSize = true, Margin = new Padding(3, 6, 3, 3), Text = "Lector de pantalla detectado: " + (Voz.Lector.Length > 0 ? Voz.Lector : "ninguno") }; p.Controls.Add(lec);
                  p.Controls.Add(B("Pro&bar el aviso hablado", (o, e) => { lec.Text = "Lector de pantalla detectado: " + (Voz.Lector.Length > 0 ? Voz.Lector : "ninguno"); if (!Voz.Hablar("Prueba del aviso hablado por " + (Voz.Lector.Length > 0 ? Voz.Lector : "el lector de pantalla"), Uia)) Aviso("No hay lector de pantalla que pueda hablar.", false); })); }
                OChk(p, "minBandeja", "Minimizar a la bandeja del sistema", false); OCmb(p, "cierre", "Al cerrar la ventana o pulsar Alt más F4", new[] { "Cerrar el programa", "Minimizar a la bandeja del sistema" }, "Cerrar el programa");
                var wc = new CheckBox { Text = "Iniciar automáticamente con Windows", AutoSize = true, Checked = GB("conWindows", false), AccessibleName = "Iniciar automáticamente con Windows" };
                wc.CheckedChanged += (o, e) => { S("conWindows", wc.Checked ? "1" : "0"); try { using (var rk = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Run", true)) { if (wc.Checked) rk.SetValue("OlProduccionesBroadcast", "\"" + Application.ExecutablePath + "\""); else rk.DeleteValue("OlProduccionesBroadcast", false); } } catch { Aviso("No se pudo cambiar el inicio con Windows.", true); } }; p.Controls.Add(wc);
                OChk(p, "iniciarMin", "Iniciar el programa minimizado en la bandeja", false);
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
                p = SubP(t, "Reproductores");
                OChk(p, "iniciarLista", "Iniciar automáticamente la lista principal al abrir el programa", false);
                OCmb(p, "saltoSegTxt", "Salto de adelantar y retroceder (Control más Av Pág o Re Pág)", new[] { "1 segundo", "2 segundos", "5 segundos", "10 segundos", "15 segundos", "30 segundos", "1 minuto" }, "5 segundos");
                p = SubP(t, "Rendimiento y estabilidad");
                OCmb(p, "perfilRend", "Perfil de rendimiento", new[] { "Ahorro de energía", "Equilibrado", "Máximo rendimiento" }, "Equilibrado");
                OCmb(p, "bufferMs", "Búfer de reproducción local", new[] { "20 milisegundos", "50 milisegundos", "100 milisegundos", "200 milisegundos", "500 milisegundos" }, "50 milisegundos");
                OChk(p, "prioAlta", "Activar prioridad multimedia en Windows", true); ONota(p, "Rendimiento y estabilidad: si el audio se corta en un equipo lento, activa la prioridad multimedia y cierra otros programas. El búfer nuevo se aplica al volver a abrir las salidas (botón Actualizar dispositivos en Salidas).");
                { var tpReg = new TabPage("Registros") { AccessibleName = "Registros" }; t.TabPages.Add(tpReg); var pReg = Pan(tpReg);
                  var ckReg = new List<CheckBox>(); string[] cats = { "Audio y motor", "Eventos y planificador", "Encoders y emisión", "Remoto", "Plugins VST", "Reproductores y listas" };
                  var rbtn = Row(); pReg.Controls.Add(rbtn);
                  rbtn.Controls.Add(B("&Marcar todos los registros", (o, e) => { foreach (var c in ckReg) c.Checked = true; }));
                  rbtn.Controls.Add(B("&Desmarcar todos los registros", (o, e) => { foreach (var c in ckReg) c.Checked = false; }));
                  foreach (var cN in cats) { var ck = new CheckBox { Text = "Anotar: " + cN, AutoSize = true, Checked = GB("reg" + cN, true), AccessibleName = "Anotar: " + cN, Margin = new Padding(3, 8, 3, 3) }; string cc = cN; ck.CheckedChanged += (o, e) => S("reg" + cc, ck.Checked ? "1" : "0"); ckReg.Add(ck); pReg.Controls.Add(ck); }
                  ONota(pReg, "Los errores internos siempre se anotan, aunque desmarques todo.");
                  foreach (var c0 in aj("Registro").Controls.Cast<Control>().ToArray()) { movidos.Add(Tuple.Create(c0, c0.Parent, (Control)pReg)); pReg.Controls.Add(c0); } }
                var pAcc = new TabPage("Accesibilidad") { AccessibleName = "Accesibilidad" }; pAcc.Controls.Add(tAcc); t.TabPages.Add(pAcc);
                // Idioma: por ahora solo español, dicho con claridad, sin inventar traducciones.
                { var pIdi = new TabPage("Idioma") { AccessibleName = "Idioma" }; var pi = Pan(pIdi);
                  pi.Controls.Add(new Label { Text = "Idioma", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                  var cmbIdi = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 320, AccessibleName = "Idioma" }; cmbIdi.Items.Add("Español"); cmbIdi.SelectedIndex = 0; pi.Controls.Add(cmbIdi);
                  ONota(pi, "El idioma se aplica al volver a abrir el perfil.");
                  ONota(pi, "Traducción en curso. Algunos apartados y avisos siguen en español. No cambia tus pistas, horarios ni el audio de emisión.");
                  t.TabPages.Add(pIdi); }
                var pVstHost = new TabPage("Plugins VST") { AccessibleName = "Plugins VST" }; var tVst = Sub(pVstHost, "Plugins VST"); t.TabPages.Add(pVstHost);
                tVst.TabPages.Add(VstPage());
                { var pPuente = SubP(tVst, "Puente VST"); ONota(pPuente, "Este programa es de 64 bits y carga directamente plugins VST2 de 64 bits (archivos .dll), sin necesidad de puente. Los plugins de 32 bits y los VST3 todavía no son compatibles."); }
                { var pMon = SubP(tVst, "Monitor de picos"); ONota(pMon, "Sin medidores: solo avisos hablados por el lector de pantalla. Si el nivel de salida pasa del umbral, el lector lo dice. La protección automática, además, baja el nivel para que no lo pase.");
                  OChk(pMon, "pkAv", "Avisar de picos con el lector de pantalla", false);
                  OCmb(pMon, "pkUmb", "Umbral de aviso de picos", new[] { "-6 dBFS", "-3 dBFS", "-2 dBFS", "-1 dBFS", "-0,5 dBFS" }, "-1 dBFS");
                  OChk(pMon, "pkLim", "Protección automática: limitar la salida al umbral de picos", false); }
                { var pPkE = SubP(tVst, "Picos de encoders");
                  ONota(pPkE, "Estas son las medidas reales de la salida que va a los encoders. Se actualizan solas cada medio segundo mientras esta ventana está abierta.");
                  pPkE.Controls.Add(new Label { Text = "Encoder", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                  var cmbPkE = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 420, AccessibleName = "Encoder" };
                  cmbPkE.Items.Add("Salida general"); foreach (var ce in cfg.Encoders) cmbPkE.Items.Add(ce.Nombre); cmbPkE.SelectedIndex = 0;
                  pPkE.Controls.Add(cmbPkE);
                  Func<string, Label> lect = nom => { pPkE.Controls.Add(new Label { Text = nom, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var v = new Label { Text = "Sin dato", AutoSize = true, AccessibleName = nom, MinimumSize = new Size(220, 20) }; pPkE.Controls.Add(v); return v; };
                  var lEst = lect("Estado del encoder:");
                  var lRuta = lect("Ruta de audio:");
                  var lPkIn = lect("Pico PCM antes de codificar:");
                  var lPkOut = lect("Pico del audio transmitido decodificado:");
                  var lPkMax = lect("Pico máximo transmitido:");
                  var lSat = lect("Bloques saturados en la salida:");
                  Func<float, string> dbTxt = v => v <= 0.00001f ? "Silencio" : (20.0 * Math.Log10(v)).ToString("0.0") + " dBFS";
                  Action leerPk = () =>
                  {
                      try
                      {
                          int iE = cmbPkE.SelectedIndex - 1;
                          if (iE >= 0 && iE < cfg.Encoders.Count)
                          {
                              var cE = cfg.Encoders[iE];
                              lEst.Text = (EncOnline(cE) ? "En línea" : "Desconectado") + ", " + cE.Tipo;
                              lRuta.Text = cE.Dsp ? "Procesada: pasa por el Procesador Ol Producciones" : "Sin procesar: va directo de la mezcla";
                          }
                          else { lEst.Text = "Salida general de la emisión"; lRuta.Text = "Depende de cada encoder"; }
                          lPkIn.Text = dbTxt(eng.PkIn);
                          lPkOut.Text = "No se puede medir desde el programa";
                          lPkMax.Text = dbTxt(eng.PkMax);
                          lSat.Text = eng.Saturados.ToString();
                      }
                      catch { }
                  };
                  var rbPk = Row();
                  rbPk.Controls.Add(B("&Restablecer picos del encoder", (o, e) => { eng.ResetPicos(); leerPk(); Aviso("Picos del encoder restablecidos.", true); }));
                  rbPk.Controls.Add(B("Consultar &niveles con el lector de pantalla", (o, e) => { leerPk(); Aviso("Encoder: " + lEst.Text + ". Ruta de audio: " + lRuta.Text + ". Pico PCM antes de codificar: " + lPkIn.Text + ". Pico máximo transmitido: " + lPkMax.Text + ". Bloques saturados: " + lSat.Text + ".", true); }));
                  pPkE.Controls.Add(rbPk);
                  OChk(pPkE, "pkEncAv", "Avisar de picos en la señal de los encoders con el lector de pantalla", false);
                  ONota(pPkE, "El pico del audio transmitido decodificado no se puede medir desde acá, porque habría que decodificar la señal que ya salió. Las otras tres son medidas reales de la salida. Los avisos hablados usan el mismo umbral que Monitor de picos.");
                  leerPk();
                  var tmrPk = new Timer { Interval = 500 }; tmrPk.Tick += (o, e) => leerPk();
                  dlg.Shown += (o, e) => tmrPk.Start(); dlg.FormClosed += (o, e) => { try { tmrPk.Stop(); tmrPk.Dispose(); } catch { } }; }
                
                } catch (Exception exMapa) { AnotarAjustes("Mapa de secciones", exMapa); }
                try {
                // ---- Red: lo que todavía no está, con su lugar reservado ----
                { var tpDns = Pag(tRed, "DNS dinámico"); var pd = Pan(tpDns);
                  ONota(pd, "Sirve para que un nombre de dominio apunte siempre a la dirección de internet de esta computadora, aunque el proveedor de internet la cambie. Necesita una cuenta en un proveedor de DNS dinámico: hasta que cargues esos datos y lo actives, esto no hace nada.");
                  OChk(pd, "dnsOn", "Activar DNS dinámico", false);
                  OCmb(pd, "dnsProv", "Proveedor", new[] { "Sin proveedor", "DuckDNS", "No-IP", "DynDNS", "Personalizado" }, "Sin proveedor");
                  pd.Controls.Add(new Label { Text = "Nombre de host", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                  var tHost = new TextBox { Width = 420, Text = G("dnsHost", ""), AccessibleName = "Nombre de host" }; tHost.Leave += (o, e) => S("dnsHost", tHost.Text.Trim()); pd.Controls.Add(tHost);
                  pd.Controls.Add(new Label { Text = "Usuario del proveedor", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                  var tUs = new TextBox { Width = 420, Text = G("dnsUser", ""), AccessibleName = "Usuario del proveedor" }; tUs.Leave += (o, e) => S("dnsUser", tUs.Text.Trim()); pd.Controls.Add(tUs);
                  pd.Controls.Add(new Label { Text = "Clave o token del proveedor", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                  var tCl = new TextBox { Width = 420, UseSystemPasswordChar = true, AccessibleName = "Clave o token del proveedor" }; tCl.Leave += (o, e) => S("dnsPass", Cifrar(tCl.Text.Trim())); pd.Controls.Add(tCl);
                  pd.Controls.Add(new Label { Text = "Dirección de actualización (solo para Personalizado; admite {host}, {usuario}, {clave} e {ip})", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                  var tUrl = new TextBox { Width = 640, Text = G("dnsUrl", ""), AccessibleName = "Dirección de actualización" }; tUrl.Leave += (o, e) => S("dnsUrl", tUrl.Text.Trim()); pd.Controls.Add(tUrl);
                  var lDnsEst = new Label { Text = "Última dirección informada: " + (G("dnsLastIp", "").Length > 0 ? G("dnsLastIp", "") : "ninguna todavía"), AutoSize = true, AccessibleName = "Estado del DNS dinámico", Margin = new Padding(3, 10, 3, 2) }; pd.Controls.Add(lDnsEst);
                  var rDns = Row();
                  rDns.Controls.Add(B("&Actualizar ahora", (o, e) => { proxDns = DateTime.MinValue; RevisarDns(); Aviso("Se pidió la actualización del DNS dinámico. Si algo falla, queda en el registro.", true); }));
                  rDns.Controls.Add(B("&Borrar la clave guardada", (o, e) => { S("dnsPass", ""); tCl.Text = ""; Aviso("Clave del proveedor borrada.", true); }));
                  pd.Controls.Add(rDns);
                  ONota(pd, "La clave se guarda cifrada con la protección de Windows, atada a este usuario. No queda escrita en texto plano en el archivo de ajustes."); }
                { var tpNtp = Pag(tRed, "Sincronización de hora"); var pn = Pan(tpNtp);
                  ONota(pn, "Corrige la hora que usa el programa para la programación. No cambia el reloj ni la zona horaria de Windows. Viene apagado.");
                  OChk(pn, "ntpOn", "Sincronizar el reloj interno con NTP", false);
                  OCmb(pn, "ntpSrv", "Servidor NTP", new[] { "pool.ntp.org", "time.windows.com", "time.google.com", "time.cloudflare.com" }, "pool.ntp.org");
                  ONum(pn, "ntpMin", "Intervalo de sincronización, en minutos", 5, 1440, 15);
                  var lNtp = new Label { Text = "Estado: " + ntpEstado + ". Desfase aplicado: " + corrMs.ToString("0") + " milisegundos.", AutoSize = true, AccessibleName = "Estado de la sincronización de hora", Margin = new Padding(3, 10, 3, 2) }; pn.Controls.Add(lNtp);
                  var rNtp = Row();
                  rNtp.Controls.Add(B("&Sincronizar ahora", (o, e) => { proxNtp = DateTime.MinValue; RevisarNtp(); Aviso("Se pidió la sincronización de hora. El resultado se avisa cuando termina.", true); }));
                  rNtp.Controls.Add(B("&Volver a la hora de Windows", (o, e) => { corrMs = 0; ntpEstado = "sin corrección, usando la hora de Windows"; Aviso("El programa vuelve a usar la hora de Windows, sin corrección.", true); }));
                  pn.Controls.Add(rNtp);
                  ONota(pn, "Si una corrección cayera justo cuando hay un evento programado, el programa no la aplica: avisa y espera a la próxima sincronización, para no mover el evento.");
                  ONota(pn, "La referencia tiene además dos casillas, enviar mi hora a los equipos conectados y sincronizar con el principal. No están porque necesitan un acuerdo de hora entre computadoras que este programa todavía no tiene.");
                  var tNtp = new Timer { Interval = 1000 }; tNtp.Tick += (o, e) => { lNtp.Text = "Estado: " + ntpEstado + ". Desfase aplicado: " + corrMs.ToString("0") + " milisegundos."; };
                  dlg.Shown += (o, e) => tNtp.Start(); dlg.FormClosed += (o, e) => { try { tNtp.Stop(); tNtp.Dispose(); } catch { } }; }
                // ---- Procesador: Ecualizador, Compresor multibanda y AGC, como en la referencia ----
                { var tpEq = new TabPage("Ecualizador") { AccessibleName = "Ecualizador" }; tProc.TabPages.Add(tpEq); var pe = Pan(tpEq);
                  ONota(pe, "Una sola configuración. Se aplica en las salidas donde active su casilla. Los cambios se oyen al momento; guarda los ajustes para conservarlos.");
                  OChk(pe, "eqOn", "Activar el Procesador Ol Producciones", false);
                  { var ckE = pe.Controls[pe.Controls.Count - 1] as CheckBox; if (ckE != null) ckE.CheckedChanged += (o, e) => { if (lEstProc != null) lEstProc.Text = EstadoProcesador(); Aviso(EstadoProcesador(), true); }; }
                  ONota(pe, "Realce de bandas y ganancia de salida. Todo en cero de fábrica: no cambia el sonido de antes.");
                  ONum(pe, "eqGraves", "Realce de graves, en dB", -12, 12, 0); ONum(pe, "eqCuerpo", "Realce de cuerpo, en dB", -12, 12, 0);
                  ONum(pe, "eqMedios", "Realce de medios, en dB", -12, 12, 0); ONum(pe, "eqAgudos", "Realce de agudos, en dB", -12, 12, 0);
                  ONum(pe, "eqSalida", "Ganancia de salida, en dB", -12, 12, 0);
                  ONota(pe, "Un nivel demasiado alto puede saturar la salida digital.");
                  OChk(pe, "eqPre", "Aplicar el Procesador Ol Producciones a la preescucha independiente", false);
                  var tpCo = new TabPage("Compresor multibanda") { AccessibleName = "Compresor multibanda" }; tProc.TabPages.Add(tpCo); var pc = Pan(tpCo);
                  ONota(pc, "El umbral indica a partir de qué nivel comprime cada banda. La relación 1 a 1 no comprime. El realce está en Ecualizador. Los cambios se guardan solos.");
                  OChk(pc, "compOn", "Activar el compresor multibanda", false);
                  { var ckC = pc.Controls[pc.Controls.Count - 1] as CheckBox; if (ckC != null) ckC.CheckedChanged += (o, e) => { if (lEstProc != null) lEstProc.Text = EstadoProcesador(); Aviso(EstadoProcesador(), true); }; }
                  string[] bandas = { "Graves", "Cuerpo", "Medios", "Agudos" }; int[] umb2 = { 14, 16, 18, 20 };
                  for (int b3 = 0; b3 < 4; b3++) { ONum(pc, "compThr" + b3, bandas[b3] + ": umbral, en dBFS negativos", 0, 60, umb2[b3]); ONum(pc, "compRel" + b3, bandas[b3] + ": relación en décimas, 10 es 1 a 1 y 40 es 4 a 1", 10, 200, 10); }
                  ONota(pc, "Guardado automático.");
                  var tpAg = new TabPage("AGC") { AccessibleName = "AGC" }; tProc.TabPages.Add(tpAg); var pa = Pan(tpAg);
                  ONota(pa, "Nivela el volumen del programa hacia el objetivo, antes del procesador. Apagado de fábrica: con el procesador encendido deshace la sonoridad de menos 14 LUFS.");
                  OChk(pa, "agcOn", "Activar AGC", false);
                  { var ckA = pa.Controls[pa.Controls.Count - 1] as CheckBox; if (ckA != null) ckA.CheckedChanged += (o, e) => { if (lEstProc != null) lEstProc.Text = EstadoProcesador(); Aviso(EstadoProcesador(), true); }; }
                  ONum(pa, "agcObj", "Nivel objetivo, en dBFS negativos", 0, 40, 18); ONum(pa, "agcMax", "Realce máximo, en dB", 0, 24, 12); ONum(pa, "agcResp", "Tiempo de respuesta, en segundos", 1, 20, 3);
                  OChk(pa, "agcPre", "Aplicar AGC a la preescucha independiente", false);
                  pa.Controls.Add(B("&Guardar ajustes de AGC", (o, e) => { ApplyAll(); cfg.Guardar(); Aviso("Ajustes de AGC guardados.", true); })); }
                // ---- Sistema: orden de las sub-pestañas, sin sacar ninguna ----
                { string[] ordenS = { "Opciones de inicio y actualización", "Idioma", "Reproductores", "Rendimiento y estabilidad", "Registros", "Accesibilidad", "Plugins VST" };
                  Func<string, TabPage> PS = nom => { foreach (TabPage x in tSis.TabPages) if (x.Text == nom) return x; return null; };
                  try { for (int i = 0; i < ordenS.Length; i++) { var x = PS(ordenS[i]); if (x != null) { tSis.TabPages.Remove(x); tSis.TabPages.Insert(Math.Min(i, tSis.TabPages.Count), x); } } }
                  catch (Exception exOS) { AnotarAjustes("Orden de Sistema", exOS); } }
                // Locuciones: mismo orden y mismos nombres que la referencia; lo que no tenemos queda marcado.
                { var tL = tLoc;
                  if (tL != null)
                  {
                      Func<string, TabPage> PL = nom => { foreach (TabPage x in tL.TabPages) if (x.Text == nom) return x; return null; };
                      var intro = PL("Intros automáticos"); if (intro != null) { intro.Text = "Auto intros"; intro.AccessibleName = "Auto intros"; }
                      string[] ordenL = { "Locuciones horarias", "Toks horarios", "Presentador automático", "Pisadores automáticos", "Publicidad", "Informativo", "Promos", "Programas enlatados", "Auto intros" };
                      // Pisadores automáticos: perfiles que se añaden, se editan y se eliminan, como en la referencia.
                      if (PL("Pisadores automáticos") == null)
                      {
                          var tPis = new TabPage("Pisadores automáticos") { AccessibleName = "Pisadores automáticos" }; tL.TabPages.Add(tPis); var pp = Pan(tPis);
                          var lbPis = new ListBox { Width = 760, Height = 300, IntegralHeight = false, AccessibleName = "Perfiles de pisadores automáticos" }; pp.Controls.Add(lbPis);
                          Action refrescar = () => { lbPis.Items.Clear(); int cant = GI("pisCant", 0); for (int i = 0; i < cant; i++) { string v = G("pis" + i, ""); if (v.Length == 0) continue; int barra = v.IndexOf('|'); lbPis.Items.Add(barra > 0 ? v.Substring(0, barra) + ". Archivo: " + v.Substring(barra + 1) : v); } };
                          Func<string, string, string> preguntar = (nombre, archivo) =>
                          {
                              using (var d2 = new Form { Text = "Perfil de pisador", Width = 700, Height = 220, StartPosition = FormStartPosition.CenterParent, AccessibleName = "Perfil de pisador" })
                              {
                                  var fl = Pan(d2);
                                  fl.Controls.Add(new Label { Text = "Nombre del perfil", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                                  var tn = new TextBox { Width = 520, Text = nombre, AccessibleName = "Nombre del perfil" }; fl.Controls.Add(tn);
                                  fl.Controls.Add(new Label { Text = "Archivo del pisador", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                                  var rf = Row(); var ta = new TextBox { Width = 420, Text = archivo, AccessibleName = "Archivo del pisador" }; rf.Controls.Add(ta);
                                  rf.Controls.Add(B("E&xaminar archivo", (o2, e2) => { using (var od = new OpenFileDialog { Filter = "Audio|*.mp3;*.wav;*.ogg;*.flac|Todos|*.*" }) if (od.ShowDialog(d2) == DialogResult.OK) ta.Text = od.FileName; })); fl.Controls.Add(rf);
                                  var rb = Row(); rb.Controls.Add(B("&Aceptar", (o2, e2) => { d2.DialogResult = DialogResult.OK; d2.Close(); })); rb.Controls.Add(B("&Cancelar", (o2, e2) => { d2.DialogResult = DialogResult.Cancel; d2.Close(); })); fl.Controls.Add(rb);
                                  d2.AcceptButton = null;
                                  return d2.ShowDialog(dlg) == DialogResult.OK ? tn.Text.Trim() + "|" + ta.Text.Trim() : null;
                              }
                          };
                          Action<int> guardar = (i) => { if (i < 0) return; int cant = GI("pisCant", 0); var lista = new System.Collections.Generic.List<string>(); for (int k = 0; k < cant; k++) { string v = G("pis" + k, ""); if (v.Length > 0) lista.Add(v); } if (i < lista.Count) lista.RemoveAt(i); S("pisCant", lista.Count.ToString()); for (int k = 0; k < lista.Count; k++) S("pis" + k, lista[k]); refrescar(); };
                          pp.Controls.Add(B("&Añadir perfil", (o2, e2) => { string v = preguntar("", ""); if (string.IsNullOrEmpty(v) || v.StartsWith("|")) return; int cant = GI("pisCant", 0); S("pis" + cant, v); S("pisCant", (cant + 1).ToString()); refrescar(); Aviso("Perfil de pisador agregado.", true); }));
                          pp.Controls.Add(B("&Editar perfil", (o2, e2) => { int i = lbPis.SelectedIndex; if (i < 0) { Aviso("Elige primero un perfil de la lista.", false); return; } string v = G("pis" + i, ""); int barra = v.IndexOf('|'); string n0 = barra > 0 ? v.Substring(0, barra) : v, a0 = barra > 0 ? v.Substring(barra + 1) : ""; string nv = preguntar(n0, a0); if (string.IsNullOrEmpty(nv) || nv.StartsWith("|")) return; S("pis" + i, nv); refrescar(); Aviso("Perfil de pisador modificado.", true); }));
                          pp.Controls.Add(B("&Eliminar perfil", (o2, e2) => { int i = lbPis.SelectedIndex; if (i < 0) { Aviso("Elige primero un perfil de la lista.", false); return; } guardar(i); Aviso("Perfil de pisador eliminado.", true); }));
                          ONota(pp, "Un perfil guarda un nombre y su archivo. Pendiente: el disparo automático de los pisadores todavía no está conectado; los perfiles quedan guardados para cuando la función esté lista.");
                          refrescar();
                      }
                      Action<string, string> ConPlanificador = (nom, que) =>
                      {
                          if (PL(nom) != null) return;
                          var tp = new TabPage(nom) { AccessibleName = nom }; tL.TabPages.Add(tp); var fl = Pan(tp);
                          ONota(fl, "En la referencia, esta pestaña programa " + que + ". En este programa eso se hace en el Planificador de eventos, que es ventana aparte: se abre con Control más E o con F2.");
                          fl.Controls.Add(B("&Abrir el Planificador de eventos", (o, e) => PlanificadorDlg()));
                      };
                      ConPlanificador("Publicidad", "las pautas publicitarias y sus horarios");
                      ConPlanificador("Informativo", "los informativos y sus horarios");
                      // Promos y Programas enlatados son listas de verdad: nombre, archivo y duración.
                      Action<string, string, string> ListaMedia = (nom, clave, ayuda) =>
                      {
                          if (PL(nom) != null) return;
                          var tp = new TabPage(nom) { AccessibleName = nom }; tL.TabPages.Add(tp); var fl = Pan(tp);
                          ONota(fl, ayuda);
                          var lb = new ListBox { Width = 740, Height = 220, IntegralHeight = false, AccessibleName = "Lista de " + nom }; fl.Controls.Add(lb);
                          Action ver = () =>
                          {
                              lb.Items.Clear();
                              int n = GI(clave + "Cant", 0);
                              for (int i = 0; i < n; i++)
                              {
                                  string v = G(clave + i, ""); if (v.Length == 0) continue;
                                  var pp = v.Split('|'); string ruta = pp.Length > 1 ? pp[1] : "";
                                  string dur = DuracionTexto(ruta);
                                  lb.Items.Add((pp.Length > 0 && pp[0].Length > 0 ? pp[0] : System.IO.Path.GetFileName(ruta)) + (dur.Length > 0 ? "  (" + dur + ")" : "") + (System.IO.File.Exists(ruta) ? "" : "  [archivo no encontrado]"));
                              }
                          };
                          Action<string, string, int> guardar = (nombre, ruta, i) =>
                          {
                              if (i < 0) { int n = GI(clave + "Cant", 0); S(clave + n, nombre + "|" + ruta); S(clave + "Cant", (n + 1).ToString()); }
                              else S(clave + i, nombre + "|" + ruta);
                              ver();
                          };
                          var r1 = Row();
                          r1.Controls.Add(B("&Añadir", (o, e) =>
                          {
                              var datos = PedirMedia(dlg, nom, "", "");
                              if (datos == null) return;
                              guardar(datos[0], datos[1], -1);
                              Aviso("Agregado a " + nom + ".", true);
                          }));
                          r1.Controls.Add(B("&Editar", (o, e) =>
                          {
                              int i = lb.SelectedIndex; if (i < 0) { Aviso("Elige primero uno de la lista.", false); return; }
                              var v = G(clave + i, "").Split('|');
                              var datos = PedirMedia(dlg, nom, v.Length > 0 ? v[0] : "", v.Length > 1 ? v[1] : "");
                              if (datos == null) return;
                              guardar(datos[0], datos[1], i);
                              Aviso("Modificado.", true);
                          }));
                          r1.Controls.Add(B("&Quitar", (o, e) =>
                          {
                              int i = lb.SelectedIndex; if (i < 0) { Aviso("Elige primero uno de la lista.", false); return; }
                              int n = GI(clave + "Cant", 0); var lista = new List<string>();
                              for (int k = 0; k < n; k++) { string v = G(clave + k, ""); if (v.Length > 0) lista.Add(v); }
                              if (i < lista.Count) lista.RemoveAt(i);
                              S(clave + "Cant", lista.Count.ToString()); for (int k = 0; k < lista.Count; k++) S(clave + k, lista[k]);
                              ver(); Aviso("Quitado de la lista.", true);
                          }));
                          r1.Controls.Add(B("&Abrir el Planificador", (o, e) => PlanificadorDlg()));
                          fl.Controls.Add(r1);
                          ONota(fl, "Para programarlos, abrí el Planificador y usá el botón Elegir de las listas: ahí aparecen estos nombres con su archivo.");
                          ver();
                      };
                      ListaMedia("Promos", "promo", "Promociones grabadas, listas para programar. Cada una guarda un nombre y su archivo.");
                      ListaMedia("Programas enlatados", "enl", "Programas grabados completos, como Rokoleando o Osvaldo Show. Cada uno guarda un nombre y su archivo.");
                      for (int i = 0; i < ordenL.Length; i++) { var x = PL(ordenL[i]); if (x != null) { tL.TabPages.Remove(x); tL.TabPages.Insert(Math.Min(i, tL.TabPages.Count), x); } }
                  } }
                // Orden final de las trece.
                // Lo que no esté en la lista (restos de la estructura vieja) se quita.
                }
                catch (Exception exAjustes) { AnotarAjustes(exAjustes); }
                var cerrar = new Panel { Dock = DockStyle.Bottom, Height = 56 };
                var bAc = new Button { Text = "&Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, Left = 8, Top = 8, AccessibleName = "Aceptar" };
                var bCa = new Button { Text = "&Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, Left = 160, Top = 8, AccessibleName = "Cancelar" };
                cerrar.Controls.Add(bAc); cerrar.Controls.Add(bCa); dlg.AcceptButton = bAc; dlg.CancelButton = bCa;
                ApplyAll(); cfg.Guardar(); string copia = null; try { copia = File.ReadAllText(Ajustes.RutaAjustes, Encoding.UTF8); } catch { }
                // Páginas que antes estaban en la ventana principal o en las secciones: ahora viven aquí.
                var propios = new List<TabPage>(); var ajenas = new List<TabPage>();
                Action<string, Control[]> nueva = (nom, cs) => { var tp = new TabPage(nom) { AccessibleName = nom }; foreach (var c in cs) { tp.Controls.Add(c); } propios.Add(tp); tc.TabPages.Add(tp); };
                                                // Las pestañas de la ventana principal se apartan mientras la configuración está abierta, sin mostrarse acá.
                                                foreach (TabPage tp in tabsX.TabPages.Cast<TabPage>().Where(x => x.Text != "Intros automáticos" && x.Text != "Entradas remotas" && x.Text != "Micrófonos" && x.Text != "Salidas de audio" && x.Text != "Grabación" && x.Text != "Registro" && x.Text != "Detector de silencio").ToList()) { tabsX.TabPages.Remove(tp); ajenas.Add(tp); }
                // Las cinco secciones ya se crearon en orden al principio de esta ventana: acá solo se comprueba que estén, sin sacar ninguna.
                { string[] ordenFijo = { "Sistema", "Audio", "Red", "Locuciones", "Fundidos" };
                  foreach (var nf in ordenFijo)
                      if (!tc.TabPages.Cast<TabPage>().Any(x => x.Text == nf))
                      {
                          AnotarAjustes(nf, new Exception("La sección no llegó a crearse y se agregó vacía."));
                          var tpf = new TabPage(nf) { AccessibleName = nf }; ONota(Pan(tpf), "Esta sección no se pudo cargar en esta apertura. Queda anotado en errores.log."); tc.TabPages.Add(tpf);
                      } }
                cfgTc = tc;
                dlg.FormClosing += (o, e) => { AplicarSalidas(); cfgTc = null; foreach (var m in movidos) { m.Item3.Controls.Remove(m.Item1); if (m.Item2 != null) m.Item2.Controls.Add(m.Item1); } foreach (var tp in propios) { tc.TabPages.Remove(tp); tp.Controls.Clear(); } foreach (var tp in ajenas) { tc.TabPages.Remove(tp); tabsX.TabPages.Add(tp); } };
                dlg.Controls.Add(tc); dlg.Controls.Add(cerrar);
                dlg.KeyDown += (o, e) => { if (e.Control && e.KeyCode == Keys.K) { e.SuppressKeyPress = true; OpenPisadores(); } };
                { var nombres = new List<string>(); foreach (TabPage tp in tc.TabPages) nombres.Add(tp.Text);
                  var faltan = new List<string>(); foreach (var nf in new[] { "Sistema", "Audio", "Red", "Locuciones", "Fundidos" }) if (!nombres.Contains(nf)) faltan.Add(nf);
                  Aviso("Configuración, " + nombres.Count + " secciones: " + string.Join(", ", nombres.ToArray()) + (faltan.Count > 0 ? ". Faltan: " + string.Join(", ", faltan.ToArray()) : "") + ". " + EstadoProcesador() + " Primera: " + tc.TabPages[0].Text + ". Con Control más Av Pág y Re Pág cambias de sección.", true); }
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
                if (tipo == 0)
                {
                    ONum(p, P + "Thr", "Umbral de la compuerta, en dB negativos", 10, 90, 45);
                    ONum(p, P + "Att", "Ataque: cuánto tarda en abrir, en milisegundos", 1, 200, 3);
                    ONum(p, P + "Hold", "Retención: cuánto se queda abierta después de bajar del umbral, en milisegundos", 0, 1000, 0);
                    ONum(p, P + "Rel", "Tiempo de cierre, en milisegundos", 10, 2000, 200);
                    ONum(p, P + "Red", "Reducción cuando está cerrada, en dB negativos", 6, 80, 80);
                }
                else if (tipo == 1)
                {
                    ONum(p, P + "MsL", "Tiempo del eco izquierdo, en milisegundos", 20, 1500, GI(P + "Ms", 300));
                    ONum(p, P + "MsR", "Tiempo del eco derecho, en milisegundos", 20, 1500, GI(P + "Ms", 300));
                    ONum(p, P + "Fb", "Repeticiones, porcentaje", 0, 90, 30);
                    ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 30);
                }
                else if (tipo == 2)
                {
                    ONum(p, P + "Size", "Tamaño de la sala, porcentaje", 0, 100, 50);
                    ONum(p, P + "Decay", "Decaimiento, en segundos (0 usa el tamaño de la sala)", 0, 20, 0);
                    ONum(p, P + "Damp", "Amortiguamiento, porcentaje (más alto, más apagada)", 0, 95, 25);
                    ONum(p, P + "Pre", "Predelay, en milisegundos", 0, 200, 0);
                    ONum(p, P + "Ancho", "Ancho estéreo, porcentaje (0 igual que antes)", 0, 100, 0);
                    ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 25);
                }
                else if (tipo == 3)
                {
                    ONum(p, P + "Vel", "Velocidad del chorus, en décimas de Hz", 1, 50, 8);
                    ONum(p, P + "Prof", "Profundidad, en milisegundos", 1, 25, 10);
                    ONum(p, P + "Ancho", "Ancho estéreo, porcentaje (0 igual que antes)", 0, 100, 0);
                    ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 30);
                }
                else
                {
                    ONum(p, P + "Vel", "Velocidad del flanger, en décimas de Hz", 1, 50, 5);
                    ONum(p, P + "Prof", "Profundidad, en milisegundos", 1, 8, 3);
                    ONum(p, P + "Fb", "Realimentación, porcentaje", 0, 90, 40);
                    ONum(p, P + "Ancho", "Ancho estéreo, porcentaje (0 igual que antes)", 0, 100, 0);
                    ONum(p, P + "Mix", "Cantidad de efecto, porcentaje", 0, 100, 40);
                }
                ONota(p, "El efecto solo suena si el canal tiene marcado Aplicar procesador DSP de canal.");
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
                    using (var d = new SaveFileDialog { Filter = "Copia de seguridad|*.json", FileName = "Ol Producciones Broadcaster copia " + DateTime.Now.ToString("yyyy-MM-dd") + ".json" })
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
                var nf = new NumericUpDown { Left = 330, Top = 300, Width = 80, Maximum = 20, DecimalPlaces = 1, Increment = 0.5m, Value = 1.5m, AccessibleName = "Fundido de entrada, segundos" };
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
