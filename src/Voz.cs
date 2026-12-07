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
            otro = Proc("jfw", "narrator", "zoomtext", "supernova", "dolphin", "nvda_slave") && !nv;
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
