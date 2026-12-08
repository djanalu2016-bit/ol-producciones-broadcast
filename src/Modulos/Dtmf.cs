// Todos los derechos reservados. Osvaldo Luis Ortiz Martinez y Ana Lucia Nunez Iza, en nombre de Ol Producciones.
using System;
using System.Collections.Generic;

namespace OLProducciones.Broadcast
{
    public interface IDetectorTonos
    {
        event Action<char> Tono;
        /// <summary>Procesa n valores float (intercalados si hay varios canales) tomados a hz muestras por segundo.</summary>
        void Procesar(float[] buf, int n, int hz);
    }

    /// <summary>Detector DTMF (0-9, *, #, A-D) con algoritmo de Goertzel. Dispara una vez por pulsación.</summary>
    public sealed class DetectorDtmf : IDetectorTonos
    {
        private static readonly double[] Bajas = { 697, 770, 852, 941 };
        private static readonly double[] Altas = { 1209, 1336, 1477, 1633 };
        private static readonly char[,] Teclas =
        {
            { '1', '2', '3', 'A' },
            { '4', '5', '6', 'B' },
            { '7', '8', '9', 'C' },
            { '*', '0', '#', 'D' }
        };

        public const string TeclasValidas = "0123456789*#ABCD";

        /// <summary>Frecuencias baja y alta de una tecla DTMF. False si la tecla no es válida.</summary>
        public static bool Frecuencias(char tecla, out double baja, out double alta)
        {
            for (int f = 0; f < 4; f++) for (int c = 0; c < 4; c++) if (Teclas[f, c] == tecla) { baja = Bajas[f]; alta = Altas[c]; return true; }
            baja = alta = 0; return false;
        }

        private double[] _bloque = new double[0];
        private int _llenado;
        private int _hz;
        private double[] _coef = new double[8];
        private char _cand;
        private int _candCuenta;
        private char _activo;
        private readonly double[] _amp = new double[8];

        /// <summary>Canales de la entrada de Procesar. Si hay más de uno se promedian.</summary>
        public int Canales { get; set; } = 1;
        /// <summary>Duración del bloque de análisis. 25 ms por defecto.</summary>
        public double DuracionBloqueMs { get; set; } = 25;
        /// <summary>Amplitud mínima de cada tono (1.0 es fondo de escala). 0.02 por defecto.</summary>
        public double UmbralAmplitud { get; set; } = 0.02;
        /// <summary>Máxima diferencia de nivel entre el tono alto y el bajo, en dB.</summary>
        public double TwistMaximoDb { get; set; } = 8;
        /// <summary>Cada grupo de frecuencias debe tener un pico al menos este número de veces mayor que el segundo.</summary>
        public double DominanciaMinima { get; set; } = 2.0;
        /// <summary>Fracción mínima de la potencia total que deben tener los dos tonos. Rechaza voz y ruido.</summary>
        public double FraccionPotenciaMinima { get; set; } = 0.4;
        /// <summary>Bloques seguidos con la misma tecla para darla por buena.</summary>
        public int BloquesParaConfirmar { get; set; } = 2;

        public event Action<char> Tono;
        public event Action<string> Aviso;

        public void Reiniciar()
        {
            _llenado = 0;
            _cand = '\0';
            _candCuenta = 0;
            _activo = '\0';
        }

        public void Procesar(float[] buf, int n, int hz)
        {
            if (buf == null) throw new ArgumentNullException("buf");
            if (hz < 4000) throw new ArgumentOutOfRangeException("hz", "Se necesitan al menos 4000 Hz para detectar DTMF.");
            if (Canales < 1) throw new InvalidOperationException("Canales debe ser 1 o más.");
            if (n > buf.Length) n = buf.Length;
            if (hz != _hz) Configurar(hz);
            int tam = _bloque.Length;
            int c = Canales;
            int frames = n / c;
            for (int j = 0; j < frames; j++)
            {
                double s = 0;
                for (int k = 0; k < c; k++) s += buf[j * c + k];
                _bloque[_llenado++] = s / c;
                if (_llenado == tam)
                {
                    _llenado = 0;
                    Evaluar(Analizar());
                }
            }
        }

        private void Configurar(int hz)
        {
            _hz = hz;
            int tam = (int)Math.Round(hz * DuracionBloqueMs / 1000.0);
            if (tam < 32) tam = 32;
            _bloque = new double[tam];
            _llenado = 0;
            _cand = '\0';
            _candCuenta = 0;
            _activo = '\0';
            for (int i = 0; i < 4; i++)
            {
                _coef[i] = 2 * Math.Cos(2 * Math.PI * Bajas[i] / hz);
                _coef[4 + i] = 2 * Math.Cos(2 * Math.PI * Altas[i] / hz);
            }
        }

        // Devuelve la tecla del bloque o '\0' si no hay un DTMF claro.
        private char Analizar()
        {
            int tam = _bloque.Length;
            double total = 0;
            for (int i = 0; i < tam; i++) total += _bloque[i] * _bloque[i];
            total /= tam;
            if (total < 1e-12) return '\0';

            for (int f = 0; f < 8; f++)
            {
                double c = _coef[f];
                double s1 = 0, s2 = 0;
                for (int i = 0; i < tam; i++)
                {
                    double s0 = _bloque[i] + c * s1 - s2;
                    s2 = s1;
                    s1 = s0;
                }
                double p = s1 * s1 + s2 * s2 - c * s1 * s2;
                if (p < 0) p = 0;
                _amp[f] = 2.0 * Math.Sqrt(p) / tam;
            }

            int bi = Mayor(0), ai = Mayor(4);
            double aL = _amp[bi], aH = _amp[ai];
            if (aL < UmbralAmplitud || aH < UmbralAmplitud) return '\0';
            if (aL < DominanciaMinima * Segundo(0, bi)) return '\0';
            if (aH < DominanciaMinima * Segundo(4, ai)) return '\0';
            double twist = 20 * Math.Log10(aH / aL);
            if (Math.Abs(twist) > TwistMaximoDb) return '\0';
            double potTonos = (aL * aL + aH * aH) / 2;
            if (potTonos < FraccionPotenciaMinima * total) return '\0';
            return Teclas[bi, ai - 4];
        }

