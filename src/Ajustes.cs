using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace OLProducciones.Broadcast
{
    public class EventItem { public string Time = "09:00"; public int Days = 127; public string Kind = "Cuña"; public string File = ""; public string Last = ""; }

    public class VstItem { public string Cadena = "master"; public string Ruta = ""; public bool Bypass; }
    public class LocutorCfg
    {
        public string Nombre = ""; public bool Activo = true;
        public string HoraInicio = "06:00", HoraFin = "12:00"; public int MinutoPausa = 30;
        public string PresCarpeta = ""; public bool PresTodas = true; public int PresN = 3; public int PresNivel = 30;
        public string MensCarpeta = ""; public int MensN = 3; public bool MensAzar = true; public string MensFondos = ""; public int MensFunEnt = 2, MensFunSal = 2; public int MensNivel = 30;
        public string IntroCarpeta = ""; public int IntroNivel = 30;
        public string PausaCarpeta = ""; public int PausaNivel = 30;
        public string VueltaCarpeta = ""; public int VueltaNivel = 30;
        public string DespCarpeta = ""; public int DespNivel = 30;
    }

    public class EncoderCfg
    {
        public string Id = Guid.NewGuid().ToString("N"), Nombre = "Nuevo Encoder", Tipo = "Servidor integrado", Estilo = "Icecast", Host = "", Monte = "/live", Usuario = "source", ClaveProt = "", Canales = "Estéreo", Genero = "Variado", Url = "https://olproducciones.com";
        public string ShoutVer = "1"; public int Puerto = 8000, Kbps = 320, Max = 100; public bool Auto, Dsp = true, Meta = true, ExigirAuth, Publico = true, Ssl;
        public int Vol = 100; public bool Agc; // volumen y AGC propios de esta emisora; el AGC viene apagado
        public List<string> Usuarios = new List<string>(); public string CertRuta = "", CertClaveProt = "";
    }
    public class Ajustes
    {
        public List<string> MainList = new List<string>(), AuxList = new List<string>(), Jingles = new List<string>();
        public List<EventItem> Events = new List<EventItem>();
        public bool HourSpeech, HalfHour; public int IdEvery; public string IdFile = "";
        public string[] OutDev = new string[] { "", "(Ninguna)", "(Ninguna)", "(Ninguna)" };
        public int[] OutVol = new int[] { 100, 100, 100, 100 };
        public bool[] OutOn; public bool[] OutMute = new bool[] { false, false, false, false };
        public int MasterVol = 100;
        public string MicDev = "(Ninguno)"; public int MicGain = 100; public bool DuckMic = true, DuckJingle = true; public int DuckPct = 25;
        public int MainVol = 100, AuxVol = 100, JingleVol = 100; public double MainFi = 1.5, MainFo = 3, AuxFi = 1, AuxFo = 2;
        public bool MainRepeat = true, AuxRepeat;
        public string RecFolder = ""; public bool RecMp3 = true; public string RecFmt = ""; public int RecKbps = 320, RecSplit = 0; public bool RecSinProc = true, EmiSinProc = true;
        public string StKind = "Icecast", StHost = "", StMount = "/stream", StUser = "source", StPassProt = "", StName = "Ol Producciones", StGenre = "Variado", StUrl = "https://olproducciones.com";
        public int StPort = 8000, StKbps = 192; public bool StSsl, StAuto;
        public List<string> Fuentes = new List<string>(), Tonos = new List<string>();
        public bool VoiceDuck; public int VoiceDb = -35;
        public List<string> Pisadores = new List<string>();
        public Dictionary<string, string> Opc = new Dictionary<string, string>(); public List<EncoderCfg> Encoders = new List<EncoderCfg>(); public List<string> Intros = new List<string>(); public bool IntrosOn = true;
        public int UpdMin = 5, UpdV = 0; public string UpdCanal = "Estable"; public bool CanalDesarrollo = true;
        public List<VstItem> Vst = new List<VstItem>();
        public List<LocutorCfg> Locutores = new List<LocutorCfg>();
        public double MainOv = 3, AuxOv = 0;
        public bool SinVoz; public string[] MicDevs = new string[] { "", "(Ninguno)", "(Ninguno)", "(Ninguno)" }; public int[] MicGains = new int[] { 100, 100, 100, 100 };
        public bool SilOn = true; public int SilDb = -55, SilSecs = 15; public string SilFile = "";

        public static string Dir { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Ol Producciones Broadcast"); } }
        public static Ajustes ConValoresPorDefecto() { return new Ajustes().Arreglar(); }
        public static string RutaAjustes { get { return Ruta; } }
        static string Ruta { get { return Path.Combine(Dir, "ajustes.json"); } }

        public static Ajustes Cargar()
        {
            try { if (File.Exists(Ruta)) { var a = new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Deserialize<Ajustes>(File.ReadAllText(Ruta, Encoding.UTF8)); if (a != null) return a.Arreglar(); } } catch { }
            return new Ajustes().Arreglar();
        }
        Ajustes Arreglar()
        {
            if (MainList == null) MainList = new List<string>(); if (AuxList == null) AuxList = new List<string>(); if (Jingles == null) Jingles = new List<string>(); if (Fuentes == null) Fuentes = new List<string>(); if (Tonos == null) Tonos = new List<string>(); if (Events == null) Events = new List<EventItem>();
            if (MicDevs == null || MicDevs.Length != 4) MicDevs = new string[] { "", "(Ninguno)", "(Ninguno)", "(Ninguno)" }; if (MicGains == null || MicGains.Length != 4) MicGains = new int[] { 100, 100, 100, 100 };
            if (string.IsNullOrEmpty(MicDevs[0])) { MicDevs[0] = MicDev; MicGains[0] = MicGain; }
            if (Pisadores == null) Pisadores = new List<string>(); while (Pisadores.Count < 80) Pisadores.Add("|");
            if (Encoders == null) Encoders = new List<EncoderCfg>();
            if (Encoders.Count == 0)
            {
                if (!string.IsNullOrEmpty(StHost)) Encoders.Add(new EncoderCfg { Nombre = StName, Tipo = StKind == "Icecast" ? "Icecast" : (StKind == "Shoutcast v2" ? "Shoutcast 2" : "Shoutcast 1"), Host = StHost, Puerto = StPort, Monte = StMount, Usuario = StUser, ClaveProt = StPassProt, Kbps = StKbps, Auto = StAuto, Ssl = StSsl, Genero = StGenre, Url = StUrl });
                if (Opc != null && Opc.ContainsKey("srvOn") && Opc["srvOn"] == "1") Encoders.Add(new EncoderCfg { Nombre = "Servidor integrado", Tipo = "Servidor integrado", Auto = true });
            }
            if (string.IsNullOrEmpty(RecFmt)) RecFmt = RecMp3 ? "MP3" : "WAV";
            foreach (var ec in Encoders) { if (ec.Tipo == "Shoutcast 1") { ec.Tipo = "Shoutcast"; ec.ShoutVer = "1"; } else if (ec.Tipo == "Shoutcast 2") { ec.Tipo = "Shoutcast"; ec.ShoutVer = "2"; } if (ec.ShoutVer != "2") ec.ShoutVer = "1"; }
            if (Opc == null) Opc = new Dictionary<string, string>(); if (Intros == null) Intros = new List<string>();
            if (Vst == null) Vst = new List<VstItem>();
            if (Locutores == null) Locutores = new List<LocutorCfg>();
            if (OutDev == null || OutDev.Length != 4) OutDev = new string[] { "", "(Ninguna)", "(Ninguna)", "(Ninguna)" };
            if (OutVol == null || OutVol.Length != 4) OutVol = new int[] { 100, 100, 100, 100 };
            if (OutOn == null || OutOn.Length != 4) { OutOn = new bool[4]; for (int oi = 0; oi < 4; oi++) OutOn[oi] = OutDev[oi] != "(Ninguna)"; }
            if (OutMute == null || OutMute.Length != 4) OutMute = new bool[] { false, false, false, false };
            if (string.IsNullOrEmpty(RecFolder)) RecFolder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Ol Producciones Broadcast", "Grabaciones");
            return this;
        }
        public void Guardar()
        {
            try { Directory.CreateDirectory(Dir); string t = Ruta + ".nuevo"; File.WriteAllText(t, new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.Serialize(this), Encoding.UTF8); if (File.Exists(Ruta)) File.Delete(Ruta); File.Move(t, Ruta); } catch { }
        }
        public static string Prot(string v) { try { return string.IsNullOrEmpty(v) ? "" : Convert.ToBase64String(ProtectedData.Protect(Encoding.UTF8.GetBytes(v), null, DataProtectionScope.CurrentUser)); } catch { return ""; } }
        public static string Desprot(string v) { try { return string.IsNullOrEmpty(v) ? "" : Encoding.UTF8.GetString(ProtectedData.Unprotect(Convert.FromBase64String(v), null, DataProtectionScope.CurrentUser)); } catch { return ""; } }
        // La contrasena de la transmision se guarda cifrada para este usuario de Windows, nunca en texto.
        public string Clave
        {
            get { try { if (string.IsNullOrEmpty(StPassProt)) return ""; return Encoding.UTF8.GetString(ProtectedData.Unprotect(Convert.FromBase64String(StPassProt), null, DataProtectionScope.CurrentUser)); } catch { return ""; } }
            set { try { StPassProt = string.IsNullOrEmpty(value) ? "" : Convert.ToBase64String(ProtectedData.Protect(Encoding.UTF8.GetBytes(value), null, DataProtectionScope.CurrentUser)); } catch { } }
        }
    }
}
