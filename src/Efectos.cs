using System;

namespace OLProducciones.Broadcast
{
    /// <summary>Efectos propios para los canales: compuerta, eco y reverberacion. Codigo original.</summary>
    class Compuerta
    {
        float env, gain = 1f;
        public void Procesar(float[] b, int o, int n, float umbralDb, int relMs)
        {
            float thr = (float)Math.Pow(10, umbralDb / 20.0); float rel = (float)Math.Exp(-1.0 / (44.1 * Math.Max(10, relMs))), att = (float)Math.Exp(-1.0 / (44.1 * 3));
            for (int i = 0; i < n; i += 2)
            {
                float lv = Math.Max(Math.Abs(b[o + i]), Math.Abs(b[o + i + 1]));
                env = lv > env ? lv : env * rel; float tg = env >= thr ? 1f : 0f;
                gain += (tg - gain) * (tg > gain ? 1f - att : 1f - rel);
                b[o + i] *= gain; b[o + i + 1] *= gain;
            }
        }
    }
    class Modulado
    {
        readonly float[] l = new float[4096], r = new float[4096]; int pos; double ph; float fl, fr;
        /// <summary>Coro (flanger=false) o flanger (true). Modifica b en sitio.</summary>
        public void Procesar(float[] b, int o, int n, bool flanger, float depth, float rateHz, float mix)
        {
            double baseMs = flanger ? 3 : 20, dMs = (flanger ? 2.5 : 6) * depth; float fb = flanger ? 0.5f : 0f; double inc = 2 * Math.PI * rateHz / 44100.0;
            for (int i = 0; i < n; i += 2)
            {
                double dl = (baseMs + dMs * (1 + Math.Sin(ph)) * 0.5) * 44.1, dr = (baseMs + dMs * (1 + Math.Sin(ph + 1.5)) * 0.5) * 44.1; ph += inc; if (ph > 1e6) ph = 0;
                l[pos] = b[o + i] + fl * fb; r[pos] = b[o + i + 1] + fr * fb;
                fl = Tomar(l, dl); fr = Tomar(r, dr);
                b[o + i] = b[o + i] * (1 - mix * 0.5f) + fl * mix; b[o + i + 1] = b[o + i + 1] * (1 - mix * 0.5f) + fr * mix;
                pos = (pos + 1) & 4095;
            }
        }
        float Tomar(float[] buf, double d) { double p = pos - d; while (p < 0) p += 4096; int i0 = (int)p; float fr = (float)(p - i0); return buf[i0 & 4095] * (1 - fr) + buf[(i0 + 1) & 4095] * fr; }
    }
    class Eco
    {
        float[] l = new float[1], r = new float[1]; int pos;
        public void Ajustar(int ms) { int len = Math.Max(1, ms * 44); if (len != l.Length) { l = new float[len]; r = new float[len]; pos = 0; } }
        /// <summary>Suma a wet solo la parte eco (mezcla en 0..1).</summary>
        public void Procesar(float[] dry, int n, float fb, float mix, float[] wet)
        {
            for (int i = 0; i < n; i += 2)
            {
                float dl = l[pos], dr = r[pos];
                l[pos] = dry[i] + dl * fb; r[pos] = dry[i + 1] + dr * fb; pos = (pos + 1) % l.Length;
                wet[i] += dl * mix; wet[i + 1] += dr * mix;
            }
        }
    }
    class Reverb
    {
        static readonly int[] cl = { 1116, 1188, 1277, 1356 }, al = { 556, 441 };
        readonly float[][] cb = new float[4][], ab = new float[2][]; readonly int[] cp = new int[4], ap = new int[2]; readonly float[] cf = new float[4];
        public Reverb() { for (int i = 0; i < 4; i++) cb[i] = new float[cl[i]]; for (int i = 0; i < 2; i++) ab[i] = new float[al[i]]; }
        public void Procesar(float[] dry, int n, float size, float mix, float[] wet)
        {
            float fb = 0.7f + 0.28f * size, damp = 0.25f;
            for (int i = 0; i < n; i += 2)
            {
                float x = (dry[i] + dry[i + 1]) * 0.5f * 0.2f, s = 0;
                for (int c = 0; c < 4; c++) { float y = cb[c][cp[c]]; cf[c] = y * (1 - damp) + cf[c] * damp; cb[c][cp[c]] = x + cf[c] * fb; cp[c] = (cp[c] + 1) % cb[c].Length; s += y; }
                for (int a = 0; a < 2; a++) { float bo = ab[a][ap[a]]; float y = -s + bo; ab[a][ap[a]] = s + bo * 0.5f; ap[a] = (ap[a] + 1) % ab[a].Length; s = y; }
                wet[i] += s * mix; wet[i + 1] += s * mix;
            }
        }
    }
    /// <summary>Retorno de un bus de efecto: entrega lo acumulado en el ciclo y lo vacia.</summary>
    public class RetornoFx : NAudio.Wave.ISampleProvider
    {
        public float[] Bus = new float[0];
        public NAudio.Wave.WaveFormat WaveFormat { get { return Fmt.F; } }
        public float[] Asegurar(int n) { if (Bus.Length != n) Bus = new float[n]; return Bus; }
        public int Read(float[] b, int o, int n) { if (Bus.Length != n) { Array.Clear(b, o, n); return n; } Array.Copy(Bus, 0, b, o, n); Array.Clear(Bus, 0, n); return n; }
    }
}

