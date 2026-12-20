using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    partial class MainForm
    {
        List<string> Categorias()
        {
            var l = G("evCats", "General").Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries).Select(x => x.Trim()).Where(x => x.Length > 0).Distinct().ToList();
            foreach (var r in plan.Reglas) { string c = string.IsNullOrEmpty(r.Categoria) ? "General" : r.Categoria; if (!l.Contains(c)) l.Add(c); }
            if (l.Count == 0) l.Add("General"); return l;
        }
        static string CatDe(ReglaProgramacion r) { return string.IsNullOrEmpty(r.Categoria) ? "General" : r.Categoria; }
        static ReglaProgramacion Clonar(ReglaProgramacion r) { return new ReglaProgramacion { Hora = r.Hora, Dias = r.Dias, Tipo = r.Tipo, Archivo = r.Archivo, Prioridad = r.Prioridad, Exacta = r.Exacta, DuracionMin = r.DuracionMin, Habilitada = r.Habilitada, Categoria = r.Categoria, Archivos = new List<string>(r.Archivos ?? new List<string>()) }; }

        string NombreDlg(IWin32Window owner, string titulo, string actual)
        {
            using (var f = Dlg(titulo, 480, 230))
            {
                var t = new TextBox { Left = 12, Top = 38, Width = 440, Text = actual, AccessibleName = "Nombre de la categoría" };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 90, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 164, Top = 90, Width = 140, Height = 40, AccessibleName = "Cancelar" };
                f.Controls.AddRange(new Control[] { new Label { Text = "&Nombre de la categoría", Left = 12, Top = 12, AutoSize = true }, t, ok, no }); f.AcceptButton = ok; f.CancelButton = no;
                while (f.ShowDialog(owner) == DialogResult.OK) { string n = t.Text.Trim().Replace(";", ""); if (n.Length == 0) { Aviso("Escribe un nombre.", true); continue; } return n; }
                return null;
            }
        }

        bool EventoDlg(IWin32Window owner, string titulo, ReglaProgramacion r)
        {
            using (var f = Dlg(titulo, 700, 720))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                Action<string> lab = t => p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var hb = new CheckBox { Text = "Evento habilitado", AutoSize = true, Checked = r.Hora == null || r.Habilitada, Margin = new Padding(3, 8, 3, 3), AccessibleName = "Evento habilitado" }; p.Controls.Add(hb);
                lab("&Tipo de evento"); var tipo = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300, AccessibleName = "Tipo de evento" }; tipo.Items.AddRange(new object[] { "Cuña", "Jingle", "Identificacion", "Hora", "Auxiliar", "Bloque", "Inmediato", "Retransmisión", "Detener retransmisión" }); string tn0 = Planificador.NormalizarTipo(r.Tipo ?? "Cuña"); int ti = tn0 == "Retransmision" ? tipo.Items.IndexOf("Retransmisión") : tn0 == "DetenerRetransmision" ? tipo.Items.IndexOf("Detener retransmisión") : tipo.Items.IndexOf(tn0); tipo.SelectedIndex = ti < 0 ? 0 : ti; p.Controls.Add(tipo);
                var gr = new Dictionary<string, List<Control>>(); int sc = 0; Action<string> mk = nn => { gr[nn] = p.Controls.Cast<Control>().Skip(sc).ToList(); sc = p.Controls.Count; }; mk("cab");
                TimeSpan t0; if (!TimeSpan.TryParse(r.Hora ?? "09:00", out t0)) t0 = new TimeSpan(9, 0, 0);
                lab("&Hora, de 00 a 23"); var hh = new NumericUpDown { Minimum = 0, Maximum = 23, Value = t0.Hours, Width = 90, AccessibleName = "Hora, de 00 a 23", TextAlign = HorizontalAlignment.Right }; p.Controls.Add(hh);
                lab("&Minuto, de 00 a 59"); var mm = new NumericUpDown { Minimum = 0, Maximum = 59, Value = t0.Minutes, Width = 90, AccessibleName = "Minuto, de 00 a 59", TextAlign = HorizontalAlignment.Right }; p.Controls.Add(mm);
                mk("hm"); lab("Días de la semana"); string[] dn = { "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo" }; var dc = new CheckBox[7]; int d0 = r.Dias == 0 ? 127 : r.Dias;
                for (int i = 0; i < 7; i++) { dc[i] = new CheckBox { Text = dn[i], AutoSize = true, Checked = (d0 & (1 << i)) != 0, AccessibleName = dn[i] }; p.Controls.Add(dc[i]); }
                mk("dias"); lab("Archivos del evento (en un Bloque suenan en este orden; en los demás tipos suena el primero; Hora no necesita archivos)"); var lb = new ListBox { Width = 600, Height = 100, IntegralHeight = false, AccessibleName = "Archivos del evento" };
                var ini = new List<string>(); if (!string.IsNullOrEmpty(r.Archivo)) ini.Add(r.Archivo); foreach (var x in r.Archivos ?? new List<string>()) if (!ini.Contains(x)) ini.Add(x);
                foreach (var x in ini) lb.Items.Add(x); p.Controls.Add(lb);
                var rb = Row();
                rb.Controls.Add(B("&Añadir archivo", (o, e) => { using (var d = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) foreach (var x in d.FileNames) lb.Items.Add(x); Aviso(lb.Items.Count + " archivos en el evento.", true); }));
                rb.Controls.Add(B("Añadir &carpeta", (o, e) => { using (var d = new FolderBrowserDialog()) if (d.ShowDialog(f) == DialogResult.OK) { int n = 0; var ext = new[] { ".mp3", ".wav", ".ogg", ".flac", ".m4a", ".aac", ".wma" }; var fs = Directory.GetFiles(d.SelectedPath).Where(x => ext.Contains(Path.GetExtension(x).ToLowerInvariant())).OrderBy(x => x, StringComparer.OrdinalIgnoreCase); foreach (var x in fs) { lb.Items.Add(x); n++; } Aviso(n + " archivos añadidos de la carpeta.", true); } }));
                rb.Controls.Add(B("&Quitar archivo", (o, e) => { if (lb.SelectedIndex >= 0) { int i = lb.SelectedIndex; lb.Items.RemoveAt(i); if (lb.Items.Count > 0) lb.SelectedIndex = Math.Max(0, i - 1); } }));
                rb.Controls.Add(B("Elegir de las &listas", (o, e) =>
                {
                    var opciones = new List<string>(); var rutas = new List<string>();
                    for (int k = 0; k < 2; k++)
                    {
                        string clave = k == 0 ? "enl" : "promo"; int n = GI(clave + "Cant", 0);
                        for (int i2 = 0; i2 < n; i2++)
                        {
                            var v = G(clave + i2, "").Split('|'); if (v.Length < 2 || v[1].Length == 0) continue;
                            rutas.Add(v[1]); opciones.Add((k == 0 ? "Enlatado: " : "Promo: ") + (v[0].Length > 0 ? v[0] : Path.GetFileName(v[1])));
                        }
                    }
                    if (opciones.Count == 0) { Aviso("No hay programas enlatados ni promos guardados. Se agregan en Configuración, Locuciones.", true); return; }
                    using (var d2 = new Form { Text = "Elegir de las listas", Width = 720, Height = 440, StartPosition = FormStartPosition.CenterParent, AccessibleName = "Elegir de las listas", Font = Font })
                    {
                        var fl2 = Pan(d2);
                        var lb2 = new ListBox { Width = 660, Height = 280, IntegralHeight = false, AccessibleName = "Programas enlatados y promos" }; fl2.Controls.Add(lb2);
                        foreach (var o1 in opciones) lb2.Items.Add(o1);
                        var rb2 = Row();
                        rb2.Controls.Add(B("&Agregar el elegido", (o2, e2) => { if (lb2.SelectedIndex >= 0) { lb.Items.Add(rutas[lb2.SelectedIndex]); d2.DialogResult = DialogResult.OK; d2.Close(); } }));
                        rb2.Controls.Add(B("&Cerrar", (o2, e2) => { d2.DialogResult = DialogResult.Cancel; d2.Close(); }));
                        fl2.Controls.Add(rb2);
                        d2.ShowDialog(f);
                    }
                }));
                mk("arch"); lab("&Dirección de la retransmisión, http o https"); var url = new TextBox { Width = 600, Text = Planificador.NormalizarTipo(r.Tipo ?? "") == "Retransmision" ? (r.Archivo ?? "") : "", AccessibleName = "Dirección de la retransmisión" }; p.Controls.Add(url);
                mk("url"); lab("Du&ración de la retransmisión, en minutos, de 1 a 720"); var dur = new NumericUpDown { Minimum = 1, Maximum = 720, Value = Math.Max(1, Math.Min(720, r.DuracionMin <= 0 ? 60 : r.DuracionMin)), Width = 100, AccessibleName = "Duración de la retransmisión en minutos" }; p.Controls.Add(dur);
                mk("dur");
                mk("pri");
                mk("ex");
                
