using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    partial class MainForm
    {
        // ---------- menús ----------
        ToolStripMenuItem Mi(string t, Action a, string atajo = null) { var m = new ToolStripMenuItem(t, null, (o, e) => a()) { AccessibleName = t.Replace("&", "") }; if (atajo != null) m.ShortcutKeyDisplayString = atajo; return m; }
        ToolStripSeparator Sep() { return new ToolStripSeparator(); }
        void VaciarDeck(Deck d, ListBox lb, string n)
        {
            if (d.Items.Count == 0) { Aviso("La lista de " + n + " ya está vacía.", true); return; }
            if (MessageBox.Show(this, "¿Vaciar toda la lista de " + n + "? Tiene " + d.Items.Count + " pistas. Las pistas no se borran del disco.", "Vaciar lista", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            d.Stop(); d.Items.Clear(); lb.Items.Clear(); SaveLists(); Aviso("Lista de " + n + " vaciada.", true);
        }
        void AlternarGrabacion() { ApplyAll(); if (eng.Rec.Running) { eng.Rec.End(); Aviso("Grabación detenida.", true); } else eng.Rec.Begin(); }
        string Tutorial() { try { using (var r = new StreamReader(System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("tutorial.txt"), System.Text.Encoding.UTF8)) return r.ReadToEnd(); } catch { return "No se pudo abrir el tutorial."; } }
        ToolStripMenuItem ayudaMenu;
        void ConstruirMenus(MenuStrip ms)
        {
            // Lista: todo lo que se hace con las listas de reproducción
            var lista = new ToolStripMenuItem("&Lista") { AccessibleName = "Lista" };
            var irA = new ToolStripMenuItem("&Ir a la lista") { AccessibleName = "Ir a la lista" };
            irA.DropDownItems.Add(Mi("&Principal", () => GoTab("Principal"), "Control más 1")); irA.DropDownItems.Add(Mi("&Sintonías", () => GoTab("Sintonías"), "Control más 2")); irA.DropDownItems.Add(Mi("&Auxiliar", () => GoTab("Auxiliar"), "Control más 3"));
            lista.DropDownItems.Add(irA); lista.DropDownItems.Add(Sep());
            lista.DropDownItems.Add(Mi("&Añadir archivos a la pestaña actual", AnadirActual, "O, o Control más Mayúsculas más A")); lista.DropDownItems.Add(Mi("Agregar archivos a Princi&pal", () => AgregarA(eng.Main, lbMain)));
            lista.DropDownItems.Add(Mi("Agregar archivos a Au&xiliar", () => AgregarA(eng.Aux, lbAux)));
            lista.DropDownItems.Add(Mi("Vaciar la lista Principal", () => VaciarDeck(eng.Main, lbMain, "Principal")));
            lista.DropDownItems.Add(Mi("Vaciar la lista Auxiliar", () => VaciarDeck(eng.Aux, lbAux, "Auxiliar"))); lista.DropDownItems.Add(Sep());
            lista.DropDownItems.Add(Mi("&Reproducir Principal", () => eng.Main.PlayOrResume()));
            lista.DropDownItems.Add(Mi("&Pausa o continuar Principal", () => { if (eng.Main.Active && eng.Main.Playing) eng.Main.Pause(); else eng.Main.PlayOrResume(); }, "Control más P"));
            lista.DropDownItems.Add(Mi("&Detener Principal", () => { eng.Main.Stop(); Aviso("Principal detenido.", true); }, "Control más S"));
            lista.DropDownItems.Add(Mi("Si&guiente en Principal", () => eng.Main.Next(), "N")); lista.DropDownItems.Add(Sep());
            lista.DropDownItems.Add(Mi("Reproducir Au&xiliar", () => eng.Aux.PlayOrResume()));
            lista.DropDownItems.Add(Mi("Detener Auxili&ar", () => eng.Aux.Stop())); lista.DropDownItems.Add(Sep());
            lista.DropDownItems.Add(Mi("Sa&lir", () => { salir = true; Close(); }, "Alt más F4"));
            // Configuración: dónde se cambia cómo funciona el programa
            var conf = new ToolStripMenuItem("&Configuración") { AccessibleName = "Configuración" };
            conf.DropDownItems.Add(Mi("&Configuración", () => OpenSettings(), "Control más O")); conf.DropDownItems.Add(Sep());
            conf.DropDownItems.Add(Mi("&Pisadores y efectos", OpenPisadores, "Control más K"));
            conf.DropDownItems.Add(Mi("Botones &R", BotonesRDlg, "Control más Mayúsculas más R"));
            conf.DropDownItems.Add(Mi("&Micrófonos", () => GoTab("Micrófonos"), "Control más 5"));
            conf.DropDownItems.Add(Mi("&Líneas y entradas remotas", () => GoTab("Entradas remotas")));
            conf.DropDownItems.Add(Mi("&Salidas de audio", () => GoTab("Salidas de audio")));
            conf.DropDownItems.Add(Mi("&Intros automáticos", () => { GoTab("Intros automáticos"); if (lbIntro != null) lbIntro.Focus(); }, "Control más L"));
                        conf.DropDownItems.Add(Mi("Planificador de &eventos", PlanificadorDlg, "Control más E o Control más Mayúsculas más E")); conf.DropDownItems.Add(Sep());
            conf.DropDownItems.Add(Mi("&Encoders y servidor integrado", () => GoTab("Encoders"), "Control más T conecta o desconecta todos"));
            // Herramientas: acciones que se usan durante la emisión
            var herr = new ToolStripMenuItem("&Herramientas") { AccessibleName = "Herramientas" };
            herr.DropDownItems.Add(Mi("&Grabar o detener la grabación", AlternarGrabacion, "Control más R"));
            herr.DropDownItems.Add(Mi("Conectar o desconectar todos los &encoders", () => EncAll(!eng.AnyEnc()), "Control más T"));
            herr.DropDownItems.Add(Mi("Registro de avisos", () => GoTab("Sistema")));
            herr.DropDownItems.Add(Mi("&Servidores y oyentes", () => GoTab("Encoders"))); herr.DropDownItems.Add(Sep());
            herr.DropDownItems.Add(Mi("Reproducir eventos &pendientes", EventosPendientes, "Control más Mayúsculas más P"));
            herr.DropDownItems.Add(Mi("&Activar o desactivar el planificador", AlternarPlanificador, "Control más Mayúsculas más D")); herr.DropDownItems.Add(Sep());
            herr.DropDownItems.Add(Mi("&Perfiles", PerfilesDlg, "Control más N")); herr.DropDownItems.Add(Sep());
            herr.DropDownItems.Add(Mi("&Iniciar retransmisión", StartRelay, "Control más I")); herr.DropDownItems.Add(Mi("D&etener retransmisión", StopRelay, "Control más D"));
            herr.DropDownItems.Add(Mi("Detector &DTMF y MF", () => TonosDlg(this)));
            herr.DropDownItems.Add(Mi("Decir qué &suena", () => Aviso("Suena: " + nowMain.Text, true), "F11"));
            herr.DropDownItems.Add(Mi("Decir la &hora", () => Aviso("Son las " + DateTime.Now.ToString("HH:mm"), true), "F12"));
            herr.DropDownItems.Add(Mi("Detener &pisador y jingles", () => { eng.Overlay.Stop(); eng.Jingle.Stop(); Aviso("Pisador y jingles detenidos.", true); }, "Control más J"));
            // Ayuda
            var ayu = new ToolStripMenuItem("A&yuda") { AccessibleName = "Ayuda" }; ayudaMenu = ayu;
            ayu.DropDownItems.Add(Mi("&Tutorial", () => ShowText("Tutorial de Ol Producciones Broadcaster", Tutorial()), "F1 abre este menú"));
            ayu.DropDownItems.Add(Mi("&Atajos de teclado", () => ShowText("Atajos de teclado", KeysText()), "Control más H"));
            ayu.DropDownItems.Add(Mi("Decir la &versión", () => Aviso("Ol Producciones Broadcaster, versión " + Actualizador.Texto() + ".", true), "Control más Mayúsculas más V"));
            ayu.DropDownItems.Add(Mi("&Buscar actualizaciones", UpdateDialog, "Ctrl+Alt+U"));
            ayu.DropDownItems.Add(Mi("A&cerca de Ol Producciones Broadcaster", () => ShowText("Acerca de Ol Producciones Broadcaster", AboutText())));
            ms.Items.Add(lista); ms.Items.Add(conf); ms.Items.Add(herr); ms.Items.Add(ayu);
        }
        static readonly string[] ExtAudio = { ".mp3", ".wav", ".wma", ".m4a", ".aac", ".flac", ".ogg", ".aif", ".aiff", ".mp2" };
        IEnumerable<string> SoloAudio(string[] fs) { var r = new List<string>(); foreach (var f in fs) { if (Directory.Exists(f)) { foreach (var x in Directory.GetFiles(f, "*", SearchOption.AllDirectories)) if (Array.IndexOf(ExtAudio, Path.GetExtension(x).ToLowerInvariant()) >= 0) r.Add(x); } else if (Array.IndexOf(ExtAudio, Path.GetExtension(f).ToLowerInvariant()) >= 0) r.Add(f); } r.Sort(StringComparer.CurrentCultureIgnoreCase); return r; }
        void SoltarEn(ListBox lb, Action<IEnumerable<string>> add)
        {
            lb.AllowDrop = true;
            lb.DragEnter += (o, e) => { e.Effect = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None; };
            lb.DragDrop += (o, e) => { var fs = e.Data.GetData(DataFormats.FileDrop) as string[]; if (fs == null) return; var l = SoloAudio(fs).ToList(); if (l.Count == 0) { Aviso("No hay archivos de audio en lo que soltaste.", true); return; } add(l); };
        }
        // ---------- cortar, copiar y pegar dentro de las listas y desde el Explorador ----------
        List<string> portap = new List<string>(); List<int> portapIdx = new List<int>(); ListBox portapOrigen; bool portapCorte;
        ListBox ListaEnfocada() { var ac = ActiveControl as ListBox; return (ac != null && (ac == lbMain || ac == lbAux || ac == lbJingle)) ? ac : null; }
        string NombreLista(ListBox lb) { return lb == lbAux ? "Auxiliar" : lb == lbJingle ? "Sintonías" : "Principal"; }
        List<string> RutasDe(ListBox lb) { return lb == lbJingle ? cfg.Jingles : lb == lbAux ? eng.Aux.Items : eng.Main.Items; }
        Deck DeckDeLista(ListBox lb) { return lb == lbJingle ? null : lb == lbAux ? eng.Aux : eng.Main; }
        void RehacerLista(ListBox lb) { var r = RutasDe(lb); lb.BeginUpdate(); lb.Items.Clear(); foreach (var s in r) lb.Items.Add(Path.GetFileName(s)); lb.EndUpdate(); }
        void GuardarListas(ListBox lb) { if (lb == lbJingle) cfg.Guardar(); else SaveLists(); }

        // Control X y Control C en una lista: guardan lo seleccionado; Control X no lo quita hasta pegar.
        bool CopiarCortarLista(bool cortar)
        {
            var lb = ListaEnfocada(); if (lb == null) return false;
            var ids = lb.SelectedIndices.Cast<int>().OrderBy(x => x).ToList();
            if (ids.Count == 0) { Aviso("No hay nada seleccionado en " + NombreLista(lb) + ".", true); return true; }
            var r = RutasDe(lb); portap = ids.Where(x => x < r.Count).Select(x => r[x]).ToList(); portapIdx = ids.Where(x => x < r.Count).ToList(); portapOrigen = lb; portapCorte = cortar;
            try { var c = new System.Collections.Specialized.StringCollection(); foreach (var s in portap) if (File.Exists(s)) c.Add(s); if (c.Count > 0) Clipboard.SetFileDropList(c); } catch { }
            int n = portap.Count; Aviso(n + (n == 1 ? " archivo " : " archivos ") + (cortar ? "cortado" : "copiado") + (n == 1 ? "" : "s") + " de " + NombreLista(lb) + ". Ve a la lista de destino y pulsa Control V; se pone en la posición del elemento enfocado.", true);
            return true;
        }

        // Inserta rutas en la lista, en la posición dada. Ajusta el índice del reproductor para no perder la pista que suena.
        int InsertarEn(ListBox lb, int pos, List<string> rutas, int sonandoK)
        {
            var r = RutasDe(lb); var d = DeckDeLista(lb);
            if (pos < 0 || pos > r.Count) pos = r.Count;
            r.InsertRange(pos, rutas);
            if (d != null) { if (sonandoK >= 0) d.Index = pos + sonandoK; else if (d.Index >= pos) d.Index += rutas.Count; }
            RehacerLista(lb);
            if (rutas.Count > 0 && pos < lb.Items.Count) { lb.ClearSelected(); for (int q = pos; q < pos + rutas.Count && q < lb.Items.Count; q++) lb.SetSelected(q, true); lb.SelectedIndex = pos; }
            GuardarListas(lb);
            return pos;
        }

        string PosTxt(ListBox lb, int pos, int n) { return " en la posición " + (pos + 1) + (pos + n < lb.Items.Count ? ", antes de " + Path.GetFileName(RutasDe(lb)[pos + n]) : ", al final") + "."; }

        // Control V: primero lo cortado o copiado dentro del programa; si no, archivos copiados en el Explorador.
        bool PegarArchivos()
        {
            var ac = ActiveControl;
            if (ac is TextBoxBase || ac is ComboBox || ac is NumericUpDown) return false;
            var lb = ListaEnfocada();
            string[] fs = new string[0]; bool hayClip = false;
            try { if (Clipboard.ContainsFileDropList()) { var c = Clipboard.GetFileDropList(); fs = new string[c.Count]; c.CopyTo(fs, 0); hayClip = true; } } catch { }
            if (lb == null)
            {
                string t = tabs.SelectedTab == null ? "Principal" : tabs.SelectedTab.Text; lb = t == "Auxiliar" ? lbAux : t == "Sintonías" ? lbJingle : lbMain;
                if (ac != null && !(ac is ListBox) && !hayClip && portap.Count == 0) return false;
            }
            string destino = NombreLista(lb);
            bool interno = portap.Count > 0 && (!hayClip || (fs.Length == portap.Count(x => File.Exists(x)) && portap.Where(x => File.Exists(x)).SequenceEqual(fs)));
            int pos = lb.SelectedIndex >= 0 ? lb.SelectedIndex : lb.Items.Count;
            if (interno)
            {
                var rutas = new List<string>(portap); int sonandoK = -1;
                if (portapCorte && portapOrigen != null)
                {
                    var ro = RutasDe(portapOrigen); var dO = DeckDeLista(portapOrigen); int quitadosAntes = 0; var borrar = new List<int>();
                    for (int k = 0; k < portapIdx.Count; k++) { int ix = portapIdx[k]; if (ix >= 0 && ix < ro.Count && ro[ix] == portap[k]) borrar.Add(ix); else { int f = ro.IndexOf(portap[k]); if (f >= 0 && !borrar.Contains(f)) borrar.Add(f); } }
                    borrar = borrar.Distinct().OrderBy(x => x).ToList();
                    if (dO != null && dO.Index >= 0 && borrar.Contains(dO.Index)) sonandoK = Math.Max(0, portap.IndexOf(ro[dO.Index]));
                    int idxDeck = dO != null ? dO.Index : -1;
                    foreach (var ix in borrar.OrderByDescending(x => x)) { ro.RemoveAt(ix); if (ix < pos && portapOrigen == lb) quitadosAntes++; if (dO != null && idxDeck > ix) dO.Index--; }
                    if (sonandoK >= 0 && dO != null) { /* el índice se fija al insertar */ }
                    pos -= quitadosAntes; if (pos < 0) pos = 0;
                    if (portapOrigen != lb) { RehacerLista(portapOrigen); GuardarListas(portapOrigen); }
                    portap = new List<string>(); portapIdx = new List<int>();
                    if (sonandoK >= 0 && DeckDeLista(lb) != dO) sonandoK = -1;
                }
                int p2 = InsertarEn(lb, pos, rutas, sonandoK);
                int n = rutas.Count; Aviso(n + (n == 1 ? " archivo movido a " : " archivos movidos a ") + destino + PosTxt(lb, p2, n).Replace("posición", "posición"), true);
                return true;
            }
            if (!hayClip) { if (ac is ListBox) { Aviso("No hay nada que pegar. Copia archivos en el Explorador, o corta pistas con Control X.", true); return true; } return false; }
            var l = SoloAudio(fs).ToList();
            if (l.Count == 0) { Aviso("Lo copiado no tiene archivos de audio. No se agregó nada a " + destino + ".", true); return true; }
            int p3 = InsertarEn(lb, pos, l, -1); int m = l.Count;
            Aviso(m + (m == 1 ? " archivo agregado a " : " archivos agregados a ") + destino + PosTxt(lb, p3, m), true);
            return true;
        }
        void AnadirDeck(Deck d, ListBox lb, IEnumerable<string> fs)
        {
            int n = 0; foreach (var x in fs) { d.Items.Add(x); lb.Items.Add(Path.GetFileName(x)); n++; }
            SaveLists(); Aviso(n + " archivos agregados.", true);
        }
        void AnadirJingles(IEnumerable<string> fs)
        {
            int n = 0; foreach (var x in fs) { cfg.Jingles.Add(x); lbJingle.Items.Add(Path.GetFileName(x)); n++; }
            cfg.Guardar(); Aviso(n + " archivos agregados.", true);
        }
        void AnadirActual()
        {
            var t = tabs.SelectedTab == null ? "Principal" : tabs.SelectedTab.Text;
            using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro, Title = "Añadir archivos a " + t })
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    if (t == "Sintonías") AnadirJingles(dlg.FileNames); else if (t == "Auxiliar") AnadirDeck(eng.Aux, lbAux, dlg.FileNames); else AnadirDeck(eng.Main, lbMain, dlg.FileNames);
                }
        }
        void AgregarA(Deck d, ListBox lb)
        {
            using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro })
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    foreach (var x in dlg.FileNames) d.Items.Add(x);
                    int i = lb.SelectedIndex; lb.Items.Clear(); foreach (var s in d.Items) lb.Items.Add(Path.GetFileName(s)); if (i >= 0 && i < lb.Items.Count) lb.SelectedIndex = i;
                    SaveLists(); Aviso(dlg.FileNames.Length + " archivos agregados.", true);
                }
        }

        // ---------- fila de planificador y botones R, siempre a la vista ----------
        Button[] btnR = new Button[10]; Button btnPlanOn;
        Button[] btnMic = new Button[4], btnLin = new Button[4], btnPis = new Button[10], btnPisN = new Button[10]; Button btnGrabar; Control ctlMicLin, ctlR, ctlCart, ctlPlan; ComboBox cbPag; int pagCart;
        GroupBox Grupo(string t) { return new GroupBox { Text = t, Dock = DockStyle.Fill, AccessibleName = t, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(6), Margin = new Padding(4) }; }
        Button Bt(string t, Action a, int minW = 0) { var b = new Button { Text = t, AccessibleName = t.Replace("&", ""), AutoSize = true, MinimumSize = new Size(minW, 40), Margin = new Padding(3) }; b.Click += (o, e) => a(); return b; }
        TabControl ConstruirPrincipal()
        {
            var tcm = new PestanasTab { Principal = true, Dice = s => Aviso(s, true), Anadir = () => AnadirActual(), Dock = DockStyle.Fill, AccessibleName = "Listas de reproducción", Multiline = true, Padding = new Point(14, 8) };
            Func<string, ListBox, Button[], TabPage> panel = (nombre, lb, bts) =>
            {
                var g = new TabPage(nombre) { AccessibleName = nombre };
                var fl = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, FlowDirection = FlowDirection.LeftToRight, WrapContents = true }; foreach (var b in bts) fl.Controls.Add(b);
                lb.Dock = DockStyle.Fill; g.Controls.Add(lb); g.Controls.Add(fl); return g;
            };
            tcm.TabPages.Add(panel("Principal", lbMain, new[] { Bt("&Añadir archivos...", () => AgregarA(eng.Main, lbMain)), Bt("&Reproducir", () => { if (lbMain.SelectedIndex >= 0 && !(eng.Main.Active && eng.Main.Playing)) eng.Main.PlayIndex(lbMain.SelectedIndex); else eng.Main.PlayOrResume(); CortaSintoniaSiPrincipal(eng.Main); }), Bt("&Detener", () => eng.Main.Stop()), Bt("&Siguiente", () => eng.Main.Next()) }));
            tcm.TabPages.Add(panel("Sintonías", lbJingle, new[] { Bt("&Añadir archivos...", () => { using (var dlg = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (dlg.ShowDialog(this) == DialogResult.OK) { foreach (var x in dlg.FileNames) { cfg.Jingles.Add(x); lbJingle.Items.Add(Path.GetFileName(x)); } cfg.Guardar(); } }), Bt("R&eproducir", () => { if (lbJingle.SelectedIndex >= 0) PlayJingle(lbJingle.SelectedIndex); }), Bt("D&etener", () => eng.Jingle.Stop()) }));
            tcm.TabPages.Add(panel("Auxiliar", lbAux, new[] { Bt("&Añadir archivos...", () => AgregarA(eng.Aux, lbAux)), Bt("Re&producir", () => { if (lbAux.SelectedIndex >= 0 && !(eng.Aux.Active && eng.Aux.Playing)) eng.Aux.PlayIndex(lbAux.SelectedIndex); else eng.Aux.PlayOrResume(); }), Bt("Det&ener", () => eng.Aux.Stop()) }));
            var ml = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, AutoSize = true }; ml.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50)); ml.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            var gm = Grupo("Micrófonos"); var fm = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = true }; gm.Controls.Add(fm);
            var gl = Grupo("Líneas de entrada"); var fln = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = true }; gl.Controls.Add(fln);
            for (int i = 0; i < 4; i++) { int k = i; btnMic[i] = Bt("", () => { micOpens[k].Checked = !micOpens[k].Checked; RefrescarMicLin(); }); fm.Controls.Add(btnMic[i]); btnLin[i] = Bt("", () => { AlternarLinea(k); RefrescarMicLin(); }); fln.Controls.Add(btnLin[i]); }
            ml.Controls.Add(gm, 0, 0); ml.Controls.Add(gl, 1, 0); ml.Dock = DockStyle.Top; ctlMicLin = ml;
            // R1 a R10
            var fr = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = true, AccessibleName = "Botones R1 a R10" };
            for (int i = 0; i < 10; i++) { int k = i; var b = new Button { AutoSize = true, MinimumSize = new Size(70, 40), Margin = new Padding(3) }; b.Click += (o, e) => EjecutarR(k); b.KeyDown += (o, e) => { if (e.KeyCode == Keys.F2) { EditarR(k); e.SuppressKeyPress = true; } }; btnR[i] = b; fr.Controls.Add(b); }
            fr.Dock = DockStyle.Top; ctlR = fr;
            // cartuchera de pisadores
            var gc = Grupo("Cartuchera de pisadores"); var tc = new TableLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, ColumnCount = 1 }; gc.Controls.Add(tc);
            var c1 = new FlowLayoutPanel { AutoSize = true, WrapContents = true }; c1.Controls.Add(new Label { Text = "&Página", AutoSize = true, Margin = new Padding(3, 12, 3, 3) });
            cbPag = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Página de la cartuchera", Margin = new Padding(3, 8, 3, 3) }; for (int i = 0; i < 8; i++) cbPag.Items.Add((i + 1) + " - " + (G("pisPag" + i, "").Length > 0 ? G("pisPag" + i, "") : "Página " + (i + 1))); cbPag.SelectedIndex = 0; cbPag.SelectedIndexChanged += (o, e) => { pagCart = cbPag.SelectedIndex; RefrescarCart(); Aviso("Página " + (pagCart + 1), true); }; c1.Controls.Add(cbPag);
            for (int i = 0; i < 10; i++) { int k = i; btnPis[i] = Bt(((i + 1) % 10).ToString(), () => PisPlay(pagCart, k), 50); c1.Controls.Add(btnPis[i]); }
            c1.Controls.Add(new Label { Text = "Volu&men de pisadores", AutoSize = true, Margin = new Padding(3, 12, 3, 3) });
            pisVolG = N("Volumen general de los pisadores, de 0 a 150, 100 es normal", 0, 150, Math.Max(0, Math.Min(150, GI("pisVolGen", 100)))); pisVolG.ValueChanged += (o, e) => { S("pisVolGen", ((int)pisVolG.Value).ToString()); }; c1.Controls.Add(pisVolG);
            c1.Controls.Add(Bt("&Detener pisador", () => { eng.Overlay.Stop(); Aviso("Pisador detenido.", true); })); c1.Controls.Add(Bt("&Editar pisadores", OpenPisadores)); tc.Controls.Add(c1);
            var c2 = new TableLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, ColumnCount = 5 }; for (int i = 0; i < 5; i++) c2.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 20));
            for (int i = 0; i < 10; i++) { int k = i; btnPisN[i] = Bt("", () => PisPlay(pagCart, k)); btnPisN[i].Dock = DockStyle.Fill; btnPisN[i].AutoSize = false; btnPisN[i].Height = 44; c2.Controls.Add(btnPisN[i], i % 5, i / 5); }
            tc.Controls.Add(c2); gc.Dock = DockStyle.Top; ctlCart = gc;
            // planificador
            var gp = Grupo("Planificador de eventos"); var fp = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = true }; gp.Controls.Add(fp);
            fp.Controls.Add(Bt("Reproducir eventos &pendientes", EventosPendientes)); btnPlanOn = Bt("Desactivar planificador", AlternarPlanificador); fp.Controls.Add(btnPlanOn);
            gp.Dock = DockStyle.None; gp.AutoSize = true; ctlPlan = gp;
            btnGrabar = Bt("&Grabar", AlternarGrabacion); btnGrabar.Dock = DockStyle.Top; btnGrabar.AutoSize = false; btnGrabar.Height = 56;
            RefrescarR(); RefrescarPlanBtn(); RefrescarMicLin(); RefrescarCart();
            SoltarEn(lbMain, f => AnadirDeck(eng.Main, lbMain, f)); SoltarEn(lbAux, f => AnadirDeck(eng.Aux, lbAux, f)); SoltarEn(lbJingle, AnadirJingles);
            return tcm;
        }
        void AlternarLinea(int k)
        {
            if (k < 0 || k > 3) { Aviso("La línea " + (k + 1) + " no tiene entrada. Añade una en Entradas remotas.", true); return; }
            bool abrir = !linAbierta[k];
            if (abrir && G("linDev" + (k + 1), "").Length == 0) { Aviso("La línea " + (k + 1) + " no tiene dispositivo elegido. Elígelo en Configuración, Entradas, Líneas de Entrada.", true); return; }
            linAbierta[k] = abrir;
            AplicarLineas();
            if (abrir) VozTrasCambio(true); else if (!eng.MicAnyOpen && !LineaAbierta()) VozTrasCambio(false);
            RefreshSrcList(); RefrescarMicLin();
            Aviso("Línea " + (k + 1) + (abrir ? " al aire." : " cerrada."), true);
        }
        void RefrescarMicLin()
        {
            if (btnMic[0] == null) return;
            for (int i = 0; i < 4; i++)
            {
                bool mo = eng.Mics[i].Open && eng.Mics[i].Running; string tm = "Micrófono " + (i + 1) + " - " + (mo ? "Al aire" : "Inactivo"); if (btnMic[i].Text != tm) { btnMic[i].Text = tm; btnMic[i].AccessibleName = tm; }
                var fs = eng.Sources.Fuentes; bool lo = i < fs.Length && fs[i].Abierta; string tl = "Línea " + (i + 1) + " - " + (lo ? "Al aire" : "Inactivo"); if (btnLin[i].Text != tl) { btnLin[i].Text = tl; btnLin[i].AccessibleName = tl; }
            }
            if (btnGrabar != null) { string g = eng.Rec.Running ? "Detener grabación" : "Grabar"; if (btnGrabar.Text != g) { btnGrabar.Text = g; btnGrabar.AccessibleName = g; } }
        }
        void RefrescarCart()
        {
            if (btnPisN[0] == null) return;
            for (int i = 0; i < 10; i++) { int ix = pagCart * 10 + i; string n = PisNombre(ix), f = PisArchivo(ix); string tx = ((i + 1) % 10) + " - " + (f.Length == 0 ? "Sin asignar" : (n.Length > 0 ? n : Path.GetFileName(f))); if (btnPisN[i].Text != tx) { btnPisN[i].Text = tx; btnPisN[i].AccessibleName = "Pisador " + tx; } }
            if (cbPag != null) for (int i = 0; i < 8; i++) { string nm = (i + 1) + " - " + (G("pisPag" + i, "").Length > 0 ? G("pisPag" + i, "") : "Página " + (i + 1)); if ((string)cbPag.Items[i] != nm) cbPag.Items[i] = nm; }
        }
        bool PlanActivo() { return G("planOn", "1") == "1"; }
        bool LineaAbierta() { foreach (var f in eng.Sources.Fuentes) if (f is EntradaRemota && f.Abierta) return true; return false; }
        // El atenuador por voz se activa solo al abrir un micrófono o una línea y se apaga al cerrar el último.
        void VozTrasCambio(bool abierta) { if (abierta) voiceChk.Checked = true; else if (!eng.MicAnyOpen && !LineaAbierta()) voiceChk.Checked = false; }
        void RefrescarPlanBtn() { if (btnPlanOn != null) { btnPlanOn.Text = PlanActivo() ? "Desactivar planificador" : "Activar planificador"; btnPlanOn.AccessibleName = btnPlanOn.Text; } }
        void AlternarPlanificador()
        {
            bool on = !PlanActivo(); S("planOn", on ? "1" : "0"); if (on) plan.Iniciar(); else plan.Detener(); RefrescarPlanBtn();
            Aviso(on ? "Eventos activados." : "Eventos desactivados. No sonarán hasta activarlos.", true);
        }
        readonly HashSet<string> disparados = new HashSet<string>();
        static string ClaveDisp(ReglaProgramacion r) { return DateTime.Now.ToString("yyyyMMdd") + "|" + r.Hora + "|" + r.Tipo + "|" + r.Archivo; }
        void EventosPendientes()
        {
            int dow = ((int)DateTime.Now.DayOfWeek + 6) % 7; var ahora = DateTime.Now.TimeOfDay;
            var pend = plan.Reglas.Where(r => r.Habilitada && ((r.Dias == 0 ? 127 : r.Dias) & (1 << dow)) != 0).Where(r => { TimeSpan t; return TimeSpan.TryParse(r.Hora, out t) && t < ahora; }).Where(r => !disparados.Contains(ClaveDisp(r))).OrderBy(r => r.Hora).ToList();
            if (pend.Count == 0) { Aviso("No hay eventos pendientes de hoy.", true); return; }
            Aviso("Hay " + pend.Count + " eventos de hoy que no han sonado. Responde Sí o No.", true);
            if (MessageBox.Show(this, "Hay " + pend.Count + " eventos de hoy cuya hora ya pasó y no han sonado. ¿Reproducirlos ahora?", "Eventos pendientes", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            foreach (var r in pend) { var fl = (Planificador.NormalizarTipo(r.Tipo) == "Bloque" || Planificador.NormalizarTipo(r.Tipo) == "Inmediato") ? new List<string>(r.Archivos ?? new List<string>()) : new List<string> { r.Archivo }; FireRule(r, fl); }
        }

        // ---------- botones R1 a R10: cada uno hace una acción que eliges ----------
        static readonly string[] AccionesR = { "Sin asignar", "Reproducir un archivo", "Reproducir un archivo como pisador", "Reproducir Principal", "Detener Principal", "Siguiente en Principal", "Reproducir Auxiliar", "Detener Auxiliar", "Detener pisador y jingles", "Abrir o cerrar micrófono 1", "Abrir o cerrar micrófono 2", "Abrir o cerrar micrófono 3", "Abrir o cerrar micrófono 4", "Decir la hora" };
        string[] ParteR(int i) { var x = G("r" + i, "").Split('|'); return new[] { x.Length > 0 ? x[0] : "", x.Length > 1 ? x[1] : "", x.Length > 2 ? x[2] : "" }; }
        string NombreR(int i) { var p = ParteR(i); if (p[0].Length == 0 || p[0] == "Sin asignar") return ""; if (p[2].Length > 0) return p[2]; if (p[1].Length > 0) return Path.GetFileNameWithoutExtension(p[1]); return p[0]; }
        void RefrescarR()
        {
            for (int i = 0; i < 10; i++) { string n = NombreR(i); btnR[i].Text = "R" + (i + 1); btnR[i].AccessibleName = "R" + (i + 1) + (n.Length > 0 ? ", " + n : ", sin asignar") + ". Control F" + (i + 1) + " la ejecuta. F2 la edita"; }
        }
        void EjecutarR(int i)
        {
            var p = ParteR(i); string a = p[0];
            if (a.Length == 0 || a == "Sin asignar") { EditarR(i); return; }
            switch (a)
            {
                case "Reproducir un archivo": if (File.Exists(p[1])) { eng.Jingle.Enqueue(p[1]); Aviso("R" + (i + 1) + ": " + NombreR(i), false); } else Aviso("No se encontró el archivo de R" + (i + 1) + ".", true); break;
                case "Reproducir un archivo como pisador": if (File.Exists(p[1])) { eng.Overlay.Stop(); eng.Overlay.Volume = 1f; eng.Overlay.Enqueue(p[1]); Aviso("R" + (i + 1) + ": " + NombreR(i), false); } else Aviso("No se encontró el archivo de R" + (i + 1) + ".", true); break;
                case "Reproducir Principal": eng.Main.PlayOrResume(); break;
                case "Detener Principal": eng.Main.Stop(); break;
                case "Siguiente en Principal": eng.Main.Next(); break;
                case "Reproducir Auxiliar": eng.Aux.PlayOrResume(); break;
                case "Detener Auxiliar": eng.Aux.Stop(); break;
                case "Detener pisador y jingles": eng.Overlay.Stop(); eng.Jingle.Stop(); Aviso("Pisador y jingles detenidos.", true); break;
                case "Decir la hora": SpeakTime(); break;
                default:
                    if (a.StartsWith("Abrir o cerrar micrófono")) { int q = a[a.Length - 1] - '1'; if (q >= 0 && q < 4) { eng.Mics[q].Open = !eng.Mics[q].Open; Aviso("Micrófono " + (q + 1) + (eng.Mics[q].Open ? " al aire." : " cerrado."), true); } }
                    break;
            }
        }
        void EditarR(int i)
        {
            var p = ParteR(i);
            using (var f = Dlg("Asignar R" + (i + 1), 640, 380))
            {
                var ac = new ComboBox { Left = 12, Top = 34, Width = 580, DropDownStyle = ComboBoxStyle.DropDownList, AccessibleName = "Acción de R" + (i + 1) }; ac.Items.AddRange(AccionesR); int ix = Array.IndexOf(AccionesR, p[0]); ac.SelectedIndex = ix < 0 ? 0 : ix;
                var ar = new TextBox { Left = 12, Top = 100, Width = 460, Text = p[1], ReadOnly = true, AccessibleName = "Archivo de audio" }; var ex = new Button { Text = "E&xaminar", Left = 480, Top = 96, Width = 110, Height = 36, AccessibleName = "Examinar" }; ex.Click += (o, e) => { using (var d = new OpenFileDialog { Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) ar.Text = d.FileName; };
                var nm = new TextBox { Left = 12, Top = 166, Width = 580, Text = p[2], AccessibleName = "Nombre del botón, opcional" };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 230, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 164, Top = 230, Width = 140, Height = 40, AccessibleName = "Cancelar" };
                f.Controls.AddRange(new Control[] { new Label { Text = "&Acción", Left = 12, Top = 10, AutoSize = true }, ac, new Label { Text = "Archivo de audio (sólo para las acciones con archivo)", Left = 12, Top = 76, AutoSize = true }, ar, ex, new Label { Text = "&Nombre del botón (opcional)", Left = 12, Top = 142, AutoSize = true }, nm, ok, no });
                f.AcceptButton = ok; f.CancelButton = no; ac.TabIndex = 0; ar.TabIndex = 1; ex.TabIndex = 2; nm.TabIndex = 3; ok.TabIndex = 4; no.TabIndex = 5;
                if (f.ShowDialog(this) != DialogResult.OK) return;
                string a = Convert.ToString(ac.SelectedItem); if (a.Contains("archivo") && ar.Text.Length == 0) { Aviso("Esa acción necesita un archivo.", true); return; }
                S("r" + i, a == "Sin asignar" ? "" : a + "|" + (a.Contains("archivo") ? ar.Text : "") + "|" + nm.Text.Trim().Replace("|", " ")); RefrescarR(); Aviso("R" + (i + 1) + " guardado.", true);
            }
        }
        void BotonesRDlg()
        {
            using (var f = Dlg("Botones R", 640, 460))
            {
                var lb = new ListBox { Dock = DockStyle.Top, Height = 300, IntegralHeight = false, AccessibleName = "Botones R. Intro o F2 edita, Suprimir deja sin asignar" };
                Action fill = () => { int s = lb.SelectedIndex; lb.Items.Clear(); for (int i = 0; i < 10; i++) { var p = ParteR(i); lb.Items.Add("R" + (i + 1) + ": " + (p[0].Length == 0 ? "sin asignar" : p[0] + (NombreR(i) != p[0] ? ", " + NombreR(i) : "")) + ". Control F" + (i + 1)); } lb.SelectedIndex = Math.Max(0, s); };
                lb.KeyDown += (o, e) => { if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.F2) { EditarR(lb.SelectedIndex); fill(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Delete && lb.SelectedIndex >= 0) { S("r" + lb.SelectedIndex, ""); RefrescarR(); fill(); e.SuppressKeyPress = true; } };
                var r = Row(); r.Dock = DockStyle.Top; r.Controls.Add(B("&Editar", (o, e) => { if (lb.SelectedIndex >= 0) { EditarR(lb.SelectedIndex); fill(); } })); r.Controls.Add(B("&Dejar sin asignar", (o, e) => { if (lb.SelectedIndex >= 0) { S("r" + lb.SelectedIndex, ""); RefrescarR(); fill(); } })); var c = B("&Cerrar", (o, e) => f.Close()); r.Controls.Add(c); f.CancelButton = c;
                f.Controls.Add(r); f.Controls.Add(lb); fill(); f.Shown += (o, e) => lb.Focus(); f.ShowDialog(this);
            }
        }

        // ---------- líneas de la lista con hora estimada y tipo de pista ----------
        readonly Dictionary<string, double> durCache = new Dictionary<string, double>(); readonly object durLk = new object(); bool durBusy;
        double Dur(string path)
        {
            lock (durLk) { double d; if (durCache.TryGetValue(path, out d)) return d; }
            return -1;
        }
        void CargarDurs(IEnumerable<string> paths)
        {
            if (durBusy) return; var falta = paths.Where(p => Dur(p) < 0).Take(40).ToList(); if (falta.Count == 0) return; durBusy = true;
            System.Threading.ThreadPool.QueueUserWorkItem(_ => { foreach (var p in falta) { double d = 0; try { using (var r = new NAudio.Wave.AudioFileReader(p)) d = r.TotalTime.TotalSeconds; } catch { } lock (durLk) durCache[p] = d; } durBusy = false; });
        }
        static string Mmss(double s) { int t = (int)Math.Round(s); return (t / 60).ToString("00") + ":" + (t % 60).ToString("00"); }
        void RefrescarLineas(Deck d, ListBox lb)
        {
            if (lb == null || lb.IsDisposed) return; var items = d.Items.ToArray(); if (items.Length != lb.Items.Count) return;
            CargarDurs(items);
            double acum = 0; var ahora = DateTime.Now; int cur = d.Active ? d.Index : -1;
            if (cur >= 0 && cur < items.Length) acum = Math.Max(0, d.Length - d.Position);
            for (int i = 0; i < items.Length; i++)
            {
                double du = Dur(items[i]); string hora, tipo = du < 0 ? "Pista" : (du <= 30 ? "Jingle" : "Música");
                if (cur >= 0 && i == cur) hora = "Sonando";
                else if (cur >= 0 && i < cur) hora = "Ya sonó";
                else if (cur < 0) hora = "Detenido"; // sin nada en marcha la hora estimada sería el reloj andando y NVDA repetiría la línea cada segundo
                else { hora = "Hora: " + ahora.AddSeconds(acum).ToString("HH:mm:ss"); if (du >= 0) acum += du; }
                string tx = Path.GetFileName(items[i]) + " | " + (du < 0 ? "--:--" : Mmss(du)) + " | " + hora + " | Tipo de pista: " + tipo;
                if (!(lb.Items[i] as string == tx)) { bool sel = lb.GetSelected(i); lb.BeginUpdate(); lb.Items[i] = tx; if (sel && !lb.GetSelected(i)) lb.SetSelected(i, true); lb.EndUpdate(); }
            }
        }
        System.Windows.Forms.Timer lineasT;
        void IniciarLineas() { lineasT = new System.Windows.Forms.Timer { Interval = 1000 }; lineasT.Tick += (o, e) => { try { RefrescarLineas(eng.Main, lbMain); RefrescarLineas(eng.Aux, lbAux); RefrescarMicLin(); } catch { } }; lineasT.Start(); }
    }

    // Pestañas que cambian con Tab y Mayúsculas más Tab; las flechas no cambian de pestaña.
    class PestanasTab : TabControl
    {
        public bool Principal; public Action<string> Dice; public Action Anadir;
        void Ir(int d)
        {
            int n = TabPages.Count; if (n < 2) return; SelectedIndex = (SelectedIndex + d + n) % n;
            if (Dice != null) Dice("Pestaña " + SelectedTab.Text);
            if (Principal) { foreach (Control c in SelectedTab.Controls) if (c is ListBox) { c.Focus(); break; } }
        }
        public static Action<string> DiceGlobal;
        static string Ini(string t)
        {
            t = (t ?? "").Replace("&", "").Trim(); if (t.Length == 0) return "";
            string d = t.Substring(0, 1).Normalize(System.Text.NormalizationForm.FormD); return d.Substring(0, 1).ToUpperInvariant();
        }
        // Una letra salta a la siguiente pestaña cuyo nombre empieza por ella y la anuncia.
        bool Saltar(char c)
        {
            int n = TabPages.Count; if (n < 2) return false; string L = c.ToString().ToUpperInvariant();
            for (int i = 1; i <= n; i++)
            {
                int j = (SelectedIndex + i) % n;
                if (Ini(TabPages[j].Text) == L)
                {
                    SelectedIndex = j; var d = Dice ?? DiceGlobal; if (d != null) d("Pestaña " + SelectedTab.Text);
                    if (Principal) { foreach (Control x in SelectedTab.Controls) if (x is ListBox) { break; } }
                    return true;
                }
            }
            return false;
        }
        bool EnLista() { var f = FindForm(); return Principal && f != null && f.ActiveControl is ListBox && SelectedTab != null && SelectedTab.Contains(f.ActiveControl); }
        protected override bool ProcessCmdKey(ref Message msg, Keys k)
        {
            if (Focused && (k & Keys.Modifiers) == 0 && k >= Keys.A && k <= Keys.Z && Saltar((char)k)) return true;
            if (!Principal) return base.ProcessCmdKey(ref msg, k);
            bool aqui = Focused || EnLista();
            if (aqui)
            {
                if (k == Keys.Tab) { Ir(1); return true; }
                if (k == (Keys.Shift | Keys.Tab)) { Ir(-1); return true; }
            }
            if (Principal && k == Keys.O && Anadir != null && (Focused || EnLista())) { Anadir(); return true; }
            if (Focused)
            {
                if (k == Keys.Left || k == Keys.Right || k == Keys.Up || (k == Keys.Home) || (k == Keys.End)) return true;
                if (k == Keys.Down || k == Keys.Return) { var c = SelectedTab == null ? null : SelectedTab.GetNextControl(null, true); if (c != null) c.Focus(); return true; }
            }
            if (Principal && k == Keys.F6 && SelectedTab != null)
            {
                foreach (Control c in SelectedTab.Controls) { var b = c.Controls.OfType<Button>().FirstOrDefault(); if (b != null) { b.Focus(); return true; } }
            }
            return base.ProcessCmdKey(ref msg, k);
        }
    }
}
