// Todos los derechos reservados. Osvaldo Luis Ortiz Martinez y Ana Lucia Nunez Iza, en nombre de Ol Producciones.
using System;
using System.Globalization;
using System.IO;
using System.Net.Sockets;
using System.Security;
using System.Text;

namespace OLProducciones.Broadcast
{
    /// <summary>
    /// Fuente (emisor) para un servidor SHOUTcast DNAS v2 con el protocolo Ultravox 2.1.
    /// La clave solo se recibe al construir el objeto y se usa para cifrar la autenticación. No se guarda en archivos ni se muestra en mensajes.
    /// </summary>
    public sealed class ShoutcastV2 : IDisposable
    {
        private const int MaxCarga = 16000;
        private readonly string _host;
        private readonly int _port;
        private readonly int _sid;
        private readonly string _clave;
        private readonly object _lock = new object();
        private TcpClient _tcp;
        private NetworkStream _red;
        private volatile bool _conectado;

        public ShoutcastV2(string host, int port, string idStream, string clave)
        {
            if (string.IsNullOrWhiteSpace(host)) throw new ArgumentException("Falta el servidor.", "host");
            if (port < 1 || port > 65535) throw new ArgumentOutOfRangeException("port", "El puerto debe estar entre 1 y 65535.");
            int sid;
            if (!int.TryParse(idStream, NumberStyles.None, CultureInfo.InvariantCulture, out sid) || sid < 1)
                throw new ArgumentException("El identificador del flujo debe ser un número de 1 a 2147483647.", "idStream");
            if (string.IsNullOrEmpty(clave)) throw new ArgumentException("Falta la clave.", "clave");
            _host = host.Trim();
            _port = port;
            _sid = sid;
            _clave = clave;
            TiempoEsperaMs = 10000;
            BitrateKbps = 128;
        }

        /// <summary>Velocidad del MP3 que se va a enviar, en kbps (máximo 320).</summary>
        public int BitrateKbps { get; set; }
        /// <summary>Nombre de la emisora, opcional. Se envía como ICY-NAME.</summary>
        public string NombreEmisora { get; set; }
        /// <summary>Tiempo máximo de espera de red, en milisegundos.</summary>
        public int TiempoEsperaMs { get; set; }
        public bool Conectado { get { return _conectado; } }

        /// <summary>Mensajes de estado en español, legibles por lector de pantalla. Puede llegar desde otro hilo.</summary>
        public event Action<string> Estado;

        private void Avisar(string t)
        {
            Action<string> h = Estado;
            if (h == null) return;
            try { h(t); } catch { }
        }

        public void Conectar()
        {
            lock (_lock)
            {
                if (_conectado) throw new InvalidOperationException("Ya está conectado.");
                Avisar("Conectando con el servidor " + _host + ", puerto " + _port + ".");
                try
                {
                    _tcp = new TcpClient();
                    _tcp.ReceiveTimeout = TiempoEsperaMs;
                    _tcp.SendTimeout = TiempoEsperaMs;
                    IAsyncResult ar = _tcp.BeginConnect(_host, _port, null, null);
                    if (!ar.AsyncWaitHandle.WaitOne(TiempoEsperaMs)) throw new IOException("El servidor no respondió a tiempo.");
                    _tcp.EndConnect(ar);
                    _tcp.NoDelay = true;
                    _red = _tcp.GetStream();

                    // 1. Pedir la llave de cifrado.
                    Enviar(0x1, 0x009, "2.1");
                    string r = Esperar(0x1, 0x009, "la llave de cifrado");
                    if (!r.StartsWith("ACK:", StringComparison.Ordinal)) throw Rechazo("la llave de cifrado", r);
                    string llave = r.Substring(4);

                    // 2. Autenticar. El usuario (DJ) va vacío; la clave va cifrada con XTEA.
                    Enviar(0x1, 0x001, "2.1:" + _sid.ToString(CultureInfo.InvariantCulture) + ":" + Cifrar("", llave) + ":" + Cifrar(_clave, llave));
                    r = Esperar(0x1, 0x001, "la autenticación");
                    if (!r.StartsWith("ACK", StringComparison.Ordinal)) throw Rechazo("la autenticación (revise el identificador del flujo y la clave)", r);

                    // 3. Configurar el flujo.
                    int kbps = Math.Max(8, Math.Min(320, BitrateKbps));
                    Paso(0x040, "audio/mpeg", "el tipo de audio");
                    Paso(0x002, kbps.ToString(CultureInfo.InvariantCulture) + ":" + kbps.ToString(CultureInfo.InvariantCulture), "la velocidad");
                    Paso(0x003, "64:16", "el tamaño del búfer");
                    Paso(0x008, "16377:1024", "el tamaño máximo de mensaje");
                    if (!string.IsNullOrWhiteSpace(NombreEmisora)) Paso(0x100, NombreEmisora, "el nombre de la emisora");

                    // 4. Pasar a modo de datos.
                    Enviar(0x1, 0x004, null);
                    r = Esperar(0x1, 0x004, "el paso a modo de datos");
                    if (!r.StartsWith("ACK", StringComparison.Ordinal)) throw Rechazo("el paso a modo de datos", r);

                    _conectado = true;
                    Avisar("Conectado. Transmitiendo al flujo " + _sid + ".");
                }
                catch (Exception ex)
                {
                    Liberar();
                    Exception tr = Traducida(ex);
                    Avisar("No se pudo conectar. " + tr.Message);
                    if (ReferenceEquals(tr, ex)) throw;
                    throw tr;
                }
            }
        }

