// Todos los derechos reservados. Osvaldo Luis Ortiz Martinez y Ana Lucia Nunez Iza, en nombre de Ol Producciones.
using System;
using System.Globalization;
using System.Text;
using System.IO;
using System.Net;
using System.Threading;
using NAudio.Wave;

namespace OLProducciones.Broadcast
{
    public interface IRetransmision : IFuenteAudio
    {
        string Url { get; set; }
        bool Reconectar { get; set; }
    }

    /// <summary>Decodifica un cuadro MP3 a PCM. Se separa para poder probar sin Windows.</summary>
    public interface IDecodificadorMp3 : IDisposable
    {
        /// <summary>Formato del PCM que entrega Decodificar (PCM 16 bits o float 32 bits).</summary>
        WaveFormat Formato { get; }
        /// <summary>Escribe el PCM en destino y devuelve los bytes escritos.</summary>
        int Decodificar(Mp3Frame cuadro, byte[] destino);
    }

    /// <summary>Decodificador por defecto: ACM de Windows, incluido en NAudio. Solo funciona en Windows.</summary>
    public sealed class DecodificadorAcm : IDecodificadorMp3
    {
        private readonly AcmMp3FrameDecompressor _d;

        public DecodificadorAcm(Mp3Frame primero)
        {
            if (primero == null) throw new ArgumentNullException("primero");
            Mp3WaveFormat wf = new Mp3WaveFormat(primero.SampleRate,
                primero.ChannelMode == ChannelMode.Mono ? 1 : 2, primero.FrameLength, primero.BitRate);
            _d = new AcmMp3FrameDecompressor(wf);
            Formato = _d.OutputFormat;
        }

        public WaveFormat Formato { get; private set; }

        public int Decodificar(Mp3Frame cuadro, byte[] destino)
        {
            return _d.DecompressFrame(cuadro, destino, 0);
        }

        public void Dispose() { _d.Dispose(); }
    }

    /// <summary>Envuelve un flujo de red (sin posición) para que NAudio pueda leer cuadros MP3. Solo lectura hacia adelante.</summary>
    internal sealed class FlujoAdelante : Stream
    {
        private readonly Stream _s;
        private long _pos;
        public FlujoAdelante(Stream s) { _s = s; }
        public override bool CanRead { get { return true; } }
        public override bool CanSeek { get { return false; } }
        public override bool CanWrite { get { return false; } }
        public override long Length { get { return long.MaxValue; } }
        public override long Position { get { return _pos; } set { throw new NotSupportedException(); } }
        public override int Read(byte[] buffer, int offset, int count)
        {
            int k = _s.Read(buffer, offset, count);
            _pos += k;
            return k;
        }
        public override void Flush() { }
        public override long Seek(long offset, SeekOrigin origin) { throw new NotSupportedException(); }
        public override void SetLength(long value) { throw new NotSupportedException(); }
        public override void Write(byte[] buffer, int offset, int count) { throw new NotSupportedException(); }
    }

    /// <summary>Recibe un flujo MP3 por HTTP o HTTPS y lo entrega como fuente de audio, con reconexión automática.</summary>
    /// <summary>Quita de un flujo Icecast/Shoutcast los bloques de metadatos (Icy-MetaData) y avisa del título.</summary>
    internal sealed class FlujoIcy : Stream
    {
        private readonly Stream _s;
        private readonly int _intervalo;
        private int _hastaMeta;
        private long _pos;
        public event Action<string> Titulo;

        public FlujoIcy(Stream s, int intervalo) { _s = s; _intervalo = intervalo; _hastaMeta = intervalo; }
        public override bool CanRead { get { return true; } }
        public override bool CanSeek { get { return false; } }
        public override bool CanWrite { get { return false; } }
        public override long Length { get { return long.MaxValue; } }
        public override long Position { get { return _pos; } set { throw new NotSupportedException(); } }

        private bool LeerExacto(byte[] b, int n)
        {
            int t = 0;
            while (t < n) { int r = _s.Read(b, t, n - t); if (r <= 0) return false; t += r; }
            return true;
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            if (count <= 0) return 0;
            if (_hastaMeta == 0)
            {
                int largo = _s.ReadByte();
                if (largo < 0) return 0;
                if (largo > 0)
                {
                    byte[] m = new byte[largo * 16];
                    if (!LeerExacto(m, m.Length)) return 0;
                    string t = Retransmision.ExtraerTitulo(DecodificarMeta(m));
                    Action<string> h = Titulo;
                    if (t != null && h != null) { try { h(t); } catch { } }
                }
                _hastaMeta = _intervalo;
            }
            int r = _s.Read(buffer, offset, Math.Min(count, _hastaMeta));
            if (r > 0) { _hastaMeta -= r; _pos += r; }
            return r;
        }

