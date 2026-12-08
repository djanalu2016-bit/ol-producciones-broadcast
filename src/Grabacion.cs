using System;
using System.Collections.Generic;
using System.IO;
using NAudio.MediaFoundation;
using NAudio.Wave;

namespace OLProducciones.Broadcast
{
    // Formatos de grabación: MP3 (LAME incluido), WAV, FLAC (codificador propio),
    // OGG Vorbis (biblioteca administrada OggVorbisEncoder, licencia MIT) y AAC (M4A) y WMA
    // mediante Windows Media Foundation, que ya trae Windows.
    class Recorder : AsyncSink
    {
        public static readonly string[] Formatos = { "MP3", "WAV", "FLAC", "OGG Vorbis", "AAC (M4A)", "WMA" };
        public static readonly int[] Calidades = { 64, 96, 128, 160, 192, 224, 256, 288, 320 };
        public static bool EsSinPerdida(string f) { return f == "WAV" || f == "FLAC"; }
        public string Folder = ""; public string Formato = "MP3"; public int Kbps = 128, SplitMin = 0;
        public string LastFile = "";
        static bool mfIniciado;

        static string Ext(string f) { switch (f) { case "WAV": return ".wav"; case "FLAC": return ".flac"; case "OGG Vorbis": return ".ogg"; case "AAC (M4A)": return ".m4a"; case "WMA": return ".wma"; default: return ".mp3"; } }

        sealed class Tira : IWaveProvider
        {
            readonly Func<byte[]> pop; readonly Func<bool> fin; byte[] resto = new byte[0]; int pos;
            public Tira(Func<byte[]> p, Func<bool> f) { pop = p; fin = f; }
            public WaveFormat WaveFormat { get { return new WaveFormat(44100, 16, 2); } }
            public int Read(byte[] buffer, int offset, int count)
            {
                int n = 0;
                while (n < count)
                {
                    if (pos >= resto.Length)
                    {
                        var b = pop();
                        if (b == null) { if (fin()) break; if (n > 0) break; continue; }
                        resto = b; pos = 0;
                    }
                    int c = Math.Min(count - n, resto.Length - pos);
                    Buffer.BlockCopy(resto, pos, buffer, offset + n, c); pos += c; n += c;
                }
                return n;
            }
        }

        protected override void Loop()
        {
            try
            {
                Directory.CreateDirectory(Folder);
                string fmt = Formato; bool mf = fmt == "AAC (M4A)" || fmt == "WMA";
                if (mf && !mfIniciado) { MediaFoundationApi.Startup(); mfIniciado = true; }
                while (run)
                {
                    string path = Path.Combine(Folder, "Ol-Producciones-Broadcast-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + Ext(fmt));
                    var wf = new WaveFormat(44100, 16, 2);
                    DateTime started = DateTime.Now; LastFile = path;
                    Say("Grabando en " + path);
                    if (mf)
                    {
                        var tira = new Tira(() => { byte[] d; return Pop(out d) ? d : null; }, () => !run || (SplitMin > 0 && (DateTime.Now - started).TotalMinutes >= SplitMin));
                        var tipo = MediaFoundationEncoder.SelectMediaType(fmt == "WMA" ? AudioSubtypes.MFAudioFormat_WMAudioV8 : AudioSubtypes.MFAudioFormat_AAC, wf, Kbps * 1000);
                        if (tipo == null) throw new InvalidOperationException("Este Windows no trae el codificador de " + fmt + ". Elige otro formato.");
                        using (var enc = new MediaFoundationEncoder(tipo)) enc.Encode(path, tira);
                        continue;
                    }
                    IDisposable w; Action<byte[]> write;
                    if (fmt == "MP3") { var m = new NAudio.Lame.LameMP3FileWriter(path, wf, Kbps); w = m; write = d => m.Write(d, 0, d.Length); }
                    else if (fmt == "FLAC") { var m = new FlacEscritor(path); w = m; write = m.Write; }
                    else if (fmt == "OGG Vorbis") { var m = new OggEscritor(path, Kbps); w = m; write = m.Write; }
                    else { var m = new WaveFileWriter(path, wf); w = m; write = d => m.Write(d, 0, d.Length); }
                    try
                    {
                        while (run)
                        {
                            byte[] blk;
                            if (Pop(out blk)) write(blk);
                            if (SplitMin > 0 && (DateTime.Now - started).TotalMinutes >= SplitMin) break;
                        }
                        byte[] resto; while (Pop(out resto)) write(resto);
                    }
                    finally { try { w.Dispose(); } catch { } }
                }
            }
            catch (Exception ex) { Say("La grabación se detuvo: " + ex.Message); }
            finally { run = false; Say("Grabación detenida."); }
        }
    }

