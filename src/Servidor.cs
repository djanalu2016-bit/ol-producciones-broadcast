using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using NAudio.Wave;

namespace OLProducciones.Broadcast
{
    /// <summary>Servidor integrado propio. Recibe el audio de la mezcla, lo codifica a MP3 y lo reparte
    /// a los oyentes por HTTP, al estilo Icecast (punto de montaje) o Shoutcast (ICY en la raiz).
    /// Solo escucha en el puerto que el usuario elige y solo entrega la emision.</summary>
    class ServidorIntegrado : AsyncSink
    {
        public string Tipo = "Icecast", Mount = "/radio", Nombre = "Ol Producciones", Genero = "Variado", Url = "https://olproducciones.com";
        public int Puerto = 8000, Kbps = 128, Max = 100; public bool Publico = true;
        public volatile string Song = ""; public bool Mono, Meta = true; public Func<string, string, bool> Auth; public System.Security.Cryptography.X509Certificates.X509Certificate2 Cert;

        public class Oyente
        {
            public string Ip = ""; public DateTime Desde = DateTime.Now; public volatile bool Expulsar; public long Bytes;
            public readonly BlockingCollection<byte[]> Cola = new BlockingCollection<byte[]>(new ConcurrentQueue<byte[]>(), 300);
            public bool Meta; public int MetaInt = 16000; public string UltimaCancion = "\u0001";
        }
        readonly List<Oyente> oyentes = new List<Oyente>(); readonly object lk = new object();
        public int Cuantos { get { lock (lk) return oyentes.Count; } }
        public List<string> Lista() { lock (lk) return oyentes.Select(o => o.Ip + ", conectado desde " + o.Desde.ToString("HH:mm:ss") + ", " + (o.Bytes / 1024) + " kilobytes").ToList(); }
        public void Expulsar(int i) { lock (lk) { if (i >= 0 && i < oyentes.Count) oyentes[i].Expulsar = true; } }
        public string Direccion()
        {
            string ip = "localhost";
            try { foreach (var a in Dns.GetHostEntry(Dns.GetHostName()).AddressList) if (a.AddressFamily == AddressFamily.InterNetwork) { ip = a.ToString(); break; } } catch { }
            return (Cert != null ? "https://" : "http://") + ip + ":" + Puerto + (Tipo == "Icecast" ? Mount : "/");
        }

        sealed class Difusor : Stream
        {
            readonly ServidorIntegrado s; public Difusor(ServidorIntegrado s) { this.s = s; }
            public override bool CanRead { get { return false; } }
            public override bool CanSeek { get { return false; } }
            public override bool CanWrite { get { return true; } }
            public override long Length { get { throw new NotSupportedException(); } }
            public override long Position { get { throw new NotSupportedException(); } set { throw new NotSupportedException(); } }
            public override void Flush() { }
            public override int Read(byte[] b, int o, int c) { throw new NotSupportedException(); }
            public override long Seek(long o, SeekOrigin r) { throw new NotSupportedException(); }
            public override void SetLength(long v) { throw new NotSupportedException(); }
            public override void Write(byte[] b, int o, int c) { var t = new byte[c]; Array.Copy(b, o, t, 0, c); s.Difundir(t); }
        }
        void Difundir(byte[] b)
        {
            lock (lk) { foreach (var o in oyentes) { if (!o.Cola.TryAdd(b)) o.Expulsar = true; } }
        }

        protected override void Loop()
        {
            TcpListener l = null; NAudio.Lame.LameMP3FileWriter enc = null;
            try
            {
                l = new TcpListener(IPAddress.Any, Puerto); l.Start();
                Say("Servidor integrado activo en el puerto " + Puerto + ", tipo " + Tipo + ".");
                var acc = new Thread(() =>
                {
                    while (run)
                    {
                        try { if (!l.Pending()) { Thread.Sleep(40); continue; } var c = l.AcceptTcpClient(); ThreadPool.QueueUserWorkItem(_ => Atender(c)); }
                        catch { Thread.Sleep(100); }
                    }
                }) { IsBackground = true, Name = "ServidorAceptar" };
                acc.Start();
                enc = new NAudio.Lame.LameMP3FileWriter(new Difusor(this), new WaveFormat(44100, 16, Mono ? 1 : 2), Kbps);
                while (run) { byte[] blk; if (Pop(out blk)) enc.Write(blk, 0, blk.Length); else Thread.Sleep(10); }
            }
            catch (SocketException) { Say("No se pudo abrir el puerto " + Puerto + ". Puede que otro programa lo esté usando. Elige otro puerto."); }
            catch (Exception ex) { Say("El servidor integrado se detuvo: " + ex.Message); }
            finally
            {
                run = false;
                try { if (enc != null) enc.Dispose(); } catch { }
                try { if (l != null) l.Stop(); } catch { }
                lock (lk) { foreach (var o in oyentes) o.Expulsar = true; }
                Say("Servidor integrado detenido.");
            }
        }

