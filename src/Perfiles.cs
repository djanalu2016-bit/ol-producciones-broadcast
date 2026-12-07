using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    // Perfiles: copias con nombre de toda la configuración (ajustes.json) y de los eventos del Planificador (programacion.json).
    partial class MainForm
    {
        static string DirPerfiles { get { return Path.Combine(Ajustes.Dir, "Perfiles"); } }
        static string ArchPerfilActivo { get { return Path.Combine(Ajustes.Dir, "perfil-activo.txt"); } }
        static string PerfilActivo() { try { var t = File.Exists(ArchPerfilActivo) ? File.ReadAllText(ArchPerfilActivo).Trim() : ""; return t.Length > 0 ? t : "Principal"; } catch { return "Principal"; } }
        static void PonerPerfilActivo(string n) { try { Directory.CreateDirectory(Ajustes.Dir); File.WriteAllText(ArchPerfilActivo, n ?? ""); } catch { } }
        static List<string> ListaPerfiles()
        {
            try { if (!Directory.Exists(DirPerfiles)) return new List<string>(); return Directory.GetDirectories(DirPerfiles).Select(Path.GetFileName).OrderBy(x => x, StringComparer.CurrentCultureIgnoreCase).ToList(); }
            catch { return new List<string>(); }
        }
        static string LimpiarNombre(string n)
        {
            if (n == null) return ""; foreach (var c in Path.GetInvalidFileNameChars()) n = n.Replace(c.ToString(), " ");
            return n.Trim().TrimEnd('.');
        }
        void GuardarEnPerfil(string nombre)
        {
            ApplyAll(); cfg.Guardar(); SavePlan();
            var d = Path.Combine(DirPerfiles, nombre); Directory.CreateDirectory(d);
            if (File.Exists(Ajustes.RutaAjustes)) File.Copy(Ajustes.RutaAjustes, Path.Combine(d, "ajustes.json"), true);
            if (File.Exists(PlanRuta)) File.Copy(PlanRuta, Path.Combine(d, "programacion.json"), true); else { var pp = Path.Combine(d, "programacion.json"); if (File.Exists(pp)) File.Delete(pp); }
        }
        const string PerfilBase = "Principal";
        void AsegurarPerfilBase()
        {
            if (Directory.Exists(Path.Combine(DirPerfiles, PerfilBase))) return;
            GuardarEnPerfil(PerfilBase); if (PerfilActivo().Length == 0) PonerPerfilActivo(PerfilBase);
        }
        void CrearPerfilNuevo(string destino)
        {
            var d = Path.Combine(DirPerfiles, destino); Directory.CreateDirectory(d);
            File.WriteAllText(Path.Combine(d, "ajustes.json"), new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Serialize(Ajustes.ConValoresPorDefecto()), System.Text.Encoding.UTF8);
            var pp = Path.Combine(d, "programacion.json"); if (File.Exists(pp)) File.Delete(pp);
        }
        void CopiarPerfilSinUso(string origen, string destino)
        {
            var o = Path.Combine(DirPerfiles, origen); var d = Path.Combine(DirPerfiles, destino); Directory.CreateDirectory(d);
            foreach (var n in new[] { "ajustes.json", "programacion.json" }) { var x = Path.Combine(o, n); if (File.Exists(x)) File.Copy(x, Path.Combine(d, n), true); }
        }
        void CargarPerfil(string nombre)
        {
            var d = Path.Combine(DirPerfiles, nombre); var a = Path.Combine(d, "ajustes.json");
            if (!File.Exists(a)) { Aviso("Ese perfil no tiene configuración guardada. Usa Guardar en ese perfil primero.", true); return; }
            Directory.CreateDirectory(Ajustes.Dir);
            File.Copy(a, Ajustes.RutaAjustes, true);
            var p = Path.Combine(d, "programacion.json"); if (File.Exists(p)) File.Copy(p, PlanRuta, true); else if (File.Exists(PlanRuta)) File.Delete(PlanRuta);
            PonerPerfilActivo(nombre);
            try { Process.Start(Application.ExecutablePath, "--reiniciado"); } catch (Exception ex) { Aviso("No se pudo reiniciar el programa: " + ex.Message + " Ábrelo de nuevo a mano.", true); }
            cfgBloqueada = true; salir = true; Close();
        }
        void PerfilesDlg()
        {
            using (var f = Dlg("Perfiles", 620, 520))
            {
                var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                try { AsegurarPerfilBase(); } catch { }
                var estado = new Label { AutoSize = true, Margin = new Padding(3, 3, 3, 8) }; p.Controls.Add(estado);
                p.Controls.Add(new Label { Text = "&Perfiles guardados", AutoSize = true });
                var lb = new ListBox { Width = 560, Height = 200, IntegralHeight = false, AccessibleName = "Perfiles guardados" }; p.Controls.Add(lb);
                var vis = new List<string>();
                Action<string> refr = sel =>
                {
                    string act = PerfilActivo(); estado.Text = act.Length > 0 ? "Perfil activo: " + act : "No hay perfil activo."; estado.AccessibleName = estado.Text;
                    vis = ListaPerfiles(); lb.Items.Clear(); foreach (var n in vis) lb.Items.Add(n + (n == act ? ", activo" : ""));
                    int i = sel == null ? vis.IndexOf(act) : vis.IndexOf(sel); if (i < 0 && vis.Count > 0) i = 0; if (i >= 0) lb.SelectedIndex = i;
                };
                Func<string> cur = () => lb.SelectedIndex >= 0 && lb.SelectedIndex < vis.Count ? vis[lb.SelectedIndex] : null;
                Action nuevo = () =>
                {
                    var n = NombreDlg(f, "Nuevo perfil", ""); if (n == null) return; n = LimpiarNombre(n);
                    if (n.Length == 0) { Aviso("Escribe un nombre para el perfil.", true); return; }
                    if (vis.Any(x => string.Equals(x, n, StringComparison.CurrentCultureIgnoreCase))) { Aviso("Ya existe un perfil con ese nombre.", true); return; }
                    try { CrearPerfilNuevo(n); refr(n); Aviso("Perfil " + n + " creado con los valores por defecto. Para usarlo, cárgalo.", true); } catch (Exception ex) { Aviso("No se pudo crear el perfil: " + ex.Message, true); }
                };
                Action cargar = () =>
                {
                    var n = cur(); if (n == null) { Aviso("No hay perfiles. Usa Nuevo.", true); return; }
                    if (MessageBox.Show(f, "Cargar el perfil " + n + " reemplaza la configuración actual y reinicia el programa. ¿Continuar?", "Cargar perfil", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
                    try { f.DialogResult = DialogResult.OK; CargarPerfil(n); } catch (Exception ex) { Aviso("No se pudo cargar el perfil: " + ex.Message, true); }
                };
                Action guardar = () =>
                {
                    var n = cur(); if (n == null) { Aviso("No hay perfiles. Usa Nuevo.", true); return; }
                    if (MessageBox.Show(f, "Guardar la configuración actual en el perfil " + n + " reemplaza lo que tenía. ¿Continuar?", "Guardar perfil", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
                    try { GuardarEnPerfil(n); PonerPerfilActivo(n); refr(n); Aviso("Perfil " + n + " guardado y activo.", true); } catch (Exception ex) { Aviso("No se pudo guardar el perfil: " + ex.Message, true); }
                };
                Action renombrar = () =>
                {
                    var n = cur(); if (n == null) { Aviso("Elige un perfil.", true); return; }
                    if (n == PerfilBase) { Aviso("El perfil Principal no se puede renombrar.", true); return; }
                    var m = NombreDlg(f, "Renombrar perfil", n); if (m == null) return; m = LimpiarNombre(m); if (m.Length == 0 || m == n) return;
                    if (vis.Any(x => string.Equals(x, m, StringComparison.CurrentCultureIgnoreCase) && x != n)) { Aviso("Ya existe un perfil con ese nombre.", true); return; }
                    try { string o = Path.Combine(DirPerfiles, n), d = Path.Combine(DirPerfiles, m); if (string.Equals(o, d, StringComparison.OrdinalIgnoreCase)) { Directory.Move(o, o + ".tmp"); Directory.Move(o + ".tmp", d); } else Directory.Move(o, d); if (PerfilActivo() == n) PonerPerfilActivo(m); refr(m); Aviso("Perfil renombrado a " + m + ".", true); } catch (Exception ex) { Aviso("No se pudo renombrar: " + ex.Message, true); }
                };
                Action suprimir = () =>
                {
                    var n = cur(); if (n == null) { Aviso("Elige un perfil.", true); return; }
                    if (n == PerfilBase) { Aviso("El perfil Principal no se puede suprimir.", true); return; }
                    if (MessageBox.Show(f, "¿Suprimir el perfil " + n + "? La configuración actual no cambia.", "Suprimir perfil", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
                    try { Directory.Delete(Path.Combine(DirPerfiles, n), true); if (PerfilActivo() == n) PonerPerfilActivo(""); refr(null); Aviso("Perfil " + n + " suprimido.", true); } catch (Exception ex) { Aviso("No se pudo suprimir: " + ex.Message, true); }
                };
                lb.KeyDown += (o, e) => { if (e.KeyCode == Keys.Enter) cargar(); else if (e.KeyCode == Keys.Insert) nuevo(); else if (e.KeyCode == Keys.F2) renombrar(); else if (e.KeyCode == Keys.Delete) suprimir(); else return; e.SuppressKeyPress = true; e.Handled = true; };
                var r = Row(); r.Controls.Add(B("&Nuevo", (o, e) => nuevo())); r.Controls.Add(B("&Cargar", (o, e) => cargar())); r.Controls.Add(B("&Guardar", (o, e) => guardar())); r.Controls.Add(B("&Renombrar", (o, e) => renombrar())); r.Controls.Add(B("&Suprimir", (o, e) => suprimir())); p.Controls.Add(r);
                p.Controls.Add(new Label { Text = "Un perfil guarda toda la configuración y los eventos del Planificador. Nuevo crea un perfil con los valores por defecto, sin copiar nada. Cargar reinicia el programa.", AutoSize = true, MaximumSize = new System.Drawing.Size(560, 0), Margin = new Padding(3, 10, 3, 2) });
                var cer = B("Ce&rrar", (o, e) => f.Close()); p.Controls.Add(cer); f.CancelButton = cer;
                refr(null); f.Shown += (o, e) => { if (lb.Items.Count > 0) lb.Focus(); }; f.ShowDialog(this);
            }
        }
    }
}
