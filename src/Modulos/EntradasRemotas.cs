// Todos los derechos reservados. Osvaldo Luis Ortiz Martinez y Ana Lucia Nunez Iza, en nombre de Ol Producciones.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text;
using NAudio.Wave;

namespace OLProducciones.Broadcast
{
    /// <summary>Fuente de audio que entrega muestras float intercaladas, 44100 Hz estéreo.</summary>
    public interface IFuenteAudio
    {
        string Nombre { get; }
        WaveFormat Formato { get; }
        /// <summary>Verdadero si la fuente está recibiendo audio en este momento.</summary>
        bool Activa { get; }
        /// <summary>Volumen propio de 0.0 a 1.0. La propia fuente lo aplica en Leer.</summary>
        float Nivel { get; set; }
        /// <summary>Verdadero si la fuente está abierta en la mezcla. Cerrada no suena.</summary>
        bool Abierta { get; set; }
        /// <summary>Lee hasta n valores float (n par: izquierda, derecha). Devuelve cuántos escribió. 0 si está detenida o cerrada.</summary>
        int Leer(float[] buf, int n);
        void Iniciar();
        void Detener();
        /// <summary>Mensajes de estado en español, legibles por lector de pantalla. Puede llegar desde otro hilo.</summary>
        event Action<string> Aviso;
    }

    /// <summary>Marca de ducking: una fuente con Ducking activo y sonando baja la música.</summary>
    public interface IMarcaDucking
    {
        bool Ducking { get; set; }
    }

    internal static class FormatoSalida
    {
        public const int Hz = 44100;
        public const int Canales = 2;
        public static WaveFormat Crear()
        {
            return WaveFormat.CreateIeeeFloatWaveFormat(Hz, Canales);
        }
    }

    internal static class Tiempo
    {
        public static long AhoraMs()
        {
            return Stopwatch.GetTimestamp() * 1000L / Stopwatch.Frequency;
        }
    }

    /// <summary>Búfer circular de float con descarte de lo más viejo si se llena.</summary>
    internal sealed class BufferAnillo
    {
        private readonly float[] _d;
        private int _r;
        private int _cuenta;
        private readonly object _l = new object();

        public BufferAnillo(int capacidad)
        {
            if (capacidad < 2) throw new ArgumentOutOfRangeException("capacidad");
            _d = new float[capacidad - (capacidad % 2)];
        }

        public int Disponible { get { lock (_l) { return _cuenta; } } }

        /// <summary>Devuelve cuántos valores se descartaron por falta de espacio.</summary>
        public int Escribir(float[] src, int off, int n)
        {
            lock (_l)
            {
                int perdidos = 0;
                if (n > _d.Length) { int sobra = n - _d.Length; off += sobra; perdidos += sobra; n = _d.Length; }
                int libre = _d.Length - _cuenta;
                if (n > libre)
                {
                    int d = n - libre;
                    if ((d & 1) == 1) d++;
                    if (d > _cuenta) d = _cuenta;
                    _r = (_r + d) % _d.Length;
                    _cuenta -= d;
                    perdidos += d;
                }
                int w = (_r + _cuenta) % _d.Length;
                for (int i = 0; i < n; i++)
                {
                    _d[w] = src[off + i];
                    w++;
                    if (w == _d.Length) w = 0;
                }
                _cuenta += n;
                return perdidos;
            }
        }

        public int Leer(float[] dst, int off, int n)
        {
            lock (_l)
            {
                int k = Math.Min(n, _cuenta);
                for (int i = 0; i < k; i++)
                {
                    dst[off + i] = _d[_r];
                    _r++;
                    if (_r == _d.Length) _r = 0;
                }
                _cuenta -= k;
                return k;
            }
        }

        public int Descartar(int n)
        {
            lock (_l)
            {
                int k = Math.Min(n, _cuenta);
                _r = (_r + k) % _d.Length;
                _cuenta -= k;
                return k;
            }
        }

        public void Vaciar()
        {
            lock (_l) { _r = 0; _cuenta = 0; }
        }
    }

    /// <summary>Convierte audio float intercalado de cualquier frecuencia y canales a 44100 Hz estéreo (interpolación lineal con estado entre bloques).</summary>
    internal sealed class ConversorSalida
    {
        private double _pos;
        private float _pl, _pr;
        private bool _hay;
        private int _hzAnterior;
        private float[] _salida = new float[4096];

        public void Reiniciar() { _hay = false; _pos = 0; }

