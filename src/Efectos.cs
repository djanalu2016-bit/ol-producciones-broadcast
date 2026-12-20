using System;

namespace OLProducciones.Broadcast
{
    /// <summary>Efectos propios para los canales: compuerta, eco y reverberacion. Codigo original.</summary>
    class Compuerta
    {
        float env, gain = 1f; int espera;
        /// <summary>Compuerta con umbral, ataque, retención, liberación y reducción. Los valores por defecto son los de siempre.</summary>
        public void Procesar(float[] b, int o, int n, float umbralDb, int relMs, int ataqueMs = 3, int retencionMs = 0, float reduccionDb = -80f)
        {
            float thr = (float)Math.Pow(10, umbralDb / 20.0);
            float rel = (float)Math.Exp(-1.0 / (44.1 * Math.Max(10, relMs)));
            float att = (float)Math.Exp(-1.0 / (44.1 * Math.Max(1, ataqueMs)));
            float piso = (float)Math.Pow(10, Math.Min(0f, reduccionDb) / 20.0);
            int hold = Math.Max(0, (int)(retencionMs * 44.1f));
            for (int i = 0; i < n; i += 2)
            {
                float lv = Math.Max(Math.Abs(b[o + i]), Math.Abs(b[o + i + 1]));
                env = lv > env ? lv : env * rel;
                if (env >= thr) espera = hold; else if (espera > 0) espera--;
                float tg = (env >= thr || espera > 0) ? 1f : piso;
                gain += (tg - gain) * (tg > gain ? 1f - att : 1f - rel);
                b[o + i] *= gain; b[o + i + 1] *= gain;
            }
        }
    }
    class Eco
    {
        float[] l = new float[1], r = new float[1]; int pl, pr;
        public void Ajustar(int ms) { Ajustar(ms, ms); }
        public void Ajustar(int msL, int msR)
        {
            int nl = Math.Max(1, msL * 44), nr = Math.Max(1, msR * 44);
            if (nl != l.Length) { l = new float[nl]; pl = 0; }
            if (nr != r.Length) { r = new float[nr]; pr = 0; }
        }
        /// <summary>Suma a wet solo la parte eco (mezcla en 0..1).</summary>
        public void Procesar(float[] dry, int n, float fb, float mix, float[] wet)
        {
            for (int i = 0; i < n; i += 2)
            {
                float dl = l[pl], dr = r[pr];
                l[pl] = dry[i] + dl * fb; r[pr] = dry[i + 1] + dr * fb;
                pl = (pl + 1) % l.Length; pr = (pr + 1) % r.Length;
                wet[i] += dl * mix; wet[i + 1] += dr * mix;
            }
        }
    }
    /// <summary>Chorus o flanger: linea de retardo modulada por un LFO senoidal; mezcla sobre el propio buffer. Codigo original.</summary>
    class ModFx
    {
        readonly int baseMs; float[] l = new float[1], r = new float[1]; int pos; double fase;
        public ModFx(int baseMs) { this.baseMs = baseMs; }
        /// <summary>Chorus o flanger. El ancho, de 0 a 100, separa la modulación entre izquierda y derecha; en 0 los dos canales se mueven igual, como siempre.</summary>
        public void Procesar(float[] b, int o, int n, float velHz, float profMs, float fb, float mix, float ancho = 0f)
        {
            int need = (int)((baseMs + profMs + 2) * 44.1f) + 4;
            if (l.Length != need) { l = new float[need]; r = new float[need]; pos = 0; }
            double inc = velHz / 44100.0, desfase = Math.Max(0f, Math.Min(100f, ancho)) / 200.0;
            for (int i = 0; i < n; i += 2)
            {
                fase += inc; if (fase >= 1) fase -= 1;
                float modL = (float)(Math.Sin(2 * Math.PI * fase) * 0.5 + 0.5);
                double fr = fase + desfase; if (fr >= 1) fr -= 1;
                float modR = (float)(Math.Sin(2 * Math.PI * fr) * 0.5 + 0.5);
                int retL = 1 + (int)((baseMs + modL * profMs) * 44.1f);
                int retR = 1 + (int)((baseMs + modR * profMs) * 44.1f);
                int rpl = pos - retL; if (rpl < 0) rpl += l.Length;
                int rpr = pos - retR; if (rpr < 0) rpr += r.Length;
                float dl = l[rpl], dr = r[rpr];
                l[pos] = b[o + i] + dl * fb; r[pos] = b[o + i + 1] + dr * fb; pos = (pos + 1) % l.Length;
                b[o + i] += dl * mix; b[o + i + 1] += dr * mix;
            }
        }
    }
    class Reverb
    {
        static readonly int[] cl = { 1116, 1188, 1277, 1356 }, al = { 556, 441 };
        readonly float[][] cb = new float[4][], ab = new float[2][]; readonly int[] cp = new int[4], ap = new int[2]; readonly float[] cf = new float[4];
        float[] pre = new float[1]; int pp;
        public Reverb() { for (int i = 0; i < 4; i++) cb[i] = new float[cl[i]]; for (int i = 0; i < 2; i++) ab[i] = new float[al[i]]; }
        /// <summary>Reverb con tamaño, decaimiento en segundos (0 usa el tamaño, como siempre), amortiguamiento, predelay y ancho. El ancho en 0 da el mismo wet a los dos canales, como siempre.</summary>
        public void Procesar(float[] dry, int n, float size, float mix, float[] wet, float amortiguamiento = 0.25f, int predelayMs = 0, float decaimiento = 0f, float ancho = 0f)
        {
            float fb = decaimiento > 0.1f ? (float)Math.Pow(10, -3.0 * cl[0] / (decaimiento * 44100.0)) : 0.7f + 0.28f * size;
            float damp = Math.Max(0f, Math.Min(0.95f, amortiguamiento));
            int np = Math.Max(1, predelayMs * 44);
            if (pre.Length != np) { pre = new float[np]; pp = 0; }
            float w = Math.Max(0f, Math.Min(1f, ancho));
            for (int i = 0; i < n; i += 2)
            {
                float xin = (dry[i] + dry[i + 1]) * 0.5f * 0.2f;
                float x = xin;
                if (np > 1) { x = pre[pp]; pre[pp] = xin; pp = (pp + 1) % np; }
                float s = 0, sl = 0, sr = 0;
                for (int c = 0; c < 4; c++)
                {
                    float y = cb[c][cp[c]]; cf[c] = y * (1 - damp) + cf[c] * damp; cb[c][cp[c]] = x + cf[c] * fb; cp[c] = (cp[c] + 1) % cb[c].Length; s += y;
                    if ((c & 1) == 0) sl += y; else sr += y;
                }
                for (int a = 0; a < 2; a++) { float bo = ab[a][ap[a]]; float y = -s + bo; ab[a][ap[a]] = s + bo * 0.5f; ap[a] = (ap[a] + 1) % ab[a].Length; s = y; }
                float izq = s * (1 - w) + sl * 2 * w, der = s * (1 - w) + sr * 2 * w;
                wet[i] += izq * mix; wet[i + 1] += der * mix;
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
        public float GateThr = -45f, DelFb = 0.3f, DelMix = 0.3f, RevSize = 0.5f, RevMix = 0.25f, ChoVel = 0.8f, ChoProf = 10f, ChoMix = 0.3f, FlaVel = 0.5f, FlaProf = 3f, FlaFb = 0.4f, FlaMix = 0.4f; public int GateRel = 200;
        public int GateAtt = 3, GateHold = 0; public float GateRed = -80f;
        public int DelMsL = 300, DelMsR = 300; public float ChoAncho, FlaAncho;
        public int RevPre = 0; public float RevDecay = 0f, RevDamp = 0.25f, RevAncho = 0f;
        public RetornoFx RetDel, RetRev;
        readonly Compuerta gate = new Compuerta(); readonly Eco eco = new Eco(); readonly Reverb rev = new Reverb(); readonly ModFx coro = new ModFx(15), flan = new ModFx(2);
        public void AjustarEco(int ms) { eco.Ajustar(ms, ms); }
        public void AjustarEco(int msL, int msR) { eco.Ajustar(msL, msR); }
        public void Procesar(float[] b, int n)
        {
            if (!DspOn) return;
            if (GateOn) gate.Procesar(b, 0, n, GateThr, GateRel, GateAtt, GateHold, GateRed);
            if (ChoOn) coro.Procesar(b, 0, n, ChoVel, ChoProf, 0f, ChoMix, ChoAncho);
            if (FlaOn) flan.Procesar(b, 0, n, FlaVel, FlaProf, FlaFb, FlaMix, FlaAncho);
            var tmp = new float[n]; Array.Copy(b, 0, tmp, 0, n);
            if (DelOn && RetDel != null) eco.Procesar(tmp, n, DelFb, DelMix, RetDel.Asegurar(n));
            if (RevOn && RetRev != null) rev.Procesar(tmp, n, RevSize, RevMix, RetRev.Asegurar(n), RevDamp, RevPre, RevDecay, RevAncho);
        }
    }

    /// <summary>Detector MF (tonos multifrecuencia R1: 700 a 1700 Hz, dos a la vez). Digitos 0-9, K (KP) y S (ST). Goertzel, codigo original.</summary>
    public sealed class DetectorMf : IDetectorTonos
    {
        static readonly double[] F = { 700, 900, 1100, 1300, 1500, 1700 };
        static readonly string[] Par = { "01", "02", "12", "03", "13", "23", "04", "14", "24", "34", "25", "45" };
        static readonly char[] Dig = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 'K', 'S' };
        public const string TeclasValidas = "0123456789KS";
        /// <summary>Las dos frecuencias de una tecla MF. False si la tecla no es válida.</summary>
        public static bool Frecuencias(char tecla, out double f1, out double f2)
        {
            int ix = Array.IndexOf(Dig, tecla);
            if (ix < 0) { f1 = f2 = 0; return false; }
            f1 = F[Par[ix][0] - '0']; f2 = F[Par[ix][1] - '0']; return true;
        }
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

namespace OLProducciones.Broadcast
{
    /// <summary>Una etapa de segundo orden (bicuadrada) con sus coeficientes normalizados.</summary>
    class Bicuadra
    {
        float a1, a2, b0, b1, b2, x1, x2, y1, y2;
        public void Coeficientes(double b0_, double b1_, double b2_, double a0_, double a1_, double a2_)
        { b0 = (float)(b0_ / a0_); b1 = (float)(b1_ / a0_); b2 = (float)(b2_ / a0_); a1 = (float)(a1_ / a0_); a2 = (float)(a2_ / a0_); }
        public void Limpiar() { x1 = x2 = y1 = y2 = 0f; }
        public float Procesar(float x)
        { float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    }

    /// <summary>Ecualizador de cuatro bandas y ganancia de salida del Procesador Ol Producciones. Todo en cero de fábrica: no cambia nada.</summary>
    class Ecualizador4
    {
        readonly Bicuadra gL = new Bicuadra(), gR = new Bicuadra(), cL = new Bicuadra(), cR = new Bicuadra();
        readonly Bicuadra mL = new Bicuadra(), mR = new Bicuadra(), aL = new Bicuadra(), aR = new Bicuadra();
        public float Salida = 1f;
        public bool Activo;
        const double Hz = 44100.0;

        public void Ajustar(float graves, float cuerpo, float medios, float agudos)
        {
            Estante(gL, Hz, 120, graves, true); Estante(gR, Hz, 120, graves, true);
            Campana(cL, Hz, 500, cuerpo, 0.9); Campana(cR, Hz, 500, cuerpo, 0.9);
            Campana(mL, Hz, 2000, medios, 0.9); Campana(mR, Hz, 2000, medios, 0.9);
            Estante(aL, Hz, 6000, agudos, false); Estante(aR, Hz, 6000, agudos, false);
        }

        static void Estante(Bicuadra b, double hz, double f0, double db, bool grave)
        {
            if (Math.Abs(db) < 0.01) { b.Coeficientes(1, 0, 0, 1, 0, 0); return; }
            double A = Math.Pow(10, db / 40.0), w = 2 * Math.PI * f0 / hz, cw = Math.Cos(w), sw = Math.Sin(w);
            double S = 1.0, al = sw / 2 * Math.Sqrt((A + 1 / A) * (1 / S - 1) + 2), ra = 2 * Math.Sqrt(A) * al;
            double b0, b1, b2, a0, a1, a2;
            if (grave)
            {
                b0 = A * ((A + 1) - (A - 1) * cw + ra); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - ra);
                a0 = (A + 1) + (A - 1) * cw + ra; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - ra;
            }
            else
            {
                b0 = A * ((A + 1) + (A - 1) * cw + ra); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - ra);
                a0 = (A + 1) - (A - 1) * cw + ra; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - ra;
            }
            b.Coeficientes(b0, b1, b2, a0, a1, a2);
        }

        static void Campana(Bicuadra b, double hz, double f0, double db, double q)
        {
            if (Math.Abs(db) < 0.01) { b.Coeficientes(1, 0, 0, 1, 0, 0); return; }
            double A = Math.Pow(10, db / 40.0), w = 2 * Math.PI * f0 / hz, cw = Math.Cos(w), al = Math.Sin(w) / (2 * q);
            double b0 = 1 + al * A, b1 = -2 * cw, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * cw, a2 = 1 - al / A;
            b.Coeficientes(b0, b1, b2, a0, a1, a2);
        }

        public void Procesar(float[] f)
        {
            for (int i = 0; i + 1 < f.Length; i += 2)
            {
                float l = f[i], r = f[i + 1];
                if (Activo) { l = aL.Procesar(mL.Procesar(cL.Procesar(gL.Procesar(l)))); r = aR.Procesar(mR.Procesar(cR.Procesar(gR.Procesar(r)))); }
                f[i] = l * Salida; f[i + 1] = r * Salida;
            }
        }
    }

    /// <summary>Compresor de cuatro bandas (graves, cuerpo, medios, agudos), con cruces Linkwitz-Riley de cuarto orden.</summary>
    class CompresorMulti
    {
        readonly Bicuadra[] lpL = new Bicuadra[3], hpL = new Bicuadra[3], lpR = new Bicuadra[3], hpR = new Bicuadra[3];
        readonly float[] env = new float[4];
        public bool Activo;
        public readonly float[] UmbralDb = { -14f, -16f, -18f, -20f };
        public readonly float[] Relacion = { 1f, 1f, 1f, 1f };
        float rel; public int Hz = 44100;

        public void Ajustar()
        {
            double[] f = { 120, 500, 2000 };
            for (int k = 0; k < 3; k++)
            {
                if (lpL[k] == null) { lpL[k] = new Bicuadra(); hpL[k] = new Bicuadra(); lpR[k] = new Bicuadra(); hpR[k] = new Bicuadra(); }
                Coef(lpL[k], f[k], true); Coef(lpR[k], f[k], true); Coef(hpL[k], f[k], false); Coef(hpR[k], f[k], false);
            }
            rel = (float)Math.Exp(-1.0 / (Hz * 0.150));
        }
        static void Coef(Bicuadra b, double f0, bool pasoBajo)
        {
            double w = 2 * Math.PI * f0 / 44100.0, cw = Math.Cos(w), sw = Math.Sin(w), al = sw / (2 * 0.7071067811865476);
            double a0 = 1 + al, a1 = -2 * cw, a2 = 1 - al;
            double b0 = pasoBajo ? (1 - cw) / 2 : (1 + cw) / 2, b1 = pasoBajo ? (1 - cw) : -(1 + cw), b2 = b0;
            b.Coeficientes(b0, b1, b2, a0, a1, a2);
        }
        public void Limpiar()
        { for (int k = 0; k < 3; k++) if (lpL[k] != null) { lpL[k].Limpiar(); hpL[k].Limpiar(); lpR[k].Limpiar(); hpR[k].Limpiar(); } Array.Clear(env, 0, env.Length); }

        public void Procesar(float[] f)
        {
            for (int i = 0; i + 1 < f.Length; i += 2)
            {
                float l = f[i], r = f[i + 1];
                float b1L = Dos(lpL[0], l), b1R = Dos(lpR[0], r);
                float r1L = Dos(hpL[0], l), r1R = Dos(hpR[0], r);
                float b2L = Dos(lpL[1], r1L), b2R = Dos(lpR[1], r1R);
                float r2L = Dos(hpL[1], r1L), r2R = Dos(hpR[1], r1R);
                float b3L = Dos(lpL[2], r2L), b3R = Dos(lpR[2], r2R);
                float b4L = Dos(hpL[2], r2L), b4R = Dos(hpR[2], r2R);
                float g1 = Ganancia(0, b1L, b1R), g2 = Ganancia(1, b2L, b2R), g3 = Ganancia(2, b3L, b3R), g4 = Ganancia(3, b4L, b4R);
                f[i] = b1L * g1 + b2L * g2 + b3L * g3 + b4L * g4;
                f[i + 1] = b1R * g1 + b2R * g2 + b3R * g3 + b4R * g4;
            }
        }
        static float Dos(Bicuadra b, float x) { return b.Procesar(b.Procesar(x)); }
        float Ganancia(int b, float l, float r)
        {
            float pico = Math.Max(Math.Abs(l), Math.Abs(r));
            env[b] = pico > env[b] ? pico : env[b] * rel;
            float db = env[b] <= 1e-7f ? -120f : (float)(20 * Math.Log10(env[b]));
            if (db <= UmbralDb[b] || Relacion[b] <= 1.001f) return 1f;
            float sobre = db - UmbralDb[b];
            float quitar = sobre - sobre / Relacion[b];
            return (float)Math.Pow(10, -quitar / 20.0);
        }
    }

    /// <summary>Control automático de ganancia del programa, antes del procesador. Apagado de fábrica.</summary>
    class AgcPrograma
    {
        public bool Activo;
        public float ObjetivoDb = -18f, RealceMaxDb = 12f, RespuestaSeg = 3f;
        public float GananciaDb { get; private set; }
        public int Hz = 44100;
        public void Reiniciar() { GananciaDb = 0f; }
        /// <summary>Corrige la ganancia con el nivel del bloque que acaba de entrar.</summary>
        public void Bloque(float[] f, int n)
        {
            if (!Activo) { GananciaDb = 0f; return; }
            double suma = 0; for (int i = 0; i < n; i++) suma += (double)f[i] * f[i];
            if (suma <= 0) return;
            float rms = (float)Math.Sqrt(suma / n);
            float db = rms <= 1e-7f ? -120f : (float)(20 * Math.Log10(rms));
            float quiero = ObjetivoDb - db;
            if (quiero > RealceMaxDb) quiero = RealceMaxDb;
            if (quiero < -24f) quiero = -24f;
            float ms = n / 2f / Hz * 1000f;
            float k = (float)(1 - Math.Exp(-ms / Math.Max(200f, RespuestaSeg * 1000f)));
            GananciaDb += (quiero - GananciaDb) * k;
        }
        public float Ganancia { get { return (float)Math.Pow(10, GananciaDb / 20.0); } }
    }
}
