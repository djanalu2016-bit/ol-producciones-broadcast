// Todos los derechos reservados. Osvaldo Luis Ortiz Martinez y Ana Lucia Nunez Iza, en nombre de Ol Producciones.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Threading;

namespace OLProducciones.Broadcast
{
    /// <summary>Regla de programación. Solo campos públicos, para serializar a JSON.</summary>
    public class ReglaProgramacion
    {
        /// <summary>Hora en formato HH:mm (24 horas).</summary>
        public string Hora;
        /// <summary>Días: bit0 = lunes, bit1 = martes ... bit6 = domingo. 0 se trata como todos los días.</summary>
        public int Dias;
        /// <summary>Cuña, Jingle, Identificacion, Hora, Auxiliar o Bloque.</summary>
        public string Tipo;
        /// <summary>Archivo de audio (todos los tipos menos Bloque).</summary>
        public string Archivo;
        /// <summary>Mayor número, mayor prioridad.</summary>
        public int Prioridad;
        /// <summary>Verdadero: se dispara en el segundo 0 sin esperar. Falso: espera a que el motor esté libre.</summary>
        public bool Exacta;
        /// <summary>Solo Retransmision: minutos que dura la retransmisión (la dirección va en Archivo).</summary>
        public int DuracionMin = 60;
        /// <summary>Archivos en orden. Solo para Tipo Bloque.</summary>
        public List<string> Archivos = new List<string>();
        /// <summary>Falso para desactivar la regla sin borrarla.</summary>
        public bool Habilitada = true;
        /// <summary>Categoría del planificador de eventos (vacía = General).</summary>
        public string Categoria = "";
    }

    /// <summary>Lanza los eventos de programación a su hora. Sin interfaz gráfica.</summary>
    public sealed class Planificador
    {
        public const int TodosLosDias = 127;
        public const int DiasLaborables = 31;
        public static readonly string[] TiposValidos = { "Inmediato", "Hora", "Retransmision", "DetenerRetransmision", "Identificacion", "Cuña", "Jingle", "Bloque", "Auxiliar" };
        private static readonly string[] Orden = TiposValidos;
        private static readonly string[] NombresDias = { "lunes", "martes", "miércoles", "jueves", "viernes", "sábado", "domingo" };

        private sealed class Item
        {
            public ReglaProgramacion Regla;
            public TimeSpan Hora;
            public string Tipo;
            public int Alta;
        }

        private sealed class Pend
        {
            public Item Item;
            public DateTime Prog;
        }

        private readonly List<Item> _items = new List<Item>();
        private readonly Dictionary<Item, string> _hechas = new Dictionary<Item, string>();
        private readonly List<Pend> _pend = new List<Pend>();
        private readonly object _lock = new object();
        private int _contAlta;
        private DateTime? _primera;
        private Timer _timer;
        private int _enRevision;

        /// <summary>Segundos de tolerancia de una regla exacta.</summary>
        public int ToleranciaExactaSegundos { get; set; } = 2;
        /// <summary>Segundos máximos de espera de una regla no exacta.</summary>
        public int VentanaSegundos { get; set; } = 300;
        /// <summary>Lo pone el motor: verdadero si puede entrar una regla no exacta. Por defecto siempre.</summary>
        public Func<bool> EstaLibre { get; set; }
        /// <summary>Reloj. Por defecto la hora local.</summary>
        public Func<DateTime> Ahora { get; set; }
        /// <summary>Para saber si existe un archivo. Por defecto File.Exists.</summary>
        public Func<string, bool> Existe { get; set; }
        /// <summary>Carpeta contra la que se resuelven las rutas relativas.</summary>
        public string CarpetaBase { get; set; }

        /// <summary>Se dispara con la regla y los archivos a reproducir, en orden y con ruta completa si hay CarpetaBase. Llega desde el hilo del temporizador.</summary>
        public event Action<ReglaProgramacion, IList<string>> Disparar;
        /// <summary>Mensajes en español, legibles por lector de pantalla.</summary>
        public event Action<string> Aviso;

        public Planificador()
        {
            EstaLibre = delegate { return true; };
            Ahora = delegate { return DateTime.Now; };
            Existe = delegate (string r) { return File.Exists(r); };
        }

        private void Avisar(string t)
        {
            Action<string> h = Aviso;
            if (h == null) return;
            try { h(t); } catch { }
        }