        public float[] Convertir(float[] ent, int n, int hz, int canales, out int cuenta)
        {
            if (hz <= 0) throw new ArgumentOutOfRangeException("hz");
            if (canales < 1) throw new ArgumentOutOfRangeException("canales");
            if (hz != _hzAnterior) { Reiniciar(); _hzAnterior = hz; }
            int m = n / canales;
            int maxFrames = (int)((long)m * FormatoSalida.Hz / hz) + 4;
            if (_salida.Length < maxFrames * 2) _salida = new float[maxFrames * 2];
            int o = 0;
            if (m == 0) { cuenta = 0; return _salida; }

            if (hz == FormatoSalida.Hz)
            {
                for (int j = 0; j < m; j++)
                {
                    float l = ent[j * canales];
                    float r = canales == 1 ? l : ent[j * canales + 1];
                    _salida[o++] = l;
                    _salida[o++] = r;
                }
                cuenta = o;
                return _salida;
            }

            if (!_hay)
            {
                _pl = ent[0];
                _pr = canales == 1 ? ent[0] : ent[1];
                _hay = true;
                _pos = 0;
            }
            double paso = (double)hz / FormatoSalida.Hz;
            while (_pos < m)
            {
                int i = (int)_pos;
                float frac = (float)(_pos - i);
                float al, ar, bl, br;
                if (i == 0) { al = _pl; ar = _pr; }
                else
                {
                    al = ent[(i - 1) * canales];
                    ar = canales == 1 ? al : ent[(i - 1) * canales + 1];
                }
                bl = ent[i * canales];
                br = canales == 1 ? bl : ent[i * canales + 1];
                _salida[o++] = al + (bl - al) * frac;
                _salida[o++] = ar + (br - ar) * frac;
                _pos += paso;
            }
            _pos -= m;
            _pl = ent[(m - 1) * canales];
            _pr = canales == 1 ? _pl : ent[(m - 1) * canales + 1];
            cuenta = o;
            return _salida;
        }

        /// <summary>Pasa PCM de 16 bits o float de 32 bits a float intercalado. Lanza NotSupportedException con otros formatos.</summary>
        public static int AFloat(byte[] datos, int n, WaveFormat f, float[] destino)
        {
            if (f.Encoding == WaveFormatEncoding.Pcm && f.BitsPerSample == 16)
            {
                int k = n / 2;
                for (int i = 0; i < k; i++)
                {
                    short s = (short)(datos[2 * i] | (datos[2 * i + 1] << 8));
                    destino[i] = s / 32768f;
                }
                return k;
            }
            if (f.Encoding == WaveFormatEncoding.IeeeFloat && f.BitsPerSample == 32)
            {
                int k = n / 4;
                Buffer.BlockCopy(datos, 0, destino, 0, k * 4);
                return k;
            }
            throw new NotSupportedException("Formato de audio no admitido: se necesita PCM de 16 bits o float de 32 bits.");
        }
    }

    /// <summary>Entrada remota alimentada por quien recibe el audio (red, tarjeta, otro programa). Sin interfaz propia.</summary>
    public sealed class EntradaRemota : IFuenteAudio, IMarcaDucking
    {
        private readonly BufferAnillo _anillo = new BufferAnillo(FormatoSalida.Hz * 2 * 5);
        private readonly ConversorSalida _conv = new ConversorSalida();
        private readonly object _lock = new object();
        private float[] _tmpFloat = new float[8192];
        private volatile bool _iniciada;
        private volatile bool _abierta = true;
        private float _nivel = 1f;
        private long _ultimoDato = -1;
        private bool _hayAudio;
        private readonly WaveFormat _formato = FormatoSalida.Crear();

        internal Func<long> Reloj = Tiempo.AhoraMs;
        /// <summary>Milisegundos sin datos tras los cuales Activa pasa a falso.</summary>
        public int MsSinDatosParaInactiva { get; set; } = 1000;

        public EntradaRemota(string nombre)
        {
            if (string.IsNullOrWhiteSpace(nombre)) throw new ArgumentException("La entrada necesita un nombre.", "nombre");
            Nombre = nombre;
        }

        public string Nombre { get; private set; }
        public WaveFormat Formato { get { return _formato; } }
        public bool Ducking { get; set; }
        public bool Abierta { get { return _abierta; } set { _abierta = value; } }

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

        public bool Activa
        {
            get
            {
                if (!_iniciada) return false;
                long u = _ultimoDato;
                return u >= 0 && Reloj() - u < MsSinDatosParaInactiva;
            }
        }

        public event Action<string> Aviso;

