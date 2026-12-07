using System;
using System.IO;

namespace OLProducciones.Broadcast
{
    /// <summary>Toks horarios: tonos sintetizados por el propio programa (código original, sin audio de terceros).</summary>
    public static class Toks
    {
        public static readonly string[] Nombres = { "Sin tok", "Tok simple", "Campanada doble", "Cuatro notas", "Cinco pitidos" };
        public static string Carpeta { get { return Path.Combine(Ajustes.Dir, "Toks"); } }

        // notas: frecuencia, inicio y duración en segundos
        static float[][] Partitura(int i)
        {
            switch (i)
            {
                case 1: return new[] { new float[] { 880, 0, 0.6f } };
                case 2: return new[] { new float[] { 660, 0, 0.7f }, new float[] { 523, 0.45f, 1.0f } };
                case 3: return new[] { new float[] { 523, 0, 0.5f }, new float[] { 659, 0.35f, 0.5f }, new float[] { 784, 0.7f, 0.5f }, new float[] { 1047, 1.05f, 0.9f } };
                case 4: return new[] { new float[] { 1000, 0, 0.12f }, new float[] { 1000, 0.25f, 0.12f }, new float[] { 1000, 0.5f, 0.12f }, new float[] { 1000, 0.75f, 0.12f }, new float[] { 1000, 1.0f, 0.12f } };
            }
            return new float[0][];
        }

        /// <summary>Devuelve la ruta del wav del tok elegido (lo genera si hace falta), o null si es "Sin tok".</summary>
        public static string Ruta(string nombre)
        {
            int i = Array.IndexOf(Nombres, nombre); if (i <= 0) return null;
            try
            {
                Directory.CreateDirectory(Carpeta);
                string p = Path.Combine(Carpeta, "tok-" + i + ".wav");
                if (File.Exists(p)) return p;
                const int sr = 44100; var notas = Partitura(i); float fin = 0; foreach (var n in notas) fin = Math.Max(fin, n[1] + n[2]);
                int total = (int)((fin + 0.3f) * sr); var d = new short[total];
                foreach (var n in notas)
                {
                    int ini = (int)(n[1] * sr), len = (int)(n[2] * sr);
                    for (int k = 0; k < len && ini + k < total; k++)
                    {
                        double t = (double)k / sr; double env = Math.Min(1.0, k / (0.005 * sr)) * Math.Exp(-4.0 * t / n[2] * (i == 4 ? 0.3 : 1.0));
                        double v = Math.Sin(2 * Math.PI * n[0] * t) * 0.6 + Math.Sin(2 * Math.PI * n[0] * 2 * t) * 0.15;
                        d[ini + k] = (short)Math.Max(-32000, Math.Min(32000, d[ini + k] + v * env * 16000));
                    }
                }
                using (var fs = new FileStream(p, FileMode.Create)) using (var w = new BinaryWriter(fs))
                {
                    w.Write(new[] { 'R', 'I', 'F', 'F' }); w.Write(36 + total * 2); w.Write(new[] { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' }); w.Write(16); w.Write((short)1); w.Write((short)1);
                    w.Write(sr); w.Write(sr * 2); w.Write((short)2); w.Write((short)16); w.Write(new[] { 'd', 'a', 't', 'a' }); w.Write(total * 2); foreach (var s in d) w.Write(s);
                }
                return p;
            }
            catch { return null; }
        }
    }
}