    // Escritor FLAC propio: 16 bits, 44100 Hz, estéreo, canales independientes,
    // predictores fijos de orden 0 a 4 y codificación Rice de una partición.
    sealed class FlacEscritor : IDisposable
    {
        const int Bloque = 4096;
        readonly FileStream f; readonly int[][] ch = { new int[Bloque], new int[Bloque] }; int n; long total; long frames;
        readonly List<byte> pend = new List<byte>();
        public FlacEscritor(string path)
        {
            f = new FileStream(path, FileMode.Create, FileAccess.ReadWrite);
            var h = new List<byte>(); h.AddRange(new byte[] { (byte)'f', (byte)'L', (byte)'a', (byte)'C', 0x80, 0, 0, 34 });
            h.Add(Bloque >> 8 & 255); h.Add(Bloque & 255); h.Add(Bloque >> 8 & 255); h.Add(Bloque & 255);
            h.AddRange(new byte[6]);
            Cabecera(h, 0);
            h.AddRange(new byte[16]);
            f.Write(h.ToArray(), 0, h.Count);
        }
        static void Cabecera(List<byte> h, long total)
        {
            ulong v = ((ulong)44100 << 44) | ((ulong)1 << 41) | ((ulong)15 << 36) | (ulong)(total & 0xFFFFFFFFFL);
            for (int i = 7; i >= 0; i--) h.Add((byte)(v >> (i * 8)));
        }
        public void Write(byte[] d)
        {
            for (int i = 0; i + 3 < d.Length; i += 4)
            {
                ch[0][n] = (short)(d[i] | d[i + 1] << 8); ch[1][n] = (short)(d[i + 2] | d[i + 3] << 8); n++;
                if (n == Bloque) Volcar();
            }
        }
        // Escritor de bits
        List<byte> o; int acc, nb;
        void Bits(uint v, int c) { for (int i = c - 1; i >= 0; i--) { acc = (acc << 1) | (int)((v >> i) & 1); if (++nb == 8) { o.Add((byte)acc); acc = 0; nb = 0; } } }
        void Alinear() { while (nb != 0) Bits(0, 1); }
        static byte Crc8(List<byte> b) { int c = 0; foreach (var x in b) { c ^= x; for (int i = 0; i < 8; i++) c = (c & 0x80) != 0 ? ((c << 1) ^ 0x07) & 255 : (c << 1) & 255; } return (byte)c; }
        static ushort Crc16(List<byte> b) { int c = 0; foreach (var x in b) { c ^= x << 8; for (int i = 0; i < 8; i++) c = (c & 0x8000) != 0 ? ((c << 1) ^ 0x8005) & 0xFFFF : (c << 1) & 0xFFFF; } return (ushort)c; }
        static int[] Residuo(int[] x, int len, int orden)
        {
            var r = new int[len];
            for (int i = orden; i < len; i++)
            {
                long p = 0;
                switch (orden) { case 1: p = x[i - 1]; break; case 2: p = 2L * x[i - 1] - x[i - 2]; break; case 3: p = 3L * x[i - 1] - 3L * x[i - 2] + x[i - 3]; break; case 4: p = 4L * x[i - 1] - 6L * x[i - 2] + 4L * x[i - 3] - x[i - 4]; break; }
                r[i] = (int)(x[i] - p);
            }
            return r;
        }
        static long Costo(int[] r, int ini, int len, out int k)
        {
            long best = long.MaxValue; k = 0;
            for (int kk = 0; kk <= 14; kk++) { long c = 0; for (int i = ini; i < len; i++) { uint u = (uint)((r[i] << 1) ^ (r[i] >> 31)); c += (u >> kk) + 1 + kk; } if (c < best) { best = c; k = kk; } }
            return best;
        }
        void Subtrama(int[] x, int len)
        {
            int mejor = 0, mk = 0; long mc = long.MaxValue; int[] mr = null;
            for (int ord = 0; ord <= 4 && ord < len; ord++) { var r = Residuo(x, len, ord); int k; long c = Costo(r, ord, len, out k) + ord * 16; if (c < mc) { mc = c; mejor = ord; mk = k; mr = r; } }
            if (mc > (long)len * 16) { Bits(0x02, 8); for (int i = 0; i < len; i++) Bits((uint)(x[i] & 0xFFFF), 16); return; }
            Bits((uint)((8 + mejor) << 1), 8);
            for (int i = 0; i < mejor; i++) Bits((uint)(x[i] & 0xFFFF), 16);
            Bits(0, 2); Bits(0, 4); Bits((uint)mk, 4);
            for (int i = mejor; i < len; i++)
            {
                uint u = (uint)((mr[i] << 1) ^ (mr[i] >> 31)); uint q = u >> mk;
                while (q >= 8) { Bits(0, 8); q -= 8; }
                Bits(1, (int)q + 1); if (mk > 0) Bits(u & ((1u << mk) - 1), mk);
            }
        }
        void Volcar()
        {
            if (n == 0) return;
            o = new List<byte>(); acc = 0; nb = 0;
            bool entero = n == Bloque;
            Bits(0xFFF8, 16); Bits(entero ? 0xCu : 0x7u, 4); Bits(9, 4); Bits(1, 4); Bits(4, 3); Bits(0, 1);
            long fr = frames; if (fr < 0x80) Bits((uint)fr, 8); else { int extra = fr < 0x800 ? 1 : fr < 0x10000 ? 2 : fr < 0x200000 ? 3 : fr < 0x4000000 ? 4 : 5; Bits((uint)((0xFF00 >> (extra + 1)) & 0xFF | (int)(fr >> (6 * extra))), 8); for (int i = extra - 1; i >= 0; i--) Bits((uint)(0x80 | ((fr >> (6 * i)) & 0x3F)), 8); }
            if (!entero) Bits((uint)(n - 1), 16);
            Bits(Crc8(o), 8);
            Subtrama(ch[0], n); Subtrama(ch[1], n);
            Alinear(); Bits(Crc16(o), 16);
            f.Write(o.ToArray(), 0, o.Count); total += n; frames++; n = 0;
        }
        public void Dispose()
        {
            try { Volcar(); var h = new List<byte>(); Cabecera(h, total); f.Position = 18; f.Write(h.ToArray(), 0, 8); } finally { f.Dispose(); }
        }
    }