        private static string DecodificarMeta(byte[] m)
        {
            int n = m.Length;
            while (n > 0 && m[n - 1] == 0) n--;
            try { return new UTF8Encoding(false, true).GetString(m, 0, n); }
            catch (ArgumentException) { return Encoding.GetEncoding(28591).GetString(m, 0, n); }
        }

        public override void Flush() { }
        public override long Seek(long offset, SeekOrigin origin) { throw new NotSupportedException(); }
        public override void SetLength(long value) { throw new NotSupportedException(); }
        public override void Write(byte[] buffer, int offset, int count) { throw new NotSupportedException(); }
    }

    public sealed class Retransmision : IRetransmision, IMarcaDucking
    {
        private readonly BufferAnillo _anillo = new BufferAnillo(FormatoSalida.Hz * 2 * 8);
        private readonly ConversorSalida _conv = new ConversorSalida();
        private readonly Func<Mp3Frame, IDecodificadorMp3> _fabrica;
        private readonly object _lock = new object();
        private readonly ManualResetEvent _salir = new ManualResetEvent(false);
        private readonly WaveFormat _formato = FormatoSalida.Crear();
        private Thread _hilo;
        private HttpWebRequest _req;
        private volatile bool _cancel;
        private volatile bool _iniciada;
        private volatile bool _abierta = true;
        private volatile bool _conectado;
        private long _ultimoDato = -1;
        private float _nivel = 1f;
        private bool _hayAudio;
        private volatile bool _audioSesion;
        private string _url;

        /// <summary>Segundos de audio que se guardan antes de frenar la lectura del flujo.</summary>
        private const int LimiteSegundos = 4;

        public Retransmision(string nombre, string url)
            : this(nombre, url, delegate (Mp3Frame f) { return new DecodificadorAcm(f); })
        {
        }

        public Retransmision(string nombre, string url, Func<Mp3Frame, IDecodificadorMp3> fabricaDecodificador)
        {
            if (string.IsNullOrWhiteSpace(nombre)) throw new ArgumentException("La retransmisión necesita un nombre.", "nombre");
            if (fabricaDecodificador == null) throw new ArgumentNullException("fabricaDecodificador");
            Nombre = nombre;
            _url = url;
            _fabrica = fabricaDecodificador;
            Reconectar = true;
        }

        public string Nombre { get; private set; }
        public WaveFormat Formato { get { return _formato; } }
        public bool Reconectar { get; set; }
        public bool Ducking { get; set; }
        public bool Abierta { get { return _abierta; } set { _abierta = value; } }

        /// <summary>Primera espera entre reintentos, en milisegundos. Se duplica en cada fallo.</summary>
        public int EsperaInicialMs { get; set; } = 1000;
        /// <summary>Tope de la espera entre reintentos, en milisegundos.</summary>
        public int EsperaMaximaMs { get; set; } = 60000;
        /// <summary>Última espera calculada antes de reintentar, en milisegundos. Sirve para pruebas.</summary>
        public int UltimaEsperaMs { get; private set; }
        /// <summary>Cantidad de intentos de conexión hechos desde Iniciar.</summary>
        public int Intentos { get { return Thread.VolatileRead(ref _intentos); } }
        private int _intentos;

        internal Func<long> Reloj = Tiempo.AhoraMs;

        public string Url
        {
            get { return _url; }
            set { _url = value; }
        }

        public float Nivel
        {
            get { return _nivel; }
            set
            {
                if (float.IsNaN(value) || value < 0f) value = 0f;
                if (value > 1f) value = 1f;
                _nivel = value;
            }
        }

        public bool Conectada { get { return _conectado; } }

        public bool Activa
        {
            get
            {
                if (!_iniciada || !_conectado) return false;
                long u = _ultimoDato;
                return u >= 0 && (Reloj() - u < 3000 || _anillo.Disponible > 0);
            }
        }

        public event Action<string> Aviso;

        /// <summary>Título de la canción que informa la emisora (Icy-MetaData), en texto. Vacío si no informa.</summary>
        public string Titulo { get { return _titulo; } }
        private volatile string _titulo = "";
        /// <summary>Se produce cuando cambia el título. El texto es el título nuevo.</summary>
        public event Action<string> TituloCambio;

        /// <summary>Saca el título de un bloque de metadatos Icy ("StreamTitle='...';"). Null si no trae título.</summary>
        public static string ExtraerTitulo(string meta)
        {
            if (string.IsNullOrEmpty(meta)) return null;
            const string clave = "StreamTitle='";
            int i = meta.IndexOf(clave, StringComparison.Ordinal);
            if (i < 0) return null;
            i += clave.Length;
            int f = meta.IndexOf("';", i, StringComparison.Ordinal);
            if (f < 0) f = meta.LastIndexOf('\'');
            if (f < i) f = meta.Length;
            return meta.Substring(i, f - i).Trim();
        }