        // ---------- Reglas ----------

        public ReglaProgramacion[] Reglas
        {
            get
            {
                lock (_lock)
                {
                    ReglaProgramacion[] r = new ReglaProgramacion[_items.Count];
                    for (int i = 0; i < r.Length; i++) r[i] = _items[i].Regla;
                    return r;
                }
            }
        }

        private static string Clave(string t)
        {
            StringBuilder sb = new StringBuilder();
            foreach (char c in t.Normalize(NormalizationForm.FormD))
            {
                if (CharUnicodeInfo.GetUnicodeCategory(c) == UnicodeCategory.NonSpacingMark) continue;
                if (char.IsWhiteSpace(c) || c == '_' || c == '-') continue;
                sb.Append(char.ToLowerInvariant(c));
            }
            return sb.ToString();
        }

        /// <summary>Tipos que se disparan en su segundo exacto: Inmediato, Hora, Retransmision y DetenerRetransmision.</summary>
        public static bool EsExacta(string tipo)
        {
            string t = NormalizarTipo(tipo);
            return t == "Inmediato" || t == "Hora" || t == "Retransmision" || t == "DetenerRetransmision";
        }

        /// <summary>Verdadero si la regla debe interrumpir lo que suena (tipo Inmediato).</summary>
        public static bool Interrumpe(ReglaProgramacion regla)
        {
            return regla != null && NormalizarTipo(regla.Tipo) == "Inmediato";
        }

        /// <summary>Normaliza el tipo (ignora mayúsculas, acepta Cuna) o devuelve null si no es válido.</summary>
        public static string NormalizarTipo(string tipo)
        {
            if (tipo == null) return null;
            string k = Clave(tipo.Trim());
            if (k.Length == 0) return null;
            if (k == "cuna") return "Cuña";
            foreach (string v in TiposValidos) if (Clave(v) == k) return v;
            return null;
        }

        public static bool TryHora(string hora, out TimeSpan t)
        {
            t = TimeSpan.Zero;
            if (hora == null) return false;
            string h = hora.Trim();
            if (h.Length != 5 || h[2] != ':') return false;
            int hh, mm;
            if (!int.TryParse(h.Substring(0, 2), NumberStyles.None, CultureInfo.InvariantCulture, out hh)) return false;
            if (!int.TryParse(h.Substring(3, 2), NumberStyles.None, CultureInfo.InvariantCulture, out mm)) return false;
            if (hh > 23 || mm > 59) return false;
            t = new TimeSpan(hh, mm, 0);
            return true;
        }

        /// <summary>Devuelve los problemas de la regla en español. Lista vacía si es válida.</summary>
        public static List<string> Validar(ReglaProgramacion r)
        {
            List<string> p = new List<string>();
            if (r == null) { p.Add("El evento está vacía."); return p; }
            TimeSpan t;
            if (!TryHora(r.Hora, out t)) p.Add("La hora \"" + r.Hora + "\" no es válida. Use el formato HH:mm, por ejemplo 08:30.");
            string tipo = NormalizarTipo(r.Tipo);
            if (tipo == null) p.Add("El tipo \"" + r.Tipo + "\" no es válido. Use Cuña, Jingle, Identificacion, Hora, Auxiliar, Bloque, Inmediato, Retransmision o DetenerRetransmision.");
            if (r.Dias < 0 || r.Dias > 127) p.Add("Los días deben ser un número de 0 a 127.");
            if (tipo == "Bloque" || tipo == "Inmediato")
            {
                if (r.Archivos == null || r.Archivos.Count == 0) p.Add("El bloque no tiene archivos.");
                else foreach (string a in r.Archivos) if (string.IsNullOrWhiteSpace(a)) { p.Add("El bloque tiene un archivo vacío."); break; }
            }
            else if (tipo == "Retransmision")
            {
                if (string.IsNullOrWhiteSpace(r.Archivo) || !(r.Archivo.StartsWith("http://", StringComparison.OrdinalIgnoreCase) || r.Archivo.StartsWith("https://", StringComparison.OrdinalIgnoreCase))) p.Add("La retransmisión necesita una dirección que empiece con http:// o https://.");
                if (r.DuracionMin < 1 || r.DuracionMin > 720) p.Add("La duración de la retransmisión va de 1 a 720 minutos.");
            }
            else if (tipo == "DetenerRetransmision") { }
            else if (tipo != null && string.IsNullOrWhiteSpace(r.Archivo)) p.Add("Falta el archivo.");
            return p;
        }

