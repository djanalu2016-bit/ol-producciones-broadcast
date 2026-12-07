using System;
using System.Net;
using System.Threading;
using System.Windows.Forms;

namespace OLProducciones.Broadcast
{
    static class Program
    {
        [STAThread]
        static void Main()
        {
            bool created;
            using (var mutex = new Mutex(true, "OLProduccionesBroadcastUnaInstancia", out created))
            {
                if (!created) return;
                try { ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072 | (SecurityProtocolType)12288; } catch { }
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new MainForm());
            }
        }
    }
}