        static string Json(string s) { return (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\""); }
        void Atender(TcpClient c)
        {
            Oyente me = null;
            try
            {
                c.ReceiveTimeout = 5000; c.SendTimeout = 5000; c.NoDelay = true;
                Stream st = c.GetStream();
                if (Cert != null) { var ss = new System.Net.Security.SslStream(st, false); ss.AuthenticateAsServer(Cert, false, (System.Security.Authentication.SslProtocols)(3072 | 12288), false); st = ss; }
                var sb = new StringBuilder();
                while (sb.Length < 8192) { int b = st.ReadByte(); if (b < 0) break; sb.Append((char)b); if (sb.Length >= 4 && sb.ToString(sb.Length - 4, 4) == "\r\n\r\n") break; }
                string head = sb.ToString(); var lines = head.Split(new[] { "\r\n" }, StringSplitOptions.None);
                var rq = lines[0].Split(' '); if (rq.Length < 2 || rq[0] != "GET") { Enviar(st, "HTTP/1.0 405 Method Not Allowed\r\n\r\n"); return; }
                string path = rq[1]; int q = path.IndexOf('?'); if (q >= 0) path = path.Substring(0, q);
                bool meta = Meta && head.ToLowerInvariant().Contains("icy-metadata: 1"); bool nav = head.Contains("Mozilla");
                string ip = ((IPEndPoint)c.Client.RemoteEndPoint).Address.ToString();
                if (path == "/status" || path == "/status-json.xsl") { string j = "{\"servidor\":\"Ol Producciones Broadcast\",\"tipo\":\"" + Tipo + "\",\"oyentes\":" + Cuantos + ",\"maximo\":" + Max + ",\"cancion\":\"" + Json(Song) + "\"}"; Enviar(st, "HTTP/1.0 200 OK\r\nContent-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n\r\n" + j); return; }
                if (path == "/7.html") { Enviar(st, "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\n\r\n<html><body>" + Cuantos + ",1," + Max + "," + Max + "," + Cuantos + "," + Kbps + "," + System.Net.WebUtility.HtmlEncode(Song) + "</body></html>"); return; }
                bool ok = Tipo == "Icecast" ? string.Equals(path, Mount, StringComparison.OrdinalIgnoreCase) : (path == "/" || path.StartsWith("/;") || path == "/stream");
                if (!ok) { Enviar(st, "HTTP/1.0 404 Not Found\r\nContent-Type: text/plain\r\n\r\nNo hay emisión en esa dirección."); return; }
                if (Tipo != "Icecast" && path == "/" && nav) { Enviar(st, "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n\r\n<html><body><h1>" + System.Net.WebUtility.HtmlEncode(Nombre) + "</h1><p>Oyentes: " + Cuantos + ". Suena: " + System.Net.WebUtility.HtmlEncode(Song) + "</p><p>Abre esta dirección en tu reproductor.</p></body></html>"); return; }
                if (Auth != null)
                {
                    string user = "", pass = ""; bool okA = false;
                    foreach (var ln in lines) if (ln.StartsWith("Authorization: Basic ", StringComparison.OrdinalIgnoreCase)) { try { var d = Encoding.UTF8.GetString(Convert.FromBase64String(ln.Substring(21).Trim())); int cp = d.IndexOf(':'); if (cp >= 0) { user = d.Substring(0, cp); pass = d.Substring(cp + 1); okA = Auth(user, pass); } } catch { } }
                    if (!okA) { Enviar(st, "HTTP/1.0 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"" + Nombre.Replace("\"", "") + "\"\r\n\r\nHace falta usuario y contraseña."); return; }
                }
                lock (lk) { if (oyentes.Count >= Max) { Enviar(st, "HTTP/1.0 503 Server Full\r\n\r\nServidor lleno."); return; } me = new Oyente { Ip = ip, Meta = meta }; oyentes.Add(me); }
                string h = (Tipo == "Icecast" ? "HTTP/1.0 200 OK\r\nContent-Type: audio/mpeg\r\n" : "ICY 200 OK\r\ncontent-type: audio/mpeg\r\n") + "icy-name:" + Nombre + "\r\nicy-genre:" + Genero + "\r\nicy-url:" + Url + "\r\nicy-pub:" + (Publico ? 1 : 0) + "\r\nicy-br:" + Kbps + "\r\nCache-Control: no-cache\r\n" + (meta ? "icy-metaint:" + me.MetaInt + "\r\n" : "") + "\r\n";
                Enviar(st, h); c.SendTimeout = 8000;
                int cnt = 0;
                while (run && !me.Expulsar)
                {
                    byte[] ch; if (!me.Cola.TryTake(out ch, 1000)) continue;
                    int off = 0;
                    while (off < ch.Length)
                    {
                        if (!me.Meta) { st.Write(ch, off, ch.Length - off); off = ch.Length; break; }
                        int n = Math.Min(me.MetaInt - cnt, ch.Length - off); st.Write(ch, off, n); off += n; cnt += n;
                        if (cnt == me.MetaInt) { cnt = 0; string sg = Song; if (sg != me.UltimaCancion) { me.UltimaCancion = sg; var t = Encoding.UTF8.GetBytes("StreamTitle='" + sg.Replace("'", " ") + "';"); int blocks = (t.Length + 15) / 16; var mb = new byte[1 + blocks * 16]; mb[0] = (byte)blocks; Array.Copy(t, 0, mb, 1, t.Length); st.Write(mb, 0, mb.Length); } else st.WriteByte(0); }
                    }
                    me.Bytes += ch.Length;
                }
            }
            catch { }
            finally { if (me != null) lock (lk) oyentes.Remove(me); try { c.Close(); } catch { } }
        }
        static void Enviar(Stream s, string t) { var b = Encoding.UTF8.GetBytes(t); s.Write(b, 0, b.Length); s.Flush(); }
    }
}