        /// <summary>Agrega una regla. Lanza ArgumentException con el motivo si no es válida.</summary>
        public void Agregar(ReglaProgramacion regla)
        {
            List<string> p = Validar(regla);
            if (p.Count > 0) throw new ArgumentException(string.Join(" ", p.ToArray()));
            TimeSpan t;
            TryHora(regla.Hora, out t);
            regla.Tipo = NormalizarTipo(regla.Tipo); regla.Prioridad = 0; if (regla.Tipo == "Inmediato" || regla.Tipo == "DetenerRetransmision" || regla.Tipo == "Retransmision") regla.Exacta = true;
            lock (_lock)
            {
                foreach (Item i in _items) if (i.Regla == regla) return;
                _items.Add(new Item { Regla = regla, Hora = t, Tipo = regla.Tipo, Alta = _contAlta++ });
            }
        }

        public bool Quitar(ReglaProgramacion regla)
        {
            lock (_lock)
            {
                for (int i = 0; i < _items.Count; i++)
                {
                    if (_items[i].Regla != regla) continue;
                    Item it = _items[i];
                    _items.RemoveAt(i);
                    _hechas.Remove(it);
                    _pend.RemoveAll(delegate (Pend p) { return p.Item == it; });
                    return true;
                }
                return false;
            }
        }

        public void Vaciar()
        {
            lock (_lock) { _items.Clear(); _hechas.Clear(); _pend.Clear(); }
        }

        // ---------- Disparo ----------

        public void Iniciar()
        {
            lock (_lock)
            {
                if (_timer != null) return;
                _timer = new Timer(delegate { TickTemporizador(); }, null, 0, 250);
            }
            Avisar("Programador iniciado.");
        }

        public void Detener()
        {
            lock (_lock)
            {
                if (_timer == null) return;
                _timer.Dispose();
                _timer = null;
            }
            Avisar("Programador detenido.");
        }

        private void TickTemporizador()
        {
            if (Interlocked.Exchange(ref _enRevision, 1) == 1) return;
            try { Revisar(Ahora()); }
            catch (Exception ex) { Avisar("Error en el programador: " + ex.Message); }
            finally { Interlocked.Exchange(ref _enRevision, 0); }
        }

        private static bool TocaDia(int dias, DateTime fecha)
        {
            if (dias == 0) return true;
            int bit = ((int)fecha.DayOfWeek + 6) % 7; // lunes = 0
            return (dias & (1 << bit)) != 0;
        }

        private static int Rango(string tipo)
        {
            int i = Array.IndexOf(Orden, tipo);
            return i < 0 ? Orden.Length : i;
        }

        private static int Comparar(Item a, Item b)
        {
            int c = Rango(a.Tipo).CompareTo(Rango(b.Tipo));
            if (c != 0) return c;
            return a.Alta.CompareTo(b.Alta);
        }

        private sealed class Salida
        {
            public ReglaProgramacion Regla;
            public IList<string> Archivos;
        }