        private void Avisar(string t)
        {
            Action<string> h = Aviso;
            if (h == null) return;
            try { h(t); } catch { }
        }

        public void Iniciar()
        {
            _iniciada = true;
        }

        public void Detener()
        {
            _iniciada = false;
            _anillo.Vaciar();
            lock (_lock) { _conv.Reiniciar(); _hayAudio = false; }
            _ultimoDato = -1;
        }

        /// <summary>Entrega audio recibido: PCM de 16 bits o float de 32 bits, cualquier frecuencia y 1 o más canales.</summary>
        public void Alimentar(byte[] datos, int n, WaveFormat origen)
        {
            if (datos == null) throw new ArgumentNullException("datos");
            if (origen == null) throw new ArgumentNullException("origen");
            if (n > datos.Length) n = datos.Length;
            int max = n / 2 + 8;
            float[] tmp;
            int k;
            lock (_lock)
            {
                if (_tmpFloat.Length < max) _tmpFloat = new float[max];
                tmp = _tmpFloat;
                try { k = ConversorSalida.AFloat(datos, n, origen, tmp); }
                catch (NotSupportedException ex) { Avisar("Entrada " + Nombre + ": " + ex.Message); return; }
            }
            Alimentar(tmp, k, origen.SampleRate, origen.Channels);
        }

        /// <summary>Entrega muestras float intercaladas (n valores en total).</summary>
        public void Alimentar(float[] muestras, int n, int hz, int canales)
        {
            if (muestras == null) throw new ArgumentNullException("muestras");
            if (!_iniciada) return;
            int perdidos;
            lock (_lock)
            {
                int cuenta;
                float[] s = _conv.Convertir(muestras, Math.Min(n, muestras.Length), hz, canales, out cuenta);
                perdidos = _anillo.Escribir(s, 0, cuenta);
            }
            _ultimoDato = Reloj();
            if (perdidos > 0) Avisar("Entrada " + Nombre + ": el búfer se llenó y se descartó audio viejo.");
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
            if (k == 0 && _hayAudio) { _hayAudio = false; Avisar("Entrada " + Nombre + ": se quedó sin audio."); }
            else if (k > 0 && !_hayAudio) { _hayAudio = true; Avisar("Entrada " + Nombre + ": recibiendo audio."); }
            return n;
        }
    }

    /// <summary>Mezcla hasta 10 fuentes (entradas remotas y retransmisiones) a 44100 Hz estéreo float.</summary>
    public sealed class MezcladorEntradas : ISampleProvider
    {
        public const int MaximoFuentes = 10;
        private readonly List<IFuenteAudio> _fuentes = new List<IFuenteAudio>();
        private readonly object _lock = new object();
        private float[] _tmp = new float[4096];
        public readonly CanalFx[] Fx = new CanalFx[] { new CanalFx(), new CanalFx(), new CanalFx(), new CanalFx() }; public readonly float[][] Linea = new float[4][]; public readonly float[] PreLinea = new float[] { 1f, 1f, 1f, 1f }; public readonly float[] GainLinea = new float[] { 1f, 1f, 1f, 1f };
        private readonly WaveFormat _formato = FormatoSalida.Crear();

        public WaveFormat WaveFormat { get { return _formato; } }

        public int Cantidad { get { lock (_lock) { return _fuentes.Count; } } }

        /// <summary>Nivel RMS en dBFS de las retransmisiones abiertas (para el detector de silencio, que solo vigila retransmisiones).</summary>
        public float RmsRetransDb { get; private set; } = -99f;
        public bool HayRetransAbierta { get; private set; }

        public IFuenteAudio[] Fuentes { get { lock (_lock) { return _fuentes.ToArray(); } } }

        /// <summary>Crea una entrada remota, la inicia y la agrega.</summary>
        public EntradaRemota CrearEntrada(string nombre)
        {
            EntradaRemota e = new EntradaRemota(nombre);
            Agregar(e);
            e.Iniciar();
            return e;
        }

        public void Agregar(IFuenteAudio fuente)
        {
            if (fuente == null) throw new ArgumentNullException("fuente");
            lock (_lock)
            {
                if (_fuentes.Contains(fuente)) return;
                if (_fuentes.Count >= MaximoFuentes)
                    throw new InvalidOperationException("Ya hay " + MaximoFuentes + " fuentes. No se pueden agregar más.");
                _fuentes.Add(fuente);
            }
        }

        public bool Quitar(IFuenteAudio fuente)
        {
            lock (_lock) { return _fuentes.Remove(fuente); }
        }

