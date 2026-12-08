using System;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace OLProducciones.Broadcast
{
    /// <summary>Detecta si hay un lector de pantalla activo. Si lo hay, el programa no habla por su cuenta (evita la doble voz).</summary>
    public static class Voz
    {
        [DllImport("nvdaControllerClient64.dll", EntryPoint = "nvdaController_testIfRunning")] static extern int Test64();
        [DllImport("nvdaControllerClient32.dll", EntryPoint = "nvdaController_testIfRunning")] static extern int Test32();
        [DllImport("nvdaControllerClient64.dll", EntryPoint = "nvdaController_speakText", CharSet = CharSet.Unicode)] static extern int Speak64(string t);
        [DllImport("nvdaControllerClient32.dll", EntryPoint = "nvdaController_speakText", CharSet = CharSet.Unicode)] static extern int Speak32(string t);
        [DllImport("nvdaControllerClient64.dll", EntryPoint = "nvdaController_cancelSpeech")] static extern int Cancel64();
        [DllImport("nvdaControllerClient32.dll", EntryPoint = "nvdaController_cancelSpeech")] static extern int Cancel32();

        static DateTime ult = DateTime.MinValue; static bool nv, otro, puente;

        static bool Proc(params string[] n) { try { foreach (var s in n) if (Process.GetProcessesByName(s).Length > 0) return true; } catch { } return false; }

        static void Refrescar()
        {
            if ((DateTime.UtcNow - ult).TotalSeconds < 2) return;
            ult = DateTime.UtcNow;
            bool br = false;
            try { br = (Environment.Is64BitProcess ? Test64() : Test32()) == 0; } catch { br = false; }
            puente = br;
            nv = br || Proc("nvda");
            jaws = Proc("jfw"); weyes = Proc("weproc", "windoweyes");
            otro = (jaws || weyes || Proc("narrator", "zoomtext", "zt", "ztcore", "supernova", "snova", "dolphin")) && !nv;
        }
        static bool jaws, weyes;
        /// <summary>Nombre del lector de pantalla activo, o vacío si no se detecta ninguno.</summary>
        public static string Lector
        {
            get
            {
                Refrescar();
                if (nv) return puente ? "NVDA (conexión directa)" : "NVDA";
                if (jaws) return "JAWS";
                if (weyes) return "Window-Eyes";
                if (Proc("supernova", "snova", "dolphin")) return "SuperNova";
                if (Proc("zoomtext", "zt", "ztcore")) return "ZoomText";
                if (Proc("narrator")) return "Narrador de Windows";
                return "";
            }
        }
        static object comJaws, comWe;
        static object Com(ref object cache, string progId)
        {
            if (cache != null) return cache;
            try { var t = Type.GetTypeFromProgID(progId); if (t != null) cache = Activator.CreateInstance(t); } catch { cache = null; }
            return cache;
        }
        static bool JawsDi(string t)
        {
            try { var o = Com(ref comJaws, "FreedomSci.JawsApi"); if (o == null) return false; o.GetType().InvokeMember("SayString", System.Reflection.BindingFlags.InvokeMethod, null, o, new object[] { t, false }); return true; }
            catch { comJaws = null; return false; }
        }
        static bool WeDi(string t)
        {
            try { var o = Com(ref comWe, "GWSpeak.Speak"); if (o == null) return false; o.GetType().InvokeMember("Speak", System.Reflection.BindingFlags.InvokeMethod, null, o, new object[] { t }); return true; }
            catch { comWe = null; return false; }
        }
        /// <summary>Habla por el lector activo: NVDA por conexión directa, JAWS y Window-Eyes por su COM; Narrador, ZoomText, SuperNova y cualquier otro por notificación de Automatización (uia). Sin lector no habla.</summary>
        public static bool Hablar(string t, Func<string, bool> uia)
        {
            Refrescar();
            if (puente && HablarPorPuente(t)) return true;
            if (jaws && JawsDi(t)) return true;
            if (weyes && WeDi(t)) return true;
            try { return uia != null && uia(t); } catch { return false; }
        }

        /// <summary>Hay NVDA: puente o proceso nvda.exe.</summary>
        public static bool Nvda { get { Refrescar(); return nv; } }
        /// <summary>Hay otro lector de pantalla conocido.</summary>
        public static bool OtroLector { get { Refrescar(); return otro; } }
        public static bool Hay { get { Refrescar(); return nv || otro; } }
        /// <summary>El puente de NVDA responde (controller client presente y NVDA corriendo).</summary>
        public static bool Puente { get { Refrescar(); return puente; } }

        public static bool HablarPorPuente(string t)
        {
            try { return (Environment.Is64BitProcess ? Speak64(t) : Speak32(t)) == 0; } catch { return false; }
        }
    }
}