        private void Paso(int tipo, string carga, string que)
        {
            Enviar(0x1, tipo, carga);
            string r = Esperar(0x1, tipo, que);
            if (!r.StartsWith("ACK", StringComparison.Ordinal)) throw Rechazo(que, r);
        }

        private static IOException Rechazo(string que, string respuesta)
        {
            string motivo = respuesta;
            if (motivo.StartsWith("NAK", StringComparison.Ordinal)) motivo = motivo.Substring(3).TrimStart(':', ' ');
            return new IOException("El servidor rechazó " + que + ": " + motivo);
        }

        /// <summary>Envía n bytes de MP3 ya codificado.</summary>
        public void Enviar(byte[] mp3, int n)
        {
            if (mp3 == null) throw new ArgumentNullException("mp3");
            if (n < 0 || n > mp3.Length) throw new ArgumentOutOfRangeException("n");
            lock (_lock)
            {
                if (!_conectado) throw new InvalidOperationException("No hay conexión con el servidor.");
                try
                {
                    int pos = 0;
                    while (pos < n)
                    {
                        int k = Math.Min(MaxCarga, n - pos);
                        EscribirMensaje(0x7, 0x000, mp3, pos, k);
                        pos += k;
                    }
                }
                catch (Exception ex)
                {
                    Liberar();
                    Exception tr = Traducida(ex);
                    Avisar("Se perdió la conexión con el servidor. " + tr.Message);
                    if (ReferenceEquals(tr, ex)) throw;
                    throw tr;
                }
            }
        }

        /// <summary>Envía el título del tema que suena.</summary>
        public void Metadatos(string tema)
        {
            if (tema == null) tema = "";
            lock (_lock)
            {
                if (!_conectado) throw new InvalidOperationException("No hay conexión con el servidor.");
                string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\" ?><metadata><TIT2>"
                    + SecurityElement.Escape(tema) + "</TIT2></metadata>";
                byte[] x = Encoding.UTF8.GetBytes(xml);
                if (x.Length > MaxCarga - 8) throw new ArgumentException("El título es demasiado largo.", "tema");
                byte[] carga = new byte[6 + x.Length]; // sin NUL final: el DNAS rechaza el XML si lo lleva
                carga[1] = 1; carga[3] = 1; carga[5] = 1; // id 1, 1 parte, índice 1
                Buffer.BlockCopy(x, 0, carga, 6, x.Length);
                try { EscribirMensaje(0x3, 0x902, carga, 0, carga.Length); }
                catch (Exception ex)
                {
                    Liberar();
                    Exception tr = Traducida(ex);
                    Avisar("Se perdió la conexión con el servidor. " + tr.Message);
                    if (ReferenceEquals(tr, ex)) throw;
                    throw tr;
                }
            }
        }

        public void Cerrar()
        {
            bool estaba;
            lock (_lock)
            {
                estaba = _conectado;
                if (_conectado)
                {
                    try { EscribirMensaje(0x1, 0x005, new byte[0], 0, 0); } catch { }
                }
                Liberar();
            }
            if (estaba) Avisar("Desconectado del servidor.");
        }

        public void Dispose() { Cerrar(); }

        /// <summary>Convierte los errores de red de .NET (en inglés) en un IOException con texto en español. Los errores propios ya están en español y se devuelven tal cual.</summary>
        internal static Exception Traducida(Exception ex)
        {
            for (Exception e = ex; e != null; e = e.InnerException)
            {
                SocketException se = e as SocketException;
                if (se == null) continue;
                string t;
                switch (se.SocketErrorCode)
                {
                    case SocketError.ConnectionRefused: t = "El servidor rechazó la conexión. Revise que esté encendido y que el puerto sea el correcto."; break;
                    case SocketError.TimedOut: t = "El servidor no respondió a tiempo."; break;
                    case SocketError.ConnectionReset: t = "El servidor cortó la conexión."; break;
                    case SocketError.ConnectionAborted: t = "Se cerró la conexión."; break;
                    case SocketError.HostNotFound:
                    case SocketError.NoData:
                    case SocketError.TryAgain: t = "No se encontró el servidor. Revise el nombre o la dirección."; break;
                    case SocketError.HostUnreachable:
                    case SocketError.NetworkUnreachable:
                    case SocketError.NetworkDown: t = "No hay ruta de red hacia el servidor. Revise su conexión a internet."; break;
                    case SocketError.Shutdown:
                    case SocketError.NotConnected: t = "La conexión ya no está abierta."; break;
                    default: t = "Falló la conexión de red (código " + (int)se.SocketErrorCode + ")."; break;
                }
                return new IOException(t, ex);
            }
            if (ex is ObjectDisposedException) return new IOException("La conexión ya estaba cerrada.", ex);
            if (ex is TimeoutException) return new IOException("El servidor no respondió a tiempo.", ex);
            return ex;
        }