        /// <summary>Inserta una fuente en una posición concreta: las líneas 1 a 4 con dispositivo propio ocupan las posiciones 0 a 3.</summary>
        public void Insertar(int pos, IFuenteAudio fuente)
        {
            if (fuente == null) throw new ArgumentNullException("fuente");
            lock (_lock)
            {
                if (_fuentes.Contains(fuente)) return;
                if (_fuentes.Count >= MaximoFuentes)
                    throw new InvalidOperationException("Ya hay " + MaximoFuentes + " fuentes. No se pueden agregar más.");
                if (pos < 0) pos = 0; if (pos > _fuentes.Count) pos = _fuentes.Count;
                _fuentes.Insert(pos, fuente);
            }
        }

        /// <summary>Verdadero si alguna fuente con marca de ducking está abierta, sonando y con nivel mayor que cero.</summary>
        public bool DuckingActivo
        {
            get
            {
                foreach (IFuenteAudio f in Fuentes)
                {
                    IMarcaDucking d = f as IMarcaDucking;
                    if (d != null && d.Ducking && f.Abierta && f.Activa && f.Nivel > 0f) return true;
                }
                return false;
            }
        }

        /// <summary>Mezcla n valores en buf (suma con recorte a -1..1). Devuelve siempre n: sin fuentes entrega silencio.</summary>
        public int Leer(float[] buf, int n)
        {
            return Mezclar(buf, 0, n);
        }

        public int Read(float[] buffer, int offset, int count)
        {
            return Mezclar(buffer, offset, count);
        }

        private int Mezclar(float[] dest, int off, int n)
        {
            if (dest == null) throw new ArgumentNullException("dest");
            if (n > dest.Length - off) n = dest.Length - off;
            if (n <= 0) return 0;
            Array.Clear(dest, off, n);
            IFuenteAudio[] fs = Fuentes;
            double sumRet = 0; int nRet = 0; bool hayRet = false;
            lock (_lock)
            {
                if (_tmp.Length < n) _tmp = new float[n];
                int idx = 0;
                foreach (IFuenteAudio f in fs)
                {
                    int k = f.Leer(_tmp, n);
                    float pre = idx < 4 ? PreLinea[idx] * GainLinea[idx] : 1f;
                    for (int i = 0; i < k; i++) _tmp[i] *= pre;
                    if (idx < 4 && Fx[idx].DspOn) { if (k < n) Array.Clear(_tmp, k, n - k); Fx[idx].Procesar(_tmp, n); }
                    for (int i = 0; i < k; i++) dest[off + i] += _tmp[i];
                    if (idx < 4) { if (Linea[idx] == null || Linea[idx].Length != n) Linea[idx] = new float[n]; Array.Copy(_tmp, Linea[idx], Math.Min(k, n)); for (int i = Math.Max(0, k); i < n; i++) Linea[idx][i] = 0f; }
                    if (f is Retransmision && f.Abierta) { hayRet = true; for (int i = 0; i < k; i++) sumRet += (double)_tmp[i] * _tmp[i]; nRet += k; }
                    idx++;
                }
                for (int z = idx; z < 4; z++) Linea[z] = null;
                HayRetransAbierta = hayRet; RmsRetransDb = hayRet && nRet > 0 ? (float)(10 * Math.Log10(sumRet / nRet + 1e-12)) : -99f;
            }
            for (int i = 0; i < n; i++)
            {
                float v = dest[off + i];
                if (v > 1f) v = 1f; else if (v < -1f) v = -1f;
                dest[off + i] = v;
            }
            return n;
        }

        /// <summary>Estado en texto plano, una línea por fuente, para lector de pantalla.</summary>
        public string DescribirEstado()
        {
            IFuenteAudio[] fs = Fuentes;
            if (fs.Length == 0) return "No hay fuentes remotas.";
            StringBuilder sb = new StringBuilder();
            for (int i = 0; i < fs.Length; i++)
            {
                IFuenteAudio f = fs[i];
                IMarcaDucking d = f as IMarcaDucking;
                sb.Append("Fuente ").Append(i + 1).Append(", ").Append(f.Nombre).Append(": ");
                sb.Append(f.Abierta ? "abierta" : "cerrada").Append(", ");
                sb.Append(f.Activa ? "con audio" : "sin audio").Append(", ");
                sb.Append("nivel ").Append((int)Math.Round(f.Nivel * 100)).Append(" por ciento");
                if (d != null && d.Ducking) sb.Append(", con ducking");
                sb.Append('.');
                if (i < fs.Length - 1) sb.Append('\n');
            }
            return sb.ToString();
        }
    }
}
