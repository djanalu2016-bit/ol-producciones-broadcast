using System;
using System.Net;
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
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new MainForm());
            }
        }
    }
}