    // Escritor OGG Vorbis con calidad variable derivada de los kbps elegidos.
    sealed class OggEscritor : IDisposable
    {
        readonly FileStream f; readonly OggVorbisEncoder.OggStream os; readonly OggVorbisEncoder.ProcessingState ps;
        static float Calidad(int kbps) { if (kbps >= 320) return 0.9f; if (kbps >= 288) return 0.85f; if (kbps >= 256) return 0.8f; if (kbps >= 224) return 0.7f; if (kbps >= 192) return 0.6f; if (kbps >= 160) return 0.5f; if (kbps >= 128) return 0.4f; if (kbps >= 96) return 0.2f; return 0.0f; }
        public OggEscritor(string path, int kbps)
        {
            f = new FileStream(path, FileMode.Create, FileAccess.Write);
            var info = OggVorbisEncoder.VorbisInfo.InitVariableBitRate(2, 44100, Calidad(kbps));
            os = new OggVorbisEncoder.OggStream(new Random().Next());
            var cm = new OggVorbisEncoder.Comments(); cm.AddTag("ENCODER", "Ol Producciones Broadcaster");
            os.PacketIn(OggVorbisEncoder.HeaderPacketBuilder.BuildInfoPacket(info)); os.PacketIn(OggVorbisEncoder.HeaderPacketBuilder.BuildCommentsPacket(cm)); os.PacketIn(OggVorbisEncoder.HeaderPacketBuilder.BuildBooksPacket(info));
            Paginas(true);
            ps = OggVorbisEncoder.ProcessingState.Create(info);
        }
        void Paginas(bool forzar)
        {
            OggVorbisEncoder.OggPage pg;
            while (os.PageOut(out pg, forzar)) { f.Write(pg.Header, 0, pg.Header.Length); f.Write(pg.Body, 0, pg.Body.Length); }
        }
        void Paquetes()
        {
            OggVorbisEncoder.OggPacket pk;
            while (!os.Finished && ps.PacketOut(out pk)) { os.PacketIn(pk); Paginas(false); }
        }
        public void Write(byte[] d)
        {
            int n = d.Length / 4; if (n == 0) return;
            var s = new float[2][] { new float[n], new float[n] };
            for (int i = 0; i < n; i++) { s[0][i] = (short)(d[i * 4] | d[i * 4 + 1] << 8) / 32768f; s[1][i] = (short)(d[i * 4 + 2] | d[i * 4 + 3] << 8) / 32768f; }
            ps.WriteData(s, n); Paquetes();
        }
        public void Dispose() { try { ps.WriteEndOfStream(); Paquetes(); Paginas(true); } finally { f.Dispose(); } }
    }
}