        private int Mayor(int ini)
        {
            int m = ini;
            for (int i = ini + 1; i < ini + 4; i++) if (_amp[i] > _amp[m]) m = i;
            return m;
        }

        private double Segundo(int ini, int excepto)
        {
            double m = 0;
            for (int i = ini; i < ini + 4; i++) if (i != excepto && _amp[i] > m) m = _amp[i];
            return m;
        }

        private void Evaluar(char r)
        {
            if (r == _activo) { _cand = '\0'; _candCuenta = 0; return; }
            if (r == '\0')
            {
                _activo = '\0';
                _cand = '\0';
                _candCuenta = 0;
                return;
            }
            if (r == _cand) _candCuenta++; else { _cand = r; _candCuenta = 1; }
            if (_candCuenta >= Math.Max(1, BloquesParaConfirmar))
            {
                _activo = r;
                _cand = '\0';
                _candCuenta = 0;
                Action<char> h = Tono;
                if (h == null) return;
                try { h(r); }
                catch (Exception ex)
                {
                    Action<string> a = Aviso;
                    if (a != null) { try { a("Error al atender el tono " + r + ": " + ex.Message); } catch { } }
                }
            }
        }
    }

    /// <summary>Asigna una sintonía (archivo) a cada tecla DTMF y avisa cuando suena la tecla.</summary>
    public sealed class DisparadorSintonias
    {
        private readonly Dictionary<char, string> _mapa = new Dictionary<char, string>();
        private readonly object _lock = new object();
        private IDetectorTonos _detector;

        /// <summary>Se dispara con la tecla y el archivo de su sintonía. Quien lo recibe reproduce el archivo.</summary>
        public event Action<char, string> Sintonia;

        public bool Habilitado { get; set; } = true;

        public void Asignar(char tono, string archivo)
        {
            tono = char.ToUpperInvariant(tono);
            if (DetectorDtmf.TeclasValidas.IndexOf(tono) < 0) throw new ArgumentException("Tecla DTMF no válida: " + tono, "tono");
            if (string.IsNullOrWhiteSpace(archivo)) throw new ArgumentException("Falta el archivo de la sintonía.", "archivo");
            lock (_lock) { _mapa[tono] = archivo; }
        }

        public bool Quitar(char tono)
        {
            lock (_lock) { return _mapa.Remove(char.ToUpperInvariant(tono)); }
        }

        public string Obtener(char tono)
        {
            string a;
            lock (_lock) { return _mapa.TryGetValue(char.ToUpperInvariant(tono), out a) ? a : null; }
        }

        public void Conectar(IDetectorTonos detector)
        {
            if (detector == null) throw new ArgumentNullException("detector");
            Desconectar();
            _detector = detector;
            detector.Tono += AlTono;
        }

        public void Desconectar()
        {
            if (_detector != null) { _detector.Tono -= AlTono; _detector = null; }
        }

        private void AlTono(char t)
        {
            if (!Habilitado) return;
            string a = Obtener(t);
            if (a == null) return;
            Action<char, string> h = Sintonia;
            if (h != null) h(t, a);
        }
    }

    /// <summary>Genera un tono DTMF (tecla y duración) para mezclarlo en la salida, a 44100 Hz estéreo.</summary>
    public sealed class GeneradorDtmf : NAudio.Wave.ISampleProvider
    {
        public NAudio.Wave.WaveFormat WaveFormat { get { return Fmt.F; } }
        readonly double inc1, inc2; double ang1, ang2; int quedan;
        public GeneradorDtmf(char tecla, int ms)
        {
            double b, a; if (!DetectorDtmf.Frecuencias(tecla, out b, out a)) throw new ArgumentException("Tecla DTMF no válida: " + tecla, "tecla");
            inc1 = 2 * Math.PI * b / 44100.0; inc2 = 2 * Math.PI * a / 44100.0;
            quedan = Math.Max(1, (int)(44100.0 * ms / 1000.0));
        }
        /// <summary>Tono de dos frecuencias cualesquiera (sirve para MF).</summary>
        public GeneradorDtmf(double f1, double f2, int ms)
        {
            inc1 = 2 * Math.PI * f1 / 44100.0; inc2 = 2 * Math.PI * f2 / 44100.0;
            quedan = Math.Max(1, (int)(44100.0 * ms / 1000.0));
        }
        public int Read(float[] buffer, int offset, int count)
        {
            int frames = count / 2, n = 0;
            for (int i = 0; i < frames && quedan > 0; i++, quedan--, n++)
            {
                float v = (float)(0.25 * Math.Sin(ang1) + 0.25 * Math.Sin(ang2));
                ang1 += inc1; ang2 += inc2;
                buffer[offset + i * 2] = v; buffer[offset + i * 2 + 1] = v;
            }
            return n * 2; // al devolver 0 el mezclador lo quita solo
        }
    }
}