        /// <summary>Revisa qué reglas tocan en este momento. Llamar al menos una vez por segundo (Iniciar lo hace solo).</summary>
        public void Revisar(DateTime ahora)
        {
            List<Salida> salir = new List<Salida>();
            List<string> avisos = new List<string>();
            lock (_lock)
            {
                if (_primera == null) _primera = ahora;
                List<Item> exactas = new List<Item>();
                foreach (Item it in _items)
                {
                    if (!it.Regla.Habilitada) continue;
                    for (int dd = 0; dd >= -1; dd--)
                    {
                        DateTime fecha = ahora.Date.AddDays(dd);
                        if (!TocaDia(it.Regla.Dias, fecha)) continue;
                        DateTime prog = fecha + it.Hora;
                        string clave = prog.ToString("yyyyMMddHHmm", CultureInfo.InvariantCulture);
                        string previa;
                        if (_hechas.TryGetValue(it, out previa) && string.CompareOrdinal(previa, clave) >= 0) continue;
                        double delta = (ahora - prog).TotalSeconds;
                        if (delta < 0 || delta > VentanaSegundos) continue;
                        if (prog < _primera.Value.AddSeconds(-ToleranciaExactaSegundos)) continue; // ya había pasado al iniciar
                        if (it.Regla.Exacta)
                        {
                            _hechas[it] = clave;
                            if (delta <= ToleranciaExactaSegundos) exactas.Add(it);
                            else avisos.Add("Se perdió el evento exacto de las " + it.Regla.Hora + " (" + Nombre(it.Regla) + "): el programador llegó " + ((int)delta) + " segundos tarde.");
                        }
                        else
                        {
                            _hechas[it] = clave;
                            _pend.Add(new Pend { Item = it, Prog = prog });
                        }
                    }
                }
                exactas.Sort(Comparar);
                foreach (Item it in exactas) Preparar(it, salir, avisos);

                // Vencidas
                for (int i = _pend.Count - 1; i >= 0; i--)
                {
                    if ((ahora - _pend[i].Prog).TotalSeconds > VentanaSegundos)
                    {
                        avisos.Add("Se descartó el evento de las " + _pend[i].Item.Regla.Hora + " (" + Nombre(_pend[i].Item.Regla) + "): el motor no se liberó a tiempo.");
                        _pend.RemoveAt(i);
                    }
                }
                if (salir.Count == 0 && _pend.Count > 0)
                {
                    bool libre = true;
                    try { libre = EstaLibre == null || EstaLibre(); } catch { libre = true; }
                    if (libre)
                    {
                        Pend mejor = null;
                        foreach (Pend p in _pend)
                            if (mejor == null || Comparar(p.Item, mejor.Item) < 0 || (Comparar(p.Item, mejor.Item) == 0 && p.Prog < mejor.Prog)) mejor = p;
                        _pend.Remove(mejor);
                        Preparar(mejor.Item, salir, avisos);
                    }
                }
            }
            foreach (string a in avisos) Avisar(a);
            Action<ReglaProgramacion, IList<string>> h = Disparar;
            foreach (Salida s in salir)
            {
                if (h == null) continue;
                try { h(s.Regla, s.Archivos); }
                catch (Exception ex) { Avisar("Error al reproducir " + Nombre(s.Regla) + ": " + ex.Message); }
            }
        }

        private string Ruta(string a)
        {
            if (string.IsNullOrEmpty(CarpetaBase) || Path.IsPathRooted(a)) return a;
            return Path.Combine(CarpetaBase, a);
        }

        private void Preparar(Item it, List<Salida> salir, List<string> avisos)
        {
            ReglaProgramacion r = it.Regla;
            List<string> lista = new List<string>();
            List<string> faltan = new List<string>();
            if (it.Tipo == "DetenerRetransmision") { salir.Add(new Salida { Regla = r, Archivos = new List<string>().AsReadOnly() }); return; }
            if (it.Tipo == "Retransmision") { salir.Add(new Salida { Regla = r, Archivos = new List<string> { r.Archivo }.AsReadOnly() }); return; }
            IEnumerable<string> fuente = (it.Tipo == "Bloque" || it.Tipo == "Inmediato") ? (IEnumerable<string>)r.Archivos : new string[] { r.Archivo };
            foreach (string a in fuente)
            {
                string ruta = Ruta(a);
                bool ok;
                try { ok = Existe == null || Existe(ruta); } catch { ok = false; }
                if (ok) lista.Add(ruta); else faltan.Add(Path.GetFileName(a));
            }
            if (faltan.Count > 0)
                avisos.Add((lista.Count == 0 ? "No se dispara " : "Se dispara con faltantes ") + Nombre(r) + " de las " + r.Hora + ": falta " + string.Join(", ", faltan.ToArray()) + ".");
            if (lista.Count == 0) return;
            salir.Add(new Salida { Regla = r, Archivos = lista.AsReadOnly() });
        }

        private static string Nombre(ReglaProgramacion r)
        {
            return r.Tipo == "Bloque" ? "bloque" : (r.Tipo + " " + (string.IsNullOrEmpty(r.Archivo) ? "" : Path.GetFileName(r.Archivo))).Trim();
        }

        /// <summary>Próxima fecha y hora en que toca la regla, a partir de "desde" (inclusive). Null si no toca en los próximos 8 días.</summary>
        public static DateTime? ProximaEjecucion(ReglaProgramacion regla, DateTime desde)
        {
            TimeSpan t;
            if (regla == null || !TryHora(regla.Hora, out t)) return null;
            for (int d = 0; d <= 8; d++)
            {
                DateTime f = desde.Date.AddDays(d);
                if (!TocaDia(regla.Dias, f)) continue;
                DateTime c = f + t;
                if (c >= desde) return c;
            }
            return null;
        }

