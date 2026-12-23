using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using NAudio.Wave;

namespace OLProducciones.Broadcast
{
    partial class MainForm : Form
    {
        readonly Engine eng = new Engine();
        Ajustes cfg;
        TabControl tabs;
        TextBox log, nowMain, nowAux;
        ListBox lbMain, lbAux, lbJingle, lbEvents;
        Desliz[] outVol = new Desliz[4]; ComboBox[] outDev = new ComboBox[4]; CheckBox[] outMute = new CheckBox[4]; CheckBox[] outOn = new CheckBox[4];
        Desliz master; NumericUpDown mainOv, auxOv, voiceDb, mainVol, auxVol, mainFi, mainFo, auxFi, auxFo, duckPct, recSplit, stPort, stKbps, silDb, silSecs, idEvery;
        CheckBox voiceChk, mainRep, auxRep, duckMic, duckJin, hourChk, halfChk, recMp3, stSsl, stAuto, silOn;
        ComboBox[] micDevs = new ComboBox[4]; CheckBox[] micOpens = new CheckBox[4]; Desliz[] micGains = new Desliz[4]; ComboBox stKind, evKind, recFmt, recCal; CheckBox recDiv, recProc, emiProc;
        TextBox recFolder, stHost, stMount, stUser, stPass, stName, stGenre, stUrl, silFile, idFile, evTime, evFile, levels, recState, stState;
        CheckBox[] evDay = new CheckBox[7];
        System.Windows.Forms.Timer tick, sched, updTimer;
        string lastKey = ""; bool loading = true;
        Actualizador.Datos updPend; string updPath; bool updBusy;
        readonly List<string> devNames = new List<string>();

        public MainForm()
        {
            cfg = Ajustes.Cargar(); if (cfg.UpdV < 2) { if (cfg.UpdV < 1 && cfg.UpdMin > 5) cfg.UpdMin = 5; cfg.UpdV = 2; cfg.EmiSinProc = true; cfg.RecSinProc = true; cfg.Guardar(); } Actualizador.Desarrollo = cfg.CanalDesarrollo; PestanasTab.DiceGlobal = s => Aviso(s, true);
            Text = "Ol Producciones Broadcaster " + Actualizador.Texto() + " - Perfil: " + PerfilActivo(); AccessibleName = "Ol Producciones Broadcaster, versión " + Actualizador.Texto() + ", perfil " + PerfilActivo();
            StartPosition = FormStartPosition.CenterScreen; Size = new Size(1280, 900); MinimumSize = new Size(900, 640);
            Font = new Font("Segoe UI", 12f); BackColor = SystemColors.Window; ForeColor = SystemColors.WindowText; KeyPreview = true;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

            tabs = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Secciones", Multiline = true, Padding = new Point(14, 8) };
            var bottom = new Panel { Dock = DockStyle.Bottom, Height = 170 };
            log = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Dock = DockStyle.Fill, AccessibleName = "Registro de avisos y estado", TabIndex = 0 };
            var lg = new Label { Text = "Registro de avisos y estado", Dock = DockStyle.Top, AutoSize = true };
            bottom.Controls.Add(log); bottom.Controls.Add(lg);
            Controls.Add(tabs);
            var ms = new MenuStrip { AccessibleName = "Menú principal", Dock = DockStyle.Top };
            ConstruirMenus(ms); Controls.Add(ms); MainMenuStrip = ms;

            for (int i = 0; i < 4; i++) { outVol[i] = new Desliz(); outDev[i] = new ComboBox(); outMute[i] = new CheckBox(); outOn[i] = new CheckBox(); }
            RefreshDevices();
            tabs.TabPages.Add(DeckPage("Principal", eng.Main, cfg.MainList, out lbMain, out nowMain, out mainVol, out mainFi, out mainFo, out mainRep));
            tabs.TabPages.Add(JinglePage());
            tabs.TabPages.Add(DeckPage("Auxiliar", eng.Aux, cfg.AuxList, out lbAux, out nowAux, out auxVol, out auxFi, out auxFo, out auxRep));
            // La ventana principal sólo lleva las tres listas. Lo demás vive en la ventana de secciones, que se abre desde los menús y los atajos.
            tabsX = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Secciones", Multiline = true, Padding = new Point(14, 8) };
            SchedPage(); tabsX.TabPages.Add(MicPage());
            tabsX.TabPages.Add(RemotePage()); tabsX.TabPages.Add(OutPage()); tabsX.TabPages.Add(RecPage()); StreamPage(); MonitorPage(); tabsX.TabPages.Add(monP2); tabsX.TabPages.Add(IntroPage());
            foreach (TabPage tp0 in tabs.TabPages.Cast<TabPage>().Reverse().ToList()) { tabs.TabPages.Remove(tp0); tabsX.TabPages.Insert(0, tp0); }
            Controls.Remove(tabs); tabs = ConstruirPrincipal(); Controls.Add(tabs); ctlR.Dock = DockStyle.Bottom; ctlR.Parent?.Controls.Remove(ctlR); Controls.Add(ctlR); for (int ri = 0; ri < 10; ri++) { int rk = ri; var cm = new ContextMenuStrip(); cm.Items.Add("Asignar este botón, F2", null, (o, e) => EditarR(rk)); btnR[ri].ContextMenuStrip = cm; } tabs.BringToFront();
            var tpL = Page("Registro"); bottom.Dock = DockStyle.Fill; tpL.Controls.Add(bottom); tabsX.TabPages.Add(tpL);

            LoadIntoControls();
            eng.Alert += s => Aviso(s, true);
            eng.Main.Changed += OnChanged; eng.Aux.Changed += OnChanged;
            eng.Main.Problem += s => Aviso(s, false); eng.Aux.Problem += s => Aviso(s, false); eng.Jingle.Problem += s => Aviso(s, false);
            eng.Rec.Status = s => Aviso(s, false); eng.Strm.Status = s => Aviso(s, false);
            eng.Strm.Version = Actualizador.Texto();
            loading = false; ApplyAll(); ApplyOutputs(); ApplyMic();
            eng.Start(); IniciarLineas();

            tick = new System.Windows.Forms.Timer { Interval = 500 }; tick.Tick += (o, e) => { Meters(); RevisarFranjas(); RevisarDns(); RevisarNtp(); RevisarAire(); }; tick.Start();
            sched = new System.Windows.Forms.Timer { Interval = 1000 }; sched.Tick += (o, e) => Schedule(); sched.Start();
            updTimer = new System.Windows.Forms.Timer { Interval = 20000 };
            bool primera = true; updTimer.Tick += (o, e) => { SetUpdInterval(); if (primera || cfg.UpdMin > 0 || updPend != null) CheckUpdate(); primera = false; };
            updTimer.Start();
            Shown += (o, e) => { IniciarOpc(); AvisoErrorAnterior(); var tm = new System.Windows.Forms.Timer { Interval = 2000 }; tm.Tick += (o2, e2) => { listo = true; tm.Stop(); if (!cfg.SinVoz && !IsDisposed) { verDicha = DateTime.Now; Anunciar("Iniciando Ol Producciones Broadcaster, versión " + Actualizador.Texto() + ", listo."); } }; tm.Start(); Aviso("Ol Producciones Broadcaster " + Actualizador.Texto() + " listo.", false); };
            FormClosing += (o, e) => { if (!salir && e.CloseReason == CloseReason.UserClosing && G("cierre", "Cerrar el programa").StartsWith("Minimizar")) { e.Cancel = true; ABandeja(); return; } if (!cfgBloqueada) { ApplyAll(); cfg.Guardar(); } eng.Shutdown(); };
        }

