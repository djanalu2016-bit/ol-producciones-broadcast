using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    partial class MainForm
    {
        static readonly string[] TiposEnc = { "Servidor integrado", "Icecast", "Shoutcast" };

        // ---------- ejecucion ----------
        void EncSong(string name) { foreach (var x in eng.EncList()) { if (x.S != null) x.S.Song = name; if (x.V != null) x.V.Song = name; } }
        bool EncOnline(EncoderCfg c) { var x = eng.EncGet(c.Id); return x != null && x.Running; }
        void EncStart(EncoderCfg c)
        {
            if (EncOnline(c)) return;
            string n = c.Nombre; var x = eng.EncGet(c.Id) ?? new Enc(); x.C = c;
            if (c.Tipo == "Servidor integrado")
            {
                var v = x.V ?? new ServidorIntegrado(); x.V = v; x.S = null; x.Sink = v;
                v.Tipo = c.Estilo; v.Puerto = c.Puerto; v.Mount = c.Monte.StartsWith("/") ? c.Monte : "/" + c.Monte; v.Max = Math.Max(1, c.Max); v.Publico = c.Publico; v.Kbps = c.Kbps; v.Nombre = c.Nombre; v.Mono = c.Canales == "Mono"; v.Meta = c.Meta; v.Url = c.Url; v.Genero = c.Genero;
                v.Auth = c.ExigirAuth ? (Func<string, string, bool>)((u, p) => VerificarUsuario(c, u, p)) : null; v.Cert = null;
                if (c.Ssl) { try { v.Cert = new X509Certificate2(c.CertRuta, Ajustes.Desprot(c.CertClaveProt)); } catch { Aviso("[" + n + "] No se pudo leer el certificado. Se emite sin HTTPS no: se cancela el inicio.", true); return; } }
                v.Status = s => Aviso("[" + n + "] " + s, true);
            }
            else
            {
                var s = x.S ?? new Streamer(); x.S = s; x.V = null; x.Sink = s;
                s.Kind = c.Tipo == "Icecast" ? "Icecast" : (c.ShoutVer == "2" ? "Shoutcast v2" : "Shoutcast"); s.Host = c.Host; s.Port = c.Puerto; s.Mount = c.Monte; s.User = c.Usuario; s.Pass = Ajustes.Desprot(c.ClaveProt); s.Name = c.Nombre; s.Genre = c.Genero; s.Url = c.Url; s.Kbps = c.Kbps; s.Ssl = c.Ssl; s.Mono = c.Canales == "Mono"; s.Meta = c.Meta; s.Version = Actualizador.Texto();
                if (s.Host.Length == 0) { Aviso("[" + n + "] Falta el servidor del encoder.", true); return; }
                s.Status = t => Aviso("[" + n + "] " + t, false);
            }
            eng.EncSet(c.Id, x); x.Sink.Begin();
        }
        void EncStop(EncoderCfg c) { var x = eng.EncGet(c.Id); if (x != null && x.Running) { x.Sink.End(); Aviso("Encoder " + c.Nombre + " desconectado.", true); } }
        void EncAll(bool start)
        {
            if (cfg.Encoders.Count == 0) { Aviso("No hay encoders. Añade uno en Configuración, pestaña Encoders.", true); return; }
            foreach (var c in cfg.Encoders) { if (start) EncStart(c); else EncStop(c); }
            Aviso(start ? "Encoders conectados." : "Encoders desconectados.", true);
        }
        string EncUrl(EncoderCfg c) { return (c.Ssl ? "https" : "http") + "://" + (c.Tipo == "Servidor integrado" ? LocalIp() : c.Host) + ":" + c.Puerto + (c.Tipo == "Servidor integrado" && c.Estilo != "Icecast" ? "/" : (c.Monte.StartsWith("/") ? c.Monte : "/" + c.Monte)); }
        static string LocalIp() { try { foreach (var a in System.Net.Dns.GetHostEntry(System.Net.Dns.GetHostName()).AddressList) if (a.AddressFamily == System.Net.Sockets.AddressFamily.InterNetwork) return a.ToString(); } catch { } return "127.0.0.1"; }
        string EncDesc(EncoderCfg c)
        {
            string lugar = c.Tipo == "Servidor integrado" ? "Servidor integrado :" + c.Puerto + (c.Estilo == "Icecast" ? c.Monte : "") + " | Máx: " + c.Max + " | " + (c.Publico ? "Pública" : "Privada") + (c.ExigirAuth ? " | Con usuario" : "") : c.Tipo + (c.Tipo == "Shoutcast" ? " versión " + (c.ShoutVer == "2" ? "2" : "1") : "") + " " + c.Host + ":" + c.Puerto;
            return "[" + (EncOnline(c) ? "EN LÍNEA" : "DESCONECTADO") + "]" + (c.Auto ? " [Autoconectar]" : "") + " " + c.Nombre + " - MP3 " + c.Kbps + " kbps, " + c.Canales + " (" + lugar + ")";
        }

        // ---------- usuarios de oyentes ----------
        static string HashClave(string clave, byte[] sal) { using (var d = new Rfc2898DeriveBytes(clave, sal, 10000)) return Convert.ToBase64String(d.GetBytes(32)); }
        static string NuevoUsuario(string user, string clave) { var sal = new byte[16]; using (var r = RandomNumberGenerator.Create()) r.GetBytes(sal); return user.Replace("|", "") + "|" + Convert.ToBase64String(sal) + "|" + HashClave(clave, sal); }
        bool VerificarUsuario(EncoderCfg c, string user, string clave)
        {
            foreach (var u in c.Usuarios.ToArray())
            {
                var x = u.Split('|'); if (x.Length != 3 || x[0] != user) continue;
                try { var h = Convert.FromBase64String(HashClave(clave, Convert.FromBase64String(x[1]))); var g = Convert.FromBase64String(x[2]); int d = h.Length ^ g.Length; for (int i = 0; i < h.Length && i < g.Length; i++) d |= h[i] ^ g[i]; return d == 0; } catch { return false; }
            }
            return false;
        }

        // ---------- pestaña Encoders de Ajustes ----------
        void EncodersTab(TabPage host, Form dlg)
        {
            var p = Pan(host); ONota(p, "Cada encoder envía la emisión a un servidor: el servidor integrado de este programa, Icecast o Shoutcast (versión 1 o 2, se elige en el mismo encoder). Puedes tener varios a la vez.");
            var lb = new ListBox { Width = 780, Height = 220, IntegralHeight = false, AccessibleName = "Lista de encoders. Insertar añade, F2 edita, Suprimir elimina, Espacio conecta o desconecta" }; p.Controls.Add(lb);
            Action fill = () => { int s = lb.SelectedIndex; lb.Items.Clear(); foreach (var c in cfg.Encoders) lb.Items.Add(EncDesc(c)); if (lb.Items.Count > 0) lb.SelectedIndex = Math.Max(0, Math.Min(s, lb.Items.Count - 1)); };
            Func<EncoderCfg> sel = () => lb.SelectedIndex >= 0 && lb.SelectedIndex < cfg.Encoders.Count ? cfg.Encoders[lb.SelectedIndex] : null;
            Action añadir = () => { var c = new EncoderCfg(); if (EncoderDlg(dlg, "Configurar encoder", c)) { cfg.Encoders.Add(c); cfg.Guardar(); fill(); lb.SelectedIndex = cfg.Encoders.Count - 1; Aviso("Encoder añadido.", true); } };
            Action editar = () => { var c = sel(); if (c == null) { Aviso("No hay encoders. Usa Añadir encoder.", true); return; } bool on = EncOnline(c); if (on) { Aviso("Desconecta el encoder antes de editarlo.", true); return; } if (EncoderDlg(dlg, "Configurar encoder", c)) { cfg.Guardar(); fill(); Aviso("Encoder guardado.", true); } };
            Action eliminar = () => { var c = sel(); if (c == null) return; if (MessageBox.Show(dlg, "¿Eliminar el encoder " + c.Nombre + "?", "Eliminar encoder", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return; EncStop(c); cfg.Encoders.Remove(c); cfg.Guardar(); fill(); Aviso("Encoder eliminado.", true); };
            Button btnAlt = null; Action etiqueta = () => { var c = sel(); if (btnAlt != null) btnAlt.Text = c != null && EncOnline(c) ? "&Desconectar" : "&Conectar"; };
            Action alternar = () => { var c = sel(); if (c == null) return; if (EncOnline(c)) { EncStop(c); if (btnAlt != null) btnAlt.Text = "&Conectar"; } else { EncStart(c); Aviso("Conectando " + c.Nombre + ".", true); if (btnAlt != null) btnAlt.Text = "&Desconectar"; } };
            Action exportar = () =>
            {
                using (var d = new SaveFileDialog { Title = "Exportar encoders a un archivo", Filter = "Configuración de encoders (*.json)|*.json", FileName = "encoders-ol-producciones.json" })
                {
                    if (d.ShowDialog(dlg) != DialogResult.OK) return;
                    try { File.WriteAllText(d.FileName, new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Serialize(cfg.Encoders), Encoding.UTF8); Aviso(cfg.Encoders.Count + (cfg.Encoders.Count == 1 ? " encoder exportado en " : " encoders exportados en ") + Path.GetFileName(d.FileName) + ".", true); }
                    catch (Exception ex) { Aviso("No se pudo exportar: " + ex.Message, true); }
                }
            };
            Action importar = () =>
            {
                using (var d = new OpenFileDialog { Title = "Importar encoders desde un archivo", Filter = "Configuración de encoders (*.json)|*.json" })
                {
                    if (d.ShowDialog(dlg) != DialogResult.OK) return;
                    List<EncoderCfg> nuevos = null;
                    try { nuevos = new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Deserialize<List<EncoderCfg>>(File.ReadAllText(d.FileName, Encoding.UTF8)); } catch (Exception ex) { Aviso("No se pudo leer el archivo: " + ex.Message, true); return; }
                    if (nuevos == null) { Aviso("Ese archivo no tiene encoders.", true); return; }
                    if (MessageBox.Show(dlg, "¿Reemplazar los " + cfg.Encoders.Count + " encoders actuales por los " + nuevos.Count + " del archivo? Los que estén emitiendo con otra configuración se desconectarán.", "Importar encoders", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                    var ser = new JavaScriptSerializer { MaxJsonLength = int.MaxValue };
                    foreach (var viejo in cfg.Encoders)
                    {
                        var x = eng.EncGet(viejo.Id); if (x == null || !x.Running) continue;
                        var n = nuevos.FirstOrDefault(c => c.Id == viejo.Id);
                        if (n == null || ser.Serialize(n) != ser.Serialize(viejo)) EncStop(viejo);
                    }
                    cfg.Encoders = nuevos; cfg.Guardar(); fill();
                    Aviso(nuevos.Count + (nuevos.Count == 1 ? " encoder importado." : " encoders importados."), true);
                }
            };
            lb.SelectedIndexChanged += (o, e) => etiqueta();
            lb.KeyDown += (o, e) => { if (e.KeyCode == Keys.Insert) { añadir(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.F2) { editar(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Delete) { eliminar(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Space) { alternar(); e.SuppressKeyPress = true; } };
            var r = Row(); r.Controls.Add(B("&Añadir encoder", (o, e) => añadir())); r.Controls.Add(B("&Editar", (o, e) => editar())); r.Controls.Add(B("E&liminar", (o, e) => eliminar())); btnAlt = B("&Conectar", (o, e) => alternar()); r.Controls.Add(btnAlt); r.Controls.Add(B("E&xportar a un archivo", (o, e) => exportar())); r.Controls.Add(B("&Importar desde un archivo", (o, e) => importar())); etiqueta();
            p.Controls.Add(r);
            OLinkChk(p, "Emitir con o sin procesamiento", emiProc); ONota(p, "Marcada: la transmisión a servidores y encoders sale igual que en la salida principal, con el volumen general y los limitadores. Desmarcada: sale la mezcla limpia, sin volumen general ni limitadores; si pasa de 0 dBFS se corta. La salida a tarjetas de sonido siempre va procesada.");
            ONota(p, "Control más T conecta o desconecta todos los encoders desde cualquier parte.");
            var tm = new System.Windows.Forms.Timer { Interval = 1500 }; tm.Tick += (o, e) => { if (lb.IsDisposed) { tm.Stop(); return; } int s = lb.SelectedIndex; var nuevo = cfg.Encoders.Select(EncDesc).ToList(); if (!nuevo.SequenceEqual(lb.Items.Cast<string>())) { lb.Items.Clear(); foreach (var t in nuevo) lb.Items.Add(t); if (lb.Items.Count > 0) lb.SelectedIndex = Math.Max(0, Math.Min(s, lb.Items.Count - 1)); } }; tm.Start();
            fill(); ServidoresEn(p, dlg);
        }

        // ---------- dialogo Configurar encoder ----------
        bool EncoderDlg(IWin32Window owner, string titulo, EncoderCfg c)
        {
            using (var f = Dlg(titulo, 700, 760))
            {
                f.AutoScroll = true; var p = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(8) }; f.Controls.Add(p);
                Func<string, TextBox> txt = (name) => { var t = new TextBox { Width = 460, AccessibleName = name }; return t; };
                Action<string> lab = t => p.Controls.Add(new Label { Text = t, AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                lab("&Nombre del encoder"); var nom = txt("Nombre del encoder"); nom.Text = c.Nombre; p.Controls.Add(nom);
                lab("&Tipo de servidor"); var tipo = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300, AccessibleName = "Tipo de servidor" }; tipo.Items.AddRange(TiposEnc); tipo.SelectedIndex = Math.Max(0, Array.IndexOf(TiposEnc, c.Tipo)); p.Controls.Add(tipo);
                lab("&Versión de Shoutcast (solo cuenta si el tipo es Shoutcast)"); var ver = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 300, AccessibleName = "Versión de Shoutcast" }; ver.Items.AddRange(new object[] { "Versión 1", "Versión 2" }); ver.SelectedIndex = c.ShoutVer == "2" ? 1 : 0; p.Controls.Add(ver);
                var ext = new FlowLayoutPanel { FlowDirection = FlowDirection.TopDown, AutoSize = true, WrapContents = false };
                ext.Controls.Add(new Label { Text = "Servidor (dirección)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var host = txt("Servidor, dirección"); host.Text = c.Host; ext.Controls.Add(host);
                ext.Controls.Add(new Label { Text = "Usuario del servidor (normalmente source)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var usu = txt("Usuario del servidor"); usu.Text = c.Usuario; ext.Controls.Add(usu);
                ext.Controls.Add(new Label { Text = "Contraseña del servidor (se muestra en texto normal para que el lector la lea; se guarda cifrada)", AutoSize = true, Margin = new Padding(3, 10, 3, 2) }); var cla = txt("Contraseña del servidor"); cla.Text = Ajustes.Desprot(c.ClaveProt ?? ""); ext.Controls.Add(cla);
                p.Controls.Add(ext);
                lab("&Puerto"); var pto = new NumericUpDown { Minimum = 1, Maximum = 65535, Value = Math.Max(1, Math.Min(65535, c.Puerto)), Width = 120, AccessibleName = "Puerto" }; p.Controls.Add(pto);
                lab("Punto de montaje (mount), por ejemplo /live"); var mon = txt("Punto de montaje"); mon.Text = c.Monte; p.Controls.Add(mon);
                lab("Códec de audio"); var cod = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Códec de audio" }; cod.Items.Add("MP3"); cod.SelectedIndex = 0; p.Controls.Add(cod);
                lab("&Bitrate"); var br = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Bitrate" }; int[] brs = { 32, 48, 64, 96, 128, 160, 192, 256, 320 }; foreach (var b in brs) br.Items.Add(b + " kbps"); br.SelectedIndex = Math.Max(0, Array.IndexOf(brs, c.Kbps)); p.Controls.Add(br);
                lab("&Canales de emisión"); var can = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Canales de emisión" }; can.Items.AddRange(new object[] { "Estéreo", "Mono" }); can.SelectedIndex = c.Canales == "Mono" ? 1 : 0; p.Controls.Add(can);
                Func<string, bool, CheckBox> chk = (t, v) => { var k = new CheckBox { Text = t, AutoSize = true, Checked = v, AccessibleName = t, Margin = new Padding(3, 8, 3, 3) }; p.Controls.Add(k); return k; };
                var auto = chk("Autoconectar al iniciar el programa y reconectar si se desconecta", c.Auto);
                var dsp = chk("Procesador Ol Producciones en esta emisora (respeta qué micrófonos y líneas van a los encoders)", c.Dsp);
                lab("&Volumen de esta emisora, en porcentaje (0 a 150, flechas)"); var volE = new NumericUpDown { Minimum = 0, Maximum = 150, Value = Math.Max(0, Math.Min(150, c.Vol)), Width = 120, AccessibleName = "Volumen de esta emisora, en porcentaje" }; p.Controls.Add(volE);
                var agc = chk("Nivel automático (AGC) de esta emisora. Viene apagado: con el Procesador Ol Producciones encendido, el AGC deshace la sonoridad de menos 14 LUFS.", c.Agc);
                agc.CheckedChanged += (o, e) => { if (agc.Checked && eng.Sonoridad) Aviso("Atención: el Procesador Ol Producciones está encendido y el AGC de esta emisora va a deshacer la sonoridad de menos 14 LUFS. Si querés la sonoridad del aire, dejá el AGC apagado.", true); };
                var meta = chk("Enviar metadatos de emisión (título de la canción)", c.Meta);
                var pub = chk("Emisora pública", c.Publico);
                var grp = new GroupBox { Text = "Opciones del servidor integrado", AutoSize = true, AccessibleName = "Opciones del servidor integrado", Width = 640 }; var g = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, AutoSize = true, WrapContents = false, Padding = new Padding(6) }; grp.Controls.Add(g);
                g.Controls.Add(new Label { Text = "Estilo del servidor integrado", AutoSize = true, Margin = new Padding(3, 6, 3, 2) }); var est = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 200, AccessibleName = "Estilo del servidor integrado" }; est.Items.AddRange(new object[] { "Icecast", "Shoutcast" }); est.SelectedIndex = c.Estilo == "Shoutcast" ? 1 : 0; g.Controls.Add(est);
                g.Controls.Add(new Label { Text = "Máximo de oyentes permitidos (mínimo 1)", AutoSize = true, Margin = new Padding(3, 6, 3, 2) }); var max = new NumericUpDown { Minimum = 1, Maximum = 10000, Value = Math.Max(1, Math.Min(10000, c.Max)), Width = 120, AccessibleName = "Máximo de oyentes permitidos" }; g.Controls.Add(max);
                var exi = new CheckBox { Text = "Exigir autenticación básica HTTP (usuario y contraseña) a los oyentes", AutoSize = true, Checked = c.ExigirAuth, AccessibleName = "Exigir autenticación básica HTTP a los oyentes", Margin = new Padding(3, 8, 3, 3) }; g.Controls.Add(exi);
                var usuarios = new List<string>(c.Usuarios); var lbu = new ListBox { Width = 600, Height = 90, IntegralHeight = false, AccessibleName = "Usuarios de oyentes. Insertar añade, F2 edita, Suprimir elimina" }; g.Controls.Add(lbu);
                Action fu = () => { int s = lbu.SelectedIndex; lbu.Items.Clear(); foreach (var u in usuarios) lbu.Items.Add(u.Split('|')[0]); if (lbu.Items.Count > 0) lbu.SelectedIndex = Math.Max(0, Math.Min(s, lbu.Items.Count - 1)); }; fu();
                Action addU = () => { string u, k; if (UsuarioDlg(f, "Añadir usuario", "", out u, out k)) { usuarios.RemoveAll(x => x.Split('|')[0] == u); usuarios.Add(NuevoUsuario(u, k)); fu(); } };
                Action edU = () => { int s = lbu.SelectedIndex; if (s < 0) return; string u, k; if (UsuarioDlg(f, "Editar usuario", usuarios[s].Split('|')[0], out u, out k)) { usuarios[s] = NuevoUsuario(u, k); fu(); } };
                Action delU = () => { int s = lbu.SelectedIndex; if (s >= 0 && MessageBox.Show(f, "¿Eliminar el usuario " + usuarios[s].Split('|')[0] + "?", "Eliminar usuario", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes) { usuarios.RemoveAt(s); fu(); } };
                lbu.KeyDown += (o, e) => { if (e.KeyCode == Keys.Insert) { addU(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.F2) { edU(); e.SuppressKeyPress = true; } else if (e.KeyCode == Keys.Delete) { delU(); e.SuppressKeyPress = true; } };
                var ru = Row(); ru.Controls.Add(B("Añadir &usuario", (o, e) => addU())); ru.Controls.Add(B("Editar usuar&io", (o, e) => edU())); ru.Controls.Add(B("Eliminar usuari&o", (o, e) => delU())); g.Controls.Add(ru);
                string certRuta = c.CertRuta, certClave = c.CertClaveProt; bool ssl = c.Ssl;
                g.Controls.Add(B("Configurar SSL o TLS (&HTTPS)", (o, e) => SslDlg(f, ref ssl, ref certRuta, ref certClave, nom.Text)));
                p.Controls.Add(grp);
                Action vis = () => { ver.Enabled = tipo.SelectedIndex == 2; bool integ = tipo.SelectedIndex == 0; ext.Visible = !integ; grp.Enabled = integ; est.Enabled = integ; if (integ && mon.Text.Length == 0) mon.Text = "/live"; };
                tipo.SelectedIndexChanged += (o, e) => vis(); vis();
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Width = 140, Height = 40, AccessibleName = "Cancelar" };
                var rb = Row(); rb.Controls.Add(ok); rb.Controls.Add(no); p.Controls.Add(rb); f.AcceptButton = ok; f.CancelButton = no;
                f.Size = new Size(720, 700); f.Shown += (o, e) => nom.Focus();
                while (true)
                {
                    if (f.ShowDialog(owner) != DialogResult.OK) return false;
                    if (nom.Text.Trim().Length == 0) { Aviso("Falta el nombre del encoder.", true); nom.Focus(); continue; }
                    if (tipo.SelectedIndex > 0 && host.Text.Trim().Length == 0) { Aviso("Falta la dirección del servidor.", true); host.Focus(); continue; }
                    if (tipo.SelectedIndex == 0 && exi.Checked && usuarios.Count == 0) { Aviso("Para exigir usuario y contraseña, añade al menos un usuario.", true); exi.Focus(); continue; }
                    if (tipo.SelectedIndex == 0 && ssl && !File.Exists(certRuta)) { Aviso("HTTPS está activado pero falta el certificado. Configura SSL o TLS.", true); tipo.Focus(); continue; }
                    c.Nombre = nom.Text.Trim(); c.Tipo = TiposEnc[tipo.SelectedIndex]; c.ShoutVer = ver.SelectedIndex == 1 ? "2" : "1"; c.Host = host.Text.Trim(); c.Usuario = usu.Text.Trim(); if (cla.Text.Length > 0) c.ClaveProt = Ajustes.Prot(cla.Text);
                    c.Puerto = (int)pto.Value; c.Monte = mon.Text.Trim().Length == 0 ? "/live" : (mon.Text.Trim().StartsWith("/") ? mon.Text.Trim() : "/" + mon.Text.Trim()); c.Kbps = brs[br.SelectedIndex]; c.Canales = can.SelectedIndex == 1 ? "Mono" : "Estéreo";
                    c.Auto = auto.Checked; c.Dsp = dsp.Checked; c.Vol = (int)volE.Value; c.Agc = agc.Checked; c.Meta = meta.Checked; c.Publico = pub.Checked; c.Estilo = est.SelectedIndex == 1 ? "Shoutcast" : "Icecast"; c.Max = (int)max.Value; c.ExigirAuth = exi.Checked; c.Usuarios = usuarios;
                    c.Ssl = tipo.SelectedIndex == 0 ? ssl : (tipo.SelectedIndex == 1 && c.Ssl); c.CertRuta = certRuta; c.CertClaveProt = certClave; return true;
                }
            }
        }
        bool UsuarioDlg(IWin32Window owner, string titulo, string nombre, out string user, out string clave)
        {
            user = ""; clave = "";
            using (var f = Dlg(titulo, 520, 300))
            {
                var tu = new TextBox { Left = 12, Top = 34, Width = 440, Text = nombre, AccessibleName = "Nombre de usuario" }; var tc = new TextBox { Left = 12, Top = 100, Width = 440, AccessibleName = "Contraseña" };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 160, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 164, Top = 160, Width = 140, Height = 40, AccessibleName = "Cancelar" };
                f.Controls.AddRange(new Control[] { new Label { Text = "&Nombre de usuario", Left = 12, Top = 10, AutoSize = true }, tu, new Label { Text = "&Contraseña (se guarda como huella, no se puede leer después)", Left = 12, Top = 76, AutoSize = true }, tc, ok, no }); f.AcceptButton = ok; f.CancelButton = no;
                tu.TabIndex = 0; tc.TabIndex = 1; ok.TabIndex = 2; no.TabIndex = 3;
                while (true)
                {
                    if (f.ShowDialog(owner) != DialogResult.OK) return false;
                    if (tu.Text.Trim().Length == 0 || tc.Text.Length < 4) { Aviso("Escribe un usuario y una contraseña de al menos 4 caracteres.", true); continue; }
                    user = tu.Text.Trim(); clave = tc.Text; return true;
                }
            }
        }
        void SslDlg(IWin32Window owner, ref bool ssl, ref string ruta, ref string claveProt, string nombre)
        {
            bool s0 = ssl; string r0 = ruta, c0 = claveProt, cp = claveProt;
            using (var f = Dlg("Configurar SSL o TLS (HTTPS)", 640, 420))
            {
                var on = new CheckBox { Text = "Activar HTTPS en este servidor", Left = 12, Top = 12, AutoSize = true, Checked = ssl, AccessibleName = "Activar HTTPS en este servidor" };
                var tr = new TextBox { Left = 12, Top = 68, Width = 460, Text = ruta, AccessibleName = "Archivo de certificado pfx" };
                var bb = new Button { Text = "&Elegir certificado", Left = 480, Top = 66, Width = 140, Height = 34, AccessibleName = "Elegir certificado" }; bb.Click += (o, e) => { using (var d = new OpenFileDialog { Filter = "Certificado|*.pfx;*.p12" }) if (d.ShowDialog(f) == DialogResult.OK) tr.Text = d.FileName; };
                var tc = new TextBox { Left = 12, Top = 132, Width = 460, AccessibleName = "Contraseña del certificado, vacía para no cambiarla" };
                var cr = new Button { Text = "&Crear certificado propio", Left = 12, Top = 180, Width = 220, Height = 40, AccessibleName = "Crear certificado propio" };
                cr.Click += (o, e) =>
                {
                    try
                    {
                        string host = LocalIp(); string dir = Path.Combine(Ajustes.Dir, "certificados"); Directory.CreateDirectory(dir); string file = Path.Combine(dir, "servidor-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".pfx");
                        var clave = Convert.ToBase64String(Guid.NewGuid().ToByteArray()) + Convert.ToBase64String(Guid.NewGuid().ToByteArray());
                        using (var rsa = RSA.Create(2048))
                        {
                            var rq = new CertificateRequest("CN=" + host, rsa, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
                            var san = new SubjectAlternativeNameBuilder(); san.AddDnsName("localhost"); san.AddIpAddress(System.Net.IPAddress.Parse(host)); san.AddIpAddress(System.Net.IPAddress.Loopback); rq.CertificateExtensions.Add(san.Build());
                            using (var cert = rq.CreateSelfSigned(DateTimeOffset.UtcNow.AddDays(-1), DateTimeOffset.UtcNow.AddYears(2))) File.WriteAllBytes(file, cert.Export(X509ContentType.Pfx, clave));
                        }
                        tr.Text = file; cp = Ajustes.Prot(clave); tc.Text = ""; on.Checked = true; Aviso("Certificado propio creado, válido dos años. Los reproductores avisarán de que no es de una autoridad conocida.", true);
                    }
                    catch (Exception ex) { Aviso("No se pudo crear el certificado: " + ex.Message, true); }
                };
                var ok = new Button { Text = "Aceptar", DialogResult = DialogResult.OK, Left = 12, Top = 250, Width = 140, Height = 40, AccessibleName = "Aceptar" }; var no = new Button { Text = "Cancelar", DialogResult = DialogResult.Cancel, Left = 164, Top = 250, Width = 140, Height = 40, AccessibleName = "Cancelar" };
                f.Controls.AddRange(new Control[] { on, new Label { Text = "Archivo de certificado (.pfx)", Left = 12, Top = 44, AutoSize = true }, tr, bb, new Label { Text = "Contraseña del certificado", Left = 12, Top = 108, AutoSize = true }, tc, cr, ok, no }); f.AcceptButton = ok; f.CancelButton = no;
                on.TabIndex = 0; tr.TabIndex = 1; bb.TabIndex = 2; tc.TabIndex = 3; cr.TabIndex = 4; ok.TabIndex = 5; no.TabIndex = 6;
                if (f.ShowDialog(owner) == DialogResult.OK) { ssl = on.Checked; ruta = tr.Text; claveProt = cp; if (tc.Text.Length > 0) claveProt = Ajustes.Prot(tc.Text); }
                else { ssl = s0; ruta = r0; claveProt = c0; }
            }
        }

        // ---------- Servidores integrados activos ----------
        void ServidoresDialog(Form owner) { GoTab("Encoders"); }
        // Servidores integrados activos y oyentes: viven dentro de la pestaña Encoders de Configuración.
        void ServidoresEn(Control p, Form f)
        {
            {
                p.Controls.Add(new Label { Text = "Servidores integrados activos", AutoSize = true, Font = new Font(Font, FontStyle.Bold), Margin = new Padding(3, 16, 3, 2) });
                p.Controls.Add(new Label { Text = "Puertos y puntos de montaje de cada encoder con servidor integrado", AutoSize = true });
                var lb = new ListBox { Width = 780, Height = 170, IntegralHeight = false, AccessibleName = "Servidores integrados. Suprimir no hace nada aquí" }; p.Controls.Add(lb);
                p.Controls.Add(new Label { Text = "Oyentes conectados al servidor elegido", AutoSize = true, Margin = new Padding(3, 10, 3, 2) });
                var lo = new ListBox { Width = 780, Height = 110, IntegralHeight = false, AccessibleName = "Oyentes del servidor elegido. Suprimir expulsa" }; p.Controls.Add(lo);
                Func<List<EncoderCfg>> integ = () => cfg.Encoders.Where(c => c.Tipo == "Servidor integrado").ToList();
                Func<string, string> acorta = s => s;
                Action refrescar = () =>
                {
                    var l = integ(); var textos = l.Select(c => { var x = eng.EncGet(c.Id); int n = x != null && x.V != null ? x.V.Cuantos : 0; return "[" + (EncOnline(c) ? "EN LÍNEA" : "DESCONECTADO") + "] " + EncUrl(c) + " | " + (c.Ssl ? "HTTPS activado" : "HTTPS desactivado") + " | " + c.Nombre + " | " + (EncOnline(c) ? "Emitiendo" : "Sin emitir") + " | Oyentes: " + n + "/" + c.Max + " | " + (c.Publico ? "Pública" : "Privada") + (c.ExigirAuth ? " | Con usuario" : ""); }).ToList();
                    int s = lb.SelectedIndex; if (!textos.SequenceEqual(lb.Items.Cast<string>())) { lb.Items.Clear(); foreach (var t in textos) lb.Items.Add(t); if (lb.Items.Count > 0) lb.SelectedIndex = Math.Max(0, Math.Min(s, lb.Items.Count - 1)); }
                    var cs = s >= 0 && s < l.Count ? eng.EncGet(l[s].Id) : null; var ol = cs != null && cs.V != null ? cs.V.Lista() : new List<string>(); if (!ol.SequenceEqual(lo.Items.Cast<string>())) { int q = lo.SelectedIndex; lo.Items.Clear(); foreach (var t in ol) lo.Items.Add(t); if (lo.Items.Count > 0) lo.SelectedIndex = Math.Max(0, Math.Min(q, lo.Items.Count - 1)); }
                };
                lb.SelectedIndexChanged += (o, e) => refrescar();
                lo.KeyDown += (o, e) => { if (e.KeyCode == Keys.Delete) { var l = integ(); int s = lb.SelectedIndex; if (s >= 0 && s < l.Count) { var x = eng.EncGet(l[s].Id); if (x != null && x.V != null && lo.SelectedIndex >= 0) { x.V.Expulsar(lo.SelectedIndex); Aviso("Oyente expulsado.", true); } } e.SuppressKeyPress = true; } };
                var r = Row();
                r.Controls.Add(B("&Iniciar todos según encoders", (o, e) => { foreach (var c in integ()) EncStart(c); refrescar(); }));
                r.Controls.Add(B("&Desconectar todos", (o, e) => { foreach (var c in integ()) EncStop(c); refrescar(); }));
                r.Controls.Add(B("&Copiar URL seleccionada", (o, e) => { var l = integ(); int s = lb.SelectedIndex; if (s >= 0 && s < l.Count) { try { Clipboard.SetText(EncUrl(l[s])); Aviso("Dirección copiada: " + EncUrl(l[s]), true); } catch { Aviso("No se pudo copiar. La dirección es " + EncUrl(l[s]), true); } } }));
                r.Controls.Add(B("&Expulsar al oyente elegido", (o, e) => { var l = integ(); int s = lb.SelectedIndex; if (s >= 0 && s < l.Count && lo.SelectedIndex >= 0) { var x = eng.EncGet(l[s].Id); if (x != null && x.V != null) { x.V.Expulsar(lo.SelectedIndex); Aviso("Oyente expulsado.", true); } } }));
                p.Controls.Add(r);
                p.Controls.Add(B("Configurar distribución mediante &puente", (o, e) =>
                {
                    Aviso("Un puente lleva tu emisión a otro servidor para repartir oyentes. Se crea como un encoder externo: elige Icecast o Shoutcast (con su versión) y escribe los datos del servidor de destino.", true);
                    var c = new EncoderCfg { Nombre = "Puente", Tipo = "Icecast" }; if (EncoderDlg(f, "Configurar encoder de puente", c)) { cfg.Encoders.Add(c); cfg.Guardar(); Aviso("Encoder de puente añadido en la pestaña Encoders.", true); }
                }));
                var tm = new System.Windows.Forms.Timer { Interval = 1000 }; tm.Tick += (o, e) => { if (p.IsDisposed || f.IsDisposed) { tm.Stop(); return; } refrescar(); }; tm.Start();
                refrescar();
            }
        }
    }
}