        private void PonerTitulo(string t)
        {
            if (t == null || t == _titulo) return;
            _titulo = t;
            Action<string> h = TituloCambio;
            if (h != null) { try { h(t); } catch { } }
            if (t.Length > 0) Avisar("Retransmisión " + Nombre + ": suena " + t + ".");
        }

        private void Avisar(string t)
        {
            Action<string> h = Aviso;
            if (h == null) return;
            try { h(t); } catch { }
        }

        /// <summary>Espera antes del intento número "intento" (0 es el primero): inicial * 2^intento, con tope.</summary>
        public static int CalcularEspera(int intento, int inicialMs, int maximoMs)
        {
            if (inicialMs < 1) inicialMs = 1;
            if (maximoMs < inicialMs) maximoMs = inicialMs;
            long e = inicialMs;
            for (int i = 0; i < intento && e < maximoMs; i++) e *= 2;
            return (int)Math.Min(e, maximoMs);
        }

        public void Iniciar()
        {
            lock (_lock)
            {
                if (_hilo != null) return;
                if (!string.IsNullOrWhiteSpace(_url) && _url.IndexOf("://", StringComparison.Ordinal) < 0)
                    _url = "http://" + _url.Trim(); // sin esquema se asume http
                Uri u;
                if (!Uri.TryCreate(_url, UriKind.Absolute, out u) || (u.Scheme != Uri.UriSchemeHttp && u.Scheme != Uri.UriSchemeHttps))
                    throw new ArgumentException("La dirección debe empezar con http:// o https://");
                _cancel = false;
                _salir.Reset();
                _iniciada = true;
                _intentos = 0;
                _hilo = new Thread(Ciclo);
                _hilo.IsBackground = true;
                _hilo.Name = "Retransmision " + Nombre;
                _hilo.Start();
            }
            Avisar("Retransmisión " + Nombre + ": iniciando.");
        }

        public void Detener()
        {
            Thread h;
            lock (_lock)
            {
                h = _hilo;
                _hilo = null;
                _cancel = true;
                _iniciada = false;
                _salir.Set();
                if (_req != null) { try { _req.Abort(); } catch { } }
            }
            if (h != null && h != Thread.CurrentThread) h.Join(3000);
            _conectado = false;
            _anillo.Vaciar();
            _conv.Reiniciar();
            _ultimoDato = -1;
            _hayAudio = false;
            if (h != null) Avisar("Retransmisión " + Nombre + ": detenida.");
        }

        public int Leer(float[] buf, int n)
        {
            if (buf == null) throw new ArgumentNullException("buf");
            if (n > buf.Length) n = buf.Length;
            if (n <= 0 || !_iniciada) return 0;
            if (!_abierta)
            {
                _anillo.Descartar(n);
                return 0;
            }
            int k = _anillo.Leer(buf, 0, n);
            float g = _nivel;
            for (int i = 0; i < k; i++) buf[i] *= g;
            if (k < n) Array.Clear(buf, k, n - k);
            if (k == 0 && _hayAudio) { _hayAudio = false; Avisar("Retransmisión " + Nombre + ": sin audio."); }
            else if (k > 0) _hayAudio = true;
            return n;
        }

        private void Ciclo()
        {
            int intento = 0;
            while (!_cancel)
            {
                bool huboAudio = false;
                _audioSesion = false;
                Interlocked.Increment(ref _intentos);
                try
                {
                    huboAudio = Sesion();
                    if (!_cancel) Avisar("Retransmisión " + Nombre + ": se cortó la conexión.");
                }
                catch (Exception ex)
                {
                    huboAudio = _audioSesion;
                    if (_cancel) break;
                    Avisar("Retransmisión " + Nombre + ": " + Explicar(ex));
                }
                finally
                {
                    _conectado = false;
                    lock (_lock) { _req = null; }
                }
                if (_cancel) break;
                if (huboAudio) intento = 0;
                if (!Reconectar)
                {
                    Avisar("Retransmisión " + Nombre + ": la reconexión automática está desactivada.");
                    break;
                }
                int espera = CalcularEspera(intento, EsperaInicialMs, EsperaMaximaMs);
                UltimaEsperaMs = espera;
                intento++;
                Avisar("Retransmisión " + Nombre + ": reintentando en "
                    + (espera / 1000.0).ToString("0.#", CultureInfo.GetCultureInfo("es-EC")) + " segundos, intento " + intento + ".");
                if (_salir.WaitOne(espera)) break;
            }
        }