        private void Liberar()
        {
            _conectado = false;
            if (_red != null) { try { _red.Close(); } catch { } _red = null; }
            if (_tcp != null) { try { _tcp.Close(); } catch { } _tcp = null; }
        }

        // ---- Mensajes Ultravox: 0x5A, QoS, clase/tipo (4+12 bits), longitud (16 bits), carga, 0x00 ----

        private void Enviar(int clase, int tipo, string carga)
        {
            byte[] b = carga == null ? new byte[0] : Encoding.UTF8.GetBytes(carga + "\0");
            EscribirMensaje(clase, tipo, b, 0, b.Length);
        }

        private void EscribirMensaje(int clase, int tipo, byte[] carga, int off, int n)
        {
            byte[] m = new byte[6 + n + 1];
            m[0] = 0x5A;
            m[1] = 0;
            m[2] = (byte)((clase << 4) | ((tipo >> 8) & 0x0F));
            m[3] = (byte)(tipo & 0xFF);
            m[4] = (byte)((n >> 8) & 0xFF);
            m[5] = (byte)(n & 0xFF);
            if (n > 0) Buffer.BlockCopy(carga, off, m, 6, n);
            m[6 + n] = 0;
            _red.Write(m, 0, m.Length);
        }

        private string Esperar(int clase, int tipo, string que)
        {
            byte[] h = LeerExacto(6);
            if (h[0] != 0x5A) throw new IOException("Respuesta no válida del servidor.");
            int c = h[2] >> 4;
            int t = ((h[2] & 0x0F) << 8) | h[3];
            int len = (h[4] << 8) | h[5];
            byte[] cuerpo = LeerExacto(len + 1);
            if (c != clase || t != tipo) throw new IOException("Respuesta inesperada del servidor al pedir " + que + ".");
            int fin = len;
            while (fin > 0 && cuerpo[fin - 1] == 0) fin--;
            return Encoding.UTF8.GetString(cuerpo, 0, fin);
        }

        private byte[] LeerExacto(int n)
        {
            byte[] b = new byte[n];
            int pos = 0;
            while (pos < n)
            {
                int k = _red.Read(b, pos, n - pos);
                if (k <= 0) throw new IOException("El servidor cerró la conexión.");
                pos += k;
            }
            return b;
        }

        // ---- XTEA como en Ultravox 2.1: llave de 16 bytes (relleno con ceros), datos en bloques de 8 bytes, salida en hexadecimal ----

        internal static string Cifrar(string texto, string llave)
        {
            byte[] kb = new byte[16];
            byte[] ks = Encoding.UTF8.GetBytes(llave ?? "");
            Buffer.BlockCopy(ks, 0, kb, 0, Math.Min(16, ks.Length));
            uint[] k = new uint[4];
            for (int i = 0; i < 4; i++) k[i] = Grande(kb, i * 4);
            byte[] d = Encoding.UTF8.GetBytes(texto ?? "");
            int tam = d.Length;
            if (tam % 8 != 0) tam += 8 - tam % 8;
            Array.Resize(ref d, tam);
            StringBuilder sb = new StringBuilder();
            for (int x = 0; x < tam; x += 8)
            {
                uint v0 = Grande(d, x), v1 = Grande(d, x + 4), sum = 0;
                const uint delta = 0x9E3779B9;
                unchecked
                {
                    for (int i = 0; i < 32; i++)
                    {
                        v0 += (((v1 << 4) ^ (v1 >> 5)) + v1) ^ (sum + k[sum & 3]);
                        sum += delta;
                        v1 += (((v0 << 4) ^ (v0 >> 5)) + v0) ^ (sum + k[(sum >> 11) & 3]);
                    }
                }
                sb.Append(v0.ToString("x8", CultureInfo.InvariantCulture));
                sb.Append(v1.ToString("x8", CultureInfo.InvariantCulture));
            }
            return sb.ToString();
        }

        private static uint Grande(byte[] b, int o)
        {
            return ((uint)b[o] << 24) | ((uint)b[o + 1] << 16) | ((uint)b[o + 2] << 8) | b[o + 3];
        }
    }
}
