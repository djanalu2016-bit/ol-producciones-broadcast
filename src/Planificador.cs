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
        List<ReglaProgramacion> evPortapapeles = new List<ReglaProgramacion>();
        List<string> Categorias()
        {
            var l = G("evCats", "General").Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries).Select(x => x.Trim()).Where(x => x.Length > 0).Distinct().ToList();
            foreach (var r in plan.Reglas) { string c = string.IsNullOrEmpty(r.Categoria) ? "General" : r.Categoria; if (!l.Contains(c)) l.Add(c); }
            if (l.Count == 0) l.Add("General"); return l;
        }
        static string CatDe(ReglaProgramacion r) { return string.IsNullOrEmpty(r.Categoria) ? "General" : r.Categoria; }
        static ReglaProgramacion Clonar(ReglaProgramacion r) { return new ReglaProgramacion { Hora = r.Hora, Dias = r.Dias, Tipo = r.Tipo, Archivo = r.Archivo, Prioridad = r.Prioridad, Exacta = r.Exacta, Habilitada = r.Habilitada, Categoria = r.Categoria, Archivos = new List<string>(r.Archivos ?? new List<string>()) }; }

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
                lab("&Hora del evento, formato 24 horas, por ejemplo 09:30"); var hora = new TextBox { Width = 120, Text = r.Hora ?? "09:00", AccessibleName = "Hora del evento, formato HH:mm" }; p.Controls.Add(hora);
                lab("Días de la semana"); string[] dn = { "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo" }; var dc = new CheckBox[7]; int d0 = r.Dias == 0 ? 127 : r.Dias;
                for (int i = 0; i < 7; i++) { dc[i] = new CheckBox { Text = dn[i], AutoSize = true, Checked = (d0 & (1 << i)) != 0, AccessibleName = dn[i] }; p.Controls.Add(dc[i]); }
                lab("&Tipo de evento"); var tipo = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300, AccessibleName = "Tipo de evento" }; tipo.Items.AddRange(new object[] { "Cuña", "Jingle", "Identificacion", "Hora", "Auxiliar", "Bloque" }); int ti = tipo.Items.IndexOf(Planificador.NormalizarTipo(r.Tipo ?? "Cuña")); tipo.SelectedIndex = ti < 0 ? 0 : ti; p.Controls.Add(tipo);
                lab("Archivo de audio (no hace falta para Hora ni Bloque)"); var fr = Row(); var arch = new TextBox { Width = 460, Text = r.Archivo ?? "", AccessibleName = "Archivo del evento" }; fr.Controls.Add(arch);
                fr.Controls.Add(B("E&xaminar", (o, e) => { using (var d = new OpenFileDialog { Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) arch.Text = d.FileName; })); p.Controls.Add(fr);
                lab("Archivos del bloque, en orden (sólo para Bloque)"); var lb = new ListBox { Width = 600, Height = 90, IntegralHeight = false, AccessibleName = "Archivos del bloque" }; foreach (var x in r.Archivos ?? new List<string>()) lb.Items.Add(x); p.Controls.Add(lb);
                var rb = Row(); rb.Controls.Add(B("Agregar archivo al &bloque", (o, e) => { using (var d = new OpenFileDialog { Multiselect = true, Filter = Filtro }) if (d.ShowDialog(f) == DialogResult.OK) foreach (var x in d.FileNames) lb.Items.Add(x); })); rb.Controls.Add(B("Quitar archivo del blo&que", (o, e) => { if (lb.SelectedIndex >= 0) lb.Items.RemoveAt(lb.SelectedIndex); })); p.Controls.Add(rb);
                lab("&Prioridad, de 0 a 100 (más alto suena primero)"); var pri = new NumericUpDown { Minimum = 0, Maximum = 100, Value = Math.Max(0, Math.Min(100, r.Prioridad)), Width = 100, AccessibleName = "Prioridad" }; p.Controls.Add(pri);
                var ex = new CheckBox { Text = "Exacto: suena justo a la hora, sin esperar", AutoSize = true, Checked = r.Exacta || r.Hora == null, Margin = new Padding(3, 8, 3, 3), AccessibleName = "Exacto" }; p.Controls.Add(ex);
                var hb = new CheckBox { Text = "Evento habilitado", AutoSize = true, Checked = r.Habilitada, AccessibleName = "Evento habilitado" }; p.Controls.Add(hb);
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, AccessibleName = "Cancelar" }; var rw = Row(); rw.Controls.Add(ok); rw.Controls.Add(no); p.Controls.Add(rw); f.AcceptButton = ok; f.CancelButton = no;
                f.Shown += (o, e) => hora.Focus();
                while (f.ShowDialog(owner) == DialogResult.OK)
                {
                    TimeSpan ts; if (!TimeSpan.TryParse(hora.Text.Trim(), out ts) || ts.TotalHours >= 24) { Aviso("La hora no es válida. Escríbela así: 09:30.", true); continue; }
                    int m = 0; for (int i = 0; i < 7; i++) if (dc[i].Checked) m |= 1 << i; if (m == 0) { Aviso("Marca al menos un día.", true); continue; }
                    var n = new ReglaProgramacion { Hora = ts.ToString(@"hh\:mm"), Dias = m, Tipo = Convert.ToString(tipo.SelectedItem), Archivo = arch.Text.Trim(), Prioridad = (int)pri.Value, Exacta = ex.Checked, Habilitada = hb.Checked, Categoria = r.Categoria };
                    foreach (var x in lb.Items) n.Archivos.Add(Convert.ToString(x));
                    var prob = Planificador.Validar(n); if (prob.Count > 0) { Aviso(string.Join(" ", prob.ToArray()), true); continue; }
                    r.Hora = n.Hora; r.Dias = n.Dias; r.Tipo = n.Tipo; r.Archivo = n.Archivo; r.Prioridad = n.Prioridad; r.Exacta = n.Exacta; r.Habilitada = n.Habilitada; r.Archivos = n.Archivos; return true;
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
        void PlanificadorDlg()
        {
            using (var f = Dlg("Planificador de eventos", 860, 640))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                p.Controls.Add(new Label { Text = "&Categoría", AutoSize = true });
                var cb = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 500, AccessibleName = "Categoría" }; p.Controls.Add(cb);
                var lb = new ListBox { Width = 800, Height = 240, IntegralHeight = false, SelectionMode = SelectionMode.MultiExtended, AccessibleName = "Eventos de la categoría. Insertar crea, F2 modifica, Suprimir quita, Intro dispara ahora, Espacio activa o desactiva, Control D duplica, Control C copia, Control X corta, Control V pega" };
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
                var rc = Row(); rc.Controls.Add(B("Nueva categoría", (o, e) => addCat())); rc.Controls.Add(B("Renombrar categoría", (o, e) => edCat())); rc.Controls.Add(B("Quitar categoría", (o, e) => delCat())); p.Controls.Add(rc);
                p.Controls.Add(new Label { Text = "Eventos de la categoría, con su próxima ejecución", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); p.Controls.Add(lb);
                Action add = () => { var r = new ReglaProgramacion { Categoria = cat() == "General" ? "" : cat() }; if (EventoDlg(f, "Añadir evento", r)) { try { plan.Agregar(r); SavePlan(); ReloadRules(); refr(r); Aviso("Evento añadido.", true); } catch (Exception ex) { Aviso("No se pudo añadir: " + ex.Message, true); } } };
                Action edit = () => { var s = sels(); if (s.Count != 1) { Aviso("Elige un solo evento para editarlo.", true); return; } var viejo = s[0]; var copia = Clonar(viejo); if (EventoDlg(f, "Editar evento", copia)) { try { plan.Agregar(copia); plan.Quitar(viejo); SavePlan(); ReloadRules(); refr(copia); Aviso("Evento guardado.", true); } catch (Exception ex) { Aviso("No se pudo guardar: " + ex.Message, true); } } };
                Action ahora = () => { var s = sels(); if (s.Count == 0) { Aviso("Elige un evento.", true); return; } foreach (var r in s) { var fl = Planificador.NormalizarTipo(r.Tipo) == "Bloque" ? new List<string>(r.Archivos ?? new List<string>()) : new List<string> { r.Archivo }; FireRule(r, fl); } Aviso(s.Count == 1 ? "Evento ejecutado." : s.Count + " eventos ejecutados.", true); };
                Action del = () => { var s = sels(); if (s.Count == 0) return; if (MessageBox.Show(f, s.Count == 1 ? "¿Eliminar el evento elegido?" : "¿Eliminar los " + s.Count + " eventos elegidos?", "Eliminar evento", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return; int ix = lb.SelectedIndex; foreach (var r in s) plan.Quitar(r); SavePlan(); ReloadRules(); refr(null); if (lb.Items.Count > 0) { lb.ClearSelected(); lb.SelectedIndex = Math.Min(ix, lb.Items.Count - 1); } Aviso("Eventos eliminados.", true); };
                Action copiar = () => { var s = sels(); if (s.Count == 0) { Aviso("Elige eventos para copiar.", true); return; } evPortapapeles = s.Select(Clonar).ToList(); Aviso(s.Count + " eventos copiados.", true); };
                Action cortar = () => { var s = sels(); if (s.Count == 0) { Aviso("Elige eventos para cortar.", true); return; } evPortapapeles = s.Select(Clonar).ToList(); foreach (var r in s) plan.Quitar(r); SavePlan(); ReloadRules(); refr(null); Aviso(s.Count + " eventos cortados.", true); };
                Action pegar = () => { if (evPortapapeles.Count == 0) { Aviso("No hay eventos copiados.", true); return; } int n = 0; ReglaProgramacion ult = null; foreach (var r in evPortapapeles) { var c = Clonar(r); c.Categoria = cat() == "General" ? "" : cat(); try { plan.Agregar(c); ult = c; n++; } catch { } } SavePlan(); ReloadRules(); refr(ult); Aviso(n + " eventos pegados en " + cat() + ".", true); };
                Action dup = () => { var s0 = sels(); if (s0.Count == 0) return; ReglaProgramacion u = null; foreach (var r in s0) { var c = Clonar(r); try { plan.Agregar(c); u = c; } catch { } } SavePlan(); ReloadRules(); refr(u); Aviso("Duplicado.", true); };
                Action alt = () => { var s0 = sels(); if (s0.Count == 0) return; foreach (var r in s0) r.Habilitada = !r.Habilitada; SavePlan(); ReloadRules(); refr(null); Aviso(s0[0].Habilitada ? "Evento activado." : "Evento desactivado.", true); };
                lb.KeyDown += (o, e) =>
                {
                    if (e.KeyCode == Keys.Space) { alt(); e.SuppressKeyPress = true; e.Handled = true; return; } if (e.Control && e.KeyCode == Keys.D) { dup(); e.SuppressKeyPress = true; e.Handled = true; return; }
                    if (e.KeyCode == Keys.Insert) add(); else if (e.KeyCode == Keys.F2) edit(); else if (e.KeyCode == Keys.Delete) del(); else if (e.KeyCode == Keys.Enter) ahora();
                    else if (e.Control && e.KeyCode == Keys.C) copiar(); else if (e.Control && e.KeyCode == Keys.X) cortar(); else if (e.Control && e.KeyCode == Keys.V) pegar(); else return;
                    e.SuppressKeyPress = true; e.Handled = true;
                };
                var r1 = Row(); r1.Controls.Add(B("&Nuevo evento", (o, e) => add())); r1.Controls.Add(B("&Modificar", (o, e) => edit())); r1.Controls.Add(B("&Disparar ahora", (o, e) => ahora())); r1.Controls.Add(B("&Quitar", (o, e) => del())); p.Controls.Add(r1);
                var r2 = Row(); r2.Controls.Add(B("Duplicar", (o, e) => dup())); r2.Controls.Add(B("Activar o desactivar", (o, e) => alt())); r2.Controls.Add(B("Copiar", (o, e) => copiar())); r2.Controls.Add(B("Cortar", (o, e) => cortar())); r2.Controls.Add(B("Pegar", (o, e) => pegar())); p.Controls.Add(r2);
                if (ctlPlan != null) { ctlPlan.Parent?.Controls.Remove(ctlPlan); p.Controls.Add(ctlPlan); RefrescarPlanBtn(); }
                var cer = B("&Cerrar", (o, e) => f.Close()); p.Controls.Add(cer); f.CancelButton = cer;
                cargarCats(null); f.Shown += (o, e) => { if (lb.Items.Count > 0) lb.Focus(); else cb.Focus(); }; f.ShowDialog(this);
                if (ctlPlan != null) p.Controls.Remove(ctlPlan);
            }
        }
    }
}