        /// <summary>Convierte un error de red en un mensaje claro en español (certificado, TLS, DNS, HTTP).</summary>
        public static string Explicar(Exception ex)
        {
            WebException w = ex as WebException;
            if (w != null)
            {
                switch (w.Status)
                {
                    case WebExceptionStatus.TrustFailure:
                        return "el certificado de seguridad del servidor no es de confianza o está vencido. Revisa la dirección o prueba con http si la emisora lo ofrece.";
                    case WebExceptionStatus.SecureChannelFailure:
                        return "no se pudo abrir la conexión segura con el servidor. Puede usar una versión de seguridad que este equipo no admite.";
                    case WebExceptionStatus.NameResolutionFailure:
                        return "no se encontró el servidor. Revisa la dirección y tu conexión a internet.";
                    case WebExceptionStatus.ConnectFailure:
                        return "no se pudo conectar con el servidor.";
                    case WebExceptionStatus.Timeout:
                        return "el servidor tardó demasiado en responder.";
                    case WebExceptionStatus.ProtocolError:
                        HttpWebResponse hr = w.Response as HttpWebResponse;
                        return "el servidor respondió con un error" + (hr != null ? " " + (int)hr.StatusCode + " " + hr.StatusDescription : "") + ".";
                }
                if (w.InnerException != null && w.InnerException.Message.IndexOf("certificate", StringComparison.OrdinalIgnoreCase) >= 0)
                    return "el certificado de seguridad del servidor no es válido.";
            }
            return "error. " + ex.Message;
        }

        /// <summary>Fuerza TLS 1.2 (y TLS 1.3 si el sistema lo tiene) además de lo que ya hubiera. Nunca quita protocolos ni acepta certificados inválidos.</summary>
        private static void ActivarTls()
        {
            try { ServicePointManager.SecurityProtocol |= (SecurityProtocolType)(3072 | 12288); return; } catch { }
            try { ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; } catch { }
        }

        // Devuelve true si llegó a entregar audio durante la sesión.
        private bool Sesion()
        {
            bool audio = false;
            ActivarTls();
            HttpWebRequest req = (HttpWebRequest)WebRequest.Create(_url);
            req.UserAgent = "OLProduccionesBroadcast/1.0";
            req.Accept = "audio/mpeg, */*";
            req.Headers["Icy-MetaData"] = "1";
            req.Timeout = 15000;
            req.ReadWriteTimeout = 15000;
            req.AllowAutoRedirect = true;
            lock (_lock)
            {
                if (_cancel) return false;
                _req = req;
            }
            IDecodificadorMp3 dec = null;
            int decHz = 0, decCanales = 0;
            byte[] pcm = new byte[1152 * 4 * 4];
            float[] flt = new float[pcm.Length / 2];
            try
            {
                using (HttpWebResponse resp = (HttpWebResponse)req.GetResponse())
                {
                    string tipo = resp.ContentType ?? "";
                    if (tipo.StartsWith("text/", StringComparison.OrdinalIgnoreCase))
                        throw new IOException("La dirección no entrega un flujo de audio MP3.");
                    Stream crudo = resp.GetResponseStream();
                    int metaint;
                    if (int.TryParse(resp.Headers["icy-metaint"], NumberStyles.None, CultureInfo.InvariantCulture, out metaint) && metaint > 0)
                    {
                        FlujoIcy fi = new FlujoIcy(crudo, metaint);
                        fi.Titulo += PonerTitulo;
                        crudo = fi;
                    }
                    using (Stream st = new FlujoAdelante(crudo))
                    {
                        _titulo = "";
                        _conectado = true;
                        _conv.Reiniciar();
                        Avisar("Retransmisión " + Nombre + ": conectada.");
                        int limite = FormatoSalida.Hz * 2 * LimiteSegundos;
                        while (!_cancel)
                        {
                            Mp3Frame f = Mp3Frame.LoadFromStream(st);
                            if (f == null) break;
                            int canales = f.ChannelMode == ChannelMode.Mono ? 1 : 2;
                            if (dec == null || f.SampleRate != decHz || canales != decCanales)
                            {
                                if (dec != null) dec.Dispose();
                                dec = _fabrica(f);
                                decHz = f.SampleRate;
                                decCanales = canales;
                            }
                            int bytes = dec.Decodificar(f, pcm);
                            if (bytes <= 0) continue;
                            if (flt.Length < bytes / 2 + 4) flt = new float[bytes / 2 + 4];
                            int k = ConversorSalida.AFloat(pcm, bytes, dec.Formato, flt);
                            int cuenta;
                            float[] s = _conv.Convertir(flt, k, dec.Formato.SampleRate, dec.Formato.Channels, out cuenta);
                            while (!_cancel && _anillo.Disponible > limite) _salir.WaitOne(20);
                            if (_cancel) break;
                            _anillo.Escribir(s, 0, cuenta);
                            _ultimoDato = Reloj();
                            audio = true;
                            _audioSesion = true;
                        }
                    }
                }
            }
            finally
            {
                if (dec != null) dec.Dispose();
            }
            return audio;
        }
    }
}
