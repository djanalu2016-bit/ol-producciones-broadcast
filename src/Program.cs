using System;
using System.IO;
using System.Net;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    static class Program
    {
        [STAThread]
        static void Main(string[] args)
        {
            bool created;
            using (var mutex = new Mutex(true, "OLProduccionesBroadcastUnaInstancia", out created))
            {
                if (!created) { bool esperar = args != null && Array.IndexOf(args, "--reiniciado") >= 0; if (!esperar) return; try { if (!mutex.WaitOne(15000)) return; } catch (AbandonedMutexException) { } }
                try { ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072 | (SecurityProtocolType)12288; } catch { }
                // Si algo falla, queda anotado en errores.log y el programa sigue, en vez de cerrarse sin rastro.
                Application.ThreadException += (o, e) => AnotarError(e.Exception);
                AppDomain.CurrentDomain.UnhandledException += (o, e) => AnotarError(e.ExceptionObject as Exception);
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new MainForm());
            }
        }

        static void AnotarError(Exception e)
        {
            if (e == null) return;
            try
            {
                Directory.CreateDirectory(Ajustes.Dir);
                File.AppendAllText(Path.Combine(Ajustes.Dir, "errores.log"),
                    DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + "  " + e + "\r\n\r\n", Encoding.UTF8);
            }
            catch { }
        }
    }
}
