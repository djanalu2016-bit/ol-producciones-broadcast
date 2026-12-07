using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace OLProducciones.Broadcast
{
    /// <summary>Lee version-windows.json del repo publico, descarga el instalador, verifica su SHA-256 y lo ejecuta en modo /actualizar.</summary>
    public static class Actualizador
    {
        public const string UrlVersion = "https://raw.githubusercontent.com/djanalu2016-bit/ol-producciones-broadcast/main/version-windows.json";
        const int Max = 60 * 1024 * 1024;
        public class Datos { public Version Version; public string Nombre, Url, Sha, Notas; }

        static byte[] Bajar(string u, int max)
        {
            try { ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072 | (SecurityProtocolType)12288; } catch { ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12; }
            var rq = (HttpWebRequest)WebRequest.Create(u);
            rq.UserAgent = "OlProduccionesBroadcast-Actualizador"; rq.Timeout = 30000; rq.ReadWriteTimeout = 30000;
            rq.Headers["Cache-Control"] = "no-cache";
            using (var rs = (HttpWebResponse)rq.GetResponse())
            using (var st = rs.GetResponseStream())
            using (var ms = new MemoryStream())
            {
                var buf = new byte[16384]; int n;
                while ((n = st.Read(buf, 0, buf.Length)) > 0) { ms.Write(buf, 0, n); if (ms.Length > max) throw new IOException("demasiado grande"); }
                return ms.ToArray();
            }
        }
        public static Version Instalada() { try { return System.Reflection.Assembly.GetExecutingAssembly().GetName().Version; } catch { return new Version(0, 0); } }
        public static string Texto() { var v = Instalada(); return v.Major + "." + v.Minor + "." + Math.Max(v.Build, 0); }

        public const string UrlDesarrollo = "https://raw.githubusercontent.com/djanalu2016-bit/ol-producciones-broadcast/main/version-windows-desarrollo.json";
        public static bool Desarrollo = true;
        public static string Estado = ""; public static bool Fallo = false;
        public static Datos Buscar()
        {
            Estado = ""; Fallo = false;
            var a = Leer(UrlVersion);
            if (Desarrollo) { var b = Leer(UrlDesarrollo); if (b != null && (a == null || b.Version > a.Version)) a = b; }
            return a;
        }
        static Datos Leer(string url)
        {
            try
            {
                string txt = Encoding.UTF8.GetString(Bajar(url + "?t=" + DateTime.UtcNow.Ticks, 1024 * 1024));
                var j = new JavaScriptSerializer().Deserialize<System.Collections.Generic.Dictionary<string, object>>(txt);
                var d = new Datos();
                d.Nombre = Convert.ToString(j["versionName"]); d.Version = new Version(d.Nombre);
                d.Url = Convert.ToString(j["installer_url"]); d.Sha = Convert.ToString(j["sha256"]).ToLowerInvariant();
                d.Notas = j.ContainsKey("notas") ? Convert.ToString(j["notas"]) : "";
                var ins = Instalada();
                var v = new Version(d.Version.Major, d.Version.Minor, Math.Max(d.Version.Build, 0));
                var i2 = new Version(ins.Major, ins.Minor, Math.Max(ins.Build, 0));
                return v > i2 ? d : null;
            }
            catch (Exception ex) { if (url == UrlVersion) { Fallo = true; Estado = "No se pudo consultar la versión nueva: " + ex.Message; } return null; }
        }
        public static string Descargar(Datos d)
        {
            try
            {
                byte[] b = Bajar(d.Url, Max);
                string h; using (var sha = SHA256.Create()) h = BitConverter.ToString(sha.ComputeHash(b)).Replace("-", "").ToLowerInvariant();
                if (d.Sha.Length == 0 || h != d.Sha) { Fallo = true; Estado = "La descarga de la versión " + d.Nombre + " no coincide con la huella oficial. No se instaló nada."; return null; }
                string ruta = Path.Combine(Path.GetTempPath(), "Instalar-Ol-Producciones-Broadcast-" + d.Nombre + ".exe");
                File.WriteAllBytes(ruta, b); return ruta;
            }
            catch (Exception ex) { Fallo = true; Estado = "No se pudo descargar la versión " + d.Nombre + ": " + ex.Message; return null; }
        }
        public static void Lanzar(string ruta) { Process.Start(new ProcessStartInfo(ruta, "/actualizar") { UseShellExecute = true }); }
    }
}