        /// <summary>Texto para lector de pantalla.</summary>
        public static string Describir(ReglaProgramacion r)
        {
            if (r == null) return "";
            StringBuilder sb = new StringBuilder();
            sb.Append(r.Tipo != null && r.Tipo.Equals("DetenerRetransmision", StringComparison.OrdinalIgnoreCase) ? "Detener retransmisión" : r.Tipo).Append(" a las ").Append(r.Hora).Append(", ").Append(DescribirDias(r.Dias));
            sb.Append(r.Exacta ? ", justo a la hora" : ", espera a que termine lo que suena");
            if (r.Tipo != null && (r.Tipo.Equals("Bloque", StringComparison.OrdinalIgnoreCase) || r.Tipo.Equals("Inmediato", StringComparison.OrdinalIgnoreCase)))
            {
                int n = r.Archivos == null ? 0 : r.Archivos.Count;
                sb.Append(", ").Append(n).Append(n == 1 ? " archivo" : " archivos");
            }
            else if (r.Tipo != null && r.Tipo.StartsWith("Detener", StringComparison.OrdinalIgnoreCase)) sb.Append(", detiene la retransmisión en curso");
            else if (r.Tipo != null && r.Tipo.StartsWith("Retransm", StringComparison.OrdinalIgnoreCase)) sb.Append(", dirección ").Append(r.Archivo).Append(", dura ").Append(r.DuracionMin).Append(" minutos");
            else sb.Append(", archivo ").Append(string.IsNullOrEmpty(r.Archivo) ? "ninguno" : Path.GetFileName(r.Archivo));
            if (!r.Habilitada) sb.Append(", desactivada");
            sb.Append('.');
            return sb.ToString();
        }

        public static string DescribirDias(int dias)
        {
            if (dias == 0 || dias == TodosLosDias) return "todos los días";
            if (dias == DiasLaborables) return "de lunes a viernes";
            List<string> l = new List<string>();
            for (int i = 0; i < 7; i++) if ((dias & (1 << i)) != 0) l.Add(NombresDias[i]);
            return string.Join(", ", l.ToArray());
        }

        // ---------- JSON ----------

        public string ToJson()
        {
            StringBuilder sb = new StringBuilder();
            sb.Append("{\"Reglas\":[");
            ReglaProgramacion[] rs = Reglas;
            for (int i = 0; i < rs.Length; i++)
            {
                ReglaProgramacion r = rs[i];
                if (i > 0) sb.Append(',');
                sb.Append("{\"Hora\":").Append(Json.Texto(r.Hora));
                sb.Append(",\"Dias\":").Append(r.Dias.ToString(CultureInfo.InvariantCulture));
                sb.Append(",\"Tipo\":").Append(Json.Texto(r.Tipo));
                sb.Append(",\"Archivo\":").Append(Json.Texto(r.Archivo));
                sb.Append(",\"Categoria\":").Append(Json.Texto(r.Categoria ?? ""));
                sb.Append(",\"Prioridad\":").Append(r.Prioridad.ToString(CultureInfo.InvariantCulture));
                sb.Append(",\"Exacta\":").Append(r.Exacta ? "true" : "false");
                sb.Append(",\"DuracionMin\":").Append(r.DuracionMin.ToString(CultureInfo.InvariantCulture));
                sb.Append(",\"Archivos\":[");
                if (r.Archivos != null)
                    for (int k = 0; k < r.Archivos.Count; k++) { if (k > 0) sb.Append(','); sb.Append(Json.Texto(r.Archivos[k])); }
                sb.Append("],\"Habilitada\":").Append(r.Habilitada ? "true" : "false").Append('}');
            }
            sb.Append("]}");
            return sb.ToString();
        }

