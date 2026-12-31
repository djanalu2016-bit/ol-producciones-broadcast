using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

static class Instalador
{
    const string Nombre = "Ol Producciones Broadcaster"; // carpetas y accesos directos: no cambiar, rompe la cadena de actualización
    const string Visible = "Ol Producciones Broadcaster"; // nombre que se ve y se oye
    const string Version = "1.0.22";
    const string Clave = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\OLProduccionesBroadcast";
    const string Exe = "OlProduccionesBroadcaster.exe";
    static bool silencio;

    static string Destino { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", Nombre); } }
    static string MenuInicio { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), Nombre); } }
    static string Escritorio { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), Nombre + ".lnk"); } }

    static void Aviso(string t, MessageBoxIcon i = MessageBoxIcon.Information)
    {
        if (!silencio) MessageBox.Show(t, "Instalador de " + Visible, MessageBoxButtons.OK, i);
    }

    [STAThread]
    static int Main(string[] args)
    {
        bool actualizar = false, desinstalar = false; string borrar = null;
        for (int i = 0; i < args.Length; i++)
        {
            string a = args[i];
            if (a.Equals("/S", StringComparison.OrdinalIgnoreCase) || a.Equals("/silent", StringComparison.OrdinalIgnoreCase)) silencio = true;
            if (a.Equals("/actualizar", StringComparison.OrdinalIgnoreCase)) { actualizar = true; silencio = true; }
            if (a.Equals("/uninstall", StringComparison.OrdinalIgnoreCase)) desinstalar = true;
            if (a.Equals("/borrar", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) borrar = args[i + 1];
        }
        if (Path.GetFileName(Application.ExecutablePath).StartsWith("Desinstalar", StringComparison.OrdinalIgnoreCase)) desinstalar = true;
        Application.EnableVisualStyles();
        try
        {
            if (borrar != null) return Borrar(borrar);
            return desinstalar ? Quitar() : Poner(actualizar);
        }
        catch (Exception ex)
        {
            Aviso("Ocurrió un error: " + ex.Message + "\nNo se terminó. Cierra " + Visible + " si está abierto y vuelve a intentarlo.", MessageBoxIcon.Error);
            return 1;
        }
    }

    static void CerrarApp()
    {
        foreach (Process p in Process.GetProcessesByName("OlProduccionesBroadcaster"))
            try { if (!p.CloseMainWindow() || !p.WaitForExit(4000)) { p.Kill(); p.WaitForExit(2000); } } catch { }
    }

    // Ventana del acuerdo de licencia: no muestra el texto de la licencia, solo una linea corta
    // que dice que al instalar se acepta, y los botones Acepto / No acepto. El texto completo de la
    // licencia queda dentro del instalador y en el repositorio, pero no se muestra ni se deja suelto
    // en la carpeta de instalacion.
    static bool AceptarLicencia()
    {
        using (var f = new Form())
        {
            f.Text = "Licencia de Ol Producciones";
            f.StartPosition = FormStartPosition.CenterScreen;
            f.ClientSize = new Size(560, 190);
            f.MinimizeBox = false;
            f.MaximizeBox = false;
            var linea = new Label
            {
                Text = "Al instalar aceptas la licencia de Ol Producciones.",
                Dock = DockStyle.Fill,
                TextAlign = ContentAlignment.MiddleLeft,
                Padding = new Padding(16),
                AccessibleName = "Al instalar aceptas la licencia de Ol Producciones",
                Font = new Font("Segoe UI", 12f)
            };
            var panel = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 64, FlowDirection = FlowDirection.RightToLeft };
            var acepto = new Button { Text = "Acepto", DialogResult = DialogResult.Yes, AutoSize = true, MinimumSize = new Size(150, 44), AccessibleName = "Acepto la licencia" };
            var no = new Button { Text = "No acepto", DialogResult = DialogResult.No, AutoSize = true, MinimumSize = new Size(150, 44), AccessibleName = "No acepto la licencia" };
            panel.Controls.Add(acepto);
            panel.Controls.Add(no);
            f.Controls.Add(linea);
            f.Controls.Add(panel);
            f.AcceptButton = acepto;
            f.CancelButton = no;
            return f.ShowDialog() == DialogResult.Yes;
        }
    }

    static int Poner(bool actualizar)
    {
        // La licencia se muestra siempre, salvo en la actualización automática (/actualizar) o con /S:
        // ahí ya se aceptó al instalar y no se puede dejar el programa esperando un clic.
        if (!silencio && !actualizar && !AceptarLicencia())
        {
            MessageBox.Show("No se instaló nada. Para instalar " + Visible + " hay que aceptar la licencia.", "Instalador de " + Visible, MessageBoxButtons.OK, MessageBoxIcon.Information);
            return 3;
        }
        bool escritorio = !actualizar || File.Exists(Escritorio);
        // Si el programa está abierto, se va a cerrar para poder instalar: si está al aire, eso
        // corta la transmisión. Se avisa antes de hacerlo, salvo en la actualización automática,
        // que ya lo avisó el propio programa.
        if (!silencio && Process.GetProcessesByName("OlProduccionesBroadcaster").Length > 0)
        {
            if (MessageBox.Show("Ol Producciones Broadcaster está abierto y se va a cerrar para instalar. Si está transmitiendo, la transmisión se corta mientras se instala, unos segundos.\n\n¿Quieres continuar?", "Instalador de " + Visible, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return 3;
        }
        CerrarApp();
        string dest = Destino;
        try { if (Directory.Exists(dest)) Directory.Delete(dest, true); } catch { }
        Directory.CreateDirectory(dest);
        // Cada archivo va incrustado por separado: sin zip ni archivos comprimidos dentro del instalador.
        Assembly asm = Assembly.GetExecutingAssembly();
        foreach (string nombre in asm.GetManifestResourceNames())
        {
            if (!nombre.StartsWith("p/", StringComparison.Ordinal)) continue;
            // La licencia y el LEEME quedan dentro del instalador, no como archivo suelto junto al programa.
            string suelto = nombre.Substring(2);
            if (string.Equals(suelto, "LICENCIA.txt", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(suelto, "LEEME.txt", StringComparison.OrdinalIgnoreCase)) continue;
            using (Stream r = asm.GetManifestResourceStream(nombre))
            { string ruta = Path.Combine(dest, nombre.Substring(2).Replace('/', Path.DirectorySeparatorChar)); Directory.CreateDirectory(Path.GetDirectoryName(ruta)); using (FileStream f = File.Create(ruta)) r.CopyTo(f); }
        }
        string exe = Path.Combine(dest, Exe);
        if (!File.Exists(exe))
        {
            Aviso("No se pudo escribir " + Exe + " en " + dest + ".\nPuede que el antivirus lo haya bloqueado. Revisá esa carpeta y volvé a intentarlo.", MessageBoxIcon.Error);
            return 4;
        }
        // La carpeta de la versión anterior se llamaba sin "er": si quedó, se borra para que no
        // queden dos instalaciones con dos accesos directos distintos.
        try
        {
            string vieja = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Ol Producciones Broadcast");
            if (!string.Equals(vieja, dest, StringComparison.OrdinalIgnoreCase) && Directory.Exists(vieja)) Directory.Delete(vieja, true);
            string menuViejo = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Ol Producciones Broadcast");
            if (Directory.Exists(menuViejo)) Directory.Delete(menuViejo, true);
        }
        catch { }
        string des = Path.Combine(dest, "Desinstalar.exe");
        File.Copy(Application.ExecutablePath, des, true);
        Directory.CreateDirectory(MenuInicio);
        Acceso(Path.Combine(MenuInicio, Nombre + ".lnk"), exe, dest, Nombre);
        Acceso(Path.Combine(MenuInicio, "Desinstalar " + Nombre + ".lnk"), des, dest, "Quitar " + Nombre + " de esta computadora");
        if (escritorio) Acceso(Escritorio, exe, dest, Nombre);
        using (RegistryKey k = Registry.CurrentUser.CreateSubKey(Clave))
        {
            k.SetValue("DisplayName", Visible);
            k.SetValue("DisplayVersion", Version);
            k.SetValue("Publisher", "Ol Producciones");
            k.SetValue("InstallLocation", dest);
            k.SetValue("DisplayIcon", exe);
            k.SetValue("UninstallString", "\"" + des + "\"");
            k.SetValue("QuietUninstallString", "\"" + des + "\" /S");
            k.SetValue("NoModify", 1, RegistryValueKind.DWord);
            k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
        }
        // En una actualización automática no se reabre el programa.
        if (!actualizar)
        {
            for (int intento = 0; intento < 3; intento++)
            {
                try { Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = dest, UseShellExecute = true }); break; }
                catch (Exception e)
                {
                    if (intento == 2) Aviso("El programa quedó instalado en " + dest + ", pero no se pudo abrir: " + e.Message + "\nAbrilo con el acceso directo del menú Inicio.", MessageBoxIcon.Warning);
                    else Thread.Sleep(700);
                }
            }
        }
        return 0;
    }

    [ComImport, Guid("00021401-0000-0000-C000-000000000046")] class CShellLink { }
    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("000214F9-0000-0000-C000-000000000046")]
    interface IShellLinkW
    {
        void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder f, int c, IntPtr fd, int fl);
        void GetIDList(out IntPtr p); void SetIDList(IntPtr p);
        void GetDescription([Out, MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder n, int c);
        void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string n);
        void GetWorkingDirectory([Out, MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder d, int c);
        void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string d);
        void GetArguments([Out, MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder a, int c);
        void SetArguments([MarshalAs(UnmanagedType.LPWStr)] string a);
        void GetHotkey(out short h); void SetHotkey(short h);
        void GetShowCmd(out int s); void SetShowCmd(int s);
        void GetIconLocation([Out, MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder p, int c, out int i);
        void SetIconLocation([MarshalAs(UnmanagedType.LPWStr)] string p, int i);
        void SetRelativePath([MarshalAs(UnmanagedType.LPWStr)] string p, int r);
        void Resolve(IntPtr h, int f);
        void SetPath([MarshalAs(UnmanagedType.LPWStr)] string p);
    }
    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("0000010b-0000-0000-C000-000000000046")]
    interface IPersistFile
    {
        void GetClassID(out Guid g); [PreserveSig] int IsDirty();
        void Load([MarshalAs(UnmanagedType.LPWStr)] string f, int m);
        void Save([MarshalAs(UnmanagedType.LPWStr)] string f, [MarshalAs(UnmanagedType.Bool)] bool r);
        void SaveCompleted([MarshalAs(UnmanagedType.LPWStr)] string f);
        void GetCurFile([MarshalAs(UnmanagedType.LPWStr)] out string f);
    }

    static void Acceso(string ruta, string objetivo, string carpeta, string descripcion)
    {
        IShellLinkW l = (IShellLinkW)new CShellLink();
        l.SetPath(objetivo); l.SetWorkingDirectory(carpeta); l.SetDescription(descripcion); l.SetIconLocation(Path.Combine(carpeta, Exe), 0);
        ((IPersistFile)l).Save(ruta, true);
    }

    static int Quitar()
    {
        if (!silencio && MessageBox.Show("Se va a quitar " + Visible + " de esta computadora. ¿Quieres continuar?", "Instalador de " + Visible, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return 2;
        CerrarApp();
        try { File.Delete(Escritorio); } catch { }
        try { if (Directory.Exists(MenuInicio)) Directory.Delete(MenuInicio, true); } catch { }
        try { Registry.CurrentUser.DeleteSubKeyTree(Clave, false); } catch { }
        // La carpeta se borra desde una copia temporal de este programa, porque este está dentro de ella.
        string tmp = Path.Combine(Path.GetTempPath(), "olpb-quitar-" + Guid.NewGuid().ToString("N") + ".exe");
        File.Copy(Application.ExecutablePath, tmp, true);
        Process.Start(new ProcessStartInfo(tmp, "/borrar \"" + Destino + "\"") { UseShellExecute = false, CreateNoWindow = true });
        Aviso(Visible + " se quitó. Tus ajustes quedan en la carpeta AppData por si lo vuelves a instalar.");
        return 0;
    }

    static int Borrar(string dir)
    {
        for (int i = 0; i < 20; i++) { try { if (Directory.Exists(dir)) Directory.Delete(dir, true); return 0; } catch { Thread.Sleep(500); } }
        return 1;
    }
}