        // ---------- ayudas de pantalla ----------
        Label L(string t) { return new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) }; }
        Button B(string t, EventHandler h) { var b = new Button { Text = t, AutoSize = true, MinimumSize = new Size(0, 40), Margin = new Padding(3), AccessibleName = t.Replace("&", "") }; b.Click += h; return b; }
        CheckBox C(string t, bool v, EventHandler h = null) { var c = new CheckBox { Text = t, AutoSize = true, Checked = v, Margin = new Padding(3, 6, 3, 3), AccessibleName = t.Replace("&", "") }; c.CheckedChanged += h ?? ((o, e) => ApplyAll()); return c; }
        /// <summary>Deslizador accesible: flechas de 1 en 1, Re Pág y Av Pág de 10 en 10, Inicio y Fin a los extremos. El lector dice el nombre y el valor.</summary>
        Desliz D(string name, int min, int max, int val)
        { var s = new Desliz { Minimum = min, Maximum = max, SmallChange = 1, LargeChange = 10, TickFrequency = 10, Width = 320, Height = 45, AccessibleName = name, Margin = new Padding(3), TabStop = true }; s.Value = val; s.ValueChanged += (o, e) => ApplyAll(); return s; }
        NumericUpDown N(string name, decimal min, decimal max, decimal val, int dec = 0, decimal step = 1)
        { var n = new NumericUpDown { Minimum = min, Maximum = max, Value = val, DecimalPlaces = dec, Increment = step, Width = 140, AccessibleName = name, Margin = new Padding(3) }; n.ValueChanged += (o, e) => ApplyAll(); return n; }
        TextBox T(string name, string v, int w = 460, bool pass = false) { var t = new TextBox { Text = v, Width = w, AccessibleName = name, Margin = new Padding(3), UseSystemPasswordChar = false }; return t; }
        TextBox RO(string name, int h = 28) { return new TextBox { ReadOnly = true, Width = 600, Multiline = h > 30, Height = h, AccessibleName = name, Margin = new Padding(3) }; }
        FlowLayoutPanel Row() { return new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.LeftToRight, WrapContents = true, Margin = new Padding(0) }; }
        TabPage Page(string name) { var p = new TabPage(name) { AutoScroll = true, AccessibleName = name, Padding = new Padding(8) }; return p; }
        FlowLayoutPanel Col(TabPage p) { var f = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true }; p.Controls.Add(f); return f; }

        // Familia de un aviso, para el registro por categorias de la configuracion.
        static string FamiliaDe(string s)
        {
            if (s.StartsWith("Evento") || s.StartsWith("Planificador") || s.StartsWith("Próximo") || s.StartsWith("Pauta")) return "eventos";
            if (s.StartsWith("Encoder") || s.StartsWith("Transmit") || s.StartsWith("Conect") || s.StartsWith("Se perd")) return "encoders";
            if (s.StartsWith("Fuente") || s.StartsWith("Remot") || s.StartsWith("Entrada remota") || s.StartsWith("Retransmisión")) return "remoto";
            if (s.StartsWith("VST") || s.StartsWith("Plugin")) return "vst";
            if (s.StartsWith("Suena") || s.StartsWith("Pista") || s.StartsWith("Lista") || s.StartsWith("Canción") || s.StartsWith("Reproduc") || s.StartsWith("Perfil")) return "reproductores";
            return "audio";
        }
        // Las casillas de la pestana Registros ya existian; esto es lo que faltaba: respetarlas al anotar.
        bool Anotar(string familia)
        {
            string k = familia == "eventos" ? "regEventos y planificador"
                     : familia == "encoders" ? "regEncoders y emisión"
                     : familia == "remoto" ? "regRemoto"
                     : familia == "vst" ? "regPlugins VST"
                     : familia == "reproductores" ? "regReproductores y listas"
                     : "regAudio y motor";
            return G(k, "1") != "0";
        }

        void Aviso(string s, bool voz)
        {
            if (IsDisposed) return;
            Action a = () =>
            {
                if (Anotar(FamiliaDe(s))) log.AppendText(DateTime.Now.ToString("HH:mm:ss") + "  " + s + "\r\n");
                if (log.TextLength > 20000) log.Text = log.Text.Substring(log.TextLength - 12000);
                if ((voz || s.StartsWith("Micrófono") || s.StartsWith("Transmitiendo") || s.StartsWith("Se perdió") || s.StartsWith("Grabando") || s.StartsWith("Grabación") || s.StartsWith("Fuente") || s.StartsWith("Evento agregado")) && !cfg.SinVoz) Anunciar(s);
                if (stState != null && s.StartsWith("Conect") || s.StartsWith("Transmit") || s.StartsWith("Se perd") || s.StartsWith("Transmisi")) { if (stState != null) stState.Text = s; }
                if (recState != null && (s.StartsWith("Grab"))) recState.Text = s;
            };
            try { if (InvokeRequired) BeginInvoke(a); else a(); } catch { }
        }

        void OnChanged(Deck d, string name)
        {
            try
            {
                BeginInvoke((Action)(() =>
                {
                    var tb = d == eng.Main ? nowMain : nowAux; if (tb != null) tb.Text = name.Length > 0 ? name : "Nada suena";
                    if (name.Length == 0 && G("anunFinLista", "0") == "1") Aviso("Se terminó la lista de " + d.Name + ".", true);
                    if (name.Length > 0) { TryIntro(d); PresCancion(d); Aviso(d.Name + ": suena " + name, G("anunTitulo", "0") == "1"); if (d == eng.Main) { eng.Strm.Song = name; eng.Srv.Song = name; EncSong(name); try { Directory.CreateDirectory(Ajustes.Dir); File.WriteAllText(Path.Combine(Ajustes.Dir, "ahora-suena.txt"), name, Encoding.UTF8); } catch { } } }
                    var lb = d == eng.Main ? lbMain : lbAux; if (lb != null && d.Index >= 0 && d.Index < lb.Items.Count && d.Active) lb.SelectedIndex = d.Index;
                }));
            }
            catch { }
        }

        // ---------- paginas ----------
        const string Filtro = "Audio|*.mp3;*.wav;*.aac;*.m4a;*.wma;*.flac;*.ogg|Todos los archivos|*.*";

        TabPage DeckPage(string title, Deck d, List<string> saved, out ListBox lb, out TextBox now, out NumericUpDown vol, out NumericUpDown fi, out NumericUpDown fo, out CheckBox rep)
        {
            var p = Page(title); var f = Col(p);
            var list = new ListBox { Width = 700, Height = 200, AccessibleName = "Lista de " + title + ". Control A selecciona todo. Control Suprimir vacía la lista", IntegralHeight = false, SelectionMode = SelectionMode.MultiExtended };
            lb = list;
            // Con la casilla "cargar la lista principal al abrir" apagada, la lista guardada queda en los
            // ajustes pero no se carga: el programa abre con el reproductor principal vacio.
            bool cargarLista = !(title == "Principal" && G("autoLista", "1") == "0");
            if (cargarLista) foreach (var s in saved) { d.Items.Add(s); list.Items.Add(Path.GetFileName(s)); }
            f.Controls.Add(L("Lista de reproducción de " + title)); f.Controls.Add(list);
            Action reload = () => { int i = list.SelectedIndex; list.Items.Clear(); foreach (var s in d.Items) list.Items.Add(Path.GetFileName(s)); if (i >= 0 && i < list.Items.Count) list.SelectedIndex = i; };
Action removeSel = () => { var idx = new List<int>(); foreach (int q in list.SelectedIndices) idx.Add(q); if (idx.Count == 0) return; idx.Sort(); int first = idx[0]; for (int q = idx.Count - 1; q >= 0; q--) d.Items.RemoveAt(idx[q]); reload(); if (list.Items.Count > 0) list.SelectedIndex = Math.Min(first, list.Items.Count - 1); SaveLists(); Aviso(idx.Count == 1 ? "Pista quitada." : idx.Count + " pistas quitadas.", true); };
            Action clearAll = () => { if (d.Items.Count == 0) { Aviso("La lista de " + title + " ya está vacía.", true); return; } Aviso("¿Vaciar la lista de " + title + "? Tiene " + d.Items.Count + " pistas. Responde Sí o No.", true); if (MessageBox.Show(this, "¿Vaciar toda la lista de " + title + "? Tiene " + d.Items.Count + " pistas. Las pistas no se borran del disco.", "Vaciar lista", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes) { d.Items.Clear(); reload(); SaveLists(); Aviso("Lista vaciada.", true); } else Aviso("No se vació la lista.", true); };
            var r1 = Row();
            r1.Controls.Add(B("&Agregar archivos", (o, e) => { using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) { foreach (var x in dlg.FileNames) d.Items.Add(x); reload(); SaveLists(); } }));
            r1.Controls.Add(B("&Quitar las seleccionadas", (o, e) => removeSel()));
            r1.Controls.Add(B("&Vaciar la lista", (o, e) => clearAll()));
            r1.Controls.Add(B("Su&bir", (o, e) => { int i = list.SelectedIndex; if (i > 0) { var t = d.Items[i]; d.Items.RemoveAt(i); d.Items.Insert(i - 1, t); reload(); list.SelectedIndex = i - 1; SaveLists(); } }));
            r1.Controls.Add(B("Ba&jar en la lista", (o, e) => { int i = list.SelectedIndex; if (i >= 0 && i < d.Items.Count - 1) { var t = d.Items[i]; d.Items.RemoveAt(i); d.Items.Insert(i + 1, t); reload(); list.SelectedIndex = i + 1; SaveLists(); } }));
            f.Controls.Add(r1);
            var r2 = Row();
            r2.Controls.Add(B("&Reproducir la seleccionada", (o, e) => { if (list.SelectedIndex >= 0) d.PlayIndex(list.SelectedIndex); else d.PlayOrResume(); CortaSintoniaSiPrincipal(d); }));
            r2.Controls.Add(B("&Pausa o continuar", (o, e) => { if (d.Active && d.Playing) d.Pause(); else d.PlayOrResume(); }));
            r2.Controls.Add(B("&Detener", (o, e) => d.Stop()));
            r2.Controls.Add(B("Si&guiente (N)", (o, e) => d.Next()));
            r2.Controls.Add(B("Atrasar 1&0 segundos", (o, e) => Buscar(d, -10)));
            r2.Controls.Add(B("Adelantar 10 &segundos", (o, e) => Buscar(d, 10)));
            r2.Controls.Add(B("Marcar punto de c&ue (Q)", (o, e) => MarcarCue(d)));
            r2.Controls.Add(B("Ir al cue (Mayús más Q)", (o, e) => IrCue(d)));
            f.Controls.Add(r2);
            list.DoubleClick += (o, e) => { if (list.SelectedIndex >= 0) d.PlayIndex(list.SelectedIndex); };
            list.KeyDown += (o, e) => { if (!e.Control && !e.Alt && !e.Shift && e.KeyCode == Keys.S) { d.Stop(); Aviso(d.Name + " detenido.", true); e.Handled = true; e.SuppressKeyPress = true; return; } if (!e.Control && !e.Alt && !e.Shift && e.KeyCode == Keys.P) { if (list.SelectedIndex >= 0) d.PlayIndex(list.SelectedIndex); else d.PlayOrResume(); CortaSintoniaSiPrincipal(d); e.Handled = true; e.SuppressKeyPress = true; return; } if (e.KeyCode == Keys.O && !e.Control && !e.Alt) { using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) { foreach (var x in dlg.FileNames) d.Items.Add(x); reload(); SaveLists(); } e.Handled = true; e.SuppressKeyPress = true; return; } if (e.KeyCode == Keys.Delete && e.Control) { clearAll(); e.Handled = true; e.SuppressKeyPress = true; return; } if (e.KeyCode == Keys.A && e.Control) { for (int q = 0; q < list.Items.Count; q++) list.SetSelected(q, true); Aviso("Toda la lista seleccionada, " + list.Items.Count + " pistas.", true); e.Handled = true; e.SuppressKeyPress = true; return; } if (e.KeyCode == Keys.Delete && list.SelectedIndex >= 0) { removeSel(); e.Handled = true; return; } if (e.KeyCode == Keys.Enter && list.SelectedIndex >= 0) { d.PlayIndex(list.SelectedIndex); CortaSintoniaSiPrincipal(d); e.Handled = true; } };
            now = RO("Ahora suena en " + title); now.Text = "Nada suena";
            f.Controls.Add(L("Ahora suena")); f.Controls.Add(now);
            var rv = Row();
            vol = N("Volumen de " + title + ", de 0 a 100", 0, 100, 100); fi = N("Fundido de entrada de " + title + ", en segundos", 0, 20, 2, 1, 0.5m); fo = N("Fundido de salida de " + title + ", en segundos", 0, 20, 3, 1, 0.5m);
            rv.Controls.Add(L("Volumen (0 a 100)")); rv.Controls.Add(vol); rv.Controls.Add(L("Fundido de entrada (segundos)")); rv.Controls.Add(fi); rv.Controls.Add(L("Fundido de salida (segundos)")); rv.Controls.Add(fo);
            f.Controls.Add(rv);
            var ov = N("Solapamiento entre pistas de " + title + ", en segundos, 0 para fundidos separados", 0, 20, d == eng.Main ? 3 : 0, 1, 0.5m);
            if (d == eng.Main) mainOv = ov; else auxOv = ov;
            f.Controls.Add(L("Solapamiento entre pistas, en segundos (fundido cruzado; 0 para que una termine y luego entre la otra)")); f.Controls.Add(ov);
            rep = C("Repetir la lista al terminar", true); f.Controls.Add(rep);
            return p;
        }

        TabPage JinglePage()
        {
            var p = Page("Sintonías"); var f = Col(p);
            lbJingle = new ListBox { Width = 700, Height = 220, AccessibleName = "Lista de jingles y cuñas", IntegralHeight = false };
            foreach (var s in cfg.Jingles) lbJingle.Items.Add(Path.GetFileName(s));
            f.Controls.Add(L("Jingles y cuñas. Las teclas Mayúsculas más F1 a F10 reproducen los diez primeros.")); f.Controls.Add(lbJingle);
            var r = Row();
            r.Controls.Add(B("&Agregar archivos", (o, e) => { using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) { foreach (var x in dlg.FileNames) { cfg.Jingles.Add(x); lbJingle.Items.Add(Path.GetFileName(x)); } cfg.Guardar(); } }));
            r.Controls.Add(B("&Quitar", (o, e) => { int i = lbJingle.SelectedIndex; if (i >= 0) { cfg.Jingles.RemoveAt(i); lbJingle.Items.RemoveAt(i); cfg.Guardar(); } }));
            r.Controls.Add(B("Reproducir el &jingle seleccionado", (o, e) => { if (lbJingle.SelectedIndex >= 0) PlayJingle(lbJingle.SelectedIndex); }));
            r.Controls.Add(B("&Detener jingle", (o, e) => eng.Jingle.Stop()));
            f.Controls.Add(r);
            lbJingle.KeyDown += (o, e) => { if (!e.Control && !e.Alt && !e.Shift && e.KeyCode == Keys.S) { eng.Jingle.Stop(); e.Handled = true; e.SuppressKeyPress = true; return; } if (!e.Control && !e.Alt && !e.Shift && e.KeyCode == Keys.P) { if (lbJingle.SelectedIndex >= 0) PlayJingle(lbJingle.SelectedIndex); e.Handled = true; e.SuppressKeyPress = true; return; } if (e.KeyCode == Keys.O && !e.Control && !e.Alt) { using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) { foreach (var x in dlg.FileNames) { cfg.Jingles.Add(x); lbJingle.Items.Add(Path.GetFileName(x)); } cfg.Guardar(); } e.Handled = true; e.SuppressKeyPress = true; return; } if (e.KeyCode == Keys.Delete && lbJingle.SelectedIndex >= 0) { int i0 = lbJingle.SelectedIndex; cfg.Jingles.RemoveAt(i0); lbJingle.Items.RemoveAt(i0); cfg.Guardar(); e.Handled = true; return; } if (e.KeyCode == Keys.Enter && lbJingle.SelectedIndex >= 0) { PlayJingle(lbJingle.SelectedIndex); e.Handled = true; } };
            duckJin = C("Bajar la música mientras suena un jingle", true); f.Controls.Add(duckJin);
            return p;
        }
        void PlayJingle(int i) { if (i >= 0 && i < cfg.Jingles.Count && File.Exists(cfg.Jingles[i])) eng.Jingle.Enqueue(cfg.Jingles[i]); else Aviso("No se encontró ese jingle.", false); }
        // Al arrancar una canción a mano en Principal, la sintonía que sonaba se detiene (no se queda encima).
        void CortaSintoniaSiPrincipal(Deck d) { if (d == eng.Main && eng.Jingle.Active) { eng.Jingle.Stop(); Aviso("Sintonía detenida.", true); } }

        // ---------- programacion (Planificador de Osvaldo) ----------
        Planificador plan = new Planificador();
        TabControl schedTabs; ListBox[] schedLists; readonly List<List<ReglaProgramacion>> schedRows = new List<List<ReglaProgramacion>>();
        NumericUpDown pisVolG; NumericUpDown evPrio; CheckBox evExacta, evHab; ListBox evBlock; ReglaProgramacion editing;
        static readonly string[] TipoNombres = { "Todas", "Cuña", "Jingle", "Identificacion", "Hora", "Auxiliar", "Bloque", "Inmediato" };
        static string PlanRuta { get { return Path.Combine(Ajustes.Dir, "programacion.json"); } }

        FlowLayoutPanel ctlPlanOpc;
        TabPage SchedPage()
        {
            var p = new TabPage("Planificador de eventos"); var f = new FlowLayoutPanel();
            ctlPlanOpc = new FlowLayoutPanel { FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoSize = true, AccessibleName = "Opciones del planificador" };
            hourChk = C("Decir la hora cada hora en punto", false); halfChk = C("Decir la hora también y media", false);
            ctlPlanOpc.Controls.Add(hourChk); ctlPlanOpc.Controls.Add(halfChk);
            ctlPlanOpc.Controls.Add(L("Identificación de la emisora cada cuántos minutos (0 para apagar)")); idEvery = N("Identificación cada cuántos minutos", 0, 240, 0); ctlPlanOpc.Controls.Add(idEvery);
            ctlPlanOpc.Controls.Add(L("Archivo de la identificación")); var ri = Row(); idFile = T("Archivo de la identificación", "", 520); ri.Controls.Add(idFile);
            ri.Controls.Add(B("Exa&minar identificación", (o, e) => { using (var dlg = new OpenFileDialog { Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) idFile.Text = dlg.FileName; })); ctlPlanOpc.Controls.Add(ri);
            LimpiarCacheRss();
            InitPlan();
            return p;
        }

        void InitPlan()
        {
            plan.Ahora = () => AhoraCorregida();
            plan.EstaLibre = () => !eng.Jingle.Active;
            plan.Aviso += s => Aviso(s, false);
            plan.Disparar += (r, files) => { var fl = new List<string>(files); try { BeginInvoke((Action)(() => FireRule(r, fl))); } catch { } };
            try
            {
                if (File.Exists(PlanRuta)) { foreach (var pr in plan.CargarArchivo(PlanRuta)) Aviso("Planificador: " + pr, false); }
                else
                {
                    foreach (var x in cfg.Events) try { plan.Agregar(new ReglaProgramacion { Hora = x.Time, Dias = x.Days, Tipo = x.Kind == "Identificación" ? "Identificacion" : x.Kind, Archivo = x.File, Exacta = true }); } catch { }
                    cfg.Events.Clear();
                }
            }
            catch (Exception ex) { Aviso("No se pudo leer la programación: " + ex.Message, false); }
            ReloadRules(); if (PlanActivo()) plan.Iniciar();
        }

        void FireRule(ReglaProgramacion r, List<string> files)
        {
            disparados.Add(ClaveDisp(r));
            string t = Planificador.NormalizarTipo(r.Tipo);
            if (t == "Hora") { SpeakTime(); return; }
            if (t == "Retransmision") { IniciarRetransmisionEvento(r); return; }
            if (t == "DetenerRetransmision") { StopRelayTodas(); Aviso("Planificador: detener retransmisión de las " + r.Hora + ".", true); return; }
            if (Planificador.Interrumpe(r) && files.Count > 0) { try { eng.Jingle.Stop(); } catch { } }
            foreach (var fl in files)
            {
                if (t == "Auxiliar") eng.Aux.Enqueue(fl); else eng.Jingle.Enqueue(fl);
            }
            Aviso("Planificador: " + Planificador.Describir(r), false);
        }

        void IniciarRetransmisionEvento(ReglaProgramacion r)
        {
            try
            {
                string url = r.Archivo; var rel = new Retransmision("Evento " + r.Hora, url) { Reconectar = true, Abierta = true };
                rel.Aviso += s2 => Aviso("Retransmisión del evento: " + s2, false);
                rel.TituloCambio += tt => Aviso("Retransmisión del evento, suena: " + tt, true);
                if (eng.Sources.Cantidad >= MezcladorEntradas.MaximoFuentes) { Aviso("No se pudo iniciar la retransmisión del evento de las " + r.Hora + ": ya hay 10 fuentes.", true); return; }
                eng.Sources.Agregar(rel); rel.Iniciar();
                Aviso("Planificador: empieza la retransmisión de las " + r.Hora + ", dura " + r.DuracionMin + " minutos.", true);
                var tm = new System.Windows.Forms.Timer { Interval = Math.Max(1, r.DuracionMin) * 60000 };
                tm.Tick += (o, e) => { tm.Stop(); tm.Dispose(); try { rel.Detener(); eng.Sources.Quitar(rel); } catch { } Aviso("Planificador: terminó la retransmisión de las " + r.Hora + ".", true); };
                tm.Start();
            }
            catch (Exception ex) { Aviso("No se pudo iniciar la retransmisión del evento: " + ex.Message, true); }
        }

        void ReloadRules() { }
        void SavePlan() { try { Directory.CreateDirectory(Ajustes.Dir); plan.GuardarArchivo(PlanRuta); } catch (Exception ex) { Aviso("No se pudo guardar la programación: " + ex.Message, false); } }

        TabPage MicPage()
        {
            var p = Page("Micrófonos"); var f = Col(p);
            for (int q = 0; q < 4; q++)
            {
                int k = q; string nm = "Micrófono " + (q + 1);
                f.Controls.Add(L(nm + ": dispositivo")); var cb = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 520, AccessibleName = "Dispositivo del " + nm.ToLower() };
                cb.Items.Add("(Ninguno)"); cb.Items.Add("(Predeterminado de Windows)");
                for (int i = 0; i < WaveInEvent.DeviceCount; i++) cb.Items.Add(WaveInEvent.GetCapabilities(i).ProductName);
                micDevs[q] = cb; f.Controls.Add(cb);
                var r = Row();
                var op = C(nm + " al &aire (Control, Mayúsculas y " + (q + 1) + ")", false, (o, e) => { eng.Mics[k].Open = micOpens[k].Checked; if (!loading) VozTrasCambio(micOpens[k].Checked); Aviso(nm + (micOpens[k].Checked ? " al aire." : " cerrado."), false); });
                op.AccessibleName = nm + " al aire"; micOpens[q] = op; r.Controls.Add(op);
                r.Controls.Add(L("Ganancia, en porcentaje (0 a 150, flechas)")); micGains[q] = D("Ganancia del " + nm.ToLower() + " en porcentaje", 0, 150, 100); r.Controls.Add(micGains[q]);
                r.Controls.Add(B("Medir el &nivel", (o, e) => MedirNivelMicrofono(k)));
                f.Controls.Add(r);
            }
            f.Controls.Add(B("&Actualizar la lista de micrófonos", (o, e) => ActualizarListaMicrofonos()));
            voiceChk = C("Atenuador por &voz (tecla M): baja la música cuando alguien habla en un micrófono o una línea abiertos", false, (o, e) => { ApplyAll(); Aviso(voiceChk.Checked ? "Atenuador activado." : "Atenuador desactivado.", true); });
            f.Controls.Add(voiceChk);
            f.Controls.Add(L("Umbral de voz en decibeles, de -70 (muy sensible) a -10 (solo voz fuerte)")); voiceDb = N("Umbral del atenuador por voz en decibeles", -70, -10, -35); f.Controls.Add(voiceDb);
            voiceChk = C("Atenuador por &voz (tecla M): baja la música solo cuando alguien habla por un micrófono o una línea", false, (o, e) => { ApplyAll(); Aviso(voiceChk.Checked ? "Atenuador activado." : "Atenuador desactivado.", true); });
            f.Controls.Add(voiceChk);
            f.Controls.Add(L("Umbral de voz en decibeles, de -70 (muy sensible) a -10 (solo voz fuerte)")); voiceDb = N("Umbral del atenuador por voz en decibeles", -70, -10, -35); f.Controls.Add(voiceDb);
            f.Controls.Add(B("&Aplicar dispositivos de micrófono", (o, e) => { ApplyAll(); ApplyMic(); }));
            duckMic = C("Bajar la música mientras el micrófono está al aire", true); f.Controls.Add(duckMic);
            f.Controls.Add(L("Nivel al que baja la música, en porcentaje (0 a 100)")); duckPct = N("Nivel de la música al bajar, porcentaje", 0, 100, 25); f.Controls.Add(duckPct);
            return p;
        }

        void RefreshDevices()
        {
            devNames.Clear(); devNames.Add("(Ninguna)"); devNames.Add("(Predeterminada de Windows)");
            for (int i = 0; i < WaveOut.DeviceCount; i++) devNames.Add(WaveOut.GetCapabilities(i).ProductName);
        }
        int DevNumber(string name)
        {
            if (name == "(Ninguna)" || string.IsNullOrEmpty(name)) return -2;
            if (name.StartsWith("(Predeterminada")) return -1;
            for (int i = 0; i < WaveOut.DeviceCount; i++) if (WaveOut.GetCapabilities(i).ProductName == name) return i;
            return -2;
        }

        // ---------- efectos VST (cadenas por micrófono y principal) ----------
        ComboBox vstChain; ListBox lbVst; TextBox vstState;
        static readonly string[] CadIds = { "mic1", "mic2", "mic3", "mic4", "master" };
        static readonly string[] CadNom = { "Micrófono 1", "Micrófono 2", "Micrófono 3", "Micrófono 4", "Salida principal" };
        TabPage VstPage()
        {
            var p = Page("Plugins"); var f = Col(p);
            // Interruptor general y ganancias: lo único de la referencia que nuestro programa puede hacer de verdad.
            CheckBox vstOn = null;
            vstOn = C("Activar VST experimental en emisión y grabación", G("vstOn", "0") == "1", (o, e) => { S("vstOn", vstOn.Checked ? "1" : "0"); VstEnableUI(); });
            f.Controls.Add(vstOn);
            var rGan = Row();
            rGan.Controls.Add(L("Ganancia de entrada VST, en dB")); var nvIn = N("Ganancia de entrada VST, en dB", -24, 24, GI("vstIn", 0)); nvIn.ValueChanged += (o, e) => { S("vstIn", ((int)nvIn.Value).ToString()); }; rGan.Controls.Add(nvIn);
            rGan.Controls.Add(L("Ganancia de salida VST, en dB")); var nvOut = N("Ganancia de salida VST, en dB", -24, 24, GI("vstOut", 0)); nvOut.ValueChanged += (o, e) => { S("vstOut", ((int)nvOut.Value).ToString()); }; rGan.Controls.Add(nvOut);
            f.Controls.Add(rGan);
            f.Controls.Add(B("Consultar &estado real de VST", (o, e) => VstEstadoReal()));
            f.Controls.Add(L("Cadena de efectos"));
            vstChain = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 320, AccessibleName = "Cadena de efectos" }; vstChain.Items.AddRange(CadNom); vstChain.SelectedIndex = 4;
            vstChain.SelectedIndexChanged += (o, e) => ReloadVst(); f.Controls.Add(vstChain);
            f.Controls.Add(L("Plugins de la cadena, en orden de proceso")); lbVst = new ListBox { Width = 760, Height = 170, IntegralHeight = false, AccessibleName = "Plugins de la cadena" }; f.Controls.Add(lbVst);
            lbVst.KeyDown += (o, e) => { if (e.KeyCode == Keys.Delete) { VstRemove(); e.Handled = true; } else if (e.KeyCode == Keys.O && !e.Control) { VstAdd(); e.SuppressKeyPress = true; } };
            var r = Row();
            r.Controls.Add(B("&Agregar plugin", (o, e) => VstAdd()));
            r.Controls.Add(B("&Quitar plugin", (o, e) => VstRemove()));
            r.Controls.Add(B("Su&bir en la cadena", (o, e) => VstMove(-1)));
            r.Controls.Add(B("Ba&jar en la cadena", (o, e) => VstMove(1)));
            r.Controls.Add(B("&Bypass del plugin elegido", (o, e) => VstBypass()));
            r.Controls.Add(B("Abrir &ventana del plugin", (o, e) => Aviso("Todavía no se puede abrir la ventana del plugin: el anfitrión de plugins aún no está instalado en esta versión.", true)));
            f.Controls.Add(r);
            vstState = RO("Estado de los plugins", 90);
            vstState.Text = "Esta versión guarda las cadenas pero todavía no procesa audio con plugins. Solo se aceptan plugins VST2 (.dll). Los plugins VST3 todavía no son compatibles. Un plugin que falle nunca debe cortar la emisión.";
            f.Controls.Add(L("Estado")); f.Controls.Add(vstState);
            f.Controls.Add(L("La referencia tiene además dos casillas para pedir compatibilidad de 32 y 64 bits. No están porque son del puente VSTBridge, que este programa no usa: es de 64 bits y carga VST2 de 64 bits directamente."));
            ReloadVst();
            VstEnableUI();
            return p;
        }
        void VstEnableUI() { bool on = G("vstOn", "0") == "1"; if (vstChain != null) vstChain.Enabled = on; if (lbVst != null) lbVst.Enabled = on; }
        void VstEstadoReal()
        {
            var sb = new System.Text.StringBuilder();
            sb.Append(G("vstOn", "0") == "1" ? "VST activado en la configuración. " : "VST apagado: las cadenas quedan guardadas pero no se usan. ");
            sb.Append("Plugins guardados en total: " + cfg.Vst.Count + ", en bypass: " + cfg.Vst.Count(x => x.Bypass) + ". ");
            sb.Append("En la cadena elegida hay " + VstCur().Count + ". ");
            sb.Append("Ganancia de entrada " + G("vstIn", "0") + " dB, ganancia de salida " + G("vstOut", "0") + " dB. ");
            sb.Append("Anfitrión de plugins: no instalado. Esta versión guarda las cadenas pero todavía no procesa audio con plugins.");
            vstState.Text = sb.ToString();
            Aviso(sb.ToString(), true);
        }
        string VstId { get { return CadIds[Math.Max(0, vstChain.SelectedIndex)]; } }
        List<VstItem> VstCur() { return cfg.Vst.Where(x => x.Cadena == VstId).ToList(); }
        void ReloadVst()
        {
            int s = lbVst.SelectedIndex; lbVst.Items.Clear();
            foreach (var x in VstCur()) lbVst.Items.Add(Path.GetFileNameWithoutExtension(x.Ruta) + (x.Bypass ? ", en bypass" : ", activo") + ", sin procesar todavía");
            if (lbVst.Items.Count > 0) lbVst.SelectedIndex = Math.Max(0, Math.Min(s, lbVst.Items.Count - 1));
        }
        void VstAdd()
        {
            using (var dlg = new OpenFileDialog { Filter = "Plugins VST2|*.dll|Todos los archivos|*.*", Title = "Elegir plugin VST2" })
            {
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                if (!dlg.FileName.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)) { Aviso("Solo se aceptan plugins VST2, archivos .dll. Los VST3 todavía no son compatibles.", true); return; }
                cfg.Vst.Add(new VstItem { Cadena = VstId, Ruta = dlg.FileName }); cfg.Guardar(); ReloadVst(); lbVst.SelectedIndex = lbVst.Items.Count - 1; Aviso("Plugin agregado a " + CadNom[vstChain.SelectedIndex] + ". Todavía no procesa audio.", true);
            }
        }
        VstItem VstSel() { var l = VstCur(); int i = lbVst.SelectedIndex; return i >= 0 && i < l.Count ? l[i] : null; }
        void VstRemove() { var x = VstSel(); if (x == null) { Aviso("Elige primero un plugin.", true); return; } cfg.Vst.Remove(x); cfg.Guardar(); ReloadVst(); Aviso("Plugin quitado.", true); }
        void VstBypass() { var x = VstSel(); if (x == null) { Aviso("Elige primero un plugin.", true); return; } x.Bypass = !x.Bypass; cfg.Guardar(); ReloadVst(); Aviso(x.Bypass ? "Bypass activado." : "Bypass desactivado.", true); }
        void VstMove(int d)
        {
            var l = VstCur(); int i = lbVst.SelectedIndex; int j = i + d; if (i < 0 || j < 0 || j >= l.Count) return;
            int a = cfg.Vst.IndexOf(l[i]), b = cfg.Vst.IndexOf(l[j]); var t = cfg.Vst[a]; cfg.Vst[a] = cfg.Vst[b]; cfg.Vst[b] = t;
            cfg.Guardar(); ReloadVst(); lbVst.SelectedIndex = j; Aviso("Plugin movido a la posición " + (j + 1) + ".", true);
        }

        // ---------- entradas remotas, retransmision y DTMF ----------
        ListBox lbSrc, lbTone; ComboBox srcKind, srcDev, toneKey; TextBox srcName, srcUrl, toneFile, srcState; CheckBox srcDuck, srcOpen;
        readonly Dictionary<IFuenteAudio, WaveInEvent> caps = new Dictionary<IFuenteAudio, WaveInEvent>();
        readonly EntradaRemota[] linEntrada = new EntradaRemota[4]; readonly WaveInEvent[] linCap = new WaveInEvent[4]; readonly string[] srcDevLinea = new string[4]; readonly bool[] linAbierta = { false, false, false, false }; readonly bool[] linGrabando = new bool[4]; readonly HashSet<IFuenteAudio> fuentesLinea = new HashSet<IFuenteAudio>(); ComboBox[] linDevCmb = new ComboBox[4];

        TabPage RemotePage()
        {
            var p = Page("Entradas remotas"); var f = Col(p);
            f.Controls.Add(L("Fuentes activas (hasta 10, entre entradas y retransmisiones)")); lbSrc = new ListBox { Width = 760, Height = 130, AccessibleName = "Fuentes activas", IntegralHeight = false }; f.Controls.Add(lbSrc);
            f.Controls.Add(L("Tipo de fuente")); srcKind = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 420, AccessibleName = "Tipo de fuente" };
            srcKind.Items.AddRange(new object[] { "Retransmisión de una emisora por internet", "Entrada de audio de un dispositivo" }); srcKind.SelectedIndex = 0; f.Controls.Add(srcKind);
            f.Controls.Add(L("Nombre de la fuente")); srcName = T("Nombre de la fuente", "Fuente 1", 300); f.Controls.Add(srcName);
            f.Controls.Add(L("Dirección de la emisora, empieza con http o https (solo para retransmisión)")); srcUrl = T("Dirección de la emisora a retransmitir", "https://", 520); f.Controls.Add(srcUrl);
            f.Controls.Add(L("Dispositivo de entrada (solo para entrada de audio)")); srcDev = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 520, AccessibleName = "Dispositivo de entrada de la fuente" };
            srcDev.Items.Add("(Predeterminado de Windows)"); for (int i = 0; i < WaveInEvent.DeviceCount; i++) srcDev.Items.Add(WaveInEvent.GetCapabilities(i).ProductName); srcDev.SelectedIndex = 0; f.Controls.Add(srcDev);
            srcDuck = C("Bajar la música mientras esta fuente suena", false, (o, e) => { }); f.Controls.Add(srcDuck);
            var r = Row();
            r.Controls.Add(B("A&gregar fuente", (o, e) => AddSource(srcKind.SelectedIndex, srcName.Text.Trim(), srcKind.SelectedIndex == 0 ? srcUrl.Text.Trim() : Convert.ToString(srcDev.SelectedItem), srcDuck.Checked, true)));
            r.Controls.Add(B("&Quitar fuente", (o, e) => RemoveSource()));
            r.Controls.Add(B("&Iniciar retransmisión", (o, e) => StartRelay()));
            r.Controls.Add(B("&Detener retransmisión", (o, e) => StopRelay()));
            f.Controls.Add(r);
            srcOpen = C("La fuente seleccionada está al &aire", false, (o, e) => { var s = SelSrc(); if (s != null) { s.Abierta = srcOpen.Checked; if (s is EntradaRemota) VozTrasCambio(s.Abierta); Aviso(s.Nombre + (s.Abierta ? " al aire." : " cerrada."), false); } });
            f.Controls.Add(srcOpen);
            lbSrc.SelectedIndexChanged += (o, e) => { var s = SelSrc(); if (s != null) { srcOpen.CheckedChanged -= null; srcOpen.Checked = s.Abierta; } };
            f.Controls.Add(B("&Estado de las fuentes", (o, e) => { Aviso(eng.Sources.DescribirEstado(), false); }));
            srcState = RO("Estado de las fuentes", 70); f.Controls.Add(srcState);
            tonosCtl.Add(L("Tonos DTMF: cada tecla que llegue por una fuente puede disparar un jingle"));
            lbTone = new ListBox { Width = 760, Height = 90, AccessibleName = "Teclas DTMF asignadas", IntegralHeight = false }; tonosCtl.Add(lbTone);
            toneKey = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100, AccessibleName = "Tecla DTMF" }; foreach (char c in DetectorDtmf.TeclasValidas) toneKey.Items.Add(c.ToString()); toneKey.SelectedIndex = 0;
            tonosCtl.Add(L("Tecla")); tonosCtl.Add(toneKey);
            tonosCtl.Add(L("Archivo del jingle de esa tecla")); var rt = Row(); toneFile = T("Archivo del jingle de la tecla", "", 520); rt.Controls.Add(toneFile);
            rt.Controls.Add(B("Examina&r jingle", (o, e) => { using (var dlg = new OpenFileDialog { Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) toneFile.Text = dlg.FileName; })); tonosCtl.Add(rt);
            var rb = Row();
            rb.Controls.Add(B("Asignar &tecla", (o, e) => { if (!File.Exists(toneFile.Text)) { Aviso("Elige un archivo que exista.", false); return; } char c = Convert.ToString(toneKey.SelectedItem)[0]; eng.Disparador.Asignar(c, toneFile.Text); SaveTones(); Aviso("Tecla " + c + " asignada.", false); }));
            rb.Controls.Add(B("Quitar tec&la", (o, e) => { char c = Convert.ToString(toneKey.SelectedItem)[0]; eng.Disparador.Quitar(c); SaveTones(); Aviso("Tecla " + c + " quitada.", false); }));
            tonosCtl.Add(rb);
            foreach (var t in cfg.Tonos) { var x = t.Split(new[] { '|' }, 2); if (x.Length == 2 && x[0].Length == 1) try { eng.Disparador.Asignar(x[0][0], x[1]); } catch { } }
            ReloadTones();
            AplicarLineas();
            foreach (var s in cfg.Fuentes) { var x = s.Split('|'); if (x.Length >= 4) AddSource(x[0] == "R" ? 0 : 1, x[1], x[2], x[3] == "1", false); }
            return p;
        }
        public readonly List<Control> tonosCtl = new List<Control>();
        Retransmision RelayTarget() { var s = SelSrc() as Retransmision; if (s != null) return s; foreach (var x in eng.Sources.Fuentes) { var r = x as Retransmision; if (r != null) return r; } return null; }
        void StartRelay()
        {
            var r = RelayTarget(); if (r == null) { Aviso("No hay ninguna retransmisión. Agrega una fuente de tipo retransmisión.", true); return; }
            try { r.Iniciar(); Aviso("Iniciando retransmisión " + r.Nombre + ".", true); } catch (Exception ex) { Aviso("No se pudo iniciar: " + ex.Message, true); }
        }
        void StopRelayTodas()
        {
            var todas = eng.Sources.Fuentes.OfType<Retransmision>().ToList();
            foreach (var r in todas) { try { r.Detener(); } catch { } if (r.Nombre.StartsWith("Evento ")) { try { eng.Sources.Quitar(r); } catch { } } }
            try { RefreshSrcList(); } catch { }
            if (todas.Count == 0) Aviso("No había ninguna retransmisión en curso.", true);
        }

        void StopRelay()
        {
            var sel = SelSrc() as Retransmision; var todas = eng.Sources.Fuentes.OfType<Retransmision>().ToList();
            var obj = sel != null ? new List<Retransmision> { sel } : todas;
            if (obj.Count == 0) { Aviso("No hay ninguna retransmisión en curso.", true); return; }
            foreach (var r in obj) { try { r.Detener(); } catch { } if (r.Nombre.StartsWith("Evento ")) { try { eng.Sources.Quitar(r); } catch { } } }
            try { RefreshSrcList(); } catch { }
            Aviso(obj.Count == 1 ? "Retransmisión " + obj[0].Nombre + " detenida." : "Retransmisiones detenidas: " + obj.Count + ".", true);
        }
        IFuenteAudio SelSrc() { int i = lbSrc == null ? -1 : lbSrc.SelectedIndex; var a = eng.Sources.Fuentes; return i >= 0 && i < a.Length ? a[i] : null; }
        void ReloadTones() { lbTone.Items.Clear(); foreach (char c in DetectorDtmf.TeclasValidas) { var a = eng.Disparador.Obtener(c); if (a != null) lbTone.Items.Add("Tecla " + c + ": " + Path.GetFileName(a)); } }
        void SaveTones() { cfg.Tonos.Clear(); foreach (char c in DetectorDtmf.TeclasValidas) { var a = eng.Disparador.Obtener(c); if (a != null) cfg.Tonos.Add(c + "|" + a); } cfg.Guardar(); ReloadTones(); }
        void SaveSources() { cfg.Fuentes.Clear(); foreach (var s in eng.Sources.Fuentes) { if (fuentesLinea.Contains(s)) continue; var r = s as Retransmision; var m = s as IMarcaDucking; string d = m != null && m.Ducking ? "1" : "0"; if (r != null && r.Nombre.StartsWith("Evento ")) continue; if (r != null) cfg.Fuentes.Add("R|" + r.Nombre + "|" + r.Url + "|" + d); else if (srcDevOf.ContainsKey(s)) cfg.Fuentes.Add("E|" + s.Nombre + "|" + srcDevOf[s] + "|" + d); } cfg.Guardar(); }
        readonly Dictionary<IFuenteAudio, string> srcDevOf = new Dictionary<IFuenteAudio, string>();
        void RefreshSrcList() { lbSrc.Items.Clear(); foreach (var s in eng.Sources.Fuentes) lbSrc.Items.Add(s.Nombre + (s.Abierta ? ", al aire" : ", cerrada") + (s.Activa ? ", recibiendo audio" : ", sin audio")); }
        void AddSource(int kind, string name, string target, bool duck, bool save)
        {
            try
            {
                if (name.Length == 0) { Aviso("Escribe un nombre para la fuente.", false); return; }
                if (eng.Sources.Cantidad >= MezcladorEntradas.MaximoFuentes) { Aviso("Ya hay 10 fuentes.", false); return; }
                if (kind == 0)
                {
                    if (target.IndexOf("://", StringComparison.Ordinal) < 0) target = "http://" + target;
                    if (!target.StartsWith("http://", StringComparison.OrdinalIgnoreCase) && !target.StartsWith("https://", StringComparison.OrdinalIgnoreCase)) { Aviso("La dirección debe empezar con http:// o https://", false); return; }
                    var r = new Retransmision(name, target) { Reconectar = true, Ducking = duck, Abierta = false }; r.Aviso += s => Aviso(name + ": " + s, true); r.TituloCambio += tt => Aviso(name + ", suena: " + tt, true);
                    eng.Sources.Agregar(r);
                }
                else
                {
                    var en = new EntradaRemota(name) { Ducking = duck, Abierta = false }; en.Aviso += s => Aviso(name + ": " + s, false);
                    int dev = -1; if (!target.StartsWith("(Predeterminado")) for (int i = 0; i < WaveInEvent.DeviceCount; i++) if (WaveInEvent.GetCapabilities(i).ProductName == target) { dev = i; break; }
                    var wi = new WaveInEvent { DeviceNumber = dev, WaveFormat = new WaveFormat(44100, 16, 2), BufferMilliseconds = 40 };
                    wi.DataAvailable += (o, a) => { try { en.Alimentar(a.Buffer, a.BytesRecorded, wi.WaveFormat); } catch { } };
                    eng.Sources.Agregar(en); en.Iniciar(); wi.StartRecording(); caps[en] = wi; srcDevOf[en] = target;
                }
                RefreshSrcList(); if (save) { SaveSources(); Aviso(kind == 0 ? "Fuente agregada. Usa Iniciar retransmisión y luego márcala al aire." : "Fuente agregada, cerrada. Márcala al aire para que suene.", false); }
            }
            catch (Exception ex) { Aviso("No se pudo agregar la fuente: " + ex.Message, false); }
        }
        void RemoveSource()
        {
            var s = SelSrc(); if (s == null) return;
            try { s.Detener(); } catch { }
            WaveInEvent w; if (caps.TryGetValue(s, out w)) { try { w.StopRecording(); w.Dispose(); } catch { } caps.Remove(s); }
            eng.Sources.Quitar(s); srcDevOf.Remove(s); RefreshSrcList(); SaveSources(); Aviso("Fuente quitada.", false);
        }

        TabPage OutPage()
        {
            var p = Page("Salidas de audio"); var f = Col(p);
            master = D("Volumen general en porcentaje", 0, 100, 100);
            string[] nom = { "Master 1", "Master 2", "Monitor 1", "Monitor 2" };
            for (int i = 0; i < 4; i++)
            {
                outOn[i] = C("Activar " + nom[i], i == 0);
                outDev[i] = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 520, AccessibleName = "Dispositivo de " + nom[i] };
                foreach (var n in devNames) outDev[i].Items.Add(n);
                outVol[i] = D("Volumen de " + nom[i] + " en porcentaje", 0, 100, 100);
                outMute[i] = C("Silenciar al abrir el micrófono", i > 0);
            }
            return p;
        }
        void AplicarSalidas() { ApplyAll(); ApplyOutputs(); }
        void ActualizarDispositivos()
        {
            devNames.Clear(); devNames.Add("(Ninguna)"); devNames.Add("(Predeterminada de Windows)");
            for (int i = 0; i < WaveOut.DeviceCount; i++) devNames.Add(WaveOut.GetCapabilities(i).ProductName);
            for (int i = 0; i < 4; i++) { string sel = Convert.ToString(outDev[i].SelectedItem); outDev[i].Items.Clear(); foreach (var n in devNames) outDev[i].Items.Add(n); int ix = outDev[i].Items.IndexOf(sel); outDev[i].SelectedIndex = ix >= 0 ? ix : 0; }
            for (int q = 0; q < 4; q++)
            {
                if (micDevs[q] != null) LlenarListaMicrofono(micDevs[q], MicNombreReal(Convert.ToString(micDevs[q].SelectedItem)));
                if (linDevCmb[q] != null) { string sel2 = Convert.ToString(linDevCmb[q].SelectedItem); linDevCmb[q].Items.Clear(); LinDevItems(linDevCmb[q]); int ix2 = linDevCmb[q].Items.IndexOf(sel2); linDevCmb[q].SelectedIndex = ix2 >= 0 ? ix2 : 0; }
            }
            ApplyMic(); AplicarLineas();
            Aviso("Dispositivos de salida encontrados: " + (devNames.Count - 2) + ". Dispositivos de entrada: " + WaveInEvent.DeviceCount + ".", true);
        }

        // ---------- líneas de entrada 1 a 4: dispositivo fijo por línea (Configuración, Entradas, Líneas de Entrada) ----------
        void LinDevItems(ComboBox c) { c.Items.Add("Sin dispositivo"); c.Items.Add("(Predeterminado de Windows)"); for (int i = 0; i < WaveInEvent.DeviceCount; i++) c.Items.Add(WaveInEvent.GetCapabilities(i).ProductName); }
        void QuitarLinea(int q)
        {
            var w = linCap[q]; if (w != null) { try { w.StopRecording(); w.Dispose(); } catch { } linCap[q] = null; } linGrabando[q] = false;
            var en = linEntrada[q]; if (en != null) { try { en.Detener(); } catch { } try { eng.Sources.Quitar(en); } catch { } fuentesLinea.Remove(en); linEntrada[q] = null; }
            srcDevLinea[q] = "";
        }
        void AplicarLineas()
        {
            for (int q = 0; q < 4; q++)
            {
                string n = G("linDev" + (q + 1), "");
                if (n.Length == 0 || n == "Sin dispositivo") { if (linEntrada[q] != null) QuitarLinea(q); continue; }
                if (linEntrada[q] != null && srcDevLinea[q] == n)
                {
                    // La línea ya existe: solo se abre o se cierra el dispositivo según su estado.
                    linEntrada[q].Abierta = linAbierta[q];
                    if (linAbierta[q] && !linGrabando[q]) { try { linCap[q].StartRecording(); } catch (Exception ex2) { Aviso("No se pudo abrir la línea " + (q + 1) + ": " + ex2.Message, true); } }
                    else if (!linAbierta[q] && linGrabando[q]) { try { linCap[q].StopRecording(); } catch { } }
                    linGrabando[q] = linAbierta[q];
                    continue;
                }
                QuitarLinea(q);
                int dev = -1;
                if (!n.StartsWith("(Predeterminado"))
                {
                    dev = -2; for (int i = 0; i < WaveInEvent.DeviceCount; i++) if (WaveInEvent.GetCapabilities(i).ProductName == n) { dev = i; break; }
                    if (dev < 0) { Aviso("La línea " + (q + 1) + " tiene elegido un dispositivo que ya no existe: " + n + ".", true); continue; }
                }
                var en = new EntradaRemota("Línea " + (q + 1)) { Ducking = false, Abierta = linAbierta[q] };
                en.Aviso += s => Aviso("Línea " + (q + 1) + ": " + s, false);
                var wi = new WaveInEvent { DeviceNumber = dev, WaveFormat = new WaveFormat(44100, 16, 2), BufferMilliseconds = 40 };
                var cap2 = en; wi.DataAvailable += (o, a) => { try { cap2.Alimentar(a.Buffer, a.BytesRecorded, wi.WaveFormat); } catch { } };
                try { eng.Sources.Insertar(q, en); } catch { try { eng.Sources.Agregar(en); } catch { continue; } }
                en.Iniciar(); fuentesLinea.Add(en); linEntrada[q] = en; linCap[q] = wi; srcDevLinea[q] = n;
                if (linAbierta[q]) { try { wi.StartRecording(); linGrabando[q] = true; } catch (Exception ex) { Aviso("No se pudo abrir la línea " + (q + 1) + ": " + ex.Message, true); } }
            }
            try { RefreshSrcList(); } catch { }
        }

        TabPage RecPage()
        {
            var p = Page("Grabación"); var f = Col(p);
            f.Controls.Add(L("Formato")); recFmt = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Formato de grabación" }; recFmt.Items.AddRange(Recorder.Formatos); recFmt.SelectedIndex = 0; recFmt.SelectedIndexChanged += (o, e) => ApplyAll(); f.Controls.Add(recFmt);
            f.Controls.Add(L("Calidad en kbps (solo formatos con compresión)")); recCal = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Calidad de grabación en kilobits por segundo" }; foreach (var cq0 in Recorder.Calidades) recCal.Items.Add(cq0 + " kbps"); recCal.SelectedIndex = 2; recCal.SelectedIndexChanged += (o, e) => ApplyAll(); f.Controls.Add(recCal);
            recProc = new CheckBox { Text = "Grabar con o sin procesamiento", AutoSize = true, Checked = false, AccessibleName = "Grabar con o sin procesamiento", AccessibleDescription = "Marcada: graba igual que suena en la salida. Desmarcada: graba la mezcla limpia, sin volumen general ni limitadores.", Margin = new Padding(3, 8, 3, 3) }; recProc.CheckedChanged += (o, e) => ApplyAll(); f.Controls.Add(recProc);
            emiProc = new CheckBox { Text = "Emitir con o sin procesamiento", AutoSize = true, Checked = false, AccessibleName = "Emitir con o sin procesamiento", AccessibleDescription = "Marcada: la transmisión (servidores y encoders) sale igual que en la salida. Desmarcada: sale la mezcla limpia, sin volumen general ni limitadores.", Margin = new Padding(3, 8, 3, 3) }; emiProc.CheckedChanged += (o, e) => ApplyAll(); f.Controls.Add(emiProc);
            recDiv = new CheckBox { Text = "Dividir la grabación en archivos", AutoSize = true, AccessibleName = "Dividir la grabación en archivos", Margin = new Padding(3, 8, 3, 3) }; recDiv.CheckedChanged += (o, e) => { recSplit.Enabled = recDiv.Checked; ApplyAll(); }; f.Controls.Add(recDiv); f.Controls.Add(L("Cada cuántos minutos se empieza un archivo nuevo (1 a 600)")); recSplit = N("Minutos de cada archivo, de 1 a 600", 1, 600, 30); recSplit.Enabled = false; f.Controls.Add(recSplit);
            f.Controls.Add(L("Carpeta de las grabaciones")); var r = Row(); recFolder = T("Carpeta de grabaciones", "", 520); r.Controls.Add(recFolder);
            r.Controls.Add(B("Elegir &carpeta", (o, e) => { using (var dlg = new FolderBrowserDialog()) if (dlg.ShowDialog(this) == DialogResult.OK) recFolder.Text = dlg.SelectedPath; })); f.Controls.Add(r);
            var rb = Row();
            rb.Controls.Add(B("&Iniciar grabación", (o, e) => { ApplyAll(); if (eng.Rec.Running) return; eng.Rec.Begin(); }));
            rb.Controls.Add(B("&Detener grabación", (o, e) => { eng.Rec.End(); }));
            f.Controls.Add(rb);
            recState = RO("Estado de la grabación"); recState.Text = "No se está grabando."; f.Controls.Add(L("Estado")); f.Controls.Add(recState);
            return p;
        }

        TabPage StreamPage()
        {
            var p = Page("Transmisión"); var f = Col(p);
            f.Controls.Add(L("Tipo de servidor")); stKind = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300, AccessibleName = "Tipo de servidor" }; stKind.Items.AddRange(new object[] { "Icecast", "Shoutcast", "Shoutcast v2" }); stKind.SelectedIndex = 0; stKind.SelectedIndexChanged += (o, e) => ApplyAll(); f.Controls.Add(stKind);
            f.Controls.Add(L("Servidor, sin http, por ejemplo radio.ejemplo.com")); stHost = T("Servidor", ""); f.Controls.Add(stHost);
            f.Controls.Add(L("Puerto")); stPort = N("Puerto", 1, 65535, 8000); f.Controls.Add(stPort);
            f.Controls.Add(L("Punto de montaje, solo para Icecast, por ejemplo /stream")); stMount = T("Punto de montaje", "/stream"); f.Controls.Add(stMount);
            f.Controls.Add(L("Usuario para Icecast. Para Shoutcast versión 2, aquí va el número del flujo, por ejemplo 1")); stUser = T("Usuario de Icecast, o número de flujo de Shoutcast versión 2", "source"); f.Controls.Add(stUser);
            f.Controls.Add(L("Contraseña de la transmisión")); stPass = T("Contraseña de la transmisión", "", 460, true); f.Controls.Add(stPass);
            stSsl = C("Usar conexión segura (solo Icecast)", false); f.Controls.Add(stSsl);
            f.Controls.Add(L("Nombre de la emisora")); stName = T("Nombre de la emisora", "Ol Producciones"); f.Controls.Add(stName);
            f.Controls.Add(L("Género")); stGenre = T("Género", "Variado"); f.Controls.Add(stGenre);
            f.Controls.Add(L("Página web")); stUrl = T("Página web", "https://olproducciones.com"); f.Controls.Add(stUrl);
            f.Controls.Add(L("Calidad en kbps (64 a 320)")); stKbps = N("Calidad en kbps", 64, 320, 128, 0, 32); f.Controls.Add(stKbps);
            stAuto = C("Conectar solo al abrir el programa", false); f.Controls.Add(stAuto);
            var r = Row(); r.Controls.Add(B("&Conectar", (o, e) => ConnectStream())); r.Controls.Add(B("&Desconectar", (o, e) => { eng.Strm.End(); stState.Text = "Desconectado."; })); f.Controls.Add(r);
            stState = RO("Estado de la transmisión"); stState.Text = "Desconectado."; f.Controls.Add(L("Estado")); f.Controls.Add(stState);
            f.Controls.Add(L("Si la conexión se pierde, el programa reintenta solo cada pocos segundos hasta que vuelve."));
            return p;
        }
        void ConnectStream()
        {
            ApplyAll();
            if (eng.Strm.Host.Length == 0) { Aviso("Escribe primero el servidor de la transmisión.", false); return; }
            if (eng.Strm.Running) { Aviso("Ya está conectado o reintentando.", false); return; }
            eng.Strm.Begin();
        }

        TabPage monP2;
        TabPage MonitorPage()
        {
            var p = Page("Monitor de niveles"); var f = Col(p); monP2 = Page("Detector de silencio"); var f2 = Col(monP2);
            
            silOn = C("Avisar si hay silencio en la retransmisión", true); f2.Controls.Add(silOn);
            f2.Controls.Add(L("Se considera silencio por debajo de estos decibeles (por ejemplo -55)")); silDb = N("Umbral de silencio en decibeles", -90, -10, -55); f2.Controls.Add(silDb);
            f2.Controls.Add(L("Avisar después de cuántos segundos de silencio")); silSecs = N("Segundos de silencio antes de avisar", 3, 600, 15); f2.Controls.Add(silSecs);
            f2.Controls.Add(L("Archivo de emergencia que suena solo si la retransmisión se queda en silencio (opcional)")); var r = Row(); silFile = T("Archivo de emergencia", "", 520); r.Controls.Add(silFile);
            r.Controls.Add(B("Elegir archivo de &emergencia", (o, e) => { using (var dlg = new OpenFileDialog { Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) silFile.Text = dlg.FileName; })); f2.Controls.Add(r);
            f.Controls.Add(L("Las entradas remotas y el detector de tonos DTMF todavía no están en esta primera versión."));
            return p;
        }

        // ---------- pisadores: 8 paginas de 10 números, teclas 1 a 0 ----------
        string[] PisParts(int i) { var x = cfg.Pisadores[i].Split('|'); return x; }
        string PisNombre(int i) { return PisParts(i)[0]; }
        string PisArchivo(int i) { var x = PisParts(i); return x.Length > 1 ? x[1] : ""; }
        int PisVol(int i) { var x = PisParts(i); int v; return x.Length > 2 && int.TryParse(x[2], out v) ? Math.Max(0, Math.Min(150, v)) : 100; }
        void PisSet(int i, string n, string f, int v) { cfg.Pisadores[i] = n.Replace("|", " ") + "|" + f + "|" + v; cfg.Guardar(); }
        void PisPlay(int page, int slot)
        {
            int i = page * 10 + slot; string f = PisArchivo(i); string n = PisNombre(i);
            if (f.Length == 0) { Aviso("El número " + ((slot + 1) % 10) + " de la página " + (page + 1) + " está vacío.", true); return; }
            if (!File.Exists(f)) { Aviso("No se encontró el archivo del pisador " + (n.Length > 0 ? n : (slot + 1).ToString()) + ".", true); return; }
            eng.Overlay.Stop(); eng.Overlay.Volume = Math.Min(1.5f, PisVol(i) / 100f * GI("pisVolGen", 100) / 100f); eng.Overlay.Enqueue(f);
            Aviso("Pisador " + (n.Length > 0 ? n : Path.GetFileName(f)), false);
        }
        readonly Dictionary<int, List<int>> pisBolsa = new Dictionary<int, List<int>>();
        readonly Random rnd = new Random();
        void PisAzar(int page)
        {
            List<int> bolsa; if (!pisBolsa.TryGetValue(page, out bolsa)) { bolsa = new List<int>(); pisBolsa[page] = bolsa; }
            if (bolsa.Count == 0) { for (int i = 0; i < 10; i++) if (PisArchivo(page * 10 + i).Length > 0) bolsa.Add(i); for (int i = bolsa.Count - 1; i > 0; i--) { int j = rnd.Next(i + 1); var t = bolsa[i]; bolsa[i] = bolsa[j]; bolsa[j] = t; } }
            if (bolsa.Count == 0) { Aviso("La página " + (page + 1) + " no tiene pistas.", true); return; }
            int s = bolsa[0]; bolsa.RemoveAt(0); PisPlay(page, s);
        }
        Form Dlg(string title, int w, int h) { return new Form { Text = title, AccessibleName = title, StartPosition = FormStartPosition.CenterParent, Size = new Size(w, h), Font = Font, KeyPreview = true, ShowInTaskbar = false, FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false }; }
        void TonoDtmfDlg()
        {
            using (var d = Dlg("Generar tono DTMF o MF", 420, 300))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, Padding = new Padding(10) };
                p.Controls.Add(L("Tipo de tono"));
                var cbt = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 120, AccessibleName = "Tipo de tono" }; cbt.Items.Add("DTMF"); cbt.Items.Add("MF"); cbt.SelectedIndex = G("tonoGenTipo", "DTMF") == "MF" ? 1 : 0;
                p.Controls.Add(cbt);
                p.Controls.Add(L("Tecla"));
                var cb = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 120, AccessibleName = "Tecla" };
                p.Controls.Add(cb);
                Action llenar = () => { string vals = cbt.SelectedIndex == 1 ? DetectorMf.TeclasValidas : DetectorDtmf.TeclasValidas; cb.Items.Clear(); foreach (char c in vals) cb.Items.Add(c.ToString()); int ult = vals.IndexOf(G("dtmfGenKey", "5")[0]); cb.SelectedIndex = ult >= 0 ? ult : 0; };
                cbt.SelectedIndexChanged += (o, e) => llenar(); llenar();
                p.Controls.Add(L("Duración en milisegundos"));
                var num = new NumericUpDown { Minimum = 40, Maximum = 5000, Increment = 20, Width = 120, Value = Math.Min(5000, Math.Max(40, GI("dtmfGenMs", 200))), AccessibleName = "Duración en milisegundos" };
                p.Controls.Add(num);
                var bGen = B("&Generar", (o, e) => { bool mf = cbt.SelectedIndex == 1; char t = cb.SelectedItem.ToString()[0]; S("tonoGenTipo", mf ? "MF" : "DTMF"); S("dtmfGenKey", t.ToString()); S("dtmfGenMs", ((int)num.Value).ToString()); eng.Tono(t, (int)num.Value, mf); Aviso("Tono " + (mf ? "MF " : "DTMF ") + t + " generado.", true); });
                var bCer = B("&Cerrar", (o, e) => d.Close());
                p.Controls.Add(bGen); p.Controls.Add(bCer); d.Controls.Add(p); d.AcceptButton = bGen; d.CancelButton = bCer;
                d.ShowDialog(this);
            }
        }
        void SilencioDlg()
        {
            using (var d = Dlg("Generar silencio", 420, 210))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, Padding = new Padding(10) };
                p.Controls.Add(L("Segundos de silencio en la emisión"));
                var num = new NumericUpDown { Minimum = 1, Maximum = 60, Width = 120, Value = Math.Min(60, Math.Max(1, GI("silGenSecs", 3))), AccessibleName = "Segundos de silencio en la emisión" };
                p.Controls.Add(num);
                var bGen = B("&Generar", (o, e) => { S("silGenSecs", ((int)num.Value).ToString()); eng.GenerarSilencio((int)num.Value * 1000); Aviso("Generando silencio de " + (int)num.Value + " segundos en la emisión.", true); });
                var bCer = B("&Cerrar", (o, e) => d.Close());
                p.Controls.Add(bGen); p.Controls.Add(bCer); d.Controls.Add(p); d.AcceptButton = bGen; d.CancelButton = bCer;
                d.ShowDialog(this);
            }
        }
        // Editor de un pisador: nombre, archivo y volumen. Devuelve false si se cancela.
        bool EditarPisador(IWin32Window owner, string titulo, ref string nombre, ref string archivo, ref int vol)
        {
            using (var f = Dlg(titulo, 640, 330))
            {
                var tn = new TextBox { Left = 12, Top = 34, Width = 600, Text = nombre, AccessibleName = "Nombre del pisador" };
                var tf = new TextBox { Left = 12, Top = 92, Width = 480, Text = archivo, ReadOnly = true, AccessibleName = "Archivo de audio del pisador" };
                var bf = new Button { Text = "&Elegir archivo", Left = 500, Top = 90, Width = 120, Height = 34, AccessibleName = "Elegir archivo" };
                bf.Click += (o, e) => { using (var d = new OpenFileDialog { Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) { tf.Text = d.FileName; if (tn.Text.Trim().Length == 0) tn.Text = Path.GetFileNameWithoutExtension(d.FileName); } };
                var nv = new NumericUpDown { Left = 12, Top = 150, Width = 120, Minimum = 0, Maximum = 150, Value = Math.Max(0, Math.Min(150, vol)), AccessibleName = "Volumen del pisador, de 0 a 150, 100 es normal" };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 210, Width = 140, Height = 40, AccessibleName = "Aceptar" };
                var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 164, Top = 210, Width = 140, Height = 40, AccessibleName = "Cancelar" };
                f.Controls.AddRange(new Control[] { new Label { Text = "&Nombre del pisador", Left = 12, Top = 10, AutoSize = true }, tn, new Label { Text = "Archivo de audio", Left = 12, Top = 68, AutoSize = true }, tf, bf, new Label { Text = "&Volumen (0 a 150, 100 es normal)", Left = 12, Top = 126, AutoSize = true }, nv, ok, no });
                f.AcceptButton = ok; f.CancelButton = no;
                // las etiquetas con & no mueven el foco a un campo si no van antes en el orden; se fija el orden
                tn.TabIndex = 0; tf.TabIndex = 1; bf.TabIndex = 2; nv.TabIndex = 3; ok.TabIndex = 4; no.TabIndex = 5;
                while (true)
                {
                    if (f.ShowDialog(owner) != DialogResult.OK) return false;
                    if (tf.Text.Length == 0) { Aviso("Falta elegir el archivo de audio.", true); continue; }
                    nombre = tn.Text.Trim(); archivo = tf.Text; vol = (int)nv.Value; return true;
                }
            }
        }
        void OpenPisadores()
        {
            try { OpenPisadores2(); } finally { RefrescarCart(); }
        }
        void OpenPisadores2()
        {
            using (var dlg = new Form { Text = "Pisadores y efectos de sonido", AccessibleName = "Pisadores y efectos de sonido", StartPosition = FormStartPosition.CenterParent, Size = new Size(860, 620), Font = Font, KeyPreview = true, ShowInTaskbar = false })
            {
                int page = 0;
                var pg = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300, AccessibleName = "Página de pisadores y efectos", Dock = DockStyle.Top };
                Func<int, string> pgNom = i => { string n = G("pisPag" + i, ""); return n.Length > 0 ? n : "Página " + (i + 1); };
                for (int i = 0; i < 8; i++) pg.Items.Add((i + 1) + " - " + pgNom(i)); pg.SelectedIndex = 0;
                var nomBox = new TextBox { Dock = DockStyle.Top, Text = pgNom(0), AccessibleName = "Nombre de la página" }; var nomLab = new Label { Dock = DockStyle.Top, Text = "&Nombre de la página", AutoSize = true };
                nomBox.Leave += (o, e) => { string t = nomBox.Text.Trim().Replace("|", " "); S("pisPag" + page, t == "Página " + (page + 1) ? "" : t); int sx = pg.SelectedIndex; pg.Items[page] = (page + 1) + " - " + pgNom(page); };
                var lb = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false, AccessibleName = "Números de la página. Teclas 1 a 0 reproducen" };
                var help = new Label { Dock = DockStyle.Bottom, Height = 100, Text = "Los pisadores y los efectos de sonido son lo mismo: cada número guarda un audio con su nombre y su volumen. Teclas 1 a 9 y 0: reproducir el número 1 a 10. R: uno al azar de la página, sin repetir hasta agotarlos. Re Pág y Av Pág: cambiar de página. Espacio: detener. Insert: añadir. F2: editar. Suprimir: eliminar. Escape: cerrar." };
                Action fill = () => { int s = lb.SelectedIndex; lb.Items.Clear(); for (int i = 0; i < 10; i++) { int ix = page * 10 + i; string n = PisNombre(ix), f = PisArchivo(ix); lb.Items.Add(((i + 1) % 10) + ", " + (f.Length == 0 ? "vacío" : (n.Length > 0 ? n : Path.GetFileNameWithoutExtension(f)) + ", volumen " + PisVol(ix))); } lb.SelectedIndex = s >= 0 ? s : 0; };
                pg.SelectedIndexChanged += (o, e) => { page = pg.SelectedIndex; nomBox.Text = pgNom(page); fill(); Aviso("Página " + (page + 1) + ", " + pgNom(page), true); };
                Action añadir = () =>
                {
                    int s = lb.SelectedIndex < 0 ? 0 : lb.SelectedIndex;
                    if (PisArchivo(page * 10 + s).Length > 0) { for (int k = 0; k < 10; k++) if (PisArchivo(page * 10 + k).Length == 0) { s = k; break; } }
                    int ix = page * 10 + s; if (PisArchivo(ix).Length > 0) { Aviso("La página " + (page + 1) + " está llena. Cambia de página o elimina uno.", true); return; }
                    string n = "", f = ""; int v = 100; if (EditarPisador(dlg, "Añadir pisador", ref n, ref f, ref v)) { PisSet(ix, n, f, v); fill(); lb.SelectedIndex = s; Aviso("Pisador añadido en el número " + ((s + 1) % 10) + ".", true); }
                };
                Action editar = () =>
                {
                    int s = lb.SelectedIndex; if (s < 0) return; int ix = page * 10 + s;
                    if (PisArchivo(ix).Length == 0) { Aviso("Este número está vacío. Usa Añadir pisador.", true); return; }
                    string n = PisNombre(ix), f = PisArchivo(ix); int v = PisVol(ix); if (EditarPisador(dlg, "Editar pisador", ref n, ref f, ref v)) { PisSet(ix, n, f, v); fill(); lb.SelectedIndex = s; Aviso("Pisador guardado.", true); }
                };
                Action eliminar = () =>
                {
                    int s = lb.SelectedIndex; if (s < 0) return; int ix = page * 10 + s;
                    if (PisArchivo(ix).Length == 0) { Aviso("Este número ya está vacío.", true); return; }
                    if (MessageBox.Show(dlg, "¿Eliminar el pisador " + PisNombre(ix) + "?", "Eliminar pisador", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                    cfg.Pisadores[ix] = "||100"; cfg.Guardar(); fill(); lb.SelectedIndex = s; Aviso("Pisador eliminado.", true);
                };
                lb.KeyDown += (o, e) =>
                {
                    int s = lb.SelectedIndex; if (s < 0) return;
                    if (e.KeyCode == Keys.Delete) { eliminar(); e.SuppressKeyPress = true; }
                    else if (e.KeyCode == Keys.F2) { editar(); e.SuppressKeyPress = true; }
                    else if (e.KeyCode == Keys.Insert) { añadir(); e.SuppressKeyPress = true; }
                    else if (e.KeyCode == Keys.Enter) { PisPlay(page, s); e.SuppressKeyPress = true; }
                };
                var pv = new NumericUpDown { Minimum = 0, Maximum = 150, Value = pisVolG.Value, Width = 80, AccessibleName = "Volumen general de los pisadores, de 0 a 150, 100 es normal. Control más Flecha arriba o abajo lo cambia desde cualquier parte de esta ventana", Margin = new Padding(3, 14, 3, 3) };
                pv.ValueChanged += (o, e) => { pisVolG.Value = pv.Value; };
                dlg.KeyDown += (o, e) =>
                {
                    if (e.KeyCode == Keys.Escape) { dlg.Close(); return; }
                    if (e.Control && !e.Alt && (e.KeyCode == Keys.Up || e.KeyCode == Keys.Down)) { pv.Value = e.KeyCode == Keys.Up ? Math.Min(150, pv.Value + 5) : Math.Max(0, pv.Value - 5); Aviso("Volumen de pisadores " + (int)pv.Value, true); e.Handled = true; e.SuppressKeyPress = true; return; }
                    if (!(dlg.ActiveControl is ListBox)) return;
                    if (e.KeyCode == Keys.PageDown && page < 7) { pg.SelectedIndex = page + 1; e.Handled = true; }
                    else if (e.KeyCode == Keys.PageUp && page > 0) { pg.SelectedIndex = page - 1; e.Handled = true; }
                    else if (e.KeyCode == Keys.R && !e.Control && !e.Alt) { PisAzar(page); e.Handled = true; e.SuppressKeyPress = true; }
                    else if (e.KeyCode == Keys.Space && !e.Control) { eng.Overlay.Stop(); e.Handled = true; e.SuppressKeyPress = true; }
                    else if (!e.Control && !e.Alt && !e.Shift)
                    {
                        int slot = e.KeyCode >= Keys.D1 && e.KeyCode <= Keys.D9 ? (int)e.KeyCode - (int)Keys.D1 : e.KeyCode == Keys.D0 ? 9 : e.KeyCode >= Keys.NumPad1 && e.KeyCode <= Keys.NumPad9 ? (int)e.KeyCode - (int)Keys.NumPad1 : e.KeyCode == Keys.NumPad0 ? 9 : -1;
                        if (slot >= 0) { lb.SelectedIndex = slot; PisPlay(page, slot); e.Handled = true; e.SuppressKeyPress = true; }
                    }
                };
                var bar = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 56, FlowDirection = FlowDirection.LeftToRight };
                bar.Controls.Add(B("&Añadir pisador", (o, e) => añadir())); bar.Controls.Add(B("&Editar pisador", (o, e) => editar())); bar.Controls.Add(B("E&liminar pisador", (o, e) => eliminar()));
                bar.Controls.Add(B("&Probar pisador (en emisión)", (o, e) => { int s = lb.SelectedIndex; if (s >= 0) PisPlay(page, s); }));
                bar.Controls.Add(B("&Detener pisador", (o, e) => { eng.Overlay.Stop(); Aviso("Pisador detenido.", true); }));
                bar.Controls.Add(B("&Quitar asignación", (o, e) => eliminar()));
                bar.Controls.Add(new Label { Text = "&Volumen general", AutoSize = true, Margin = new Padding(3, 18, 3, 3) }); bar.Controls.Add(pv); bar.Controls.Add(B("A&ceptar", (o, e) => { nomBox.Focus(); dlg.Close(); }));
                dlg.Controls.Add(lb); dlg.Controls.Add(bar); dlg.Controls.Add(help); dlg.Controls.Add(nomBox); dlg.Controls.Add(nomLab); dlg.Controls.Add(pg); bar.Height = 100;
                fill(); Aviso("Pisadores y efectos. Página 1. Teclas 1 a 0 reproducen.", true); lb.Focus();
                dlg.ShowDialog(this);
            }
        }

        // ---------- intros automaticos ----------
        // Regla: tipo|criterio|archivo de intro|volumen|bajar musica(0/1)|nivel de la musica|activa(0/1)
        string[] IntroParts(int i) { var x = cfg.Intros[i].Split('|'); var r = new string[] { "Canción", "", "", "100", "1", "40", "1", "1111111", "", "" }; for (int k = 0; k < x.Length && k < 10; k++) r[k] = x[k]; return r; }
        string IntroDesc(int i)
        {
            var p = IntroParts(i); string c = p[0] == "Canción" ? Path.GetFileNameWithoutExtension(p[1]) : p[1];
            return (p[6] == "1" ? "Activa" : "Desactivada") + ": " + p[0] + " " + c + ", intro " + Path.GetFileNameWithoutExtension(p[2]) + ", volumen " + p[3] + (p[4] == "1" ? ", baja la música a " + p[5] + " por ciento" : ", sin bajar la música") + ", " + IntroDiasTexto(p[7]) + (p[8].Length > 0 || p[9].Length > 0 ? ", de " + (p[8].Length > 0 ? p[8] : "00:00") + " a " + (p[9].Length > 0 ? p[9] : "24:00") : ", a cualquier hora");
        }
        static readonly string[] NombresDias = { "lunes", "martes", "miércoles", "jueves", "viernes", "sábado", "domingo" };
        string IntroDiasTexto(string d)
        {
            if (string.IsNullOrEmpty(d) || d == "1111111") return "todos los días";
            var l = new List<string>(); for (int k = 0; k < 7 && k < d.Length; k++) if (d[k] == '1') l.Add(NombresDias[k]);
            return l.Count == 0 ? "ningún día" : "los días " + string.Join(", ", l);
        }
        int IntroMin(string hhmm, int def) { TimeSpan t; if (TimeSpan.TryParse(hhmm, out t)) return (int)t.TotalMinutes; return def; }
        bool MismoTipoIntro(string a, string b) { if (string.Equals(a, b, StringComparison.OrdinalIgnoreCase)) return true; return a.StartsWith("Carpeta", StringComparison.OrdinalIgnoreCase) && b.StartsWith("Carpeta", StringComparison.OrdinalIgnoreCase); }
        string IntroChoque(string[] p, int editando)
        {
            for (int i = 0; i < cfg.Intros.Count; i++)
            {
                if (i == editando) continue; var q = IntroParts(i); if (q[6] != "1") continue;
                if (!MismoTipoIntro(q[0], p[0]) || !string.Equals(q[1], p[1], StringComparison.OrdinalIgnoreCase)) continue;
                bool dias = false; for (int k = 0; k < 7; k++) if (p[7].Length > k && q[7].Length > k && p[7][k] == '1' && q[7][k] == '1') { dias = true; break; }
                if (!dias) continue;
                int i1 = IntroMin(p[8], 0), f1 = IntroMin(p[9], 1440), i2 = IntroMin(q[8], 0), f2 = IntroMin(q[9], 1440);
                if (i1 < f2 && i2 < f1) return IntroDesc(i);
            }
            return null;
        }
        bool EditarIntro(IWin32Window owner, string titulo, string[] p, int editando)
        {
            using (var f = Dlg(titulo, 720, 700))
            {
                var tipo = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Left = 12, Top = 34, Width = 320, AccessibleName = "Tipo de intro" }; tipo.Items.AddRange(new object[] { "Canción", "Artista", "Carpeta o categoría" }); tipo.SelectedIndex = Math.Max(0, tipo.Items.IndexOf(p[0]));
                var crit = new TextBox { Left = 12, Top = 92, Width = 480, Text = p[1], AccessibleName = "Canción, artista o carpeta a la que se aplica" };
                var bc = new Button { Text = "Elegir &canción", Left = 500, Top = 90, Width = 150, Height = 34, AccessibleName = "Elegir canción" };
                bc.Click += (o, e) => { using (var d = new OpenFileDialog { Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) { tipo.SelectedIndex = 0; crit.Text = d.FileName; } };
                var intro = new TextBox { Left = 12, Top = 150, Width = 480, Text = p[2], ReadOnly = true, AccessibleName = "Archivo de la intro" };
                var bi = new Button { Text = "Elegir &intro", Left = 500, Top = 148, Width = 150, Height = 34, AccessibleName = "Elegir intro" };
                bi.Click += (o, e) => { using (var d = new OpenFileDialog { Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) intro.Text = d.FileName; };
                int v, n; int.TryParse(p[3], out v); int.TryParse(p[5], out n);
                var nv = new NumericUpDown { Left = 12, Top = 208, Width = 120, Minimum = 0, Maximum = 150, Value = Math.Max(0, Math.Min(150, v)), AccessibleName = "Volumen de la intro, de 0 a 150" };
                var duck = new CheckBox { Left = 12, Top = 250, AutoSize = true, Text = "&Bajar la música mientras suena la intro", Checked = p[4] == "1", AccessibleName = "Bajar la música mientras suena la intro" };
                var nn = new NumericUpDown { Left = 12, Top = 306, Width = 120, Minimum = 0, Maximum = 100, Value = Math.Max(0, Math.Min(100, n)), AccessibleName = "Nivel de la música al bajar, porcentaje" };
                var act = new CheckBox { Left = 12, Top = 346, AutoSize = true, Text = "Intro &activa", Checked = p[6] == "1", AccessibleName = "Intro activo" };
                var lblDias = new Label { Text = "Días en que suena", Left = 12, Top = 384, AutoSize = true };
                var dias = new CheckBox[7]; string[] dn = { "&Lunes", "&Martes", "M&iércoles", "&Jueves", "&Viernes", "&Sábado", "&Domingo" };
                for (int k = 0; k < 7; k++) { dias[k] = new CheckBox { Text = dn[k], Left = 12 + k * 96, Top = 408, Width = 94, AutoSize = true, Checked = p[7].Length > k ? p[7][k] == '1' : true, AccessibleName = NombresDias[k] }; }
                var hora = new CheckBox { Left = 12, Top = 446, AutoSize = true, Text = "Solo &dentro de este horario", Checked = p[8].Length > 0 || p[9].Length > 0, AccessibleName = "Solo dentro de este horario" };
                int hi = 0, mi = 0, hf = 23, mf = 59; TimeSpan tt; if (TimeSpan.TryParse(p[8], out tt)) { hi = tt.Hours; mi = tt.Minutes; } if (TimeSpan.TryParse(p[9], out tt)) { hf = tt.Hours; mf = tt.Minutes; }
                var nhi = new NumericUpDown { Left = 12, Top = 498, Width = 70, Minimum = 0, Maximum = 23, Value = hi, AccessibleName = "Hora de inicio" };
                var nmi = new NumericUpDown { Left = 90, Top = 498, Width = 70, Minimum = 0, Maximum = 59, Value = mi, AccessibleName = "Minutos de inicio" };
                var nhf = new NumericUpDown { Left = 240, Top = 498, Width = 70, Minimum = 0, Maximum = 23, Value = hf, AccessibleName = "Hora de fin" };
                var nmf = new NumericUpDown { Left = 318, Top = 498, Width = 70, Minimum = 0, Maximum = 59, Value = mf, AccessibleName = "Minutos de fin" };
                var test = new Button { Text = "&Probar intro", Left = 300, Top = 560, Width = 150, Height = 40, AccessibleName = "Probar intro" };
                test.Click += (o, e) => { if (File.Exists(intro.Text)) { eng.Intro.Stop(); eng.Intro.Volume = (float)nv.Value / 100f; eng.IntroDuck = false; eng.Intro.Enqueue(intro.Text); } else Aviso("Elige primero el archivo de la intro.", true); };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 560, Width = 130, Height = 40, AccessibleName = "Aceptar" };
                var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 150, Top = 560, Width = 130, Height = 40, AccessibleName = "Cancelar" };
                var ctrls = new List<Control> { new Label { Text = "&Tipo de intro", Left = 12, Top = 10, AutoSize = true }, tipo, new Label { Text = "Para Artista o Carpeta, escribe el nombre. Para Canción, elige el archivo.", Left = 12, Top = 68, AutoSize = true }, crit, bc, new Label { Text = "Archivo de la intro", Left = 12, Top = 126, AutoSize = true }, intro, bi, new Label { Text = "&Volumen de la intro (100 es normal)", Left = 12, Top = 184, AutoSize = true }, nv, duck, new Label { Text = "&Nivel de la música al bajar (porcentaje)", Left = 12, Top = 282, AutoSize = true }, nn, act, lblDias };
                ctrls.AddRange(dias); ctrls.AddRange(new Control[] { hora, new Label { Text = "De, hora y minutos", Left = 12, Top = 474, AutoSize = true }, nhi, nmi, new Label { Text = "A, hora y minutos", Left = 240, Top = 474, AutoSize = true }, nhf, nmf, ok, no, test });
                f.Controls.AddRange(ctrls.ToArray());
                tipo.TabIndex = 0; crit.TabIndex = 1; bc.TabIndex = 2; intro.TabIndex = 3; bi.TabIndex = 4; nv.TabIndex = 5; duck.TabIndex = 6; nn.TabIndex = 7; act.TabIndex = 8; ok.TabIndex = 20; no.TabIndex = 21; test.TabIndex = 22;
                f.AcceptButton = ok; f.CancelButton = no;
                while (true)
                {
                    var r = f.ShowDialog(owner); eng.Intro.Stop(); eng.IntroDuck = true;
                    if (r != DialogResult.OK) return false;
                    if (crit.Text.Trim().Length == 0) { Aviso("Falta decir a qué canción, artista o carpeta se aplica.", true); continue; }
                    if (intro.Text.Length == 0) { Aviso("Falta elegir el archivo de la intro.", true); continue; }
                    var ds = new char[7]; for (int k = 0; k < 7; k++) ds[k] = dias[k].Checked ? '1' : '0';
                    if (!dias.Any(x => x.Checked)) { Aviso("Elige al menos un día de la semana.", true); continue; }
                    p[0] = tipo.SelectedItem.ToString(); p[1] = crit.Text.Trim().Replace("|", " "); p[2] = intro.Text; p[3] = ((int)nv.Value).ToString(); p[4] = duck.Checked ? "1" : "0"; p[5] = ((int)nn.Value).ToString(); p[6] = act.Checked ? "1" : "0";
                    p[7] = new string(ds); p[8] = hora.Checked ? ((int)nhi.Value).ToString("00") + ":" + ((int)nmi.Value).ToString("00") : ""; p[9] = hora.Checked ? ((int)nhf.Value).ToString("00") + ":" + ((int)nmf.Value).ToString("00") : "";
                    if (p[6] == "1") { var cho = IntroChoque(p, editando); if (cho != null) { Aviso("Choca en días y horas con otra intro activa: " + cho + ". Cambia los días o el horario.", true); continue; } }
                    return true;
                }
            }
        }
        ListBox lbIntro; CheckBox introOn;
        void RefillIntros() { int s = lbIntro.SelectedIndex; lbIntro.Items.Clear(); for (int i = 0; i < cfg.Intros.Count; i++) lbIntro.Items.Add(IntroDesc(i)); if (lbIntro.Items.Count > 0) lbIntro.SelectedIndex = Math.Max(0, Math.Min(s, lbIntro.Items.Count - 1)); }
        TabPage IntroPage()
        {
            var tp = new TabPage("Intros automáticos") { AccessibleName = "Intros automáticos" };
            var f = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true };
            introOn = new CheckBox { Text = "Activar intros automáticos", AutoSize = true, Checked = cfg.IntrosOn, Margin = new Padding(3, 6, 3, 3), AccessibleName = "Activar intros automáticos" };
            introOn.CheckedChanged += (o, e) => { cfg.IntrosOn = introOn.Checked; cfg.Guardar(); Aviso("Intros automáticos " + (cfg.IntrosOn ? "activados." : "desactivados."), true); };
            f.Controls.Add(introOn);
            f.Controls.Add(L("Intros. Cada uno pone una intro encima del arranque de una canción, de un artista o de una carpeta. Gana la más específica: canción, luego artista, luego carpeta."));
            lbIntro = new ListBox { Width = 780, Height = 220, IntegralHeight = false, AccessibleName = "Lista de intros. Insert añade, F2 edita, Suprimir elimina" }; f.Controls.Add(lbIntro);
            Action añadir = () => { var p = new string[] { "Canción", "", "", "100", "1", "40", "1", "1111111", "", "" }; if (EditarIntro(this, "Añadir intro", p, -1)) { cfg.Intros.Add(string.Join("|", p)); cfg.Guardar(); RefillIntros(); lbIntro.SelectedIndex = cfg.Intros.Count - 1; Aviso("Intro añadida.", true); } };
            Action editar = () => { int s = lbIntro.SelectedIndex; if (s < 0) { Aviso("No hay intros. Usa Añadir intro.", true); return; } var p = IntroParts(s); if (EditarIntro(this, "Editar intro", p, s)) { cfg.Intros[s] = string.Join("|", p); cfg.Guardar(); RefillIntros(); Aviso("Intro guardada.", true); } };
            Action eliminar = () => { int s = lbIntro.SelectedIndex; if (s < 0) return; if (MessageBox.Show(this, "¿Eliminar este intro?", "Eliminar intro", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return; cfg.Intros.RemoveAt(s); cfg.Guardar(); RefillIntros(); Aviso("Intro eliminada.", true); };
            lbIntro.KeyDown += (o, e) => { if (e.KeyCode == Keys.Insert) { añadir(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.F2 || e.KeyCode == Keys.Enter) { editar(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Delete) { eliminar(); e.SuppressKeyPress = true; } };
            var r = Row(); r.Controls.Add(B("&Añadir intro", (o, e) => añadir())); r.Controls.Add(B("&Editar intro", (o, e) => editar())); r.Controls.Add(B("E&liminar intro", (o, e) => eliminar()));
            r.Controls.Add(B("&Activar o desactivar el intro", (o, e) => { int s = lbIntro.SelectedIndex; if (s < 0) return; var p = IntroParts(s); p[6] = p[6] == "1" ? "0" : "1"; cfg.Intros[s] = string.Join("|", p); cfg.Guardar(); RefillIntros(); Aviso(p[6] == "1" ? "Intro activo." : "Intro desactivado.", true); }));
            f.Controls.Add(r); tp.Controls.Add(f); RefillIntros(); return tp;
        }
        // Al empezar una canción (cuando suena en Principal o Auxiliar) se busca el intro más específico
        void TryIntro(Deck d)
        {
            if (!cfg.IntrosOn) return; string path = d.CurrentPath; if (string.IsNullOrEmpty(path)) return;
            string name = Path.GetFileNameWithoutExtension(path), folder = Path.GetFileName(Path.GetDirectoryName(path) ?? ""), artist = name.Contains(" - ") ? name.Substring(0, name.IndexOf(" - ")).Trim() : "";
            int best = -1, bestRank = 99;
            for (int i = 0; i < cfg.Intros.Count; i++)
            {
                var p = IntroParts(i); if (p[6] != "1") continue; int rank = 99;
                int dow = ((int)DateTime.Now.DayOfWeek + 6) % 7; if (p[7].Length > dow && p[7][dow] != '1') continue;
                if (p[8].Length > 0 || p[9].Length > 0) { int mnow = DateTime.Now.Hour * 60 + DateTime.Now.Minute; if (mnow < IntroMin(p[8], 0) || mnow >= IntroMin(p[9], 1440)) continue; }
                if (p[0] == "Canción" && string.Equals(p[1], path, StringComparison.OrdinalIgnoreCase)) rank = 0;
                else if (p[0] == "Artista" && artist.Length > 0 && string.Equals(p[1], artist, StringComparison.OrdinalIgnoreCase)) rank = 1;
                else if (p[0].StartsWith("Carpeta") && folder.Length > 0 && string.Equals(p[1], folder, StringComparison.OrdinalIgnoreCase)) rank = 2;
                if (rank < bestRank) { bestRank = rank; best = i; }
            }
            if (best < 0) return; var q = IntroParts(best);            if (!File.Exists(q[2])) { Aviso("No se encontró el archivo de la intro de " + name + ".", true); return; }
            int v, n; int.TryParse(q[3], out v); int.TryParse(q[5], out n);
            eng.Intro.Stop(); eng.Intro.Volume = v / 100f; eng.IntroDuck = q[4] == "1"; eng.IntroLevel = n / 100f; eng.Intro.Enqueue(q[2]);
            Aviso("Intro automática: " + Path.GetFileNameWithoutExtension(q[2]), false);
        }
        string Pedir(IWin32Window owner, string titulo, string valor)
        {
            using (var f = new Form { Text = titulo, AccessibleName = titulo, StartPosition = FormStartPosition.CenterParent, Size = new Size(520, 180), Font = Font, ShowInTaskbar = false, FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false })
            {
                var t = new TextBox { Text = valor, Left = 12, Top = 40, Width = 480, AccessibleName = titulo };
                var l = new Label { Text = titulo, Left = 12, Top = 12, AutoSize = true };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 90, Width = 120, AccessibleName = "Aceptar" };
                var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 140, Top = 90, Width = 120, AccessibleName = "Cancelar" };
                f.Controls.AddRange(new Control[] { l, t, ok, no }); f.AcceptButton = ok; f.CancelButton = no;
                return f.ShowDialog(owner) == DialogResult.OK ? t.Text.Trim() : null;
            }
        }

        void OpenSettingsOld()
        {
            using (var dlg = new Form { Text = "Configuración - Ol Producciones Broadcaster", AccessibleName = "Configuración", StartPosition = FormStartPosition.CenterParent, Size = new Size(720, 460), Font = Font, KeyPreview = true, ShowInTaskbar = false })
            {
                var tc = new PestanasTab { Dock = DockStyle.Fill, AccessibleName = "Secciones de configuración" };
                var sis = new TabPage("Sistema") { AccessibleName = "Sistema" }; var dis = new TabPage("Dispositivos") { AccessibleName = "Dispositivos" };
                var fs = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true }; sis.Controls.Add(fs);
                var fd = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true }; dis.Controls.Add(fd);
                var voz = new CheckBox { Text = "Avisos hablados por el lector de pantalla", Checked = !cfg.SinVoz, AutoSize = true, AccessibleName = "Avisos hablados por el lector de pantalla" };
                voz.CheckedChanged += (o, e) => { cfg.SinVoz = !voz.Checked; cfg.Guardar(); };
                fs.Controls.Add(voz);
                fs.Controls.Add(new Label { Text = "Versión instalada: " + Actualizador.Texto(), AutoSize = true, Margin = new Padding(3, 10, 3, 3) });
                fs.Controls.Add(new Label { Text = "Cada cuánto buscar actualizaciones", AutoSize = true, Margin = new Padding(3, 10, 3, 3) });
                var iv = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 360, AccessibleName = "Cada cuánto buscar actualizaciones" };
                int[] mins = { 5, 15, 30, 60, 120, 360, 720, 1440, 0 }; string[] nom = { "Cada 5 minutos", "Cada 15 minutos", "Cada 30 minutos", "Cada hora", "Cada 2 horas", "Cada 6 horas", "Cada 12 horas", "Cada día", "Solo a mano" };
                iv.Items.AddRange(nom); int sel = Array.IndexOf(mins, cfg.UpdMin); iv.SelectedIndex = sel < 0 ? 0 : sel;
                iv.SelectedIndexChanged += (o, e) => { cfg.UpdMin = mins[iv.SelectedIndex]; cfg.Guardar(); SetUpdInterval(); Aviso("Se buscarán actualizaciones: " + nom[iv.SelectedIndex].ToLower() + ".", true); };
                fs.Controls.Add(iv);
                var adv = new CheckBox { Text = "Opciones &avanzadas de actualización", AutoSize = true, AccessibleName = "Opciones avanzadas de actualización" };
                var can = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 360, AccessibleName = "Canal de actualización", Visible = false };
                can.Items.AddRange(new object[] { "Estable (oficial)", "Pruebas (todavía no disponible)" }); can.SelectedIndex = 0;
                can.SelectedIndexChanged += (o, e) => { if (can.SelectedIndex != 0) { can.SelectedIndex = 0; Aviso("El canal de pruebas todavía no existe. Se queda en Estable, el oficial.", true); } };
                adv.CheckedChanged += (o, e) => { can.Visible = adv.Checked; if (adv.Checked) can.Focus(); };
                fs.Controls.Add(adv); fs.Controls.Add(can);
                fs.Controls.Add(B("&Buscar actualización ahora", (o, e) => { UpdateDialog(); }));
                fs.Controls.Add(B("Abrir la carpeta de &configuración", (o, e) => { try { Directory.CreateDirectory(Ajustes.Dir); System.Diagnostics.Process.Start(Ajustes.Dir); } catch { } }));
                fd.Controls.Add(new Label { Text = "Los dispositivos de micrófono y de salida se eligen en sus secciones.", AutoSize = true });
                fd.Controls.Add(B("Ir a &Micrófonos", (o, e) => { GoTabD(dlg, "Entradas"); }));
                fd.Controls.Add(B("Ir a &Salidas de audio", (o, e) => { GoTabD(dlg, "Salidas"); }));
                fd.Controls.Add(B("Ir a &Entradas remotas", (o, e) => { GoTabD(dlg, "Entradas"); }));
                var cerrar = B("&Cerrar configuración", (o, e) => dlg.Close()); fd.Controls.Add(cerrar); fs.Controls.Add(B("C&errar configuración", (o, e) => dlg.Close()));
                tc.TabPages.Add(sis); tc.TabPages.Add(dis); dlg.Controls.Add(tc);
                dlg.KeyDown += (o, e) => { if (e.KeyCode == Keys.Escape) dlg.Close(); };
                Aviso("Configuración. Sección Sistema.", true);
                dlg.ShowDialog(this);
            }
        }
        TabControl tabsX; TabControl cfgTc;
        void GoTabD(Form dlg, string name) { foreach (TabPage t in tabsX.TabPages) if (t.Text == name) { GoTab(name); return; } if (cfgTc != null) foreach (TabPage t in cfgTc.TabPages) if (t.Text == name) { GoTab(name); return; } }
        void GoTab(string name)
        {
            if (name == "Planificador de eventos") { PlanificadorDlg(); return; }
            foreach (TabPage t in tabs.TabPages) if (t.Text == name) { if (cfgTc != null && cfgTc.FindForm() != null) cfgTc.FindForm().Close(); tabs.SelectedTab = t; tabs.Focus(); Aviso("Pestaña " + name, true); return; }
            if (cfgTc != null) { foreach (TabPage t in cfgTc.TabPages) if (t.Text == name) { cfgTc.SelectedTab = t; cfgTc.Focus(); Aviso("Configuración, pestaña " + name, true); return; } }
            foreach (TabPage t in tabsX.TabPages) if (t.Text == name) { OpenSettings(name); return; }
            if (name == "Botones R1 a R10") { btnR[0].Focus(); Aviso("Botones R1 a R10, F2 asigna el botón elegido.", true); return; }
        }

        string KeysText() { return "Atajos de teclado, valen en cualquier parte del programa.\r\n\r\nControl más 1, 2 y 3: ir a Principal, Sintonías o Auxiliar. Lo demás está en Configuración, Control más O.\r\nTab y Mayúsculas más Tab: cambiar de pestaña (las flechas no cambian de pestaña). Con la lista enfocada, Tab también cambia de pestaña; F6 pasa a los botones de la pestaña. En la tira de pestañas, Flecha abajo o Enter entran en el contenido. En Configuración las pestañas van de izquierda a derecha con las flechas, y dentro de cada pestaña Tab recorre los controles de arriba abajo.\r\nControl más Alt más U: buscar actualizaciones.\r\nControl más X y Control más C en una lista: cortan o copian las pistas seleccionadas; Control más V las pega en la lista con el foco, en la posición del elemento enfocado (también entre Principal, Auxiliar y Sintonías), o pega los archivos de audio copiados en el Explorador, y dice cuántos y dónde.\r\nControl más M: micrófono al aire o cerrado.\r\nControl más P: pausa o continuar del reproductor principal.\r\nControl más Flecha derecha: siguiente tema.\r\nControl más S: detener el principal.\r\nControl más Mayúsculas más 1 a 4: abrir o cerrar los micrófonos 1 a 4.\r\nControl más Mayúsculas más 5 a 8: abrir o cerrar las líneas 1 a 4, que son las primeras cuatro fuentes de Entradas remotas.\r\nTecla M sola: activar o apagar a mano el atenuador por voz, también con el foco en una lista, y lo anuncia ('Atenuador activado' o 'desactivado'). Se activa solo al abrir un micrófono o una línea y se apaga solo al cerrar el último. Baja la música cuando alguien habla en un micrófono o una línea abiertos (umbral en la sección Micrófonos).\r\nControl más N: abrir el gestor de perfiles (Nuevo, Cargar, Guardar, Renombrar y Suprimir). La N sola sigue siendo siguiente pista.\r\nControl más K: abrir los pisadores y efectos de sonido (son lo mismo: 8 páginas de 10 números, cada uno con nombre y volumen; dentro, teclas 1 a 0 los reproducen, R toca uno al azar de la página, Re Pág y Av Pág cambian de página, Insertar añade, F2 edita, Suprimir elimina, Espacio detiene).\r\nControl más L: ir a Intros automáticos (Insertar añade un intro, F2 la edita, Suprimir la elimina).\r\nN: pasar a la pista siguiente de Principal o, si estás en Auxiliar, de Auxiliar.\r\nW: preescuchar la pista elegida en Principal o Auxiliar por el dispositivo de preescucha, y W otra vez detiene.\r\nQ: marcar el punto de cue en la posición actual de la pista que suena. Mayúsculas más Q: volver a ese punto.\r\nControl más Mayúsculas más Flecha derecha: adelantar 10 segundos. Control más Mayúsculas más Flecha izquierda: atrasar 10 segundos.\r\nEn una lista de reproducción: Control más A selecciona toda la lista; Suprimir quita las pistas seleccionadas; Control más Suprimir vacía la lista, con una pregunta que se lee y se contesta con Sí o No. Dentro de esas listas, N, Q y M mandan sobre la búsqueda por letra.\r\nControl más I: iniciar la retransmisión elegida (o la primera).\r\nControl más D: detener la retransmisión elegida (o la primera).\r\nControl más Mayúsculas más E: también abre el Planificador de eventos. Control más Mayúsculas más P: reproducir eventos pendientes. Control más Mayúsculas más D: activar o desactivar el planificador (pausa y reanuda todos los eventos).\r\nControl más Mayúsculas más V: dice la versión.\r\nControl más F1 a F10: ejecutar los botones R1 a R10. Control más Mayúsculas más R: asignarlos.\r\nControl más H: abrir esta lista de atajos. Menú Ayuda: atajos, buscar actualizaciones y acerca de (Alt más Y).\r\nControl más E: abre el Planificador de eventos, una ventana aparte.\r\nControl más O: abrir la configuración.\r\nLa tecla O sola (en una lista o en la tira de pestañas) o Control más Mayúsculas más A: añadir archivos a la pestaña actual. También puedes arrastrar archivos o carpetas de audio a la lista.\r\nControl más Flecha arriba y abajo: sube o baja el volumen de la pestaña que está sonando, Auxiliar o Principal, y dice cuál y el valor nuevo. El volumen general de la emisión es otro atajo: Control más Mayúsculas más Re Pág y Av Pág.\r\nControl más Mayúsculas más Re Pág y Av Pág: volumen master (general de la emisión), de 5 en 5. También está en Configuración, Salidas de audio, Dispositivos.\r\nControl más Mayúsculas más Flecha arriba y abajo: volumen general de los pisadores, de 5 en 5 (también está en la cartuchera). Dentro de Control más K, Control más Flecha arriba y abajo hace lo mismo. El volumen de cada pisador se ajusta con F2 sobre su número en Control más K.\r\nTecla R sola, o Control más R: iniciar o detener la grabación (también con el foco en una lista; no actúa mientras escribes en un cuadro; dentro de Pisadores, R toca una pista al azar). Alterna: la primera vez graba y la segunda detiene.\r\nControl más T: conectar o desconectar todos los encoders.\r\nControl más J: detener el jingle.\r\nMayúsculas más F1 a F10: reproducir los diez primeros de la lista Jingles y cuñas, que está en la pestaña Sintonías. (La cartuchera de pisadores y efectos es otra cosa: está en Configuración y se abre con Control más K; ahí las teclas 1 a 0 reproducen cada número.)\r\nF1: abrir el menú Ayuda (tutorial, atajos, versión, buscar actualizaciones y acerca de). También Alt más Y.\r\nF2: abrir el Planificador de eventos.\r\nF3: activar o desactivar los eventos del planificador.\r\nF4: generar un tono DTMF o MF en la emisión (tipo, tecla y duración a elegir).\r\nF5: generar silencio en la emisión durante los segundos elegidos.\r\nF11: decir qué suena ahora.\r\nF12 o la tecla H sola: reproducir la locución horaria de la hora actual (archivo hHHmMM de la carpeta de locuciones, y si no existe lo anuncia el lector de pantalla). Control más H: esta lista de atajos.\r\n\r\nCada botón también tiene una letra subrayada: se usa con Alt más esa letra.\r\nEn las listas de Principal, Sintonías y Auxiliar: P o Enter reproducen la pista elegida, S detiene, Espacio marca o desmarca la pista elegida, O añade archivos y Suprimir quita."; }
        string AboutText()
        {
            try { using (var r = new StreamReader(System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("acerca.txt"), Encoding.UTF8)) return "Versión " + Actualizador.Texto() + "\r\n\r\n" + r.ReadToEnd().Replace("\r\n", "\n").Replace("\n", "\r\n"); }
            catch { return "No se pudo leer el texto."; }
        }
        // Ventana de texto: el foco queda en el texto, Escape cierra, el lector de pantalla la lee completa.
        void ShowText(string title, string text)
        {
            using (var dlg = new Form { Text = title, AccessibleName = title, StartPosition = FormStartPosition.CenterParent, Size = new Size(760, 560), Font = Font, KeyPreview = true, ShowInTaskbar = false, MinimizeBox = false })
            {
                var tb = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Dock = DockStyle.Fill, Text = text, AccessibleName = title, BackColor = SystemColors.Window, TabIndex = 0 };
                var cerrar = new Button { Text = "&Cerrar", Dock = DockStyle.Bottom, Height = 44, DialogResult = DialogResult.Cancel, AccessibleName = "Cerrar", TabIndex = 1 };
                dlg.Controls.Add(tb); dlg.Controls.Add(cerrar); dlg.CancelButton = cerrar;
                dlg.KeyDown += (o, e) => { if (e.KeyCode == Keys.Escape) dlg.Close(); };
                dlg.Shown += (o, e) => { tb.Focus(); tb.SelectionStart = 0; tb.SelectionLength = 0; };
                dlg.ShowDialog(this);
            }
        }
        void UpdateDialog()
        {
            using (var dlg = new Form { Text = "Buscar actualizaciones", AccessibleName = "Buscar actualizaciones", StartPosition = FormStartPosition.CenterParent, Size = new Size(640, 360), Font = Font, KeyPreview = true, ShowInTaskbar = false, MinimizeBox = false })
            {
                var tb = new TextBox { Multiline = true, ReadOnly = true, Dock = DockStyle.Fill, AccessibleName = "Resultado de la búsqueda de actualizaciones", BackColor = SystemColors.Window, TabIndex = 0, Text = "Versión instalada: " + Actualizador.Texto() + "\r\nBuscando una versión nueva..." };
                var cerrar = new Button { Text = "&Cerrar", Dock = DockStyle.Bottom, Height = 44, DialogResult = DialogResult.Cancel, AccessibleName = "Cerrar", TabIndex = 1 };
                var instalarYa = new Button { Text = "&Instalar ahora", Dock = DockStyle.Bottom, Height = 44, AccessibleName = "Instalar ahora", TabIndex = 1, Visible = false };
                cerrar.TabIndex = 2; cerrar.Text = "&Más tarde"; cerrar.AccessibleName = "Más tarde. Cierra esta ventana sin instalar; el programa te volverá a avisar";
                instalarYa.Click += (o, e) => { dlg.Close(); BeginInvoke((Action)(() => TryInstall(true))); };
                dlg.Controls.Add(tb); dlg.Controls.Add(instalarYa); dlg.Controls.Add(cerrar); dlg.CancelButton = cerrar;
                dlg.KeyDown += (o, e) => { if (e.KeyCode == Keys.Escape) dlg.Close(); };
                Action<string> say = s => { try { if (!dlg.IsDisposed) dlg.BeginInvoke((Action)(() => { tb.Text = "Versión instalada: " + Actualizador.Texto() + "\r\n" + s; tb.SelectionStart = 0; tb.SelectionLength = 0; if (!cfg.SinVoz) Anunciar(s); })); } catch { } };
                dlg.Shown += (o, e) => tb.Focus();
                ThreadPool.QueueUserWorkItem(_ =>
                {
                    try
                    {
                        var d = Actualizador.Buscar();
                        if (d == null) { say(Actualizador.Fallo ? Actualizador.Estado + " Si no hay internet, intenta de nuevo más tarde." : "Tienes la última versión."); return; }
                        say("Hay una versión nueva: " + d.Nombre + ". Descargando y comprobando que sea oficial...");
                        string r = Actualizador.Descargar(d);
                        if (r == null) { say(Actualizador.Estado); return; }
                        BeginInvoke((Action)(() => { updPend = d; updPath = r; updPospuesto = DateTime.Now.AddMinutes(30); instalarYa.Visible = true; instalarYa.Focus(); }));
                        say("La versión " + d.Nombre + " está lista y comprobada. Al instalar se corta la transmisión unos segundos, mientras el programa se cierra y se vuelve a abrir. Elige Instalar ahora, o Más tarde para que el programa te vuelva a avisar. No se cerrará nada sin que lo confirmes.");
                    }
                    catch (Exception ex) { say("No se pudo buscar: " + ex.Message); }
                });
                dlg.ShowDialog(this);
            }
        }

        // ---------- ajustes ----------
        void SaveLists()
        {
            // Si la lista principal no se cargo al abrir, no se pisa la guardada con la vacia.
            if (G("autoLista", "1") != "0" || eng.Main.Items.Count > 0) cfg.MainList = new List<string>(eng.Main.Items);
            cfg.AuxList = new List<string>(eng.Aux.Items); cfg.Guardar();
        }

        void LoadIntoControls()
        {
            Func<ComboBox, string, int> pick = (c, s) => { int i = c.Items.IndexOf(s); return i < 0 ? 0 : i; };
            mainVol.Value = Clamp(cfg.MainVol, 0, 100); auxVol.Value = Clamp(cfg.AuxVol, 0, 100);
            mainFi.Value = (decimal)Math.Max(0, Math.Min(20, cfg.MainFi)); mainFo.Value = (decimal)Math.Max(0, Math.Min(20, cfg.MainFo));
            auxFi.Value = (decimal)Math.Max(0, Math.Min(20, cfg.AuxFi)); auxFo.Value = (decimal)Math.Max(0, Math.Min(20, cfg.AuxFo)); mainOv.Value = (decimal)Math.Max(0, Math.Min(20, cfg.MainOv)); auxOv.Value = (decimal)Math.Max(0, Math.Min(20, cfg.AuxOv));
            mainRep.Checked = cfg.MainRepeat; auxRep.Checked = cfg.AuxRepeat; duckJin.Checked = cfg.DuckJingle; duckMic.Checked = cfg.DuckMic;
            for (int q = 0; q < 4; q++) { LlenarListaMicrofono(micDevs[q], cfg.MicDevs[q]); micGains[q].Value = Clamp(cfg.MicGains[q], 0, 150); } duckPct.Value = Clamp(cfg.DuckPct, 0, 100); voiceChk.Checked = cfg.VoiceDuck; voiceDb.Value = Clamp(cfg.VoiceDb, -70, -10);
            master.Value = Clamp(cfg.MasterVol, 0, 100);
            for (int i = 0; i < 4; i++) { outDev[i].SelectedIndex = pick(outDev[i], cfg.OutDev[i] == "" ? "(Predeterminada de Windows)" : cfg.OutDev[i]); outVol[i].Value = Clamp(cfg.OutVol[i], 0, 100); outMute[i].Checked = cfg.OutMute[i]; outOn[i].Checked = cfg.OutOn[i]; }
            recFmt.SelectedIndex = Math.Max(0, Array.IndexOf(Recorder.Formatos, cfg.RecFmt)); { int bi = 0; for (int qi = 0; qi < Recorder.Calidades.Length; qi++) if (Math.Abs(Recorder.Calidades[qi] - cfg.RecKbps) < Math.Abs(Recorder.Calidades[bi] - cfg.RecKbps)) bi = qi; recCal.SelectedIndex = bi; } recProc.Checked = !cfg.RecSinProc; emiProc.Checked = !cfg.EmiSinProc; recDiv.Checked = cfg.RecSplit > 0; if (cfg.RecSplit > 0) recSplit.Value = Clamp(cfg.RecSplit, 1, 600); recSplit.Enabled = recDiv.Checked; recFolder.Text = cfg.RecFolder;
            stKind.SelectedIndex = pick(stKind, cfg.StKind); stHost.Text = cfg.StHost; stPort.Value = Clamp(cfg.StPort, 1, 65535); stMount.Text = cfg.StMount; stUser.Text = cfg.StUser; stPass.Text = cfg.Clave; stSsl.Checked = cfg.StSsl;
            stName.Text = cfg.StName; stGenre.Text = cfg.StGenre; stUrl.Text = cfg.StUrl; stKbps.Value = Clamp(cfg.StKbps, 64, 320); stAuto.Checked = cfg.StAuto;
            silOn.Checked = cfg.SilOn; silDb.Value = Clamp(cfg.SilDb, -90, -10); silSecs.Value = Clamp(cfg.SilSecs, 3, 600); silFile.Text = cfg.SilFile;
            hourChk.Checked = cfg.HourSpeech; halfChk.Checked = cfg.HalfHour; idEvery.Value = Clamp(cfg.IdEvery, 0, 240); idFile.Text = cfg.IdFile;
        }
        static decimal Clamp(int v, int a, int b) { return Math.Max(a, Math.Min(b, v)); }

        void ApplyAll()
        {
            if (loading) return;
            cfg.MainVol = (int)mainVol.Value; cfg.AuxVol = (int)auxVol.Value; cfg.MainFi = (double)mainFi.Value; cfg.MainFo = (double)mainFo.Value; cfg.AuxFi = (double)auxFi.Value; cfg.AuxFo = (double)auxFo.Value; cfg.MainOv = (double)mainOv.Value; cfg.AuxOv = (double)auxOv.Value;
            cfg.MainRepeat = mainRep.Checked; cfg.AuxRepeat = auxRep.Checked; cfg.DuckJingle = duckJin.Checked; cfg.DuckMic = duckMic.Checked;
            for (int q = 0; q < 4; q++) { cfg.MicDevs[q] = MicNombreReal(Convert.ToString(micDevs[q].SelectedItem)); cfg.MicGains[q] = (int)micGains[q].Value; } cfg.DuckPct = (int)duckPct.Value; cfg.VoiceDuck = voiceChk.Checked; cfg.VoiceDb = (int)voiceDb.Value; cfg.MasterVol = (int)master.Value;
            for (int i = 0; i < 4; i++) { cfg.OutDev[i] = Convert.ToString(outDev[i].SelectedItem); cfg.OutVol[i] = (int)outVol[i].Value; cfg.OutMute[i] = outMute[i].Checked; cfg.OutOn[i] = outOn[i].Checked; }
            cfg.RecFmt = Recorder.Formatos[Math.Max(0, recFmt.SelectedIndex)]; cfg.RecMp3 = cfg.RecFmt == "MP3"; cfg.RecKbps = Recorder.Calidades[Math.Max(0, recCal.SelectedIndex)]; recCal.Enabled = !Recorder.EsSinPerdida(cfg.RecFmt); cfg.RecSinProc = !recProc.Checked; cfg.EmiSinProc = !emiProc.Checked; cfg.RecSplit = recDiv.Checked ? (int)recSplit.Value : 0; cfg.RecFolder = recFolder.Text;
            cfg.StKind = Convert.ToString(stKind.SelectedItem); cfg.StHost = stHost.Text.Trim(); cfg.StPort = (int)stPort.Value; cfg.StMount = stMount.Text.Trim(); cfg.StUser = stUser.Text.Trim(); cfg.Clave = stPass.Text; cfg.StSsl = stSsl.Checked;
            cfg.StName = stName.Text; cfg.StGenre = stGenre.Text; cfg.StUrl = stUrl.Text; cfg.StKbps = (int)stKbps.Value; cfg.StAuto = stAuto.Checked;
            cfg.SilOn = silOn.Checked; cfg.SilDb = (int)silDb.Value; cfg.SilSecs = (int)silSecs.Value; cfg.SilFile = silFile.Text;
            cfg.HourSpeech = hourChk.Checked; cfg.HalfHour = halfChk.Checked; cfg.IdEvery = (int)idEvery.Value; cfg.IdFile = idFile.Text;
            cfg.MainList = new List<string>(eng.Main.Items); cfg.AuxList = new List<string>(eng.Aux.Items);

            eng.Main.Volume = cfg.MainVol / 100f; eng.Aux.Volume = cfg.AuxVol / 100f;
            // Interruptor general de Fundidos: apagado no borra nada, solo hace que el motor use cero segundos.
            { bool fund = G("fadeOn", "1") == "1";
              eng.Main.FadeIn = fund ? (float)cfg.MainFi : 0f; eng.Main.FadeOut = fund ? (float)cfg.MainFo : 0f;
              eng.Aux.FadeIn = fund ? (float)cfg.AuxFi : 0f; eng.Aux.FadeOut = fund ? (float)cfg.AuxFo : 0f;
              eng.Main.Overlap = fund ? (float)cfg.MainOv : 0f; eng.Aux.Overlap = fund ? (float)cfg.AuxOv : 0f; }
            eng.Main.Repeat = cfg.MainRepeat; eng.Aux.Repeat = cfg.AuxRepeat;
            Deck.FadeStop = G("fadeOn", "1") == "1" && G("fadeStop", "0") == "1";
            { bool antes = eng.Sonoridad; eng.Sonoridad = G("sonor", "0") == "1";
              eng.SonoridadLufs = Num("sonorLufs", "-14 LUFS", -14f); eng.SonoridadTp = Num("sonorTp", "-1,5 dBTP", -1.5f);
              if (antes != eng.Sonoridad) eng.ReiniciarSonoridad(); }
            for (int q = 0; q < 4; q++) { eng.SoloFx[q] = G("soloFx" + q, "0") == "1"; eng.OutProc[q] = G("outProc" + q, "1") != "0"; eng.OutAgc[q] = G("outAgc" + q, "1") != "0"; }
            eng.DuckOnJingle = cfg.DuckJingle; eng.DuckOnMic = cfg.DuckMic; eng.DuckLevel = cfg.DuckPct / 100f; eng.BufferMs = BufMs(); eng.VoiceDuck = cfg.VoiceDuck; eng.VoiceDb = cfg.VoiceDb; for (int q = 0; q < 4; q++) eng.Mics[q].Gain = cfg.MicGains[q] / 100f; eng.MasterVolume = cfg.MasterVol / 100f;
            eng.Rec.Folder = cfg.RecFolder; eng.Rec.Formato = cfg.RecFmt; eng.Rec.Kbps = cfg.RecKbps; eng.Rec.SplitMin = cfg.RecSplit; eng.RecSinProc = cfg.RecSinProc; eng.EmiSinProc = cfg.EmiSinProc;
            var s = eng.Strm; if (!s.Running) { s.Kind = cfg.StKind; s.Host = cfg.StHost; s.Port = cfg.StPort; s.Mount = cfg.StMount; s.User = cfg.StUser; s.Pass = stPass.Text; s.Ssl = cfg.StSsl; s.Name = cfg.StName; s.Genre = cfg.StGenre; s.Url = cfg.StUrl; s.Kbps = cfg.StKbps; }
            eng.SilenceOn = cfg.SilOn; eng.SilenceDb = cfg.SilDb; eng.SilenceSecs = cfg.SilSecs; eng.EmergencyFile = cfg.SilFile;
        }

        // Si la vez anterior quedó un error anotado, se dice al abrir.
        void AvisoErrorAnterior()
        {
            try
            {
                string ruta = Path.Combine(Ajustes.Dir, "errores.log");
                if (!File.Exists(ruta)) return;
                if ((DateTime.Now - File.GetLastWriteTime(ruta)).TotalHours > 24) return;
                Aviso("La vez anterior el programa anotó un error en el archivo errores.log, en la carpeta de configuración.", true);
            }
            catch { }
        }

        // Sufijo con el que se marca en la lista un micrófono guardado que ahora no está conectado.
        const string MicMarcaGuardado = " (guardado, no conectado)";
        static bool MicEsGuardado(string item) { return item != null && item.EndsWith(MicMarcaGuardado); }
        // Devuelve el nombre real del dispositivo a partir del texto que se ve en la lista.
        static string MicNombreReal(string item)
        {
            string s = item == null ? "" : item;
            return MicEsGuardado(s) ? s.Substring(0, s.Length - MicMarcaGuardado.Length) : s;
        }
        // Llena la lista de un micrófono con los dispositivos reales y, si el guardado no está conectado,
        // agrega una entrada con su nombre marcada como guardada y no conectada, y la deja elegida.
        // Así el micrófono guardado no se pierde ni se reemplaza por "Sin dispositivo" al guardar.
        void LlenarListaMicrofono(ComboBox cb, string guardado)
        {
            if (cb == null) return;
            string g = guardado == null ? "" : guardado;
            if (g.Length == 0) g = "(Ninguno)";
            cb.Items.Clear(); cb.Items.Add("(Ninguno)"); cb.Items.Add("(Predeterminado de Windows)");
            for (int i = 0; i < WaveInEvent.DeviceCount; i++) cb.Items.Add(WaveInEvent.GetCapabilities(i).ProductName);
            int ix = cb.Items.IndexOf(g);
            if (ix < 0) { cb.Items.Add(g + MicMarcaGuardado); ix = cb.Items.Count - 1; }
            cb.SelectedIndex = ix;
        }

        // Actualiza la lista de micrófonos de los cuatro canales, conservando lo elegido.
        void ActualizarListaMicrofonos()
        {
            for (int q = 0; q < 4; q++)
            {
                var cb = micDevs[q]; if (cb == null) continue;
                LlenarListaMicrofono(cb, MicNombreReal(Convert.ToString(cb.SelectedItem)));
            }
            Aviso("Lista de micrófonos actualizada. Hay " + WaveInEvent.DeviceCount + " dispositivos de entrada.", true);
        }

        // Mide dos segundos el nivel del micrófono y lo dice por el lector de pantalla.
        void MedirNivelMicrofono(int q)
        {
            var mi = eng.Mics[q];
            if (!mi.Running) { Aviso("El micrófono " + (q + 1) + " no está abierto; abrílo antes de medir.", true); return; }
            Aviso("Midiendo el nivel del micrófono " + (q + 1) + " durante dos segundos.", true);
            float maximo = 0f;
            var t = new System.Windows.Forms.Timer { Interval = 50 };
            var reloj = System.Diagnostics.Stopwatch.StartNew();
            t.Tick += (o, e) =>
            {
                float p = mi.Peak; if (p > maximo) maximo = p;
                if (reloj.ElapsedMilliseconds < 2000) return;
                t.Stop(); t.Dispose();
                float db = maximo <= 0.0000001f ? -90f : (float)(20 * Math.Log10(maximo));
                Aviso("Nivel del micrófono " + (q + 1) + ": " + Db(db) + ".", true);
            };
            t.Start();
        }

        // Toma el número del principio de un texto de opción, como "-14 LUFS" o "-1,5 dBTP".
        float Num(string k, string d, float porDefecto)
        {
            string v = G(k, d); int i = 0; var sb = new StringBuilder();
            while (i < v.Length && (char.IsDigit(v[i]) || v[i] == '-' || v[i] == ',' || v[i] == '.')) { sb.Append(v[i] == ',' ? '.' : v[i]); i++; }
            float r; return float.TryParse(sb.ToString(), System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out r) ? r : porDefecto;
        }

        void ApplyOutputs()
        {
            var l = new List<Tuple<int, float, bool>>();
            for (int i = 0; i < 4; i++) l.Add(Tuple.Create(cfg.OutOn[i] ? DevNumber(cfg.OutDev[i]) : -2, cfg.OutVol[i] / 100f, cfg.OutMute[i]));
            eng.SetOutputs(l);
        }
        void ApplyMic()
        {
            for (int q = 0; q < 4; q++)
            {
                string n = cfg.MicDevs[q]; var mi = eng.Mics[q];
                if (n == "(Ninguno)" || string.IsNullOrEmpty(n)) { mi.Stop(); continue; }
                int dev = -1;
                bool encontrado = n.StartsWith("(Predeterminado");
                if (!encontrado) for (int i = 0; i < WaveInEvent.DeviceCount; i++) if (WaveInEvent.GetCapabilities(i).ProductName == n) { dev = i; encontrado = true; break; }
                if (!encontrado)
                {
                    // Igual que la 1.0.55: si el micrófono guardado no está conectado se avisa y no se abre otro en su lugar.
                    mi.Stop();
                    Aviso("El micrófono guardado del canal " + (q + 1) + ", " + n + ", no está conectado. No se abre ningún micrófono en su lugar; revisá la lista de dispositivos.", true);
                    continue;
                }
                mi.Start(dev);
                if (mi.Error.Length > 0) Aviso("No se pudo abrir el micrófono " + (q + 1) + ": " + mi.Error, false);
            }
        }

        // ---------- tiempo ----------
        static string Db(float v) { return v <= -89f ? "silencio" : v.ToString("0") + " decibeles"; }
        string MicsText()
        {
            var sb = new StringBuilder();
            for (int q = 0; q < 4; q++) { var x = eng.Mics[q]; sb.Append("\r\nMicrófono " + (q + 1) + ": " + (x.Running ? (x.Open ? "al aire, " : "cerrado, ") + (x.Peak < 0.0001f ? "silencio" : (20 * Math.Log10(x.Peak)).ToString("0") + " dB") : "sin dispositivo")); }
            if (eng.Sonoridad) sb.Append("\r\nSonoridad del aire: " + (eng.LufsAhora < -89f ? "midiendo" : eng.LufsAhora.ToString("0.0") + " LUFS") + ", objetivo " + eng.SonoridadLufs.ToString("0.0") + " LUFS; pico real máximo " + (eng.TpAhora < -89f ? "sin medir" : eng.TpAhora.ToString("0.0") + " dBTP") + ", tope " + eng.SonoridadTp.ToString("0.0") + " dBTP.");
            return sb.ToString();
        }
        void Meters()
        {
            AvisoFin(); AvisoPicos();
            if (srcState != null) { var st = eng.Sources.DescribirEstado(); if (srcState.Text != st) srcState.Text = st; }
            float pl = eng.PeakL, pr = eng.PeakR;
            Func<float, string> d = p => p < 0.0001f ? "silencio" : (20 * Math.Log10(p)).ToString("0") + " dB";
        }

        void Schedule()
        {
            HorariasYAvisos();
            var now = AhoraCorregida(); string hm = now.ToString("HH:mm"); int dow = ((int)now.DayOfWeek + 6) % 7;
            string key0 = now.ToString("yyyyMMddHHmm");
            if (now.Second > 3) return;
            if (lastKey == key0) return; lastKey = key0;
            if (cfg.HourSpeech && now.Minute == 0) Fire("Hora", "");
            else if (cfg.HalfHour && now.Minute == 30) Fire("Hora", "");
            if (cfg.IdEvery > 0 && File.Exists(cfg.IdFile) && (now.Hour * 60 + now.Minute) % cfg.IdEvery == 0) Fire("Identificación", cfg.IdFile);
            if (G("anunCuarto", "0") == "1" && now.Minute % 15 == 0) Aviso("Son las " + now.ToString("HH:mm") + ".", true);
        }
        void Fire(string kind, string file)
        {
            if (kind == "Hora") { SpeakTime(); return; }
            if (!File.Exists(file)) { Aviso("No se encontró el archivo del evento " + kind + ": " + file, false); return; }
            if (kind == "Auxiliar") eng.Aux.Enqueue(file); else eng.Jingle.Enqueue(file);
            Aviso("Evento: " + kind + " " + Path.GetFileName(file), false);
        }
        // Anuncio para el lector de pantalla (NVDA, JAWS, Narrador) por notificación UIA: una sola vez, sin voz propia.
        bool listo;
        string CarpetaLoc() { string v; return cfg.Opc.TryGetValue("locCarpeta", out v) && v.Length > 0 ? v : Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Locuciones"); }
        // Un solo emisor de voz por aviso: el lector de pantalla (NVDA por puente o notificación UIA). El programa no trae voz propia: sin lector no habla.
        DateTime verDicha = DateTime.MinValue, desactivada = DateTime.MinValue;
        // Dice la versión instalada, breve y sin sonido propio si hay transmisión o grabación en curso.
        void DiceVersion()
        {
            if (!listo || cfg.SinVoz || IsDisposed) return;
            if ((DateTime.Now - verDicha).TotalSeconds < 5) return;
            if ((eng.AnyEnc() || eng.Rec.Running) && !Voz.Hay) return;
            verDicha = DateTime.Now; Anunciar("Ol Producciones Broadcaster, versión " + Actualizador.Texto() + ".");
        }
        protected override void OnDeactivate(EventArgs e) { base.OnDeactivate(e); desactivada = DateTime.Now; }
        protected override void OnActivated(EventArgs e)
        {
            base.OnActivated(e);
            if (desactivada != DateTime.MinValue && (DateTime.Now - desactivada).TotalSeconds >= 1) { desactivada = DateTime.MinValue; BeginInvoke((Action)(() => DiceVersion())); }
        }
        bool Uia(string s)
        {
            if (IsDisposed || !IsHandleCreated) return false;
            AccessibilityObject.RaiseAutomationNotification(System.Windows.Forms.Automation.AutomationNotificationKind.ActionCompleted, System.Windows.Forms.Automation.AutomationNotificationProcessing.ImportantMostRecent, s); return true;
        }
        void Anunciar(string s)
        {
            if (!listo) return;
            try { Voz.Hablar(s, Uia); } catch { }
        }
        void AbrirAyuda()
        {
            try { if (ayudaMenu != null && MainMenuStrip != null) { MainMenuStrip.Focus(); ayudaMenu.Select(); ayudaMenu.ShowDropDown(); if (ayudaMenu.DropDownItems.Count > 0) ayudaMenu.DropDownItems[0].Select(); } } catch { }
        }
        static readonly string[] ExtLoc = { ".mp3", ".wav", ".m4a", ".aac", ".wma", ".flac" };
        // Archivo de la locución horaria propia: hHHmMM con cualquier formato de audio común; respeta el formato de 12 o 24 horas.
        string ArchivoHora(DateTime n)
        {
            string dir = CarpetaLoc(); if (dir.Length == 0) return "";
            int h = G("locFmt", "24 horas").StartsWith("12") ? (n.Hour % 12 == 0 ? 12 : n.Hour % 12) : n.Hour;
            string b = "h" + h.ToString("00") + "m" + n.Minute.ToString("00");
            foreach (var x in ExtLoc) { string f = Path.Combine(dir, b + x); if (File.Exists(f)) return f; }
            return "";
        }
        void SpeakTime()
        {
            var n = DateTime.Now;
            try
            {
                string f = ArchivoHora(n);
                if (f.Length > 0) { eng.Jingle.Enqueue(f); return; }
            }
            catch { }
            Aviso("Son las " + n.ToString("HH:mm") + ".", true);
        }

        string Tiempo(double s) { int t = (int)Math.Round(s); return (t / 60) + " minutos " + (t % 60) + " segundos"; }
        void Buscar(Deck d, double delta) { if (!d.Active) { Aviso(d.Name + " no está sonando.", true); return; } if (d.Seek(delta)) Aviso((delta > 0 ? "Adelantado " : "Atrasado ") + Math.Abs((int)delta) + " segundos. Va en " + Tiempo(d.Position) + ".", true); }
        void MarcarCue(Deck d) { if (!d.Active) { Aviso(d.Name + " no está sonando. El cue se marca sobre la pista que suena.", true); return; } d.CuePoint = d.Position; Aviso("Cue marcado en " + Tiempo(d.CuePoint) + ".", true); }
        int SaltoSeg() { var s = G("saltoSegTxt", "5 segundos"); int n; if (!int.TryParse(s.Split(' ')[0], out n)) n = 5; if (s.IndexOf("minuto") >= 0) n *= 60; return n; }
        int BufMs() { var s = G("bufferMs", "50 milisegundos"); int n; if (!int.TryParse(s.Split(' ')[0], out n)) n = 50; return Math.Max(20, Math.Min(1000, n)); }
        void IrCue(Deck d) { if (d.CuePoint < 0 || !d.Active) { Aviso("No hay punto de cue en la pista actual.", true); return; } d.SeekTo(d.CuePoint); Aviso("Vuelve al cue, " + Tiempo(d.CuePoint) + ".", true); }
        Deck DeckActual() { bool aux = (lbAux != null && lbAux.ContainsFocus) || (cfgTc != null && cfgTc.SelectedTab != null && cfgTc.SelectedTab.Text == "Auxiliar"); return aux ? eng.Aux : eng.Main; }
        protected override bool ProcessCmdKey(ref Message msg, Keys k)
        {
            if (k == (Keys.Control | Keys.M)) { micOpens[0].Checked = !micOpens[0].Checked; return true; }
            if (k == (Keys.Control | Keys.P)) { if (eng.Main.Active && eng.Main.Playing) eng.Main.Pause(); else eng.Main.PlayOrResume(); return true; }
            if (k == (Keys.Control | Keys.Right)) { eng.Main.Next(); return true; }
            if (k == (Keys.Control | Keys.O)) { OpenSettings(); return true; }
            if (k == (Keys.Control | Keys.Alt | Keys.U)) { UpdateDialog(); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.A)) { AnadirActual(); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.Right)) { Buscar(DeckActual(), 10); return true; }
            if (k == (Keys.Control | Keys.PageDown)) { Buscar(DeckActual(), SaltoSeg()); return true; }
            if (k == (Keys.Control | Keys.PageUp)) { Buscar(DeckActual(), -SaltoSeg()); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.Left)) { Buscar(DeckActual(), -10); return true; }
            if (k == (Keys.Control | Keys.L)) { GoTab("Intros automáticos"); if (lbIntro != null) lbIntro.Focus(); return true; }
            if ((k == Keys.N || k == Keys.Q || k == (Keys.Shift | Keys.Q)) && !(ActiveControl is TextBox) && !(ActiveControl is ComboBox) && !(ActiveControl is NumericUpDown) && (!(ActiveControl is ListBox) || ActiveControl == lbMain || ActiveControl == lbAux))
            { var dk = DeckActual(); if (k == Keys.N) { dk.Next(); Aviso("Siguiente pista en " + dk.Name, true); } else if (k == Keys.Q) MarcarCue(dk); else IrCue(dk); return true; }
            if (k == Keys.W && (ActiveControl == lbMain || ActiveControl == lbAux)) { Preescuchar(ActiveControl == lbMain ? eng.Main : eng.Aux, ActiveControl as ListBox); return true; }
            if (k == (Keys.Control | Keys.N)) { PerfilesDlg(); return true; }
            if (k == (Keys.Control | Keys.K)) { OpenPisadores(); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.E)) { PlanificadorDlg(); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.P)) { EventosPendientes(); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.D)) { AlternarPlanificador(); return true; }
            if (k == Keys.H && !(ActiveControl is TextBox) && !(ActiveControl is ComboBox) && !(ActiveControl is NumericUpDown)) { SpeakTime(); return true; }
            if (k == (Keys.Control | Keys.H)) { ShowText("Atajos de teclado", KeysText()); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.F)) { DecirRestante(); return true; }
            if (k == Keys.H && !(ActiveControl is TextBox) && !(ActiveControl is ComboBox) && !(ActiveControl is NumericUpDown) && G("teclaHora", "1") == "0") return true;
            if (k == Keys.M && !(ActiveControl is TextBox) && !(ActiveControl is ComboBox) && !(ActiveControl is NumericUpDown)) { voiceChk.Checked = !voiceChk.Checked; return true; }
            if (k == (Keys.Control | Keys.I)) { StartRelay(); return true; }
            if (k == (Keys.Control | Keys.D)) { StopRelay(); return true; }
            if (k == (Keys.Control | Keys.E)) { PlanificadorDlg(); return true; }
            if ((k & Keys.Modifiers) == (Keys.Control | Keys.Shift) && (k & Keys.KeyCode) >= Keys.D1 && (k & Keys.KeyCode) <= Keys.D8)
            {
                int n = (int)(k & Keys.KeyCode) - (int)Keys.D1 + 1;
                if (n <= 4) { micOpens[n - 1].Checked = !micOpens[n - 1].Checked; }
                else
                {
                    AlternarLinea(n - 5);
                }
                return true;
            }
            if (k == (Keys.Control | Keys.S)) { eng.Main.Stop(); Aviso("Principal detenido.", true); return true; }
            if ((k == (Keys.Control | Keys.R)) || (k == Keys.R && !(ActiveControl is TextBox) && !(ActiveControl is ComboBox) && !(ActiveControl is NumericUpDown))) { ApplyAll(); if (eng.Rec.Running) { eng.Rec.End(); Aviso("Grabación detenida.", true); } else { eng.Rec.Begin(); } return true; }
            if (k == (Keys.Control | Keys.T)) { EncAll(!eng.AnyEnc()); return true; }
            if (k == (Keys.Control | Keys.J)) { eng.Jingle.Stop(); return true; }
            if (k == Keys.F11) { string n = nowMain.Text; Aviso("Suena: " + n, true); return true; }
            if (k == Keys.F12) { SpeakTime(); return true; }
            if (k == Keys.F2) { Control fc = ActiveControl; while (fc is ContainerControl cc) fc = cc.ActiveControl; if (Array.IndexOf(btnR, fc) < 0) { PlanificadorDlg(); return true; } }
            if (k == Keys.F3) { AlternarPlanificador(); return true; }
            if (k == Keys.F4) { TonoDtmfDlg(); return true; }
            if (k == Keys.F5) { SilencioDlg(); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.Up)) { pisVolG.Value = Math.Min(150, pisVolG.Value + 5); Aviso("Volumen de pisadores " + (int)pisVolG.Value, true); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.Down)) { pisVolG.Value = Math.Max(0, pisVolG.Value - 5); Aviso("Volumen de pisadores " + (int)pisVolG.Value, true); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.PageUp)) { master.Value = Math.Min(100, master.Value + 5); Aviso("Volumen master " + (int)master.Value, true); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.PageDown)) { master.Value = Math.Max(0, master.Value - 5); Aviso("Volumen master " + (int)master.Value, true); return true; }
            if (k == (Keys.Control | Keys.Up) || k == (Keys.Control | Keys.Down))
            {
                // Sube o baja el volumen de la pestaña que está sonando: Auxiliar si es la que suena, Principal en cualquier otro caso.
                bool sube = k == (Keys.Control | Keys.Up);
                bool esAux = eng.Aux.Active && !eng.Main.Active;
                var vol = esAux ? auxVol : mainVol; string cual = esAux ? "Auxiliar" : "Principal";
                vol.Value = sube ? Math.Min(100, vol.Value + 5) : Math.Max(0, vol.Value - 5);
                Aviso("Volumen de " + cual + " " + (int)vol.Value, true);
                return true;
            }
            if (k >= (Keys.Control | Keys.D1) && k <= (Keys.Control | Keys.D9) || k == (Keys.Control | Keys.D0))
            { int i = k == (Keys.Control | Keys.D0) ? 9 : (int)(k & Keys.KeyCode) - (int)Keys.D1; if (i < tabs.TabPages.Count) { GoTab(tabs.TabPages[i].Text); } return true; }
            if (k >= (Keys.Control | Keys.F1) && k <= (Keys.Control | Keys.F10)) { EjecutarR((int)(k & Keys.KeyCode) - (int)Keys.F1); return true; }
            if (k == (Keys.Control | Keys.V) && PegarArchivos()) return true;
            if (k == (Keys.Control | Keys.X) && CopiarCortarLista(true)) return true;
            if (k == (Keys.Control | Keys.C) && CopiarCortarLista(false)) return true;
            if (k == (Keys.Control | Keys.Shift | Keys.V)) { Aviso("Ol Producciones Broadcaster, versión " + Actualizador.Texto() + ".", true); return true; }
            if (k == (Keys.Control | Keys.Shift | Keys.R)) { BotonesRDlg(); return true; }
            if (k >= (Keys.Shift | Keys.F1) && k <= (Keys.Shift | Keys.F10)) { PlayJingle((int)(k & Keys.KeyCode) - (int)Keys.F1); return true; }
            if (k == Keys.F1) { AbrirAyuda(); return true; }
            return base.ProcessCmdKey(ref msg, k);
        }

        // ---------- actualizacion automatica ----------
        void SetUpdInterval()
        {
            if (cfg.UpdMin <= 0) { updTimer.Interval = 3600000; return; }
            updTimer.Interval = updPend != null ? 300000 : Math.Max(60000, cfg.UpdMin * 60000);
        }
        bool updPrimero = true, updAvisoFallo = false, updAireAvisado = false;
        // Al aire, como lo definió Ana: al menos un encoder encendido o conectado. Un micrófono abierto o música
        // sonando sin encoder no llega a ningún oyente, así que no cuenta. El servidor integrado es un tipo de
        // encoder, así que cuando transmite por ahí también cuenta.
        bool AlAire() { try { return eng.AnyEnc(); } catch { return false; } }
        // Reloj del programa: nunca se toca el de Windows. La corrección se guarda acá y la usan el Planificador,
        // los avisos horarios y el reloj interno.
        double corrMs = 0; string ntpEstado = "sin sincronizar"; DateTime proxNtp = DateTime.MinValue, ultNtp = DateTime.MinValue;
        DateTime AhoraCorregida() { return DateTime.Now.AddMilliseconds(corrMs); }
        static double? ConsultarNtp(string servidor)
        {
            try
            {
                var partes = new byte[48]; partes[0] = 0x1B;
                using (var udp = new System.Net.Sockets.UdpClient())
                {
                    udp.Client.ReceiveTimeout = 3000;
                    udp.Connect(servidor, 123);
                    var t1 = DateTime.UtcNow;
                    udp.Send(partes, partes.Length);
                    var ip = new System.Net.IPEndPoint(System.Net.IPAddress.Any, 0);
                    var resp = udp.Receive(ref ip);
                    var t4 = DateTime.UtcNow;
                    if (resp == null || resp.Length < 48) return null;
                    long seg = ((long)resp[40] << 24) | ((long)resp[41] << 16) | ((long)resp[42] << 8) | resp[43];
                    long frac = ((long)resp[44] << 24) | ((long)resp[45] << 16) | ((long)resp[46] << 8) | resp[47];
                    var t2 = new DateTime(1900, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddSeconds(seg).AddTicks(frac * 10000000L / 4294967296L);
                    long seg3 = ((long)resp[32] << 24) | ((long)resp[33] << 16) | ((long)resp[34] << 8) | resp[35];
                    long frac3 = ((long)resp[36] << 24) | ((long)resp[37] << 16) | ((long)resp[38] << 8) | resp[39];
                    var t3 = new DateTime(1900, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddSeconds(seg3).AddTicks(frac3 * 10000000L / 4294967296L);
                    return ((t2 - t1) + (t3 - t4)).TotalMilliseconds / 2.0;
                }
            }
            catch { return null; }
        }
        // No se aplica una corrección si hay un evento a punto de dispararse: se avisa una vez y se reintenta después.
        bool EventoCerca()
        {
            try
            {
                var ahora = AhoraCorregida(); int dow = ((int)ahora.DayOfWeek + 6) % 7;
                for (int i = 0; i < cfg.Events.Count; i++)
                {
                    var x = cfg.Events[i]; TimeSpan ts;
                    if ((x.Days & (1 << dow)) == 0 || !TimeSpan.TryParse(x.Time, out ts)) continue;
                    double seg = (ahora.Date + ts - ahora).TotalSeconds;
                    if (seg > -60 && seg < 120) return true;
                }
            }
            catch { }
            return false;
        }
        void RevisarNtp()
        {
            try
            {
                if (DateTime.Now < proxNtp) return;
                int min = 15; int.TryParse(G("ntpMin", "15"), out min); if (min < 1) min = 15;
                proxNtp = DateTime.Now.AddMinutes(min);
                if (G("ntpOn", "0") != "1") return;
                string srv = G("ntpSrv", "pool.ntp.org"); if (srv.Length == 0) return;
                ThreadPool.QueueUserWorkItem(_ =>
                {
                    var off = ConsultarNtp(srv);
                    BeginInvoke((Action)(() =>
                    {
                        if (off == null) { ntpEstado = "no se pudo consultar " + srv; return; }
                        double nuevo = off.Value;
                        if (EventoCerca())
                        {
                            ntpEstado = "corrección de " + nuevo.ToString("0") + " ms aplazada: hay un evento cerca";
                            Aviso("Sincronización de hora: hay un evento programado en los próximos dos minutos, así que la corrección de " + nuevo.ToString("0") + " milisegundos queda aplazada para no moverlo. Se reintenta en la próxima sincronización.", true);
                            return;
                        }
                        corrMs = nuevo; ultNtp = DateTime.Now;
                        ntpEstado = "sincronizado con " + srv + ", desfase " + corrMs.ToString("0") + " milisegundos";
                        Aviso("Hora del programa corregida: " + corrMs.ToString("0") + " milisegundos. No se tocó el reloj de Windows.", true);
                    }));
                });
            }
            catch { }
        }
        bool recAutoIniciada = false;
        DateTime proxFranja = DateTime.MinValue;
        // Grabación automática por franjas: nunca corta lo que está sonando ni una grabación manual.
        void RevisarFranjas()
        {
            try
            {
                if (DateTime.Now < proxFranja) return;
                proxFranja = DateTime.Now.AddSeconds(20);
                if (G("recAuto", "0") != "1")
                {
                    if (recAutoIniciada && eng.Rec.Running) { eng.Rec.End(); Aviso("Terminó el horario de grabación automática. Grabación cerrada.", true); }
                    recAutoIniciada = false;
                    return;
                }
                if (!eng.Rec.Running) recAutoIniciada = false;
                bool dentro = EnFranja();
                if (dentro && !eng.Rec.Running)
                {
                    ApplyAll(); AlternarGrabacion(); recAutoIniciada = true;
                    Aviso("Empezó el horario de grabación automática. Grabando.", true);
                }
                else if (!dentro && eng.Rec.Running && recAutoIniciada)
                {
                    eng.Rec.End(); recAutoIniciada = false;
                    Aviso("Terminó el horario de grabación automática. Grabación cerrada.", true);
                }
            }
            catch { }
        }
        bool EnFranja()
        {
            int n = 0; int.TryParse(G("franjaCant", "0"), out n);
            var ahora = DateTime.Now; int dia = ((int)ahora.DayOfWeek + 6) % 7 + 1; // 1 lunes ... 7 domingo
            var hm = ahora.TimeOfDay;
            for (int i = 0; i < n; i++)
            {
                string v = G("franja" + i, ""); var p = v.Split('|');
                if (p.Length < 4) continue;
                if (!p[1].Contains(dia.ToString())) continue;
                TimeSpan a, b;
                if (!TimeSpan.TryParse(p[2], out a) || !TimeSpan.TryParse(p[3], out b)) continue;
                if (a == b) continue;
                if (a < b) { if (hm >= a && hm < b) return true; }
                else { if (hm >= a || hm < b) return true; }
            }
            return false;
        }
        DateTime proxDns = DateTime.MinValue; string dnsIp = "";
        // DNS dinámico: apagado y sin datos no hace nada. La clave se guarda cifrada con la protección de Windows.
        void RevisarDns()
        {
            try
            {
                if (DateTime.Now < proxDns) return;
                proxDns = DateTime.Now.AddMinutes(5);
                if (G("dnsOn", "0") != "1") return;
                string host = G("dnsHost", ""); if (host.Length == 0) return;
                ThreadPool.QueueUserWorkItem(_ =>
                {
                    string ip = "";
                    try
                    {
                        using (var wc = new System.Net.WebClient())
                        {
                            wc.Headers["Cache-Control"] = "no-cache";
                            ip = wc.DownloadString("https://api.ipify.org").Trim();
                        }
                    }
                    catch { return; }
                    if (ip.Length == 0 || ip == G("dnsLastIp", "")) return;
                    string url = UrlDns(ip);
                    if (url.Length == 0) return;
                    try { using (var wc2 = new System.Net.WebClient()) { wc2.Headers["User-Agent"] = "OlProduccionesBroadcast-DNS"; wc2.DownloadString(url); } }
                    catch { return; }
                    BeginInvoke((Action)(() => { S("dnsLastIp", ip); Aviso("DNS dinámico actualizado con la dirección " + ip + ".", true); }));
                });
            }
            catch { }
        }
        string UrlDns(string ip)
        {
            string prov = G("dnsProv", "Sin proveedor"), host = G("dnsHost", ""), us = G("dnsUser", ""), cl = Descifrar(G("dnsPass", ""));
            switch (prov)
            {
                case "DuckDNS": return "https://www.duckdns.org/update?domains=" + Uri.EscapeDataString(host) + "&token=" + Uri.EscapeDataString(cl) + "&ip=" + ip;
                case "No-IP": return "https://" + Uri.EscapeDataString(us) + ":" + Uri.EscapeDataString(cl) + "@dynupdate.no-ip.com/nic/update?hostname=" + Uri.EscapeDataString(host) + "&myip=" + ip;
                case "DynDNS": return "https://" + Uri.EscapeDataString(us) + ":" + Uri.EscapeDataString(cl) + "@members.dyndns.org/nic/update?hostname=" + Uri.EscapeDataString(host) + "&myip=" + ip;
                case "Personalizado":
                    string u = G("dnsUrl", "");
                    return u.Replace("{host}", Uri.EscapeDataString(host)).Replace("{usuario}", Uri.EscapeDataString(us)).Replace("{clave}", Uri.EscapeDataString(cl)).Replace("{ip}", ip);
                default: return "";
            }
        }
        static string Cifrar(string t)
        {
            if (string.IsNullOrEmpty(t)) return "";
            try { var b = System.Security.Cryptography.ProtectedData.Protect(Encoding.UTF8.GetBytes(t), null, System.Security.Cryptography.DataProtectionScope.CurrentUser); return Convert.ToBase64String(b); }
            catch { return ""; }
        }
        static string Descifrar(string t)
        {
            if (string.IsNullOrEmpty(t)) return "";
            try { var b = System.Security.Cryptography.ProtectedData.Unprotect(Convert.FromBase64String(t), null, System.Security.Cryptography.DataProtectionScope.CurrentUser); return Encoding.UTF8.GetString(b); }
            catch { return ""; }
        }
        void DecirRestante()
        {
            if (G("anunRestante", "1") != "1") return;
            var d = (eng.Main.Active && !eng.Aux.Active) ? eng.Main : (eng.Aux.Active ? eng.Aux : eng.Main);
            if (!d.Active || string.IsNullOrEmpty(d.Current)) { Aviso("No hay ninguna pista sonando.", true); return; }
            double falta = Math.Max(0, d.Length - d.Position);
            Aviso(d.Name + ": " + d.Current + ". Faltan " + ((int)Math.Ceiling(falta / 60)) + " minutos con " + ((int)Math.Ceiling(falta)) % 60 + " segundos.", true);
        }
        DateTime aireCaidoDesde = DateTime.MinValue; bool aireCaidoAvisado = false;
        void RevisarAire()
        {
            try
            {
                if (G("anunAireCaido", "0") != "1") { aireCaidoDesde = DateTime.MinValue; aireCaidoAvisado = false; return; }
                bool alAire = eng.AnyEnc();
                if (alAire) { aireCaidoDesde = DateTime.MinValue; aireCaidoAvisado = false; return; }
                if (aireCaidoDesde == DateTime.MinValue) { aireCaidoDesde = DateTime.Now; return; }
                if (!aireCaidoAvisado && (DateTime.Now - aireCaidoDesde).TotalSeconds >= 30)
                {
                    aireCaidoAvisado = true;
                    Aviso("El aire está caído: no hay ningún encoder encendido desde hace treinta segundos.", true);
                }
            }
            catch { }
        }
        void AvisoAireUnaVez()
        {
            if (updAireAvisado || updPend == null) return;
            updAireAvisado = true;
            Aviso("Hay una actualización lista, la " + updPend.Nombre + ". Se instalará cuando termine la emisión.", true);
        }
        void CheckUpdate()
        {
            if (updBusy) return;
            if (updPend != null && updPath != null) { TryInstall(); return; }
            // Versión conocida pero todavía sin descargar: se descarga recién cuando el aire está abajo.
            if (updPend != null && updPath == null)
            {
                if (AlAire()) { AvisoAireUnaVez(); return; }
                var dp = updPend; updBusy = true;
                ThreadPool.QueueUserWorkItem(_ =>
                {
                    string r = Actualizador.Descargar(dp);
                    BeginInvoke((Action)(() =>
                    {
                        updBusy = false;
                        if (r == null) { if (!updAvisoFallo) { Aviso("Actualizaciones: " + Actualizador.Estado, true); updAvisoFallo = true; } return; }
                        updPath = r; updAireAvisado = false; updAvisoFallo = false;
                        Aviso("La emisión terminó y hay una versión nueva, " + dp.Nombre + ". Ya se descargó y se comprobó que es oficial.", true);
                        TryInstall();
                    }));
                });
                return;
            }
            updBusy = true;
            ThreadPool.QueueUserWorkItem(_ =>
            {
                try
                {
                    var d = Actualizador.Buscar();
                    if (d == null)
                    {
                        string m = Actualizador.Fallo ? Actualizador.Estado : (updPrimero ? "Actualizaciones: tienes la última versión, " + Actualizador.Texto() + "." : null);
                        bool fb = Actualizador.Fallo; bool dec = m != null && (updPrimero || !updAvisoFallo);
                        BeginInvoke((Action)(() => { if (dec) { Aviso(m, fb || updPrimero); if (fb) updAvisoFallo = true; } updPrimero = false; updBusy = false; }));
                        return;
                    }
                    if (AlAire())
                    {
                        BeginInvoke((Action)(() => { updPend = d; updBusy = false; updPrimero = false; AvisoAireUnaVez(); }));
                        return;
                    }
                    updAireAvisado = false;
                    string r = Actualizador.Descargar(d);
                    if (r == null) { string m = Actualizador.Estado; BeginInvoke((Action)(() => { if (!updAvisoFallo) { Aviso("Actualizaciones: " + m, true); updAvisoFallo = true; } updPrimero = false; updBusy = false; })); return; }
                    BeginInvoke((Action)(() => { updPend = d; updPath = r; updBusy = false; updPrimero = false; updAvisoFallo = false; Aviso("Hay una versión nueva, " + d.Nombre + ". Ya se descargó y se comprobó.", true); TryInstall(); }));
                }
                catch (Exception ex) { try { BeginInvoke((Action)(() => { if (!updAvisoFallo) { Aviso("Actualizaciones: no se pudo comprobar. " + ex.Message, true); updAvisoFallo = true; } updBusy = false; })); } catch { updBusy = false; } }
            });
        }
        DateTime updPospuesto = DateTime.MinValue; bool updPreguntando = false;
        void TryInstall(bool confirmado = false)
        {
            if (updPend == null || updPath == null) return;
            // Nunca se interrumpe una emisión o una grabación: se espera a que terminen.
            if (AlAire() || eng.Rec.Running) { AvisoAireUnaVez(); return; }
            if (!confirmado)
            {
                if (updPreguntando || DateTime.Now < updPospuesto) return;
                updPreguntando = true;
                bool si = PreguntarActualizar(updPend);
                updPreguntando = false;
                if (!si) { updPospuesto = DateTime.Now.AddMinutes(30); Aviso("Actualización pospuesta. Se te volverá a avisar en treinta minutos.", true); return; }
            }
            Aviso("Instalando la versión " + updPend.Nombre + ". El programa se cerrará y se abrirá solo.", true);
            ApplyAll(); cfg.Guardar();
            try { Actualizador.Lanzar(updPath); } catch { Aviso("No se pudo iniciar la actualización.", false); return; }
            var t = new System.Windows.Forms.Timer { Interval = 2500 }; t.Tick += (o, e) => Close(); t.Start();
        }
        bool PreguntarActualizar(Actualizador.Datos d)
        {
            string msg = "Hay una versión nueva de Ol Producciones Broadcaster: " + d.Nombre + ". Ya se descargó y se comprobó que es oficial." + (string.IsNullOrEmpty(d.Notas) ? "" : "\r\nNovedades: " + d.Notas) + "\r\nAl instalar, el programa se cierra, se instala y se vuelve a abrir solo. Mientras eso pasa la transmisión se corta: son unos segundos. Si estás al aire, elige Posponer y hazlo cuando puedas cortar. Elige Instalar ahora o Posponer.";
            using (var dlg = new Form { Text = "Actualización disponible", AccessibleName = "Actualización disponible", StartPosition = FormStartPosition.CenterParent, Size = new Size(640, 340), Font = Font, KeyPreview = true, ShowInTaskbar = false, MinimizeBox = false })
            {
                var tb = new TextBox { Multiline = true, ReadOnly = true, Dock = DockStyle.Fill, AccessibleName = "Aviso de actualización", BackColor = SystemColors.Window, TabIndex = 0, Text = msg };
                var si = new Button { Text = "&Instalar ahora", Dock = DockStyle.Bottom, Height = 44, DialogResult = DialogResult.Yes, AccessibleName = "Instalar ahora", TabIndex = 1 };
                var no = new Button { Text = "&Posponer treinta minutos", Dock = DockStyle.Bottom, Height = 44, DialogResult = DialogResult.No, AccessibleName = "Posponer treinta minutos", TabIndex = 2 };
                dlg.Controls.Add(tb); dlg.Controls.Add(si); dlg.Controls.Add(no); dlg.CancelButton = no;
                dlg.Shown += (o, e) => { tb.SelectionStart = 0; tb.SelectionLength = 0; tb.Focus(); if (!cfg.SinVoz) Anunciar("Actualización disponible. Versión " + d.Nombre + ". Instalar corta la transmisión unos segundos. Elige Instalar ahora o Posponer."); };
                return dlg.ShowDialog(this) == DialogResult.Yes;
            }
        }
    }
}

namespace OLProducciones.Broadcast
{
    /// <summary>TrackBar cuyo Value es decimal para sustituir a un NumericUpDown sin tocar el resto del código.</summary>
    class Desliz : System.Windows.Forms.TrackBar
    {
        public new decimal Value { get { return base.Value; } set { base.Value = (int)Math.Max(Minimum, Math.Min(Maximum, value)); } }
    }
}