        /// <summary>Reemplaza las reglas con las del JSON. Las inválidas se saltan. Devuelve los problemas en español (vacía si todo bien).
        /// Si el JSON no se puede leer, no cambia nada y la lista trae el motivo.</summary>
        public List<string> CargarJson(string json)
        {
            List<string> problemas = new List<string>();
            object raiz;
            try { raiz = Json.Leer(json); }
            catch (FormatException ex) { problemas.Add("No se pudo leer el JSON: " + ex.Message); return problemas; }
            List<object> lista = raiz as List<object>;
            Dictionary<string, object> obj = raiz as Dictionary<string, object>;
            object val;
            // Acepta la lista bajo "Reglas" (como la escribe el programa), "Eventos" (formato anterior) o sin nombre.
            if (lista == null && obj != null)
            {
                foreach (string clave in new[] { "Reglas", "reglas", "Eventos", "eventos" })
                {
                    if (obj.TryGetValue(clave, out val)) { lista = val as List<object>; if (lista != null) break; }
                }
            }
            if (lista == null) { problemas.Add("El JSON no tiene una lista de eventos."); return problemas; }
            List<ReglaProgramacion> nuevas = new List<ReglaProgramacion>();
            for (int i = 0; i < lista.Count; i++)
            {
                Dictionary<string, object> o = lista[i] as Dictionary<string, object>;
                if (o == null) { problemas.Add("Evento " + (i + 1) + ": no es un objeto."); continue; }
                ReglaProgramacion r = new ReglaProgramacion();
                string err = null;
                r.Hora = Json.Cad(o, "Hora", ref err);
                r.Tipo = Json.Cad(o, "Tipo", ref err);
                r.Archivo = Json.Cad(o, "Archivo", ref err);
                r.Dias = Json.Ent(o, "Dias", 0, ref err);
                r.Prioridad = Json.Ent(o, "Prioridad", 0, ref err);
                object cat; if (o.TryGetValue("Categoria", out cat) && cat is string) r.Categoria = (string)cat;
                r.Exacta = Json.Bool(o, "Exacta", false, ref err);
                r.DuracionMin = Json.Ent(o, "DuracionMin", 60, ref err);
                r.Habilitada = Json.Bool(o, "Habilitada", true, ref err);
                object arr;
                if (o.TryGetValue("Archivos", out arr) && arr != null)
                {
                    List<object> la = arr as List<object>;
                    if (la == null) err = err ?? "Archivos debe ser una lista.";
                    else foreach (object x in la)
                    {
                        string s = x as string;
                        if (s == null) { err = err ?? "Archivos solo admite texto."; break; }
                        r.Archivos.Add(s);
                    }
                }
                if (err != null) { problemas.Add("Evento " + (i + 1) + ": " + err); continue; }
                List<string> v = Validar(r);
                if (v.Count > 0) { problemas.Add("Evento " + (i + 1) + ": " + string.Join(" ", v.ToArray())); continue; }
                nuevas.Add(r);
            }
            Vaciar();
            foreach (ReglaProgramacion r in nuevas) Agregar(r);
            return problemas;
        }

        public void GuardarArchivo(string ruta)
        {
            string tmp = ruta + ".tmp";
            File.WriteAllText(tmp, ToJson(), new UTF8Encoding(false));
            if (File.Exists(ruta)) File.Delete(ruta);
            File.Move(tmp, ruta);
        }

        public List<string> CargarArchivo(string ruta)
        {
            return CargarJson(File.ReadAllText(ruta, Encoding.UTF8));
        }
    }

    /// <summary>Lector y escritor de JSON mínimo, propio, para no usar paquetes externos.</summary>
    internal static class Json
    {
        public static string Texto(string s)
        {
            if (s == null) return "null";
            StringBuilder sb = new StringBuilder("\"");
            foreach (char c in s)
            {
                switch (c)
                {
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    default:
                        if (c < 0x20) sb.Append("\\u").Append(((int)c).ToString("x4", CultureInfo.InvariantCulture));
                        else sb.Append(c);
                        break;
                }
            }
            return sb.Append('"').ToString();
        }

        public static string Cad(Dictionary<string, object> o, string k, ref string err)
        {
            object v;
            if (!o.TryGetValue(k, out v) || v == null) return null;
            string s = v as string;
            if (s == null && err == null) err = k + " debe ser texto.";
            return s;
        }

        public static int Ent(Dictionary<string, object> o, string k, int def, ref string err)
        {
            object v;
            if (!o.TryGetValue(k, out v) || v == null) return def;
            if (v is double)
            {
                double d = (double)v;
                if (d == Math.Floor(d) && Math.Abs(d) < 1e9) return (int)d;
            }
            if (err == null) err = k + " debe ser un número entero.";
            return def;
        }

