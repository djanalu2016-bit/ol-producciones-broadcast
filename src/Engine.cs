using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace OLProducciones.Broadcast
{
    static class Fmt { public static readonly WaveFormat F = WaveFormat.CreateIeeeFloatWaveFormat(44100, 2); }

    /// <summary>Reproductor con lista, cola de archivos sueltos y fundidos de entrada y salida.</summary>
    class Deck : ISampleProvider
    {
        public WaveFormat WaveFormat { get { return Fmt.F; } }
        readonly object lk = new object();
        public readonly List<string> Items = new List<string>();
        readonly Queue<string> pending = new Queue<string>();
        public int Index = -1;
        public bool Auto = true, Repeat = true;
        public static int Curve; public static Func<string, double[]> Regla; public static float SilThr = -1f;
        /// <summary>Con verdadero, al detener la musica baja el volumen en vez de cortar de golpe.</summary>
        public static bool FadeStop;
        float effIn = -1, effOut = -1, effOv = -1, nEffIn = -1, nEffOut = -1, nEffOv = -1; string nPath = "";
        float InEff { get { return effIn >= 0 ? effIn : FadeIn; } } float OutEff { get { return effOut >= 0 ? effOut : FadeOut; } } float OvEff { get { return effOv >= 0 ? effOv : Overlap; } }
        void Regl(string path, out float i, out float o, out float v) { i = -1; o = -1; v = -1; try { var r = Regla == null ? null : Regla(path); if (r != null) { i = (float)r[0]; o = (float)r[1]; v = (float)r[2]; } } catch { } }
        static double[] ScanSil(string path, float thrDb)
        {
            float thr = (float)Math.Pow(10, -thrDb / 20.0);
            using (var r = new AudioFileReader(path))
            {
                int bps = r.WaveFormat.AverageBytesPerSecond; double len = (double)r.Length / bps; double st = 0, en = len; var buf = new float[8192]; int ch = r.WaveFormat.Channels, sr = r.WaveFormat.SampleRate;
                long read = 0; bool found = false; long maxS = 30L * sr * ch;
                while (read < maxS && !found) { int k = r.Read(buf, 0, buf.Length); if (k <= 0) break; for (int i = 0; i < k; i++) if (Math.Abs(buf[i]) > thr) { st = (double)(read + i) / (sr * ch); found = true; break; } read += k; }
                if (!found) return new double[] { 0, len };
                long back = (long)(30.0 * bps); long pos = Math.Max(0, r.Length - back); pos -= pos % r.WaveFormat.BlockAlign; r.Position = pos; read = pos / 4; long last = -1;
                while (true) { int k = r.Read(buf, 0, buf.Length); if (k <= 0) break; for (int i = k - 1; i >= 0; i--) if (Math.Abs(buf[i]) > thr) { last = read + i; break; } read += k; }
                if (last >= 0) en = Math.Min(len, (double)last / (sr * ch) + 0.3);
                return new double[] { Math.Max(0, st - 0.05), Math.Max(st + 1, en) };
            }
        } public float Volume = 1f, FadeIn = 2f, FadeOut = 3f, Overlap = 0f;
        AudioFileReader nReader; ISampleProvider nCur; long nFrames, nTotal; int nIndex; string nName = "";
        public Func<float> GainExtra;
        public string Name = "";
        AudioFileReader reader; ISampleProvider cur;
        long frames, total;
        volatile bool playing, paused;
        public string Current = "", CurrentPath = "";
        public event Action<Deck, string> Changed;
        public event Action<string> Problem;

        public bool Playing { get { return playing && !paused; } }
        public bool Active { get { return playing; } }

        public void PlayIndex(int i)
        {
            lock (lk)
            {
                if (i < 0 || i >= Items.Count) return;
                Index = i; Open(Items[i]); playing = true; paused = false;
            }
        }
        public void PlayOrResume()
        {
            lock (lk)
            {
                if (playing && paused) { paused = false; return; }
                if (playing) return;
                if (cur == null && pending.Count > 0) { Open(pending.Dequeue()); playing = true; return; }
                if (Items.Count == 0) return;
                if (Index < 0 || Index >= Items.Count) Index = 0;
                Open(Items[Index]); playing = true; paused = false;
            }
        }
        public double CuePoint = -1;
        public double Position { get { return frames / 44100.0; } }
        public double Length { get { return total / 44100.0; } }
        public bool SeekTo(double sec) { lock (lk) { if (reader == null || !playing) return false; sec = Math.Max(0, Math.Min(sec, Math.Max(0, total / 44100.0 - 1))); try { reader.CurrentTime = TimeSpan.FromSeconds(sec); frames = (long)(sec * 44100); return true; } catch { return false; } } }
        public bool Seek(double delta) { return SeekTo(Position + delta); }
        public void Pause() { lock (lk) { if (playing) paused = true; } }
        float stopGain = 1f; bool parando; bool avisarFin; DateTime stopInicio = DateTime.MinValue;
        public void Stop()
        {
            bool avisar = false;
            lock (lk)
            {
                // Con el fundido de salida activado, primero baja el volumen y despues se detiene.
                if (FadeStop && playing && !paused && cur != null && !parando) { parando = true; stopGain = 1f; stopInicio = DateTime.Now; }
                else { CloseCur(); playing = false; paused = false; parando = false; pending.Clear(); Current = ""; avisar = true; }
            }
            if (avisar) Notify("");
        }
        public void Next() { lock (lk) { AdvanceLocked(true); } }
        /// <summary>Pone un archivo suelto: suena de inmediato si no hay nada, o al terminar lo actual.</summary>
        public void Enqueue(string path)
        {
            lock (lk)
            {
                if (!playing || cur == null) { Open(path); playing = true; paused = false; }
                else pending.Enqueue(path);
            }
        }
        /// <summary>Pone un archivo suelto cortando lo que suene.</summary>
        public void PlayNow(string path) { lock (lk) { pending.Clear(); Open(path); playing = true; paused = false; } }

        void Notify(string n) { var h = Changed; if (h != null) { try { h(this, n); } catch { } } }

        void CloseNext()
        {
            nCur = null; if (nReader != null) { try { nReader.Dispose(); } catch { } nReader = null; }
            nFrames = 0; nTotal = 0; nName = "";
        }

        ISampleProvider OpenTrack(string path, out AudioFileReader rd, out long tot)
        {
            rd = new AudioFileReader(path);
            ISampleProvider p = rd;
            if (p.WaveFormat.SampleRate != 44100) p = new WdlResamplingSampleProvider(p, 44100);
            if (p.WaveFormat.Channels == 1) p = new MonoToStereoSampleProvider(p);
            else if (p.WaveFormat.Channels > 2) p = new MultiplexingSampleProvider(new ISampleProvider[] { p, p }, 2);
            tot = (long)(rd.TotalTime.TotalSeconds * 44100);
            if (SilThr > 0) { try { var se = ScanSil(path, SilThr); rd.CurrentTime = TimeSpan.FromSeconds(se[0]); tot = (long)((se[1] - se[0]) * 44100); rd.CurrentTime = TimeSpan.FromSeconds(se[0]); } catch { } }
            return p;
        }

        // Empieza la pista siguiente para mezclarla encima del final de la actual (fundido cruzado).
        void StartNext()
        {
            string path = null; int ix = Index;
            if (pending.Count > 0) path = pending.Peek();
            else if (Auto && Items.Count > 0)
            {
                int n = Index + 1;
                if (n >= Items.Count) { if (Repeat) n = 0; else return; }
                path = Items[n]; ix = n;
            }
            if (path == null) return;
            try
            {
                AudioFileReader rd; long tot; var p = OpenTrack(path, out rd, out tot);
                if (pending.Count > 0) pending.Dequeue();
                nReader = rd; nCur = p; nTotal = tot; nFrames = 0; nIndex = ix; nName = Path.GetFileNameWithoutExtension(path); nPath = path; Regl(path, out nEffIn, out nEffOut, out nEffOv);
            }
            catch (Exception ex)
            {
                if (pending.Count > 0) pending.Dequeue(); else Index = ix;
                var h = Problem; if (h != null) { try { h("No se pudo abrir " + Path.GetFileName(path) + ": " + ex.Message); } catch { } }
            }
        }

        void CloseCur()
        {
            CloseNext();
            cur = null;
            if (reader != null) { try { reader.Dispose(); } catch { } reader = null; }
            frames = 0; total = 0;
        }

        void Open(string path)
        {
            CloseCur();
            try
            {
                reader = new AudioFileReader(path);
                ISampleProvider p = reader;
                if (p.WaveFormat.SampleRate != 44100) p = new WdlResamplingSampleProvider(p, 44100);
                if (p.WaveFormat.Channels == 1) p = new MonoToStereoSampleProvider(p);
                else if (p.WaveFormat.Channels > 2) p = new MultiplexingSampleProvider(new ISampleProvider[] { p, p }, 2);
                cur = p;
                total = (long)(reader.TotalTime.TotalSeconds * 44100);
                if (SilThr > 0) { try { var se = ScanSil(path, SilThr); reader.CurrentTime = TimeSpan.FromSeconds(se[0]); total = (long)((se[1] - se[0]) * 44100); } catch { } }
                Regl(path, out effIn, out effOut, out effOv);
                Current = Path.GetFileNameWithoutExtension(path); CurrentPath = path; CuePoint = -1;
                Notify(Current);
            }
            catch (Exception ex)
            {
                CloseCur();
                Current = "";
                var h = Problem; if (h != null) { try { h("No se pudo abrir " + Path.GetFileName(path) + ": " + ex.Message); } catch { } }
            }
        }

        void AdvanceLocked(bool manual)
        {
            CloseCur();
            if (pending.Count > 0) { Open(pending.Dequeue()); if (cur != null) { playing = true; paused = false; return; } }
            if (Auto && Items.Count > 0)
            {
                for (int tries = 0; tries < Items.Count; tries++)
                {
                    int n = Index + 1;
                    if (n >= Items.Count) { if (Repeat) n = 0; else { playing = false; Current = ""; Notify(""); return; } }
                    Index = n; Open(Items[n]);
                    if (cur != null) { playing = true; paused = false; return; }
                }
            }
            playing = false; paused = false; Current = ""; Notify("");
        }

        public int Read(float[] b, int o, int c)
        {
            int got = 0;
            lock (lk)
            {
                while (got < c && playing && !paused)
                {
                    if (cur == null) { AdvanceLocked(false); if (cur == null) break; continue; }
                    int n;
                    if (SilThr > 0 && total > 0 && frames >= total) n = 0; else { try { n = cur.Read(b, o + got, c - got); } catch { n = 0; } }
                    if (n <= 0)
                    {
                        if (nCur != null)
                        {
                            if (reader != null) { try { reader.Dispose(); } catch { } }
                            reader = nReader; cur = nCur; frames = nFrames; total = nTotal; Index = nIndex; Current = nName; CurrentPath = nPath; CuePoint = -1; effIn = nEffIn; effOut = nEffOut; effOv = nEffOv;
                            nReader = null; nCur = null; nFrames = 0; nTotal = 0; nName = "";
                            Notify(Current); continue;
                        }
                        AdvanceLocked(false); continue;
                    }
                    float ex = GainExtra != null ? GainExtra() : 1f;
                    float vol = Volume * ex;
                    bool cross = OvEff > 0.05f;
                    float fi = InEff * 44100f, fo = (cross ? OvEff : OutEff) * 44100f;
                    float[] mixb = null; int n2 = 0;
                    if (cross && nCur == null && total > fo * 2 && total - (frames + n / 2) <= fo) StartNext();
                    if (nCur != null)
                    {
                        mixb = new float[n];
                        try { n2 = nCur.Read(mixb, 0, n); } catch { n2 = 0; }
                    }
                    for (int i = 0; i + 1 < n; i += 2)
                    {
                        long f = frames + i / 2;
                        float g = vol;
                        if (fi > 0 && f < fi && nFrames == 0 && frames == f && !cross) g *= f / fi;
                        else if (fi > 0 && f < fi && !cross) g *= f / fi;
                        if (fo > 0 && total > 0)
                        {
                            float left = total - f;
                            if (left < fo)
                            {
                                float t = Math.Max(0f, left / fo);
                                g *= (cross || Curve == 1) ? (float)Math.Sin(t * Math.PI / 2) : (Curve == 2 ? t * t : t);
                            }
                        }
                        if (parando) g *= stopGain;
                        b[o + got + i] *= g; b[o + got + i + 1] *= g;
                        if (mixb != null && i + 1 < n2)
                        {
                            float t2 = Math.Min(1f, (nFrames + i / 2) / Math.Max(1f, fo));
                            float g2 = vol * (float)Math.Sin(t2 * Math.PI / 2);
                            b[o + got + i] += mixb[i] * g2; b[o + got + i + 1] += mixb[i + 1] * g2;
                        }
                    }
                    if (mixb != null) nFrames += n2 / 2;
                    frames += n / 2;
                    got += n;
                    if (parando)
                    {
                        if ((DateTime.Now - stopInicio).TotalSeconds > 1.5) stopGain = 0f;
                        stopGain -= n / (0.4f * 44100f);
                        if (stopGain <= 0f) { stopGain = 0f; CloseCur(); playing = false; paused = false; parando = false; pending.Clear(); Current = ""; avisarFin = true; }
                    }
                }
            }
            if (avisarFin) { avisarFin = false; Notify(""); }
            for (int k = got; k < c; k++) b[o + k] = 0f;
            return c;
        }
    }

    /// <summary>Entrada del micrófono. Solo entra a la mezcla cuando esta abierto.</summary>
    class MicInput : ISampleProvider
    {
        public WaveFormat WaveFormat { get { return Fmt.F; } }
        WaveInEvent wi; BufferedWaveProvider buf; ISampleProvider src;
        public volatile bool Open;
        public float Gain = 1f, Pre = 1f;
        public bool DspOn, GateOn, DelOn, RevOn, ChoOn, FlaOn; public float GateThr = -45f, DelFb = 0.3f, DelMix = 0.3f, RevSize = 0.5f, RevMix = 0.25f, ChoVel = 0.8f, ChoProf = 10f, ChoMix = 0.3f, FlaVel = 0.5f, FlaProf = 3f, FlaFb = 0.4f, FlaMix = 0.4f; public int GateRel = 200;
        // Parámetros ampliados del procesador de canal. Los valores de fábrica son neutros: no cambian el sonido de antes.
        public int GateAtt = 3, GateHold = 0; public float GateRed = -80f;
        public int DelMsL = 300, DelMsR = 300; public float ChoAncho, FlaAncho;
        public int RevPre = 0; public float RevDecay = 0f, RevDamp = 0.25f, RevAncho = 0f;
        
        public RetornoFx RetDel, RetRev; readonly Compuerta gate = new Compuerta(); readonly Eco eco = new Eco(); readonly Reverb rev = new Reverb(); readonly ModFx coro = new ModFx(15), flan = new ModFx(2); public void AjustarEco(int ms) { eco.Ajustar(ms, ms); }
        public void AjustarEco(int msL, int msR) { eco.Ajustar(msL, msR); }
        public volatile float Peak;
        public string Error = "";
        public bool Running { get { return wi != null; } }

        public void Start(int device)
        {
            Stop();
            try
            {
                wi = new WaveInEvent { DeviceNumber = device, WaveFormat = new WaveFormat(44100, 16, 1), BufferMilliseconds = 40 };
                buf = new BufferedWaveProvider(wi.WaveFormat) { DiscardOnBufferOverflow = true, BufferDuration = TimeSpan.FromSeconds(1) };
                src = new MonoToStereoSampleProvider(buf.ToSampleProvider());
                wi.DataAvailable += (s, e) =>
                {
                    float pk = 0;
                    for (int i = 0; i + 1 < e.BytesRecorded; i += 2) { float v = Math.Abs(BitConverter.ToInt16(e.Buffer, i) / 32768f); if (v > pk) pk = v; }
                    Peak = pk;
                    if (Open) buf.AddSamples(e.Buffer, 0, e.BytesRecorded);
                };
                wi.StartRecording(); Error = "";
            }
            catch (Exception ex) { Error = ex.Message; Stop(); }
        }
        public void Stop()
        {
            if (wi != null) { try { wi.StopRecording(); wi.Dispose(); } catch { } wi = null; }
            buf = null; src = null; Peak = 0;
        }
        public int Read(float[] b, int o, int c)
        {
            int n = 0;
            if (Open && src != null) { try { n = src.Read(b, o, c); } catch { n = 0; } }
            for (int i = 0; i < n; i++) b[o + i] *= Gain * Pre;
            for (int i = n; i < c; i++) b[o + i] = 0f;
            if (DspOn && Open)
            {
                var tmp = new float[c]; Array.Copy(b, o, tmp, 0, c);
                if (GateOn) { gate.Procesar(b, o, c, GateThr, GateRel, GateAtt, GateHold, GateRed); Array.Copy(b, o, tmp, 0, c); }
                if (ChoOn) coro.Procesar(b, o, c, ChoVel, ChoProf, 0f, ChoMix, ChoAncho);
                if (FlaOn) flan.Procesar(b, o, c, FlaVel, FlaProf, FlaFb, FlaMix, FlaAncho);
                if (DelOn && RetDel != null) eco.Procesar(tmp, c, DelFb, DelMix, RetDel.Asegurar(c));
                if (RevOn && RetRev != null) rev.Procesar(tmp, c, RevSize, RevMix, RetRev.Asegurar(c), RevDamp, RevPre, RevDecay, RevAncho);
            }
            return c;
        }
    }

    /// <summary>Cola de bloques de audio atendida por su propio hilo (grabacion y transmision).</summary>
    abstract class AsyncSink
    {
        readonly ConcurrentQueue<byte[]> q = new ConcurrentQueue<byte[]>();
        Thread th; protected volatile bool run;
        public Action<string> Status;
        readonly System.Threading.AutoResetEvent hay = new System.Threading.AutoResetEvent(false);
        // Cola corta: bloques de 20 ms, como mucho 1 segundo de retraso acumulado si la red se atasca.
        public void Push(byte[] pcm) { if (!run) return; q.Enqueue(pcm); byte[] d; while (q.Count > 50) q.TryDequeue(out d); try { hay.Set(); } catch { } }
        // Espera a que llegue audio en vez de dormir 10 ms: el bloque sale en cuanto existe.
        protected bool Pop(out byte[] d) { if (q.TryDequeue(out d)) return true; try { hay.WaitOne(5); } catch { } return q.TryDequeue(out d); }
        protected void ClearQ() { byte[] d; while (q.TryDequeue(out d)) { } }
        protected void Say(string s) { var h = Status; if (h != null) { try { h(s); } catch { } } }
        public void Begin() { if (run) return; run = true; th = new Thread(Loop) { IsBackground = true, Name = GetType().Name }; th.Start(); }
        public void End() { run = false; var t = th; if (t != null) { try { t.Join(4000); } catch { } } th = null; ClearQ(); }
        public bool Running { get { return run; } }
        protected abstract void Loop();
    }

    class Streamer : AsyncSink
    {
        public string Kind = "Icecast", Host = "", Mount = "/", User = "source", Pass = "", Name = "Ol Producciones", Genre = "Variado", Url = "";
        public int Port = 8000, Kbps = 128; public bool Ssl, Mono, Meta = true;
        public volatile string Song = ""; volatile string sentSong = "";
        public string Version = "1.0";

        sealed class V2Stream : Stream
        {
            readonly ShoutcastV2 sc; public V2Stream(ShoutcastV2 s) { sc = s; }
            public override bool CanRead { get { return false; } }
            public override bool CanSeek { get { return false; } }
            public override bool CanWrite { get { return true; } }
            public override long Length { get { throw new NotSupportedException(); } }
            public override long Position { get { throw new NotSupportedException(); } set { throw new NotSupportedException(); } }
            public override void Flush() { }
            public override int Read(byte[] b, int o, int c) { throw new NotSupportedException(); }
            public override long Seek(long o, SeekOrigin r) { throw new NotSupportedException(); }
            public override void SetLength(long v) { throw new NotSupportedException(); }
            public override void Write(byte[] b, int o, int c) { var t = new byte[c]; Array.Copy(b, o, t, 0, c); sc.Enviar(t, c); }
        }

        void LoopV2()
        {
            int waitMs = 250;
            while (run)
            {
                ShoutcastV2 sc = null; NAudio.Lame.LameMP3FileWriter enc = null;
                try
                {
                    Say("Conectando con " + Host + ":" + Port + " (Shoutcast versión 2)...");
                    sc = new ShoutcastV2(Host, Port, User, Pass) { BitrateKbps = Kbps, NombreEmisora = Name };
                    sc.Conectar();
                    enc = new NAudio.Lame.LameMP3FileWriter(new V2Stream(sc), new WaveFormat(44100, 16, Mono ? 1 : 2), Kbps);
                    ClearQ(); sentSong = ""; waitMs = 250;
                    Say("Transmitiendo en vivo.");
                    while (run)
                    {
                        byte[] blk;
                        if (!Pop(out blk)) blk = null; if (blk != null) enc.Write(blk, 0, blk.Length);
                        string sg = Meta ? Song : "";
                        if (sg != sentSong) { sentSong = sg; try { sc.Metadatos(sg); } catch { } }
                    }
                }
                catch (Exception ex) { if (run) Say("Se perdió la conexión: " + ex.Message + " Reintentando en " + (waitMs < 1000 ? "menos de un segundo" : (waitMs / 1000) + " segundos") + "."); }
                finally
                {
                    try { if (enc != null) enc.Dispose(); } catch { }
                    try { if (sc != null) sc.Cerrar(); } catch { }
                }
                for (int i = 0; i < waitMs / 50 && run; i++) Thread.Sleep(50);
                waitMs = Math.Min(8000, waitMs * 2);
            }
            Say("Transmisión desconectada.");
        }

        sealed class OutStream : Stream
        {
            readonly Stream s; public OutStream(Stream s) { this.s = s; }
            public override bool CanRead { get { return false; } }
            public override bool CanSeek { get { return false; } }
            public override bool CanWrite { get { return true; } }
            public override long Length { get { throw new NotSupportedException(); } }
            public override long Position { get { throw new NotSupportedException(); } set { throw new NotSupportedException(); } }
            public override void Flush() { s.Flush(); }
            public override int Read(byte[] b, int o, int c) { throw new NotSupportedException(); }
            public override long Seek(long o, SeekOrigin r) { throw new NotSupportedException(); }
            public override void SetLength(long v) { throw new NotSupportedException(); }
            public override void Write(byte[] b, int o, int c) { s.Write(b, o, c); }
        }

        static string ReadHead(Stream s, string endMark, int max)
        {
            var sb = new System.Text.StringBuilder();
            while (sb.Length < max)
            {
                int b = s.ReadByte(); if (b < 0) break; sb.Append((char)b);
                if (sb.ToString().EndsWith(endMark, StringComparison.Ordinal)) break;
            }
            return sb.ToString();
        }

        Stream Connect(out System.Net.Sockets.TcpClient tcp)
        {
            int port = Kind == "Shoutcast" ? Port + 1 : Port;
            tcp = new System.Net.Sockets.TcpClient();
            var ar = tcp.BeginConnect(Host, port, null, null);
            if (!ar.AsyncWaitHandle.WaitOne(5000)) { tcp.Close(); throw new IOException("No hubo respuesta del servidor en 5 segundos."); }
            tcp.EndConnect(ar);
            tcp.NoDelay = true; tcp.SendBufferSize = 16384; tcp.SendTimeout = 8000; tcp.ReceiveTimeout = 8000;
            Stream s = tcp.GetStream();
            if (Ssl && Kind != "Shoutcast") { var ss = new System.Net.Security.SslStream(s); ss.AuthenticateAsClient(Host); s = ss; }
            var enc = System.Text.Encoding.UTF8;
            if (Kind == "Shoutcast")
            {
                byte[] a = enc.GetBytes(Pass + "\r\n"); s.Write(a, 0, a.Length);
                string r = ReadHead(s, "\n", 200);
                if (!r.StartsWith("OK")) throw new IOException("El servidor Shoutcast no aceptó la contraseña: " + r.Trim());
                ReadHead(s, "\n", 200);
                string h = "icy-name:" + Name + "\r\nicy-genre:" + Genre + "\r\nicy-url:" + Url + "\r\nicy-pub:0\r\nicy-br:" + Kbps + "\r\ncontent-type:audio/mpeg\r\n\r\n";
                byte[] hb = enc.GetBytes(h); s.Write(hb, 0, hb.Length);
            }
            else
            {
                string m = Mount.StartsWith("/") ? Mount : "/" + Mount;
                string auth = Convert.ToBase64String(enc.GetBytes(User + ":" + Pass));
                string h = "PUT " + m + " HTTP/1.1\r\nHost: " + Host + ":" + Port + "\r\nAuthorization: Basic " + auth + "\r\nUser-Agent: OlProduccionesBroadcast/" + Version + "\r\nContent-Type: audio/mpeg\r\nice-name: " + Name + "\r\nice-genre: " + Genre + "\r\nice-url: " + Url + "\r\nice-public: 0\r\nice-audio-info: ice-samplerate=44100;ice-bitrate=" + Kbps + ";ice-channels=2\r\nExpect: 100-continue\r\n\r\n";
                byte[] hb = enc.GetBytes(h); s.Write(hb, 0, hb.Length);
                string r = ReadHead(s, "\r\n\r\n", 2000);
                if (!(r.StartsWith("HTTP/1.1 100") || r.StartsWith("HTTP/1.0 200") || r.StartsWith("HTTP/1.1 200")))
                    throw new IOException("El servidor Icecast respondió: " + (r.Split('\n')[0]).Trim());
            }
            tcp.ReceiveTimeout = 0;
            return s;
        }

        void SendSong(string song)
        {
            try
            {
                string q = Uri.EscapeDataString(song);
                string u;
                var rq = default(System.Net.HttpWebRequest);
                if (Kind == "Shoutcast")
                {
                    u = "http://" + Host + ":" + Port + "/admin.cgi?pass=" + Uri.EscapeDataString(Pass) + "&mode=updinfo&song=" + q;
                    rq = (System.Net.HttpWebRequest)System.Net.WebRequest.Create(u);
                    rq.UserAgent = "Mozilla/5.0";
                }
                else
                {
                    string m = Mount.StartsWith("/") ? Mount : "/" + Mount;
                    u = (Ssl ? "https://" : "http://") + Host + ":" + Port + "/admin/metadata?mode=updinfo&mount=" + Uri.EscapeDataString(m) + "&song=" + q;
                    rq = (System.Net.HttpWebRequest)System.Net.WebRequest.Create(u);
                    rq.Headers["Authorization"] = "Basic " + Convert.ToBase64String(System.Text.Encoding.UTF8.GetBytes(User + ":" + Pass));
                    rq.UserAgent = "OlProduccionesBroadcast";
                }
                rq.Timeout = 6000;
                using (rq.GetResponse()) { }
            }
            catch { }
        }

        protected override void Loop()
        {
            if (Kind == "Shoutcast v2") { LoopV2(); return; }
            int waitMs = 250;
            while (run)
            {
                System.Net.Sockets.TcpClient tcp = null; Stream s = null; NAudio.Lame.LameMP3FileWriter enc = null;
                try
                {
                    Say("Conectando con " + Host + ":" + Port + "...");
                    s = Connect(out tcp);
                    enc = new NAudio.Lame.LameMP3FileWriter(new OutStream(s), new WaveFormat(44100, 16, Mono ? 1 : 2), Kbps);
                    ClearQ(); sentSong = ""; waitMs = 250;
                    Say("Transmitiendo en vivo.");
                    DateTime lastOk = DateTime.Now;
                    while (run)
                    {
                        byte[] blk;
                        if (Pop(out blk)) { enc.Write(blk, 0, blk.Length); lastOk = DateTime.Now; }
                        
                        string sg = Meta ? Song : "";
                        if (sg != sentSong) { sentSong = sg; var t = sg; ThreadPool.QueueUserWorkItem(_ => SendSong(t)); }
                    }
                }
                catch (Exception ex) { if (run) Say("Se perdió la conexión: " + ex.Message + " Reintentando en " + (waitMs < 1000 ? "menos de un segundo" : (waitMs / 1000) + " segundos") + "."); }
                finally
                {
                    try { if (enc != null) enc.Dispose(); } catch { }
                    try { if (s != null) s.Close(); } catch { }
                    try { if (tcp != null) tcp.Close(); } catch { }
                }
                for (int i = 0; i < waitMs / 50 && run; i++) Thread.Sleep(50);
                waitMs = Math.Min(8000, waitMs * 2);
            }
            Say("Transmisión desconectada.");
        }
    }

    class OutDev
    {
        public int Idx;
        public WaveOutEvent Out; public BufferedWaveProvider Buf; public float Volume = 1f; public bool MuteOnMic; public bool EffectOnly;
    }

    class Cap : ISampleProvider
    {
        readonly ISampleProvider src; public float[] Last = new float[0];
        public Cap(ISampleProvider s) { src = s; }
        public WaveFormat WaveFormat { get { return src.WaveFormat; } }
        public int Read(float[] b, int o, int n)
        {
            int k = src.Read(b, o, n); if (Last.Length != n) Last = new float[n];
            Array.Copy(b, o, Last, 0, Math.Min(k, n)); for (int i = Math.Max(0, k); i < n; i++) Last[i] = 0f;
            return k;
        }
    }
    /// <summary>Filtro de segundo orden, para el pesaje K del medidor de sonoridad.</summary>
    internal sealed class Biquad
    {
        public float B0, B1, B2, A1, A2; float x1, x2, y1, y2;
        public float Procesar(float x)
        {
            float y = B0 * x + B1 * x1 + B2 * x2 - A1 * y1 - A2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y; return y;
        }
        public void Limpiar() { x1 = x2 = y1 = y2 = 0; }
        // Etapa 1 del pesaje K (estante) según la norma ITU-R BS.1770, calculada para la frecuencia de muestreo que se use.
        public static Biquad Estante(double fs)
        {
            double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            double K = Math.Tan(Math.PI * f0 / fs), Vh = Math.Pow(10, G / 20.0), Vb = Math.Pow(Vh, 0.4996667741545416);
            double a0 = 1 + K / Q + K * K;
            return new Biquad { B0 = (float)((Vh + Vb * K / Q + K * K) / a0), B1 = (float)(2 * (K * K - Vh) / a0), B2 = (float)((Vh - Vb * K / Q + K * K) / a0), A1 = (float)(2 * (K * K - 1) / a0), A2 = (float)((1 - K / Q + K * K) / a0) };
        }
        // Etapa 2 del pesaje K (paso alto).
        public static Biquad PasoAlto(double fs)
        {
            double f0 = 38.13547087602444, Q = 0.5003270373238773;
            double K = Math.Tan(Math.PI * f0 / fs), d = 1 + K / Q + K * K;
            return new Biquad { B0 = 1f, B1 = -2f, B2 = 1f, A1 = (float)(2 * (K * K - 1) / d), A2 = (float)((1 - K / Q + K * K) / d) };
        }
    }

    internal class Enc { public EncoderCfg C; public AsyncSink Sink; public Streamer S; public ServidorIntegrado V; public float AgcG = 1f; public bool Running { get { return Sink != null && Sink.Running; } } public volatile float Pk, PkMax; public volatile int Sat; }
    public class TapDtmf : NAudio.Wave.ISampleProvider
    {
        readonly NAudio.Wave.ISampleProvider src; readonly IDetectorTonos det;
        public bool On = true;
        public TapDtmf(NAudio.Wave.ISampleProvider s, IDetectorTonos d) { src = s; det = d; }
        public NAudio.Wave.WaveFormat WaveFormat { get { return src.WaveFormat; } }
        public int Read(float[] b, int o, int n)
        {
            int k = src.Read(b, o, n);
            if (On && k > 0) { var t = new float[k]; Array.Copy(b, o, t, 0, k); try { det.Procesar(t, k, 44100); } catch { } }
            return k;
        }
    }

    /// <summary>Mezclador principal: decks, microfono, salidas, grabacion, transmision y medidores.</summary>
    class Engine
    {
        public readonly Deck Main = new Deck { Name = "Principal" };
        public readonly Deck Aux = new Deck { Name = "Auxiliar", Repeat = false };
        public readonly Deck Jingle = new Deck { Name = "Jingles", Auto = false, FadeIn = 0, FadeOut = 0 };
        public readonly Deck Intro = new Deck { Name = "Intros", Auto = false, FadeIn = 0, FadeOut = 0 }; public volatile bool IntroDuck = true; public float IntroLevel = 0.5f;
        public int DuckHoldMs = 1500; public float PresBaja = 0.12f, PresSube = 0.03f;
        public readonly Deck Overlay = new Deck { Name = "Pisadores", Auto = false, FadeIn = 0, FadeOut = 0 };
        public readonly Deck Voz = new Deck { Name = "Locutor", Auto = false, FadeIn = 0, FadeOut = 0 }; public volatile bool VozDuck = true; public float VozLevel = 0.3f;
        public readonly Deck Fondo = new Deck { Name = "Fondo del locutor", Auto = false, FadeIn = 0, FadeOut = 0 };
        public readonly MicInput[] Mics = { new MicInput(), new MicInput(), new MicInput(), new MicInput() };
        public MicInput Mic { get { return Mics[0]; } }
        public volatile bool VoiceDuck; public float VoiceDb = -35f; long voiceUntil;
        public readonly bool[] DuckMic = { true, true, true, true };
        bool VoiceActive() { if (!VoiceDuck) return false; long n = Environment.TickCount; float th = (float)Math.Pow(10, VoiceDb / 20.0); for (int i = 0; i < Mics.Length; i++) { if (i < DuckMic.Length && !DuckMic[i]) continue; var x = Mics[i]; if (x.Running && x.Open && x.Peak > th) voiceUntil = n + DuckHoldMs; } foreach (var f in Sources.Fuentes) { var er = f as EntradaRemota; if (er != null && er.Ducking && er.Abierta && er.Nivel > th) voiceUntil = n + DuckHoldMs; } return (int)(voiceUntil - n) > 0; }
        public bool MicAnyOpen { get { foreach (var x in Mics) if (x.Open) return true; return false; } }
        public readonly Recorder Rec = new Recorder();
        public readonly Streamer Strm = new Streamer();
        public readonly ServidorIntegrado Srv = new ServidorIntegrado();
        public readonly MezcladorEntradas Sources = new MezcladorEntradas();
        public readonly Ecualizador4 Eq = new Ecualizador4();
        public readonly CompresorMulti Comp = new CompresorMulti();
        public readonly AgcPrograma Agc = new AgcPrograma();
        public readonly DetectorDtmf Dtmf = new DetectorDtmf { Canales = 2 }; public readonly DetectorMf Mf = new DetectorMf { Canales = 2 }; public TapDtmf tapD, tapM;
        public readonly DisparadorSintonias Disparador = new DisparadorSintonias();
        public float MasterVolume = 1f;
        public float AutoLevel = 0.3f, FallM = 0.12f, RiseM = 0.03f, FallA = 0.12f, RiseA = 0.03f; 
        public bool DuckOnMic = true, DuckOnJingle = true; public float DuckLevel = 0.25f; public volatile int BufferMs = 120;
        public bool SilenceOn = true; public float SilenceDb = -55f; public float SilenceSecs = 15f;
        public string EmergencyFile = "";
        public volatile float PeakL, PeakR, RmsDb = -90f; public volatile float PkIn, PkOut, PkMax; public volatile int Saturados; public volatile bool Limitar; public volatile bool RecSinProc, EmiSinProc; public volatile float LimTh = 0.8913f; float limG = 1f;
        // Cadena de sonoridad: -14 LUFS de promedio y pico real bajo -1,5 dBTP, un solo limitador, sin AGC.
        public volatile bool Sonoridad; public volatile float SonoridadLufs = -14f, SonoridadTp = -1.5f;
        public volatile float LufsAhora = -90f, TpAhora = -90f;
        float sonG = 1f, tpG = 1f, prevL, prevL2, prevR, prevR2;
        readonly Biquad k1L = Biquad.Estante(44100), k2L = Biquad.PasoAlto(44100), k1R = Biquad.Estante(44100), k2R = Biquad.PasoAlto(44100);
        readonly float[] bloques = new float[600]; int nBloques, posBloque; double sumaBloque; int muestrasBloque;
        // Segunda cadena, solo para las salidas que llevan el procesador pero dejan afuera el AGC.
        public readonly CompresorMulti CompB = new CompresorMulti(); public readonly Ecualizador4 EqB = new Ecualizador4();
        float limGB = 1f, segGB = 1f, sonGB = 1f, tpGB = 1f, prevLB, prevL2B, prevRB, prevR2B;
        readonly Biquad k1LB = Biquad.Estante(44100), k2LB = Biquad.PasoAlto(44100), k1RB = Biquad.Estante(44100), k2RB = Biquad.PasoAlto(44100);
        readonly float[] bloquesB = new float[600]; int nBloquesB, posBloqueB; double sumaBloqueB; int muestrasBloqueB;
        float[] fSinProc, fB;
        // Cierra un bloque de 100 ms de la segunda cadena (sin AGC): igual que la principal, sin medidores.
        void CerrarBloqueB()
        {
            if (muestrasBloqueB == 0) return;
            float ms = (float)(sumaBloqueB / muestrasBloqueB);
            float lufs = ms <= 1e-10f ? -90f : (float)(-0.691 + 10 * Math.Log10(ms));
            bloquesB[posBloqueB] = lufs; posBloqueB = (posBloqueB + 1) % bloquesB.Length; if (nBloquesB < bloquesB.Length) nBloquesB++;
            sumaBloqueB = 0; muestrasBloqueB = 0;
            double acum = 0; int cuantos = 0;
            for (int i = 0; i < nBloquesB; i++) if (bloquesB[i] > -70f) { acum += Math.Pow(10, bloquesB[i] / 10.0); cuantos++; }
            if (cuantos == 0) return;
            double media = acum / cuantos;
            double corte = media / 10.0; acum = 0; cuantos = 0;
            for (int i = 0; i < nBloquesB; i++) { double e = Math.Pow(10, bloquesB[i] / 10.0); if (bloquesB[i] > -70f && e >= corte) { acum += e; cuantos++; } }
            if (cuantos == 0) return;
            float lufsAhora = (float)(10 * Math.Log10(acum / cuantos));
            if (!Sonoridad) { sonGB = 1f; return; }
            float error = SonoridadLufs - lufsAhora;
            if (Math.Abs(error) > 0.5f)
            {
                float paso = Math.Max(-0.4f, Math.Min(0.4f, error * 0.2f));
                sonGB *= (float)Math.Pow(10, paso / 20.0);
                float tope = (float)Math.Pow(10, 12 / 20.0);
                if (sonGB > tope) sonGB = tope; else if (sonGB < 1f / tope) sonGB = 1f / tope;
            }
        }
        // Corre el procesador sin el AGC sobre la mezcla sin procesar. Solo se usa si alguna salida deja el AGC afuera.
        void ProcesarCadenaB()
        {
            if (fB == null || fB.Length != raw.Length) fB = new float[raw.Length];
            Array.Copy(raw, fB, raw.Length);
            if (CompB.Activo) CompB.Procesar(fB);
            EqB.Procesar(fB);
            float pin = 0; for (int i = 0; i < fB.Length; i++) { float a = Math.Abs(fB[i]) * MasterVolume; if (a > pin) pin = a; }
            float need = Limitar && pin > LimTh ? LimTh / pin : 1f; if (need < limGB) limGB = need; else limGB = Math.Min(1f, limGB + 0.0005f * (fB.Length / 2f) / 441f * 10f); if (!Limitar) limGB = 1f;
            for (int i = 0; i < fB.Length; i += 2)
            {
                float v = fB[i] * MasterVolume * limGB, w = fB[i + 1] * MasterVolume * limGB;
                { float pk = Math.Max(Math.Abs(v), Math.Abs(w)); float tg = pk > 0.989f ? 0.989f / pk : 1f; if (tg < segGB) segGB = tg; else segGB += (1f - segGB) * 0.000227f; v *= segGB; w *= segGB; }
                if (Sonoridad)
                {
                    v *= sonGB; w *= sonGB;
                    float tpl = Math.Max(Math.Abs(v), EntreMuestras(prevL2B, prevLB, v));
                    float tpr = Math.Max(Math.Abs(w), EntreMuestras(prevR2B, prevRB, w));
                    float tp = tpl > tpr ? tpl : tpr;
                    float tope = (float)Math.Pow(10, (SonoridadTp - 0.1f) / 20.0);
                    float tg2 = tp > tope ? tope / tp : 1f;
                    if (tg2 < tpGB) tpGB = tg2; else tpGB += (1f - tpGB) * 0.000113f;
                    v *= tpGB; w *= tpGB;
                    prevL2B = prevLB; prevLB = v; prevR2B = prevRB; prevRB = w;
                }
                else { prevL2B = prevLB; prevLB = v; prevR2B = prevRB; prevRB = w; }
                if (v > 1f) v = 1f; else if (v < -1f) v = -1f;
                if (w > 1f) w = 1f; else if (w < -1f) w = -1f;
                if (Sonoridad)
                {
                    float kl = k2LB.Procesar(k1LB.Procesar(v)), kr = k2RB.Procesar(k1RB.Procesar(w));
                    sumaBloqueB += (double)kl * kl + (double)kr * kr;
                    muestrasBloqueB++;
                    if (muestrasBloqueB >= 4410) CerrarBloqueB();
                }
                fB[i] = v; fB[i + 1] = w;
            }
        }
        public void ReiniciarSonoridad() { k1L.Limpiar(); k2L.Limpiar(); k1R.Limpiar(); k2R.Limpiar(); Array.Clear(bloques, 0, bloques.Length); nBloques = 0; posBloque = 0; sumaBloque = 0; muestrasBloque = 0; sonG = 1f; tpG = 1f; LufsAhora = -90f; TpAhora = -90f; }
        // Cierra un bloque de 100 ms: calcula la sonoridad del momento y corrige despacio la ganancia hacia el objetivo.
        void CerrarBloqueSonoridad()
        {
            if (muestrasBloque == 0) return;
            // La norma suma las medias cuadraticas de los dos canales; no se promedian.
            float ms = (float)(sumaBloque / muestrasBloque);
            float lufs = ms <= 1e-10f ? -90f : (float)(-0.691 + 10 * Math.Log10(ms));
            bloques[posBloque] = lufs; posBloque = (posBloque + 1) % bloques.Length; if (nBloques < bloques.Length) nBloques++;
            sumaBloque = 0; muestrasBloque = 0;
            // Promedio de los últimos 60 segundos, descartando lo que está por debajo de -70 LUFS y lo que está 10 dB por debajo del promedio.
            double acum = 0; int cuantos = 0;
            for (int i = 0; i < nBloques; i++) if (bloques[i] > -70f) { acum += Math.Pow(10, bloques[i] / 10.0); cuantos++; }
            if (cuantos == 0) { LufsAhora = -90f; return; }
            double media = acum / cuantos;
            double corte = media / 10.0; acum = 0; cuantos = 0;
            for (int i = 0; i < nBloques; i++) { double e = Math.Pow(10, bloques[i] / 10.0); if (bloques[i] > -70f && e >= corte) { acum += e; cuantos++; } }
            if (cuantos == 0) { LufsAhora = -90f; return; }
            LufsAhora = (float)(10 * Math.Log10(acum / cuantos));
            if (!Sonoridad) { sonG = 1f; return; }
            float error = SonoridadLufs - LufsAhora;
            if (Math.Abs(error) > 0.5f)
            {
                float paso = Math.Max(-0.4f, Math.Min(0.4f, error * 0.2f));
                sonG *= (float)Math.Pow(10, paso / 20.0);
                float tope = (float)Math.Pow(10, 12 / 20.0);
                if (sonG > tope) sonG = tope; else if (sonG < 1f / tope) sonG = 1f / tope;
            }
        }
        // Pico entre muestras, por interpolación cuadrática de tres puntos (aproxima el pico real de la señal).
        static float EntreMuestras(float a, float b, float c)
        {
            float p = 0;
            for (int k = 1; k <= 4; k++)
            {
                float t = k / 5f;
                float v = 0.5f * (2 * b + (-a + c) * t + (a - 2 * b + c) * t * t);
                float av = Math.Abs(v); if (av > p) p = av;
            }
            return p;
        }
        public void ResetPicos() { PkMax = 0; Saturados = 0; }
        public event Action<string> Alert;
        readonly MixingSampleProvider mixer; float segG = 1f;
        volatile int silGen;
        /// <summary>Emite silencio en toda la salida (aire, encoders y retransmisiones) durante ms milisegundos.</summary>
        public void GenerarSilencio(int ms) { int q = (int)(ms * 44.1); if (q > silGen) silGen = q; }
        /// <summary>Mezcla un tono DTMF o MF en la salida.</summary>
        public void Tono(char tecla, int ms, bool mf) { try { double b, a; bool ok = mf ? DetectorMf.Frecuencias(tecla, out b, out a) : DetectorDtmf.Frecuencias(tecla, out b, out a); if (!ok) throw new ArgumentException("Tecla no válida para " + (mf ? "MF" : "DTMF") + ": " + tecla); mixer.AddMixerInput(new GeneradorDtmf(b, a, ms)); } catch (Exception ex) { var h = Alert; if (h != null) h(ex.Message); } }
        readonly List<OutDev> outs = new List<OutDev>();
        readonly object outLock = new object();
        Thread pump; volatile bool run;
        float duck = 1f, silentFor; bool alerted;
        public volatile bool MicOpenMuting;

        internal readonly Dictionary<string, Enc> Encs = new Dictionary<string, Enc>(); readonly object encLk = new object();
        internal Enc[] EncList() { lock (encLk) return Encs.Values.ToArray(); }
        internal Enc EncGet(string id) { lock (encLk) { Enc x; return Encs.TryGetValue(id, out x) ? x : null; } }
        internal void EncSet(string id, Enc x) { lock (encLk) Encs[id] = x; }
        public bool AnyEnc() { foreach (var x in EncList()) if (x.Running) return true; return false; }
        static byte[] Prep(byte[] src, float vol, bool mono)
        {
            if (!mono && Math.Abs(vol - 1f) < 0.001f) return (byte[])src.Clone();
            int fr = src.Length / 4; var o = new byte[mono ? fr * 2 : src.Length];
            for (int i = 0; i < fr; i++)
            {
                float l = (short)(src[i * 4] | (src[i * 4 + 1] << 8)) * vol, r = (short)(src[i * 4 + 2] | (src[i * 4 + 3] << 8)) * vol;
                if (mono) { float m = (l + r) * 0.5f; short s = (short)Math.Max(-32768, Math.Min(32767, m)); o[i * 2] = (byte)s; o[i * 2 + 1] = (byte)(s >> 8); }
                else { short s1 = (short)Math.Max(-32768, Math.Min(32767, l)), s2 = (short)Math.Max(-32768, Math.Min(32767, r)); o[i * 4] = (byte)s1; o[i * 4 + 1] = (byte)(s1 >> 8); o[i * 4 + 2] = (byte)s2; o[i * 4 + 3] = (byte)(s2 >> 8); }
            }
            return o;
        }
        // Nivel automático propio de Ol Producciones, por emisora: corrige despacio hacia -18 dBFS y no bombea.
        float AgcEmisora(Enc x, byte[] src)
        {
            double sum = 0; int n = 0;
            for (int i = 0; i + 1 < src.Length; i += 2) { float v = (short)(src[i] | (src[i + 1] << 8)) / 32768f; sum += v * v; n++; }
            if (n == 0) return x.AgcG;
            float rms = (float)Math.Sqrt(sum / n);
            float db = rms < 0.000001f ? -90f : (float)(20 * Math.Log10(rms));
            float error = -18f - db;
            if (Math.Abs(error) > 1f) { float paso = Math.Max(-0.3f, Math.Min(0.3f, error * 0.15f)); x.AgcG *= (float)Math.Pow(10, paso / 20.0); }
            float tope = (float)Math.Pow(10, 12 / 20.0);
            if (x.AgcG > tope) x.AgcG = tope; else if (x.AgcG < 1f / tope) x.AgcG = 1f / tope;
            return x.AgcG;
        }
        void EncPush(byte[] full, byte[] mixEnc)
        {
            foreach (var x in EncList()) { if (!x.Running) continue; try { var fuente = x.C.Dsp ? mixEnc : full; float vol = Math.Max(0, Math.Min(150, x.C.Vol)) / 100f; if (x.C.Agc) vol *= AgcEmisora(x, fuente); var pb = Prep(fuente, vol, x.C.Canales == "Mono"); int mx = 0; for (int q = 0; q + 1 < pb.Length; q += 2) { int sv = Math.Abs((int)(short)(pb[q] | (pb[q + 1] << 8))); if (sv > mx) mx = sv; } float pk = mx / 32768f; x.Pk = pk; if (pk > x.PkMax) x.PkMax = pk; if (mx >= 32700) x.Sat++; x.Sink.Push(pb); } catch { } }
        }
        readonly Cap[] capMic = new Cap[4]; public readonly RetornoFx RetDel = new RetornoFx(), RetRev = new RetornoFx(); Cap capDel, capRev; float[] raw = new float[0];
        public readonly bool[,] Ruta = new bool[4, 10]; public readonly bool[] EncExcl = new bool[10]; // true = no entra
        public readonly bool[] SoloFx = new bool[4]; // salida que lleva solo delay y reverb
        // Por salida: si lleva el Procesador Ol Producciones y si lleva su AGC. Encendidas de fábrica: el aire suena igual que siempre.
        public readonly bool[] OutProc = { true, true, true, true }; public readonly bool[] OutAgc = { true, true, true, true };
        bool AnyEx(Func<int, bool> ex) { for (int k = 0; k < 10; k++) if (ex(k)) return true; return false; }
        float[] Lin(int k) { return k < 4 ? capMic[k].Last : k < 8 ? Sources.Linea[k - 4] : k == 8 ? capDel.Last : capRev.Last; }
        float[] Restar(Func<int, bool> ex)
        {
            var t = (float[])raw.Clone();
            for (int k = 0; k < 10; k++) if (ex(k)) { var l = Lin(k); if (l != null) for (int i = 0; i < t.Length && i < l.Length; i++) t[i] -= l[i]; }
            for (int i = 0; i < t.Length; i++) { float v = t[i] * MasterVolume; t[i] = v > 1f ? 1f : (v < -1f ? -1f : v); }
            return t;
        }
        public Engine()
        {
            mixer = new MixingSampleProvider(Fmt.F) { ReadFully = true };
            Main.GainExtra = () => duck; Aux.GainExtra = () => duck;
            mixer.AddMixerInput(Main); mixer.AddMixerInput(Aux); mixer.AddMixerInput(Jingle); for (int q = 0; q < 4; q++) { capMic[q] = new Cap(Mics[q]); mixer.AddMixerInput(capMic[q]); }
            mixer.AddMixerInput(Overlay); mixer.AddMixerInput(Intro); mixer.AddMixerInput(Voz); mixer.AddMixerInput(Fondo);
            tapD = new TapDtmf(Sources, Dtmf); tapM = new TapDtmf(tapD, Mf); mixer.AddMixerInput(tapM);
            for (int q = 0; q < 4; q++) { Mics[q].RetDel = RetDel; Mics[q].RetRev = RetRev; Sources.Fx[q].RetDel = RetDel; Sources.Fx[q].RetRev = RetRev; }
            capDel = new Cap(RetDel); capRev = new Cap(RetRev); mixer.AddMixerInput(capDel); mixer.AddMixerInput(capRev);
            Disparador.Conectar(new UnionTonos(Dtmf, Mf)); Disparador.Sintonia += (t, f) => { if (System.IO.File.Exists(f)) Jingle.Enqueue(f); };
        }

        public void SetOutputs(IList<Tuple<int, float, bool>> list)
        {
            lock (outLock)
            {
                foreach (var d in outs) { try { d.Out.Stop(); d.Out.Dispose(); } catch { } }
                outs.Clear();
                int ix = -1;
                foreach (var t in list)
                {
                    ix++; if (t.Item1 < -1) continue;
                    try
                    {
                        var buf = new BufferedWaveProvider(Fmt.F) { DiscardOnBufferOverflow = true, BufferDuration = TimeSpan.FromMilliseconds(1500) };
                        var wo = new WaveOutEvent { DeviceNumber = t.Item1, DesiredLatency = BufferMs };
                        wo.Init(buf); wo.Play();
                        outs.Add(new OutDev { Idx = ix, Out = wo, Buf = buf, Volume = t.Item2, MuteOnMic = t.Item3, EffectOnly = ix >= 0 && ix < 4 && SoloFx[ix] });
                    }
                    catch (Exception ex) { var h = Alert; if (h != null) h("No se pudo abrir una salida de audio: " + ex.Message); }
                }
            }
        }

        public void Start()
        {
            if (run) return; run = true;
            pump = new Thread(Pump) { IsBackground = true, Name = "Mezclador", Priority = ThreadPriority.AboveNormal };
            pump.Start();
        }
        public void Shutdown()
        {
            run = false; if (pump != null) { try { pump.Join(2000); } catch { } }
            Rec.End(); Strm.End(); Srv.End(); foreach (var x in EncList()) { try { x.Sink.End(); } catch { } } foreach (var x in Mics) x.Stop(); foreach (var s in Sources.Fuentes) { try { s.Detener(); } catch { } }
            lock (outLock) { foreach (var d in outs) { try { d.Out.Stop(); d.Out.Dispose(); } catch { } } outs.Clear(); }
        }

        void Pump()
        {
            const int frames = 882; // 20 ms
            var f = new float[frames * 2]; var bytes = new byte[f.Length * 4]; var pcm = new byte[frames * 4];
            var sw = System.Diagnostics.Stopwatch.StartNew(); long next = 0;
            while (run)
            {
                try
                {
                    // bajada de volumen (ducking)
                    float target = 1f;
                    if ((DuckOnMic && MicAnyOpen) || ((DuckOnJingle && Jingle.Active) || Overlay.Active) || Sources.DuckingActivo || VoiceActive()) target = DuckLevel;
                    bool porPres = false;
                    if (IntroDuck && Intro.Active) { target = Math.Min(target, IntroLevel); porPres = target == IntroLevel; }
                    if (VozDuck && Voz.Active) target = Math.Min(target, VozLevel);
                    bool vz = VoiceActive() && !(DuckOnMic && MicAnyOpen);
                    if (vz) target = AutoLevel;
                    float cBaja = porPres ? PresBaja : (vz ? FallA : FallM), cSube = porPres ? PresSube : (vz ? RiseA : RiseM);
                    duck += (target - duck) * (target < duck ? cBaja : cSube);
                    mixer.Read(f, 0, f.Length); if (silGen > 0) { Array.Clear(f, 0, f.Length); silGen -= frames; } if (raw.Length != f.Length) raw = new float[f.Length]; Array.Copy(f, raw, f.Length);
                    // Qué señales hacen falta este bloque, según lo que pida cada salida.
                    bool necesitaSinProc = false, necesitaSinAgc = false;
                    for (int q = 0; q < 4; q++)
                    {
                        if (!OutProc[q]) necesitaSinProc = true;
                        else if (!OutAgc[q] && Agc.Activo) necesitaSinAgc = true;
                    }
                    if (necesitaSinProc && (fSinProc == null || fSinProc.Length != f.Length)) fSinProc = new float[f.Length];
                    // Cadena del procesador, en el orden de la referencia: AGC del programa, compresor multibanda y ecualizador, antes del limitador.
                    if (Agc.Activo) { Agc.Bloque(f, f.Length); float ag = Agc.Ganancia; if (ag != 1f) for (int i = 0; i < f.Length; i++) f[i] *= ag; }
                    if (Comp.Activo) Comp.Procesar(f);
                    Eq.Procesar(f);
                    float pl = 0, pr = 0; double sum = 0; float pin = 0;
                    for (int i = 0; i < f.Length; i++) { float a = Math.Abs(f[i]) * MasterVolume; if (a > pin) pin = a; }
                    float need = Limitar && pin > LimTh ? LimTh / pin : 1f; if (need < limG) limG = need; else limG = Math.Min(1f, limG + 0.0005f * (f.Length / 2f) / 441f * 10f); if (!Limitar) limG = 1f;
                    PkIn = pin; if (pin >= LimTh) Saturados++;
                    for (int i = 0; i < f.Length; i += 2)
                    {
                        float v = f[i] * MasterVolume * limG, w = f[i + 1] * MasterVolume * limG;
                        // Limitador de seguridad (siempre activo): evita el recorte duro cuando dos canciones suman mas de 0 dBFS en un fundido.
                        { float pk = Math.Max(Math.Abs(v), Math.Abs(w)); float tg = pk > 0.989f ? 0.989f / pk : 1f; if (tg < segG) segG = tg; else segG += (1f - segG) * 0.000227f; v *= segG; w *= segG; }
                        // La mezcla sin el procesador: mismo volumen general y mismos limitadores, sin AGC, compresor, ecualizador ni sonoridad.
                        if (necesitaSinProc)
                        {
                            float vr = raw[i] * MasterVolume * limG * segG, wr = raw[i + 1] * MasterVolume * limG * segG;
                            if (vr > 1f) vr = 1f; else if (vr < -1f) vr = -1f;
                            if (wr > 1f) wr = 1f; else if (wr < -1f) wr = -1f;
                            fSinProc[i] = vr; fSinProc[i + 1] = wr;
                        }
                        // Cadena de sonoridad: ganancia de normalización, un solo limitador de pico real y medición del pesaje K.
                        if (Sonoridad)
                        {
                            v *= sonG; w *= sonG;
                            float tpl = Math.Max(Math.Abs(v), EntreMuestras(prevL2, prevL, v));
                            float tpr = Math.Max(Math.Abs(w), EntreMuestras(prevR2, prevR, w));
                            float tp = tpl > tpr ? tpl : tpr;
                            // Un décimo de dB de margen: la medición va una muestra atrasada y así el pico real queda siempre por debajo del tope.
                            float tope = (float)Math.Pow(10, (SonoridadTp - 0.1f) / 20.0);
                            float tg2 = tp > tope ? tope / tp : 1f;
                            if (tg2 < tpG) tpG = tg2; else tpG += (1f - tpG) * 0.000113f;
                            v *= tpG; w *= tpG;
                            float tpd = tp <= 1e-7f ? -90f : (float)(20 * Math.Log10(tp));
                            if (tpd > TpAhora) TpAhora = tpd;
                            prevL2 = prevL; prevL = v; prevR2 = prevR; prevR = w;
                        }
                        else { prevL2 = prevL; prevL = v; prevR2 = prevR; prevR = w; }
                        if (v > 1f) v = 1f; else if (v < -1f) v = -1f;
                        if (w > 1f) w = 1f; else if (w < -1f) w = -1f;
                        // Medición: pesaje K de la señal final y cierre de bloque cada 100 ms.
                        if (Sonoridad)
                        {
                            float kl = k2L.Procesar(k1L.Procesar(v)), kr = k2R.Procesar(k1R.Procesar(w));
                            sumaBloque += (double)kl * kl + (double)kr * kr;
                            muestrasBloque++;
                            if (muestrasBloque >= 4410) CerrarBloqueSonoridad();
                        }
                        f[i] = v; f[i + 1] = w;
                        float av = Math.Abs(v), aw = Math.Abs(w);
                        if (av > pl) pl = av; if (aw > pr) pr = aw;
                        sum += v * v + w * w;
                        short s1 = (short)(v * 32767f), s2 = (short)(w * 32767f);
                        int k = (i / 2) * 4; pcm[k] = (byte)s1; pcm[k + 1] = (byte)(s1 >> 8); pcm[k + 2] = (byte)s2; pcm[k + 3] = (byte)(s2 >> 8);
                    }
                    PeakL = pl; PeakR = pr; { float po = Math.Max(pl, pr); PkOut = po; if (po > PkMax) PkMax = po; }
                    double rms = Math.Sqrt(sum / f.Length); RmsDb = rms < 1e-6 ? -90f : (float)(20 * Math.Log10(rms));
                    Buffer.BlockCopy(f, 0, bytes, 0, bytes.Length);
                    if (necesitaSinAgc) ProcesarCadenaB();
                    lock (outLock)
                    {
                        foreach (var d in outs)
                        {
                            if (d.MuteOnMic && MicAnyOpen) { d.Buf.AddSamples(new byte[bytes.Length], 0, bytes.Length); continue; }
                            float[] sf = f; byte[] bb = bytes; int di = d.Idx;
                            if (di >= 0 && di < 4)
                            {
                                if (!OutProc[di] && fSinProc != null) { sf = fSinProc; bb = new byte[bytes.Length]; Buffer.BlockCopy(sf, 0, bb, 0, bb.Length); }
                                else if (!OutAgc[di] && necesitaSinAgc && fB != null) { sf = fB; bb = new byte[bytes.Length]; Buffer.BlockCopy(sf, 0, bb, 0, bb.Length); }
                            }
                            if (d.EffectOnly)
                            {
                                // Solo efectos: esta salida lleva unicamente los retornos de delay y reverb, sin nada seco.
                                var e = new float[raw.Length];
                                for (int k = 8; k <= 9; k++) { var l = Lin(k); if (l != null) for (int i2 = 0; i2 < e.Length && i2 < l.Length; i2++) e[i2] += l[i2]; }
                                for (int i2 = 0; i2 < e.Length; i2++) { float v2 = e[i2] * MasterVolume * limG * segG; e[i2] = v2 > 1f ? 1f : (v2 < -1f ? -1f : v2); }
                                sf = e; bb = new byte[bytes.Length]; Buffer.BlockCopy(sf, 0, bb, 0, bb.Length);
                                if (d.Volume >= 0.999f) d.Buf.AddSamples(bb, 0, bb.Length);
                                else { var tmp2 = new float[sf.Length]; for (int i2 = 0; i2 < sf.Length; i2++) tmp2[i2] = sf[i2] * d.Volume; var tb2 = new byte[bb.Length]; Buffer.BlockCopy(tmp2, 0, tb2, 0, tb2.Length); d.Buf.AddSamples(tb2, 0, tb2.Length); }
                                continue;
                            }
                            if (di >= 0 && di < 4 && AnyEx(k => Ruta[di, k])) { sf = Restar(k => Ruta[di, k]); bb = new byte[bytes.Length]; Buffer.BlockCopy(sf, 0, bb, 0, bb.Length); }
                            if (d.Volume >= 0.999f) d.Buf.AddSamples(bb, 0, bb.Length);
                            else
                            {
                                var tmp = new float[sf.Length]; for (int i = 0; i < sf.Length; i++) tmp[i] = sf[i] * d.Volume;
                                var tb = new byte[bb.Length]; Buffer.BlockCopy(tmp, 0, tb, 0, tb.Length); d.Buf.AddSamples(tb, 0, tb.Length);
                            }
                        }
                    }
                    if (Rec.Running || Strm.Running || Srv.Running || AnyEnc())
                    {
                        var copy = (byte[])pcm.Clone();
                        if (AnyEx(k => EncExcl[k])) { var ef = Restar(k => EncExcl[k]); for (int i = 0; i < ef.Length; i += 2) { short a1 = (short)(ef[i] * 32767f), a2 = (short)(ef[i + 1] * 32767f); int kk = (i / 2) * 4; copy[kk] = (byte)a1; copy[kk + 1] = (byte)(a1 >> 8); copy[kk + 2] = (byte)a2; copy[kk + 3] = (byte)(a2 >> 8); } } byte[] rawPcm = null;
                        if ((RecSinProc || EmiSinProc) && !AnyEx(k => EncExcl[k])) { rawPcm = new byte[pcm.Length]; for (int i = 0; i + 1 < raw.Length && (i / 2) * 4 + 3 < rawPcm.Length; i += 2) { float rl = raw[i], rr = raw[i + 1]; if (rl > 1f) rl = 1f; else if (rl < -1f) rl = -1f; if (rr > 1f) rr = 1f; else if (rr < -1f) rr = -1f; short r1 = (short)(rl * 32767f), r2 = (short)(rr * 32767f); int kq = (i / 2) * 4; rawPcm[kq] = (byte)r1; rawPcm[kq + 1] = (byte)(r1 >> 8); rawPcm[kq + 2] = (byte)r2; rawPcm[kq + 3] = (byte)(r2 >> 8); } }
                        byte[] em = (EmiSinProc && rawPcm != null) ? rawPcm : copy;
                        if (Rec.Running) { try { Rec.Push((RecSinProc && rawPcm != null) ? rawPcm : copy); } catch { } } if (Strm.Running) Strm.Push(em); if (Srv.Running) Srv.Push((byte[])em.Clone()); EncPush((EmiSinProc && rawPcm != null) ? rawPcm : pcm, em); }
                    Silence();
                }
                catch { }
                next += 20; long now = sw.ElapsedMilliseconds;
                if (next - now > 0) Thread.Sleep((int)(next - now)); else if (now - next > 300) next = now;
            }
        }

        void Silence()
        {
            if (!SilenceOn || !Sources.HayRetransAbierta) { silentFor = 0; alerted = false; return; }
            if (Sources.RmsRetransDb < SilenceDb) silentFor += 0.02f; else { if (silentFor > 1f && alerted) { alerted = false; var h = Alert; if (h != null) h("Volvió el sonido de la retransmisión."); } silentFor = 0; }
            if (silentFor >= SilenceSecs && !alerted)
            {
                alerted = true;
                var h = Alert; if (h != null) h("Alerta: hay silencio en la retransmisión desde hace " + (int)SilenceSecs + " segundos.");
                if (!string.IsNullOrEmpty(EmergencyFile) && File.Exists(EmergencyFile)) { Aux.Stop(); Aux.PlayNow(EmergencyFile); }
            }
        }
    }
}