namespace OLProducciones.Broadcast
{
    /// <summary>Cadena de efectos de un canal (se usa en las lineas de entrada).</summary>
    public class CanalFx
    {
        public bool DspOn, GateOn, DelOn, RevOn, ChoOn, FlaOn;
        public float GateThr = -45f, DelFb = 0.3f, DelMix = 0.3f, RevSize = 0.5f, RevMix = 0.25f, ChoDepth = 0.5f, ChoRate = 0.8f, ChoMix = 0.5f, FlaDepth = 0.5f, FlaRate = 0.3f, FlaMix = 0.5f; public int GateRel = 200;
        public RetornoFx RetDel, RetRev;
        readonly Compuerta gate = new Compuerta(); readonly Eco eco = new Eco(); readonly Reverb rev = new Reverb(); readonly Modulado cho = new Modulado(), fla = new Modulado();
        public void AjustarEco(int ms) { eco.Ajustar(ms); }
        public void Procesar(float[] b, int n)
        {
            if (!DspOn) return;
            if (ChoOn) cho.Procesar(b, 0, n, false, ChoDepth, ChoRate, ChoMix);
            if (FlaOn) fla.Procesar(b, 0, n, true, FlaDepth, FlaRate, FlaMix);
            if (GateOn) gate.Procesar(b, 0, n, GateThr, GateRel);
            var tmp = new float[n]; Array.Copy(b, 0, tmp, 0, n);
            if (DelOn && RetDel != null) eco.Procesar(tmp, n, DelFb, DelMix, RetDel.Asegurar(n));
            if (RevOn && RetRev != null) rev.Procesar(tmp, n, RevSize, RevMix, RetRev.Asegurar(n));
        }
    }

    /// <summary>Detector MF (tonos multifrecuencia R1: 700 a 1700 Hz, dos a la vez). Digitos 0-9, K (KP) y S (ST). Goertzel, codigo original.</summary>
    public sealed class DetectorMf : IDetectorTonos
    {
        static readonly double[] F = { 700, 900, 1100, 1300, 1500, 1700 };
        static readonly string[] Par = { "01", "02", "12", "03", "13", "23", "04", "14", "24", "34", "25", "45" };
        static readonly char[] Dig = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 'K', 'S' };
        public const string TeclasValidas = "0123456789KS";
        public int Canales = 2; public double UmbralAmplitud = 0.03, DominanciaMinima = 2.0; public int BloquesParaConfirmar = 2;
        public event Action<char> Tono;
        double[] blk = new double[0]; int fill, hz; readonly double[] amp = new double[6], coef = new double[6]; char cand, activo; int cuenta;
        public void Procesar(float[] buf, int n, int rate)
        {
            if (rate != hz) { hz = rate; blk = new double[Math.Max(64, (int)(rate * 0.025))]; fill = 0; for (int i = 0; i < 6; i++) coef[i] = 2 * Math.Cos(2 * Math.PI * F[i] / rate); }
            int c = Math.Max(1, Canales), frames = Math.Min(n, buf.Length) / c;
            for (int j = 0; j < frames; j++)
            {
                double s = 0; for (int k = 0; k < c; k++) s += buf[j * c + k]; blk[fill++] = s / c;
                if (fill == blk.Length) { fill = 0; Evaluar(Analizar()); }
            }
        }
        char Analizar()
        {
            int t = blk.Length; double tot = 0; for (int i = 0; i < t; i++) tot += blk[i] * blk[i]; tot /= t; if (tot < 1e-12) return '\0';
            for (int f = 0; f < 6; f++) { double c = coef[f], s1 = 0, s2 = 0; for (int i = 0; i < t; i++) { double s0 = blk[i] + c * s1 - s2; s2 = s1; s1 = s0; } double p = Math.Max(0, s1 * s1 + s2 * s2 - c * s1 * s2); amp[f] = 2.0 * Math.Sqrt(p) / t; }
            int a = 0, b = -1; for (int i = 1; i < 6; i++) if (amp[i] > amp[a]) a = i; for (int i = 0; i < 6; i++) if (i != a && (b < 0 || amp[i] > amp[b])) b = i;
            if (amp[a] < UmbralAmplitud || amp[b] < UmbralAmplitud) return '\0';
            double tercero = 0; for (int i = 0; i < 6; i++) if (i != a && i != b && amp[i] > tercero) tercero = amp[i];
            if (amp[b] < DominanciaMinima * tercero) return '\0';
            if (20 * Math.Abs(Math.Log10(amp[a] / amp[b])) > 8) return '\0';
            if ((amp[a] * amp[a] + amp[b] * amp[b]) / 2 < 0.4 * tot) return '\0';
            string p2 = Math.Min(a, b).ToString() + Math.Max(a, b).ToString(); int ix = Array.IndexOf(Par, p2); return ix < 0 ? '\0' : Dig[ix];
        }
        void Evaluar(char k)
        {
            if (k == '\0') { cand = '\0'; cuenta = 0; activo = '\0'; return; }
            if (k == cand) cuenta++; else { cand = k; cuenta = 1; }
            if (cuenta >= BloquesParaConfirmar && activo != k) { activo = k; var h = Tono; if (h != null) { try { h(k); } catch { } } }
        }
    }
}

namespace OLProducciones.Broadcast
{
    /// <summary>Junta varios detectores en uno solo para el disparador de sintonias.</summary>
    public sealed class UnionTonos : IDetectorTonos
    {
        public event Action<char> Tono;
        public UnionTonos(params IDetectorTonos[] ds) { foreach (var d in ds) d.Tono += c => { var h = Tono; if (h != null) h(c); }; }
        public void Procesar(float[] buf, int n, int hz) { }
    }
}