        public static bool Bool(Dictionary<string, object> o, string k, bool def, ref string err)
        {
            object v;
            if (!o.TryGetValue(k, out v) || v == null) return def;
            if (v is bool) return (bool)v;
            if (err == null) err = k + " debe ser verdadero o falso.";
            return def;
        }

        public static object Leer(string s)
        {
            if (s == null) throw new FormatException("texto vacío");
            int p = 0;
            object r = Valor(s, ref p);
            Espacios(s, ref p);
            if (p != s.Length) throw new FormatException("sobra texto en la posición " + p);
            return r;
        }

        private static void Espacios(string s, ref int p)
        {
            while (p < s.Length && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n' || s[p] == '\uFEFF')) p++;
        }

        private static object Valor(string s, ref int p)
        {
            Espacios(s, ref p);
            if (p >= s.Length) throw new FormatException("termina antes de tiempo");
            char c = s[p];
            if (c == '{')
            {
                p++;
                Dictionary<string, object> d = new Dictionary<string, object>();
                Espacios(s, ref p);
                if (p < s.Length && s[p] == '}') { p++; return d; }
                while (true)
                {
                    Espacios(s, ref p);
                    if (p >= s.Length || s[p] != '"') throw new FormatException("se esperaba un nombre en la posición " + p);
                    string k = Cadena(s, ref p);
                    Espacios(s, ref p);
                    if (p >= s.Length || s[p] != ':') throw new FormatException("falta ':' en la posición " + p);
                    p++;
                    d[k] = Valor(s, ref p);
                    Espacios(s, ref p);
                    if (p < s.Length && s[p] == ',') { p++; continue; }
                    if (p < s.Length && s[p] == '}') { p++; return d; }
                    throw new FormatException("se esperaba ',' o '}' en la posición " + p);
                }
            }
            if (c == '[')
            {
                p++;
                List<object> l = new List<object>();
                Espacios(s, ref p);
                if (p < s.Length && s[p] == ']') { p++; return l; }
                while (true)
                {
                    l.Add(Valor(s, ref p));
                    Espacios(s, ref p);
                    if (p < s.Length && s[p] == ',') { p++; continue; }
                    if (p < s.Length && s[p] == ']') { p++; return l; }
                    throw new FormatException("se esperaba ',' o ']' en la posición " + p);
                }
            }
            if (c == '"') return Cadena(s, ref p);
            if (string.CompareOrdinal(s, p, "true", 0, 4) == 0) { p += 4; return true; }
            if (string.CompareOrdinal(s, p, "false", 0, 5) == 0) { p += 5; return false; }
            if (string.CompareOrdinal(s, p, "null", 0, 4) == 0) { p += 4; return null; }
            int ini = p;
            while (p < s.Length && "+-0123456789.eE".IndexOf(s[p]) >= 0) p++;
            double n;
            if (p == ini || !double.TryParse(s.Substring(ini, p - ini), NumberStyles.Float, CultureInfo.InvariantCulture, out n))
                throw new FormatException("valor no válido en la posición " + ini);
            return n;
        }

        private static string Cadena(string s, ref int p)
        {
            StringBuilder sb = new StringBuilder();
            p++;
            while (true)
            {
                if (p >= s.Length) throw new FormatException("texto sin cerrar");
                char c = s[p++];
                if (c == '"') return sb.ToString();
                if (c != '\\') { sb.Append(c); continue; }
                if (p >= s.Length) throw new FormatException("texto sin cerrar");
                char e = s[p++];
                switch (e)
                {
                    case '"': sb.Append('"'); break;
                    case '\\': sb.Append('\\'); break;
                    case '/': sb.Append('/'); break;
                    case 'b': sb.Append('\b'); break;
                    case 'f': sb.Append('\f'); break;
                    case 'n': sb.Append('\n'); break;
                    case 'r': sb.Append('\r'); break;
                    case 't': sb.Append('\t'); break;
                    case 'u':
                        int cod;
                        if (p + 4 > s.Length || !int.TryParse(s.Substring(p, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out cod))
                            throw new FormatException("secuencia \\u no válida");
                        sb.Append((char)cod);
                        p += 4;
                        break;
                    default: throw new FormatException("secuencia de escape no válida");
                }
            }
        }
    }
}