mk("ex"); var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, AccessibleName = "Cancelar" }; var rw = Row(); rw.Controls.Add(ok); rw.Controls.Add(no); p.Controls.Add(rw); f.AcceptButton = ok; f.CancelButton = no;
                mk("fin");
                Action ajusta = () => { bool rt = Convert.ToString(tipo.SelectedItem) == "Retransmisión"; bool dt = Convert.ToString(tipo.SelectedItem) == "Detener retransmisión"; var orden = rt ? new[] { "url", "cab", "dur", "hm", "dias", "fin" } : dt ? new[] { "cab", "hm", "dias", "fin" } : new[] { "cab", "hm", "dias", "arch", "fin" }; foreach (var kv in gr) foreach (var c in kv.Value) c.Visible = orden.Contains(kv.Key); int ix2 = 0; foreach (var nn in orden) foreach (var c in gr[nn]) p.Controls.SetChildIndex(c, ix2++); };
                tipo.SelectedIndexChanged += (o, e) => ajusta(); ajusta();
                f.Shown += (o, e) => { if (Convert.ToString(tipo.SelectedItem) == "Retransmisión") url.Focus(); else hb.Focus(); };
                while (f.ShowDialog(owner) == DialogResult.OK)
                {
                    TimeSpan ts = new TimeSpan((int)hh.Value, (int)mm.Value, 0);
                    int m = 0; for (int i = 0; i < 7; i++) if (dc[i].Checked) m |= 1 << i; if (m == 0) { Aviso("Marca al menos un día.", true); continue; }
                    var n = new ReglaProgramacion { Hora = ts.ToString(@"hh\:mm"), Dias = m, Tipo = Convert.ToString(tipo.SelectedItem), Archivo = Convert.ToString(tipo.SelectedItem) == "Retransmisión" ? url.Text.Trim() : (lb.Items.Count > 0 ? Convert.ToString(lb.Items[0]) : ""), DuracionMin = (int)dur.Value, Prioridad = 0, Exacta = new[] { "Inmediato", "Hora", "Retransmisión", "Detener retransmisión" }.Contains(Convert.ToString(tipo.SelectedItem)), Habilitada = hb.Checked, Categoria = r.Categoria };
                    if (Planificador.NormalizarTipo(n.Tipo) == "Bloque" || Planificador.NormalizarTipo(n.Tipo) == "Inmediato") foreach (var x in lb.Items) n.Archivos.Add(Convert.ToString(x));
                    var prob = Planificador.Validar(n); if (prob.Count > 0) { Aviso(string.Join(" ", prob.ToArray()), true); continue; }
                    r.Hora = n.Hora; r.Dias = n.Dias; r.Tipo = n.Tipo; r.Archivo = n.Archivo; r.Prioridad = n.Prioridad; r.Exacta = n.Exacta; r.DuracionMin = n.DuracionMin; r.Habilitada = n.Habilitada; r.Archivos = n.Archivos; return true;
                }
                return false;
            }
        }

        static string Proxima(ReglaProgramacion r)
        {
            TimeSpan ts; if (!TimeSpan.TryParse(r.Hora, out ts)) return "sin fecha"; int m = r.Dias == 0 ? 127 : r.Dias; var now = DateTime.Now;
            for (int d = 0; d < 8; d++) { var t = now.Date.AddDays(d) + ts; int dow = ((int)t.DayOfWeek + 6) % 7; if (t > now && (m & (1 << dow)) != 0) return d == 0 ? "hoy a las " + r.Hora : d == 1 ? "mañana a las " + r.Hora : t.ToString("dddd d", new System.Globalization.CultureInfo("es-ES")) + " a las " + r.Hora; }
            return "sin fecha";
        }
        /// <summary>Arma el planificador como panel, para usarlo en su ventana o dentro de Ajustes.</summary>
        FlowLayoutPanel PanelPlanificador(Form f, bool conCerrar)
        {
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) };
                p.Controls.Add(new Label { Text = "&Categoría", AutoSize = true });
                var cb = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 500, AccessibleName = "Categoría" }; p.Controls.Add(cb);
                var lb = new ListBox { Width = 800, Height = 240, IntegralHeight = false, SelectionMode = SelectionMode.MultiExtended, AccessibleName = "Eventos de la categoría. Insertar añade, F2 modifica, Suprimir suprime, Intro dispara ahora, Espacio activa o desactiva" };
                var vis = new List<ReglaProgramacion>();
                Func<string> cat = () => cb.SelectedItem as string ?? "General";
                Action<string> cargarCats = sel => { var l = Categorias(); S("evCats", string.Join(";", l)); cb.Items.Clear(); foreach (var c in l) cb.Items.Add(c); int i = sel == null ? -1 : l.IndexOf(sel); cb.SelectedIndex = i >= 0 ? i : 0; };
                Action<ReglaProgramacion> refr = null;
                refr = pick =>
                {
                    var keep = lb.SelectedIndices.Cast<int>().Select(i => i < vis.Count ? vis[i] : null).ToList(); if (pick != null) { keep.Clear(); keep.Add(pick); }
                    vis.Clear(); vis.AddRange(plan.Reglas.Where(r => CatDe(r) == cat()).OrderBy(r => r.Hora)); lb.Items.Clear();
                    foreach (var r in vis) lb.Items.Add(r.Hora + ", " + Planificador.Describir(r) + (r.Habilitada ? ". Próxima: " + Proxima(r) : ". Desactivado"));
                    for (int i = 0; i < vis.Count; i++) if (keep.Contains(vis[i])) lb.SetSelected(i, true); if (lb.SelectedIndices.Count == 0 && lb.Items.Count > 0) lb.SelectedIndex = 0;
                };
                cb.SelectedIndexChanged += (o, e) => refr(null);
                Func<List<ReglaProgramacion>> sels = () => lb.SelectedIndices.Cast<int>().Where(i => i < vis.Count).Select(i => vis[i]).ToList();
                Action addCat = () => { var n = NombreDlg(f, "Añadir categoría", ""); if (n == null) return; if (Categorias().Contains(n)) { Aviso("Ya existe esa categoría.", true); return; } var l = Categorias(); l.Add(n); S("evCats", string.Join(";", l)); cargarCats(n); Aviso("Categoría añadida.", true); };
                Action edCat = () => { string c = cat(); var n = NombreDlg(f, "Editar categoría", c); if (n == null || n == c) return; if (Categorias().Contains(n)) { Aviso("Ya existe esa categoría.", true); return; } foreach (var r in plan.Reglas) if (CatDe(r) == c) r.Categoria = n; var l = Categorias(); l = l.Select(x => x == c ? n : x).ToList(); S("evCats", string.Join(";", l)); SavePlan(); cargarCats(n); Aviso("Categoría renombrada.", true); };
                Action delCat = () => { string c = cat(); int n = plan.Reglas.Count(r => CatDe(r) == c); if (Categorias().Count <= 1) { Aviso("Tiene que quedar al menos una categoría.", true); return; } if (MessageBox.Show(f, "¿Eliminar la categoría " + c + (n > 0 ? " y sus " + n + " eventos?" : "?"), "Eliminar categoría", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return; foreach (var r in plan.Reglas.Where(r => CatDe(r) == c).ToList()) plan.Quitar(r); var l = Categorias().Where(x => x != c).ToList(); S("evCats", string.Join(";", l)); SavePlan(); ReloadRules(); cargarCats(null); Aviso("Categoría eliminada.", true); };
                var rc = Row(); rc.Controls.Add(B("Añadir categoría", (o, e) => addCat())); rc.Controls.Add(B("Modificar categoría", (o, e) => edCat())); rc.Controls.Add(B("Suprimir categoría", (o, e) => delCat())); p.Controls.Add(rc);
                p.Controls.Add(new Label { Text = "Eventos de la categoría, con su próxima ejecución", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); p.Controls.Add(lb);
                Action add = () => { var r = new ReglaProgramacion { Categoria = cat() == "General" ? "" : cat() }; if (EventoDlg(f, "Añadir evento", r)) { try { plan.Agregar(r); SavePlan(); ReloadRules(); refr(r); Aviso("Evento añadido.", true); } catch (Exception ex) { Aviso("No se pudo añadir: " + ex.Message, true); } } };
                Action edit = () => { var s = sels(); if (s.Count != 1) { Aviso("Elige un solo evento para editarlo.", true); return; } var viejo = s[0]; var copia = Clonar(viejo); if (EventoDlg(f, "Editar evento", copia)) { try { plan.Agregar(copia); plan.Quitar(viejo); SavePlan(); ReloadRules(); refr(copia); Aviso("Evento guardado.", true); } catch (Exception ex) { Aviso("No se pudo guardar: " + ex.Message, true); } } };
                Action ahora = () => { var s = sels(); if (s.Count == 0) { Aviso("Elige un evento.", true); return; } foreach (var r in s) { var fl = (Planificador.NormalizarTipo(r.Tipo) == "Bloque" || Planificador.NormalizarTipo(r.Tipo) == "Inmediato") ? new List<string>(r.Archivos ?? new List<string>()) : new List<string> { r.Archivo }; FireRule(r, fl); } Aviso(s.Count == 1 ? "Evento ejecutado." : s.Count + " eventos ejecutados.", true); };
                Action del = () => { var s = sels(); if (s.Count == 0) return; if (MessageBox.Show(f, s.Count == 1 ? "¿Eliminar el evento elegido?" : "¿Eliminar los " + s.Count + " eventos elegidos?", "Eliminar evento", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return; int ix = lb.SelectedIndex; foreach (var r in s) plan.Quitar(r); SavePlan(); ReloadRules(); refr(null); if (lb.Items.Count > 0) { lb.ClearSelected(); lb.SelectedIndex = Math.Min(ix, lb.Items.Count - 1); } Aviso("Eventos eliminados.", true); };
                Action alt = () => { var s0 = sels(); if (s0.Count == 0) return; foreach (var r in s0) r.Habilitada = !r.Habilitada; SavePlan(); ReloadRules(); refr(null); Aviso(s0[0].Habilitada ? "Evento activado." : "Evento desactivado.", true); };
                lb.KeyDown += (o, e) =>
                {
                    if (e.KeyCode == Keys.Space) { alt(); e.SuppressKeyPress = true; e.Handled = true; return; } 
                    if (e.KeyCode == Keys.Insert) add(); else if (e.KeyCode == Keys.F2) edit(); else if (e.KeyCode == Keys.Delete) del(); else if (e.KeyCode == Keys.Enter) ahora();
                    else return;
                    e.SuppressKeyPress = true; e.Handled = true;
                };
                var r1 = Row(); r1.Controls.Add(B("&Añadir evento", (o, e) => add())); r1.Controls.Add(B("&Modificar evento", (o, e) => edit())); r1.Controls.Add(B("&Disparar ahora", (o, e) => ahora())); r1.Controls.Add(B("&Suprimir evento", (o, e) => del())); p.Controls.Add(r1);
                var r2 = Row(); r2.Controls.Add(B("Activar o desactivar", (o, e) => alt())); p.Controls.Add(r2);
                // Exportar e importar la parrilla completa, como los encoders: archivo JSON, confirmación antes de reemplazar y aviso de cuántos entraron.
                Action exportar = () =>
                {
                    int n = plan.Reglas.Length;
                    if (n == 0) { Aviso("No hay eventos para exportar.", true); return; }
                    using (var d = new SaveFileDialog { Title = "Exportar la parrilla de eventos a un archivo", Filter = "Parrilla de eventos (*.json)|*.json", FileName = "parrilla-ol-producciones.json" })
                    {
                        if (d.ShowDialog(f) != DialogResult.OK) return;
                        try { File.WriteAllText(d.FileName, plan.ToJson(), new UTF8Encoding(false)); Aviso("Parrilla exportada: " + n + (n == 1 ? " evento." : " eventos."), true); }
                        catch (Exception ex) { Aviso("No se pudo exportar: " + ex.Message, true); }
                    }
                };
                Action importar = () =>
                {
                    using (var d = new OpenFileDialog { Title = "Importar la parrilla de eventos desde un archivo", Filter = "Parrilla de eventos (*.json)|*.json|Todos los archivos (*.*)|*.*" })
                    {
                        if (d.ShowDialog(f) != DialogResult.OK) return;
                        string texto;
                        try { texto = File.ReadAllText(d.FileName, Encoding.UTF8); }
                        catch (Exception ex) { Aviso("No se pudo leer el archivo: " + ex.Message, true); return; }
                        // Se prueba primero en un planificador aparte, para no tocar la parrilla si el archivo tiene errores.
                        var prueba = new Planificador();
                        var problemas = prueba.CargarJson(texto);
                        if (problemas.Count > 0) { Aviso("El archivo tiene problemas y no se importó nada: " + string.Join(" ", problemas.ToArray()), true); return; }
                        int nuevos = prueba.Reglas.Length;
                        if (nuevos == 0) { Aviso("El archivo no tiene eventos. No se cambió nada.", true); return; }
                        int actuales = plan.Reglas.Length;
                        if (MessageBox.Show(f, "¿Reemplazar los " + actuales + (actuales == 1 ? " evento actual" : " eventos actuales") + " por los " + nuevos + " del archivo?", "Importar parrilla de eventos", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                        var sobrantes = plan.CargarJson(texto);
                        SavePlan(); ReloadRules(); cargarCats(cat()); refr(null);
                        Aviso("Parrilla importada: " + nuevos + (nuevos == 1 ? " evento." : " eventos.") + (sobrantes.Count > 0 ? " Se saltaron " + sobrantes.Count + " con problemas." : ""), true);
                    }
                };
                var r3 = Row(); r3.Controls.Add(B("E&xportar a un archivo", (o, e) => exportar())); r3.Controls.Add(B("&Importar desde un archivo", (o, e) => importar())); p.Controls.Add(r3);
                if (ctlPlan != null) { ctlPlan.Parent?.Controls.Remove(ctlPlan); p.Controls.Add(ctlPlan); RefrescarPlanBtn(); }
                Label lop = null; if (ctlPlanOpc != null) { lop = new Label { Text = "Opciones del planificador: hora e identificación", AutoSize = true, Margin = new Padding(3, 12, 3, 2) }; p.Controls.Add(lop); ctlPlanOpc.Parent?.Controls.Remove(ctlPlanOpc); p.Controls.Add(ctlPlanOpc); }
                if (conCerrar) { var cer = B("&Cerrar", (o, e) => f.Close()); p.Controls.Add(cer); f.CancelButton = cer; }
                cargarCats(null);
                f.Shown += (o, e) => { if (lb.Items.Count > 0) lb.Focus(); else cb.Focus(); };
                return p;
            }
        }
        void PlanificadorDlg()
        {
            using (var f = Dlg("Planificador de eventos", 860, 640))
            {
                var p = PanelPlanificador(f, true);
                f.Controls.Add(p);
                f.ShowDialog(this);
                if (ctlPlan != null) p.Controls.Remove(ctlPlan);
                if (ctlPlanOpc != null) p.Controls.Remove(ctlPlanOpc);
            }
        }
    }
}
