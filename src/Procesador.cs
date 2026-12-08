using System;
using System.Collections.Generic;

namespace OLProducciones.Broadcast
{
    /// <summary>Procesador de audio propio: ecualizador de 5 bandas, compresor y limitador final. Codigo original de Ol Producciones.</summary>
    class ProcesadorAudio
    {
        public volatile bool On;
        public volatile float GrComp, GrLim; // reduccion actual en dB (positivo)
        public float MaxGrComp, MaxGrLim;
        class Bq { public double b0, b1, b2, a1, a2; }
        class Estado { public double x1, x2, y1, y2; }
        Bq[] coef = new Bq[5]; readonly Estado[,] st = new Estado[2, 5];
        float thr = -18, ratio = 3, makeup = 1.5f, ceil = 0.891f, atk, rel, limRel; float env = 0, limG = 1f; double cG = 1;
        public static readonly double[] Frec = { 80, 250, 1000, 4000, 10000 };
        public static readonly string[] NombresBandas = { "Graves, 80 Hz", "Medios graves, 250 Hz", "Medios, 1 kHz", "Presencia, 4 kHz", "Agudos, 10 kHz" };
        public ProcesadorAudio() { for (int c = 0; c < 2; c++) for (int b = 0; b < 5; b++) st[c, b] = new Estado(); Configurar(new double[5], -18, 3, 10, 150, 0, -1); }

        static Bq Banda(int i, double g)
        {
            double fs = 44100, f0 = Frec[i], A = Math.Pow(10, g / 40), w = 2 * Math.PI * f0 / fs, cw = Math.Cos(w), sw = Math.Sin(w);
            double b0, b1, b2, a0, a1, a2;
            if (i == 0) { double al = sw / 2 * Math.Sqrt(2), s = 2 * Math.Sqrt(A) * al; b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s); a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s; }
            else if (i == 4) { double al = sw / 2 * Math.Sqrt(2), s = 2 * Math.Sqrt(A) * al; b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s); a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s; }
            else { double al = sw / (2 * 1.0); b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; }
            return new Bq { b0 = b0 / a0, b1 = b1 / a0, b2 = b2 / a0, a1 = a1 / a0, a2 = a2 / a0 };
        }
        /// <summary>gainsDb: 5 ganancias. thrDb umbral, ratio, atkMs, relMs, makeupDb, ceilDb techo del limitador.</summary>
        public void Configurar(double[] gainsDb, double thrDb, double ratioV, double atkMs, double relMs, double makeupDb, double ceilDb)
        {
            var c = new Bq[5]; for (int i = 0; i < 5; i++) c[i] = Banda(i, gainsDb[i]); coef = c;
            thr = (float)thrDb; ratio = (float)Math.Max(1, ratioV); makeup = (float)Math.Pow(10, makeupDb / 20); ceil = (float)Math.Pow(10, Math.Min(0, ceilDb) / 20);
            atk = (float)Math.Exp(-1.0 / (44.1 * Math.Max(0.5, atkMs))); rel = (float)Math.Exp(-1.0 / (44.1 * Math.Max(5, relMs))); limRel = (float)Math.Exp(-1.0 / (44.1 * 80));
        }
        public void ResetMax() { MaxGrComp = 0; MaxGrLim = 0; }
        /// <summary>Procesa un par estereo en sitio.</summary>
        public void Par(ref float l, ref float r)
        {
            var c = coef; double[] x = { l, r };
            for (int ch = 0; ch < 2; ch++)
            {
                double v = x[ch];
                for (int b = 0; b < 5; b++)
                {
                    var q = c[b]; var s = st[ch, b];
                    if (q.b0 == 1 && q.b1 == q.a1 && q.b2 == q.a2) continue; // banda a 0 dB
                    double y = q.b0 * v + q.b1 * s.x1 + q.b2 * s.x2 - q.a1 * s.y1 - q.a2 * s.y2; s.x2 = s.x1; s.x1 = v; s.y2 = s.y1; s.y1 = y; v = y;
                }
                x[ch] = v;
            }
            float a = (float)Math.Max(Math.Abs(x[0]), Math.Abs(x[1]));
            env = a > env ? atk * env + (1 - atk) * a : rel * env + (1 - rel) * a; if (a > env) env = a * (1 - atk) + env * atk;
            float lv = env > 1e-6f ? 20f * (float)Math.Log10(env) : -120f, over = lv - thr, red = 0;
            if (over > 3) red = over * (1 - 1 / ratio); else if (over > -3) { float t = over + 3; red = (1 - 1 / ratio) * t * t / 12f; }
            float gC = (float)Math.Pow(10, -red / 20) * makeup; GrComp = red; if (red > MaxGrComp) MaxGrComp = red;
            float o0 = (float)x[0] * gC, o1 = (float)x[1] * gC;
            float pk = Math.Max(Math.Abs(o0), Math.Abs(o1)), need = pk > ceil ? ceil / pk : 1f;
            if (need < limG) limG = need; else limG = 1f - (1f - limG) * limRel;
            if (limG < 1f) { float gr = -20f * (float)Math.Log10(limG); GrLim = gr; if (gr > MaxGrLim) MaxGrLim = gr; } else GrLim = 0;
            l = o0 * limG; r = o1 * limG;
        }
    }

    static class PresetsProcesador
    {
        // orden: 5 ganancias EQ, umbral, relacion, ataque, liberacion, ganancia de salida, techo
        public static readonly string[] Nombres = { "Estudio de radio FM, profesional", "Voz clara", "Música suave", "Plano, sin cambios" };
        public static readonly int[][] Valores = {
            new[] { 2, -1, 0, 2, 2, -18, 3, 10, 150, 4, -1 },
            new[] { -3, -2, 1, 3, 1, -20, 3, 5, 120, 3, -1 },
            new[] { 1, 0, 0, 1, 1, -14, 2, 20, 250, 2, -1 },
            new[] { 0, 0, 0, 0, 0, 0, 1, 10, 100, 0, -1 } };
        public static readonly string[] Claves = { "paEq0", "paEq1", "paEq2", "paEq3", "paEq4", "paThr", "paRatio", "paAtk", "paRel", "paMk", "paCeil" };
    }
}
