// RL Bridge — relie la Stats API officielle de Rocket League à l'écran ESP32 (RL Rank Display).
using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Web.Script.Serialization;
using System.Windows.Forms;
using Microsoft.Win32;
using Obj = System.Collections.Generic.Dictionary<string, object>;

[assembly: AssemblyTitle("RL Bridge")]
[assembly: AssemblyProduct("RL Bridge")]
[assembly: AssemblyDescription("Relais entre Rocket League et l'écran ESP32")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

static class Log {
    static readonly object L = new object();
    static readonly List<string> lines = new List<string>();
    static string file;
    public static int Version;
    static bool on;
    public static string Last = "";                            // dernier message, sans l'heure
    public static void Init(string path, bool enabled) { file = path; Enable(enabled); }
    public static void Enable(bool enabled) {                  // coupé : rien n'est écrit sur le disque
        lock (L) {
            on = enabled;
            if (on) try { File.WriteAllText(file, lines.Count == 0 ? "" : string.Join("\r\n", lines.ToArray()) + "\r\n", Encoding.UTF8); } catch (Exception) { }
        }
    }
    public static void Write(string s) {
        lock (L) {
            Last = s;
            s = DateTime.Now.ToString("HH:mm:ss") + "  " + s;
            lines.Add(s);
            if (lines.Count > 300) lines.RemoveRange(0, 100);
            Version++;
            if (on) try { File.AppendAllText(file, s + "\r\n", Encoding.UTF8); } catch (Exception) { }
        }
    }
    public static string Text() { lock (L) return string.Join("\r\n", lines.ToArray()); }
}

class Config {
    public string Dir, Pseudo = "", Url = "http://rocket.local";
    public bool LogOn, TipShown;
    public int GamePort = 49123;
    string PathIni { get { return Path.Combine(Dir, "config.ini"); } }

    public Config() {
        Dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "RLBridge");
        Directory.CreateDirectory(Dir);
        if (!File.Exists(PathIni)) return;
        foreach (string l in File.ReadAllLines(PathIni, Encoding.UTF8)) {
            int i = l.IndexOf('=');
            if (i < 0) continue;
            string k = l.Substring(0, i).Trim(), v = l.Substring(i + 1).Trim();
            if (k == "pseudo" && v != "") Pseudo = v;
            else if (k == "ecran" && v != "") Url = v;
            else if (k == "journal") LogOn = v == "1";
            else if (k == "info_vue") TipShown = v == "1";
            else if (k == "port_jeu") { int p; if (int.TryParse(v, out p) && p > 0 && p < 65536) GamePort = p; }
        }
    }
    public void Save() {
        try {
            File.WriteAllLines(PathIni, new[] {
                "pseudo=" + Pseudo, "ecran=" + Url, "journal=" + (LogOn ? "1" : "0"),
                "info_vue=" + (TipShown ? "1" : "0"), "port_jeu=" + GamePort }, Encoding.UTF8);
        } catch (Exception e) { Log.Write("Réglages non enregistrés : " + e.Message); }
    }
    // Accepte "rocket.local", "192.168.1.42" ou une adresse complète
    public static string CleanUrl(string s) {
        s = s.Trim().TrimEnd('/');
        if (s == "") return null;
        if (!s.StartsWith("http://", StringComparison.OrdinalIgnoreCase)) {
            if (s.Contains("://")) return null;
            s = "http://" + s;
        }
        Uri u;
        return Uri.TryCreate(s, UriKind.Absolute, out u) && u.Host != "" ? "http://" + u.Authority : null;
    }
}

// Paramètres d'une requête /event, dans l'ordre
class Params : List<KeyValuePair<string, string>> {
    Params() { }
    public Params Copy() { Params p = new Params(); p.AddRange(this); return p; }
    public Params(string type) { Add("type", type); }
    public Params Add(string k, object v) {
        Add(new KeyValuePair<string, string>(k, Convert.ToString(v, CultureInfo.InvariantCulture)));
        return this;
    }
    public bool Has(string k) { return Exists(p => p.Key == k); }
    public override string ToString() {
        List<string> l = new List<string>();
        foreach (KeyValuePair<string, string> p in this) l.Add(p.Key + "=" + Uri.EscapeDataString(p.Value));
        return string.Join("&", l.ToArray());
    }
}

// Envoie à l'ESP32 depuis un seul thread : évènements dans l'ordre, score = dernière valeur
class Display {
    readonly Config cfg;
    readonly object L = new object();
    readonly Queue<Params> events = new Queue<Params>();
    readonly List<Params> retry = new List<Params>();          // fiches de match à renvoyer
    readonly AutoResetEvent wake = new AutoResetEvent(false);
    Params live;
    string baseUrl;
    bool down;
    public volatile int State;                                 // 0 inconnu, 1 joignable, 2 injoignable
    public volatile string Ip = "";
    volatile string sendName;                                  // pseudo à envoyer à l'écran
    readonly Display first;                                    // non nul : je suis le second écran
    bool seen;                                                 // déjà joint au moins une fois

    public Display(Config c) : this(c, null) { }
    public Display(Config c, Display main) {
        cfg = c; first = main;
        Thread t = new Thread(Loop);
        t.IsBackground = true;
        t.Start();
    }
    public void Event(Params p, bool dropLive) {
        lock (L) { if (dropLive) live = null; events.Enqueue(p); }
        wake.Set();
    }
    public void Score(Params p) { lock (L) live = p; wake.Set(); }
    public void AddressChanged() { lock (L) baseUrl = null; down = false; State = 0; wake.Set(); }

    public void SendPseudo(string s) { sendName = s; wake.Set(); }

    // Le pseudo est réglé à un seul endroit : l'application reprend celui de l'écran
    void ReadPseudo(string json) {
        Obj o = null;
        try { o = Json.Parse(json) as Obj; } catch (Exception) { }
        object v;
        if (o == null || !o.TryGetValue("pseudo", out v)) return;
        string s = (Convert.ToString(v) ?? "").Trim();
        if (first != null && s == "Joueur" && cfg.Pseudo != "") { SendPseudo(cfg.Pseudo); return; }   // second écran tout neuf
        if (first != null && first.State == 1) return;                       // le premier écran décide
        if (s == "" || s == "Joueur" || sendName != null) return;            // "Joueur" : écran pas encore réglé
        if (string.Equals(s, cfg.Pseudo, StringComparison.OrdinalIgnoreCase)) return;
        if (Encoding.UTF8.GetByteCount(s) >= 15 && cfg.Pseudo.StartsWith(s, StringComparison.OrdinalIgnoreCase)) return;   // coupé à 16 par l'écran
        cfg.Pseudo = s;
        cfg.Save();
        Log.Write("Pseudo repris de l'écran : " + s);
    }

    string Base() {
        string b, url;
        string main = cfg.Url;
        if (first != null) return SecondBase();
        lock (L) { b = baseUrl; url = main; }
        if (b != null) return b;
        Uri u = new Uri(url);                                  // rocket.local résolu une seule fois
        foreach (IPAddress a in Dns.GetHostAddresses(u.Host))
            if (a.AddressFamily == AddressFamily.InterNetwork) {
                b = "http://" + a + ":" + u.Port;
                Ip = a.ToString();
                lock (L) if (cfg.Url == main) baseUrl = b;
                return b;
            }
        throw new WebException("adresse introuvable");
    }
    // Les deux écrans s'appellent rocket.local ; sur un même réseau, le deuxième allumé devient rocket-2.local.
    // Le second écran est donc celui des deux qui n'a pas l'adresse du premier.
    string SecondBase() {
        if (first.State == 0) throw new WebException("premier écran d'abord");
        string taken = first.State == 1 ? first.Ip : "";
        lock (L) if (baseUrl != null && Ip != taken) return baseUrl;
        foreach (string host in new[] { "rocket.local", "rocket-2.local" }) {
            IPAddress[] all;
            try { all = Dns.GetHostAddresses(host); } catch (Exception) { continue; }
            foreach (IPAddress a in all)
                if (a.AddressFamily == AddressFamily.InterNetwork && a.ToString() != taken) {
                    Ip = a.ToString();
                    lock (L) return baseUrl = "http://" + a;
                }
        }
        throw new WebException("pas de second écran");
    }
    bool Get(string path) { string b; return Get(path, out b); }
    bool Get(string path, out string body) {                   // true = l'écran a répondu
        body = null;
        try {
            HttpWebRequest r = (HttpWebRequest)WebRequest.Create(Base() + path);
            r.Proxy = null; r.Timeout = r.ReadWriteTimeout = 3000; r.KeepAlive = false;
            using (WebResponse w = r.GetResponse())
            using (StreamReader s = new StreamReader(w.GetResponseStream(), Encoding.UTF8)) body = s.ReadToEnd();
            if (State != 1) Log.Write("Écran connecté (" + Ip + ")");
            down = false; State = 1; seen = true;
            return true;
        } catch (Exception e) {
            WebException we = e as WebException;
            HttpWebResponse h = we == null ? null : we.Response as HttpWebResponse;
            if (h != null) {
                if (!down) Log.Write("L'écran refuse la demande (code " + (int)h.StatusCode + ") : firmware pas à jour ?");
                h.Close();
                down = true; State = 1;
                return true;
            }
            lock (L) baseUrl = null;                           // l'IP a peut-être changé
            if (!down && (first == null || seen)) Log.Write((first == null ? "Écran injoignable : " : "Second écran injoignable : ") + e.Message);
            down = true; State = 2;
            return false;
        }
    }
    static string Nice(Params p) {
        string t = p[0].Value;
        return t == "goal" ? "but" : t == "post" ? "poteau" : t == "save" ? "arrêt" : t == "demo" ? "démolition" : t == "end" ? "retour au rang" : (t == "win" ? "victoire" : "défaite") + (p.Has("ts") ? ", match enregistré" : "");
    }
    readonly Stopwatch probe = new Stopwatch();                // temps depuis le dernier essai
    int Wait() { return retry.Count > 0 || State != 1 ? 15000 : 30000; }
    void Loop() {
        while (true) {
            bool idle = !wake.WaitOne(Wait());
            while (true) {
                Params p;
                lock (L) {
                    if (events.Count > 0) p = events.Dequeue();
                    else { p = live; live = null; }
                }
                if (p == null) break;
                if (first != null && State != 1) {             // pas de second écran, ou éteint : on ne l'attend pas
                    if (seen && p.Has("ts")) retry.Add(p.Add("late", 1));
                    continue;
                }
                idle = false;
                bool ok = Get("/event?" + p);
                if (p[0].Value != "live" && ok) Log.Write("→ écran : " + Nice(p));
                if (!ok && p.Has("ts")) retry.Add(p.Add("late", 1));
            }
            while (retry.Count > 50) retry.RemoveAt(0);
            while (retry.Count > 0 && (first == null || State == 1) && Get("/event?" + retry[0])) {
                Log.Write("→ écran (en retard) : " + Nice(retry[0]));
                retry.RemoveAt(0);
                idle = false;
            }
            string name = sendName, json;
            if (name != null && Get("/save?js=1&pseudo=" + Uri.EscapeDataString(name))) {
                if (sendName == name) sendName = null;
                Log.Write("Pseudo envoyé à l'écran");
            }
            // Pendant un match, le score réveille cette boucle sans arrêt : un second écran absent est quand même recherché
            if (first != null && State != 1) idle = !probe.IsRunning || probe.ElapsedMilliseconds > 15000;
            if (idle || State == 0) {                          // présence + pseudo
                probe.Restart();
                if (Get("/api", out json) && json != null) ReadPseudo(json);
            }
        }
    }
}

// Suit un match à partir des messages du jeu
// Compte une action signalée de deux façons par le jeu, son annonce et mon total, sans la compter deux fois
class Tally {
    int first, total, announced, shown;                        // first : total au début, -1 = pas encore vu
    public Tally() { Reset(); }
    public void Reset() { first = -1; total = announced = shown = 0; }
    public int Count { get { return Math.Max(0, first) + shown; } }
    public bool Total(int n) { if (first < 0) first = Math.Max(0, n - announced); total = Math.Max(total, n - first); return New(); }
    public bool Announce() { announced++; return New(); }
    bool New() { int m = Math.Max(total, announced); if (m <= shown) return false; shown = m; return true; }
}

// Les deux écrans GoalDock (le petit et le rond), vus comme un seul. Celui qui est absent est ignoré.
class Screens {
    readonly Display a, b;
    public Screens(Config c) { a = new Display(c); b = new Display(c, a); }
    public void Event(Params p, bool dropLive) { b.Event(p.Copy(), dropLive); a.Event(p, dropLive); }
    public void Score(Params p) { b.Score(p); a.Score(p); }
    public void AddressChanged() { a.AddressChanged(); b.AddressChanged(); }
    public void SendPseudo(string s) { a.SendPseudo(s); b.SendPseudo(s); }
    public int State { get { return a.State == 1 || b.State == 1 ? 1 : a.State; } }
    public string Ip { get { return a.State == 1 && b.State == 1 ? a.Ip + " et " + b.Ip : b.State == 1 ? b.Ip : a.Ip; } }
}

class Match {
    readonly Screens screen;
    readonly Config cfg;
    readonly object L = new object();
    int team, size, playlist, left, winner, serial;
    bool started, over, overtime, replay, doubt, played;
    int? goalClock;
    int[] score;
    Obj me;
    Goal pending;
    Dictionary<string, int> teams;
    string last;
    Params lastP;
    Stopwatch lastT;
    readonly Tally saves = new Tally(), demos = new Tally();   // mes arrêts et mes démolitions
    double topHit, topGoal;                                    // mes records du match
    Stopwatch lastPost;
    string colors;                                             // couleurs des équipes, "RRGGBB-RRGGBB"
    static bool unreal;                                        // vitesses de balle en unités Unreal/s

    class Goal { public string Name, Assist; public object Raw; }

    // Numéro de playlist -> mode de l'écran, classé. Sinon le mode vient du nombre de joueurs.
    static readonly Dictionary<int, int[]> Playlists = new Dictionary<int, int[]> {
        {1, new[]{0,0}}, {2, new[]{1,0}}, {3, new[]{2,0}}, {10, new[]{0,1}}, {11, new[]{1,1}}, {13, new[]{2,1}},
        {27, new[]{3,1}}, {28, new[]{4,1}}, {29, new[]{5,1}}, {30, new[]{6,1}} };

    public Match(Screens s, Config c) { screen = s; cfg = c; Reset(); }
    public bool Playing { get { lock (L) return started && !over; } }
    public string Summary { get { lock (L) return started && !over ? score[0] + " - " + score[1] : null; } }

    void Reset() {
        team = -1; size = 0; playlist = -1; left = 300; winner = -1; serial++;
        started = over = overtime = replay = doubt = played = false;
        goalClock = null; score = new int[2]; me = new Obj(); pending = null;
        teams = new Dictionary<string, int>(); last = null; lastP = null; lastT = Stopwatch.StartNew();
        saves.Reset(); demos.Reset(); topHit = topGoal = 0; lastPost = null; colors = null;
    }

    // ---- lecture tolérante du JSON ----
    static object Val(Obj o, string k) { object v; return o != null && o.TryGetValue(k, out v) ? v : null; }
    static Obj Sub(Obj o, string k) { return Val(o, k) as Obj; }
    static string Str(Obj o, string k) { return Convert.ToString(Val(o, k), CultureInfo.InvariantCulture) ?? ""; }
    static double Num(object v) {
        if (v == null) return 0;
        try { return Convert.ToDouble(v, CultureInfo.InvariantCulture); } catch (Exception) { return 0; }
    }
    static int Int(Obj o, string k, int def) { object v = Val(o, k); return v == null ? def : (int)Num(v); }
    static List<Obj> Arr(Obj o, string k) {
        List<Obj> l = new List<Obj>();
        IEnumerable e = Val(o, k) as IEnumerable;
        if (e != null && !(e is string)) foreach (object x in e) if (x is Obj) l.Add((Obj)x);
        return l;
    }
    bool IsMe(string name) { return cfg.Pseudo != "" && string.Equals(name, cfg.Pseudo, StringComparison.OrdinalIgnoreCase); }
    static int Kmh(object raw) {                               // grandes valeurs = unités Unreal/s, sinon déjà converti
        double v = Num(raw);
        return (int)Math.Round(v > 250 ? v * 0.036 : v);
    }
    // Vitesse de la balle. Au-delà de 250, la valeur ne peut pas être en km/h : elle est en unités Unreal/s,
    // et toutes les suivantes aussi, même petites.
    static void Seen(double v) { if (v > 250) unreal = true; }
    static int BallKmh(double v) { Seen(v); return (int)Math.Round(unreal ? v * 0.036 : v); }
    static string Hex(Obj team) {
        string c = Str(team, "ColorPrimary").TrimStart('#');
        return Regex.IsMatch(c, "^[0-9A-Fa-f]{6}$") ? c.ToUpperInvariant() : null;
    }
    static string Ascii(string s) {                            // l'écran n'affiche que l'ASCII
        StringBuilder b = new StringBuilder();
        foreach (char c in (s ?? "").Normalize(NormalizationForm.FormKD)) if (c >= 32 && c < 127) b.Append(c);
        s = b.ToString().Trim();
        return s.Length > 16 ? s.Substring(0, 16) : s;
    }

    public void Handle(Obj msg) {
        lock (L) {
            string ev = Str(msg, "Event");
            object raw = Val(msg, "Data");
            if (raw is string) try { raw = Json.Parse((string)raw); } catch (Exception) { raw = null; }
            Obj d = raw as Obj ?? new Obj();
            switch (ev) {
                case "UpdateState": Update(d); break;
                case "GoalScored": GoalScored(d); break;
                case "BallHit": Hit(d); break;
                case "StatfeedEvent": Feed(d); break;
                case "CrossbarHit": Post(d); break;
                case "GoalReplayStart": replay = true; break;
                case "GoalReplayEnd": replay = false; break;
                case "CountdownBegin":
                case "RoundStarted": replay = false; goalClock = null; pending = null; break;
                case "MatchEnded": Ended(Int(d, "WinnerTeamNum", -1)); break;
                case "PodiumStart": Finish(); break;
                case "MatchCreated":
                case "MatchInitialized": Finish(); Reset(); break;
                case "MatchDestroyed": Leave(); Reset(); break;
            }
        }
    }
    public void Disconnected() { lock (L) { Leave(); Reset(); } }

    void GoalScored(Obj d) {
        // Le jeu annonce aussi le but pendant le ralenti : un seul but jusqu'à la remise en jeu
        if (over || replay || goalClock != null) return;
        goalClock = left;
        Obj sc = Sub(d, "Scorer");
        Goal g = new Goal { Name = Str(sc, "Name"), Assist = Str(Sub(d, "Assister"), "Name"), Raw = Val(d, "GoalSpeed") };
        int t;
        if (IsMe(g.Name) && team >= 0) t = team;
        else {
            t = Int(sc, "TeamNum", -1);
            if (t != 0 && t != 1 && !teams.TryGetValue(g.Name.ToLowerInvariant(), out t)) t = -1;
        }
        if (t >= 0) SendGoal(t, g); else pending = g;          // équipe inconnue : on attend le score
    }
    bool InPlay { get { return started && !over && !replay && goalClock == null; } }

    void Hit(Obj d) {                                          // ma frappe la plus rapide du match
        double v = Num(Val(Sub(d, "Ball"), "PostHitSpeed"));
        Seen(v);
        if (!InPlay) return;
        List<Obj> p = Arr(d, "Players");
        if (p.Count == 1 && IsMe(Str(p[0], "Name"))) topHit = Math.Max(topHit, v);   // à deux sur la balle : pas compté
    }
    void Post(Obj d) {                                         // poteau ou barre
        if (!InPlay || (lastPost != null && lastPost.ElapsedMilliseconds < 2500)) return;
        lastPost = Stopwatch.StartNew();
        string name = Str(Sub(Sub(d, "BallLastTouch"), "Player"), "Name");
        int v = BallKmh(Num(Val(d, "BallSpeed")));
        Params p = new Params("post").Add("name", Ascii(name)).Add("speed", v);
        // Position vue par le tireur, en % : x de -100 (poteau gauche) à 100 (droit), z de 0 (sol) à 100 (barre).
        // But orange au fond en Y positif, but bleu en Y négatif ; un but fait 1786 de large et 643 de haut.
        Obj l = Sub(d, "BallLocation");
        double y = Num(Val(l, "Y"));
        bool bar = false;
        if (Math.Abs(y) > 4000) {                              // sinon position absente ou terrain spécial
            double x = Num(Val(l, "X")) * (y > 0 ? -1 : 1), z = Num(Val(l, "Z"));
            bar = Math.Abs(643 - z) <= Math.Abs(893 - Math.Abs(x));
            p.Add("g", y > 0 ? 1 : 0).Add("x", (int)Math.Round(x / 8.93)).Add("z", (int)Math.Round(z / 6.43)).Add("bar", bar ? 1 : 0);
        }
        Log.Write((bar ? "BARRE de " : "POTEAU de ") + (name == "" ? "?" : name) + " " + v + " km/h");
        screen.Event(p, false);
    }
    void MyStats(Obj p) {                                      // mes totaux, plusieurs fois par seconde
        if (saves.Total(Int(p, "Saves", 0))) Mine("save", saves);
        if (demos.Total(Int(p, "Demos", 0))) Mine("demo", demos);
    }
    void Feed(Obj d) {                                         // annonce du jeu : « Arrêt », « Démolition »…
        string e = Str(d, "EventName");
        if (replay || over || !IsMe(Str(Sub(d, "MainTarget"), "Name"))) return;
        Log.Write("Annonce du jeu : " + e);
        if (e == "Save" && saves.Announce()) Mine("save", saves);
        if (Regex.IsMatch(e, "^Demoli(sh|tion)$", RegexOptions.IgnoreCase) && demos.Announce()) Mine("demo", demos);
    }
    void Mine(string type, Tally t) {
        Log.Write(type == "save" ? "ARRÊT" : "DÉMOLITION");
        screen.Event(new Params(type).Add("n", t.Count), false);
    }

    void SendGoal(int t, Goal g) {
        bool mine = team >= 0 && t == team;
        int v = Kmh(g.Raw);
        Log.Write("BUT de " + (g.Name == "" ? "?" : g.Name) + (mine ? " (nous) " : " (adversaire) ") + v + " km/h");
        Params p = new Params("goal").Add("mine", mine ? 1 : 0).Add("team", t).Add("name", Ascii(g.Name)).Add("speed", v);
        if (Ascii(g.Assist) != "") p.Add("assist", Ascii(g.Assist));
        if (IsMe(g.Name)) { p.Add("self", 1); topGoal = Math.Max(topGoal, v); }
        screen.Event(p, false);
    }

    void Ended(int w) {
        if (!over && team >= 0 && (w == 0 || w == 1)) {
            winner = w;
            // Quitter en menant donne aussi une « victoire ». Une fin normale a lieu à 0:00 ou sur un but
            // en prolongation ; sinon on attend le podium pour y croire.
            doubt = overtime ? score[0] == score[1] && goalClock == null : left > 1;
            int s = serial, wait = doubt ? 6000 : 1500;
            ThreadPool.QueueUserWorkItem(_ => { Thread.Sleep(wait); lock (L) if (s == serial) Finish(); });
        }
        over = true;
    }
    void Finish() {                                            // résultat confirmé, envoyé une seule fois
        if (winner < 0) return;
        int w = winner;
        winner = -1;
        int[] sc = { score[0], score[1] };
        if (sc[w] == sc[1 - w] && (overtime || left <= 1)) sc[w]++;   // but décisif pas encore compté
        Result(w == team, sc);
    }
    void Leave() {                                             // retour au menu ou jeu fermé
        if (doubt && winner >= 0) winner = -1;                 // abandon
        else { Finish(); if (!started || over) return; }
        int[] pl;
        bool ranked = Playlists.TryGetValue(playlist, out pl) && pl[1] == 1;
        if (ranked && team >= 0 && played) {
            Log.Write("Match compétitif quitté : compté comme défaite");
            Result(false, score);
        } else {
            Log.Write("Match quitté : non enregistré");
            screen.Event(new Params("end"), true);
        }
    }
    void Result(bool won, int[] sc) {
        int[] pl;
        bool known = Playlists.TryGetValue(playlist, out pl);
        int mode = known ? pl[0] : size >= 1 && size <= 3 ? size - 1 : 8;
        long ts = (long)(DateTime.Now - new DateTime(1970, 1, 1)).TotalSeconds;      // heure locale
        Params p = new Params(won ? "win" : "loss").Add("b", sc[0]).Add("o", sc[1]).Add("me", team).Add("m", mode)
            .Add("rk", known ? pl[1] : 0).Add("ot", overtime ? 1 : 0).Add("ts", ts)
            .Add("g", Int(me, "Goals", 0)).Add("a", Int(me, "Assists", 0)).Add("sv", Int(me, "Saves", 0))
            .Add("sh", Int(me, "Shots", 0)).Add("pts", Int(me, "Score", 0))
            .Add("top", BallKmh(topHit)).Add("tg", (int)topGoal);
        Log.Write((won ? "VICTOIRE " : "Défaite ") + sc[team] + "-" + sc[1 - team] + " (playlist " + playlist + ")");
        screen.Event(p, true);
    }

    void Update(Obj d) {
        List<Obj> players = Arr(d, "Players");
        Obj game = Sub(d, "Game") ?? new Obj();
        int b0 = score[0], b1 = score[1];
        string c0 = null, c1 = null;
        foreach (Obj t in Arr(game, "Teams")) {
            int n = Int(t, "TeamNum", -1), v = Int(t, "Score", 0);
            if (n != 0 && n != 1) continue;
            score[n] = over ? Math.Max(score[n], v) : v;       // après la fin : jamais à la baisse
            string h = Hex(t);
            if (h != null) { if (n == 0) c0 = h; else c1 = h; }
        }
        if (c0 != null && c1 != null) colors = c0 + "-" + c1;
        Seen(Num(Val(Sub(game, "Ball"), "Speed")));
        if (over) { if (!doubt) Finish(); return; }
        playlist = Int(game, "PlaylistId", playlist);
        overtime = Val(game, "bOvertime") is bool && (bool)Val(game, "bOvertime");
        int l = Int(game, "TimeSeconds", 0);
        if (started && l != left) played = true;
        left = l;
        bool rep = Val(game, "bReplay") is bool && (bool)Val(game, "bReplay");
        if (pending != null && (score[0] > b0 || score[1] > b1)) {
            Goal g = pending;
            pending = null;
            SendGoal(score[0] > b0 ? 0 : 1, g);
        }
        if (goalClock != null && !rep && !replay && Math.Abs(left - goalClock.Value) >= 2) { goalClock = null; pending = null; }
        int[] cnt = new int[2];
        foreach (Obj p in players) {
            int n = Int(p, "TeamNum", -1);
            if (n != 0 && n != 1) continue;
            cnt[n]++;
            string name = Str(p, "Name");
            if (!rep) teams[name.ToLowerInvariant()] = n;
            if (!IsMe(name)) continue;
            me = p;
            if (!rep && !replay) MyStats(p);
            if (team != n && !(rep && team >= 0)) {
                team = n;
                Log.Write("Équipe détectée : " + (n == 1 ? "orange" : "bleue"));
            }
        }
        size = Math.Max(size, Math.Max(cnt[0], cnt[1]));
        if (cnt[0] > 0 && cnt[1] > 0) started = true;          // pas d'écran de score en entraînement libre
        if (!started) return;
        bool late = lastT.ElapsedMilliseconds > 5000;
        if (rep) { if (lastP != null && late) Push(lastP); return; }
        Params live = new Params("live").Add("b", score[0]).Add("o", score[1]).Add("t", left)
            .Add("ot", overtime ? 1 : 0).Add("me", team);
        if (colors != null) live.Add("c", colors);
        if (live.ToString() != last || late) Push(live);
    }
    void Push(Params p) { lastP = p; last = p.ToString(); lastT = Stopwatch.StartNew(); screen.Score(p); }
}

static class Json {
    public static object Parse(string s) {
        JavaScriptSerializer j = new JavaScriptSerializer();
        j.MaxJsonLength = int.MaxValue;
        return j.DeserializeObject(s);
    }
}

// Se connecte au jeu et découpe les messages JSON collés les uns aux autres
class GameLink {
    readonly Config cfg;
    readonly Match match;
    public volatile bool Connected;
    public GameLink(Config c, Match m) {
        cfg = c; match = m;
        Thread t = new Thread(Loop);
        t.IsBackground = true;
        t.Start();
    }
    void Loop() {
        Log.Write("En attente de Rocket League…");
        while (true) {
            try {
                using (TcpClient c = new TcpClient()) {
                    c.Connect(IPAddress.Loopback, cfg.GamePort);
                    Connected = true;
                    Log.Write("Connecté à Rocket League");
                    Read(c.GetStream());
                }
            } catch (SocketException) { } catch (IOException) { } catch (Exception e) { Log.Write("Erreur : " + e.Message); }
            if (Connected) {
                Connected = false;
                match.Disconnected();
                Log.Write("Rocket League fermé, en attente…");
            }
            Thread.Sleep(3000);
        }
    }
    void Read(Stream s) {
        byte[] buf = new byte[65536];
        char[] ch = new char[65536 + 4];
        Decoder dec = Encoding.UTF8.GetDecoder();
        StringBuilder msg = new StringBuilder();
        int depth = 0, n;
        bool str = false, esc = false;
        while ((n = s.Read(buf, 0, buf.Length)) > 0) {
            int k = dec.GetChars(buf, 0, n, ch, 0);
            for (int i = 0; i < k; i++) {
                char c = ch[i];
                if (depth == 0 && c != '{') continue;
                msg.Append(c);
                if (esc) esc = false;
                else if (str) { if (c == '\\') esc = true; else if (c == '"') str = false; }
                else if (c == '"') str = true;
                else if (c == '{') depth++;
                else if (c == '}' && --depth == 0) {
                    try {
                        Obj o = Json.Parse(msg.ToString()) as Obj;
                        if (o != null) match.Handle(o);
                    } catch (Exception e) { Log.Write("Message illisible : " + e.Message); }
                    msg.Length = 0;
                }
            }
        }
    }
}

// Active la Stats API dans les fichiers du jeu (elle est coupée par défaut)
static class GameSetup {
    const string Section = "[TAGame.MatchStatsExporter_TA]";

    // Dossiers d'installation possibles : Epic Games puis Steam
    public static List<string> Find() {
        List<string> l = new List<string>();
        try {
            string m = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData),
                @"Epic\EpicGamesLauncher\Data\Manifests");
            if (Directory.Exists(m)) foreach (string f in Directory.GetFiles(m, "*.item")) {
                Obj o = Json.Parse(File.ReadAllText(f, Encoding.UTF8)) as Obj;
                object name, dir;
                if (o != null && o.TryGetValue("DisplayName", out name) && o.TryGetValue("InstallLocation", out dir)
                    && Convert.ToString(name).IndexOf("Rocket League", StringComparison.OrdinalIgnoreCase) >= 0)
                    Add(l, Convert.ToString(dir));
            }
        } catch (Exception) { }
        try {
            using (RegistryKey k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam")) {
                string s = k == null ? null : k.GetValue("SteamPath") as string;
                if (s != null) {
                    Add(l, Path.Combine(s, @"steamapps\common\rocketleague"));
                    string v = Path.Combine(s, @"steamapps\libraryfolders.vdf");
                    if (File.Exists(v)) foreach (Match2 x in Match2.All(File.ReadAllText(v, Encoding.UTF8)))
                        Add(l, Path.Combine(x.Path, @"steamapps\common\rocketleague"));
                }
            }
        } catch (Exception) { }
        return l;
    }
    class Match2 {                                             // "path"  "D:\\Jeux"
        public string Path;
        public static IEnumerable<Match2> All(string vdf) {
            foreach (System.Text.RegularExpressions.Match m in Regex.Matches(vdf, "\"path\"\\s+\"([^\"]+)\""))
                yield return new Match2 { Path = m.Groups[1].Value.Replace(@"\\", @"\") };
        }
    }
    static void Add(List<string> l, string dir) { if (IsGame(dir) && !l.Contains(dir)) l.Add(dir); }
    public static bool IsGame(string dir) { return dir != "" && Directory.Exists(Path.Combine(Path.Combine(dir, "TAGame"), "Config")); }

    // Le jeu lit TAStatsAPI.ini, ou DefaultStatsAPI.ini s'il n'existe pas
    public static string IniPath(string dir) {
        string c = Path.Combine(Path.Combine(dir, "TAGame"), "Config"), a = Path.Combine(c, "TAStatsAPI.ini");
        return File.Exists(a) ? a : Path.Combine(c, "DefaultStatsAPI.ini");
    }
    static double Value(string text, string key, double def) {
        bool sec = false;
        foreach (string line in text.Split('\n')) {
            string t = line.Trim();
            if (t.StartsWith("[")) sec = string.Equals(t, Section, StringComparison.OrdinalIgnoreCase);
            else if (sec && t.StartsWith(key, StringComparison.OrdinalIgnoreCase) && t.Substring(key.Length).TrimStart().StartsWith("=")) {
                double v;
                if (double.TryParse(t.Substring(t.IndexOf('=') + 1).Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out v)) return v;
            }
        }
        return def;
    }
    public static bool IsOn(string text) { return Value(text, "PacketSendRate", 0) > 0 && Value(text, "Port", 49123) > 0; }
    public static int PortOf(string text) { return (int)Value(text, "Port", 49123); }

    // Met PacketSendRate=2 et un port valide, sans toucher au reste du fichier
    public static string Enable(string text) {
        double rate = Value(text, "PacketSendRate", 0), port = Value(text, "Port", 49123);
        string sr = "PacketSendRate=" + (rate > 0 ? rate : 2).ToString(CultureInfo.InvariantCulture);
        string sp = "Port=" + (port > 0 ? (int)port : 49123);
        List<string> res = new List<string>();
        bool sec = false, done = false;
        foreach (string line in text.Replace("\r\n", "\n").TrimEnd('\n').Split('\n')) {
            string t = line.Trim();
            if (t.StartsWith("[")) {
                sec = string.Equals(t, Section, StringComparison.OrdinalIgnoreCase);
                res.Add(line);
                if (sec && !done) { res.Add(sr); res.Add(sp); done = true; }
                continue;
            }
            if (sec && Regex.IsMatch(t, @"^(PacketSendRate|Port)\s*=", RegexOptions.IgnoreCase)) continue;
            res.Add(line);
        }
        if (!done) {
            if (res.Count == 1 && res[0] == "") res.Clear();
            if (res.Count > 0) res.Add("");
            res.Add(Section); res.Add(sr); res.Add(sp);
        }
        return string.Join("\r\n", res.ToArray()) + "\r\n";
    }
    public static bool IsOnAt(string dir) {
        try { string f = IniPath(dir); return File.Exists(f) && IsOn(File.ReadAllText(f)); } catch (Exception) { return false; }
    }
    public static int Apply(string dir) {                      // renvoie le port du jeu
        string f = IniPath(dir), text = File.Exists(f) ? File.ReadAllText(f) : "";
        if (File.Exists(f) && !File.Exists(f + ".sauvegarde")) File.Copy(f, f + ".sauvegarde");
        text = Enable(text);
        File.WriteAllText(f, text, new UTF8Encoding(false));
        return PortOf(text);
    }
    public static bool Running() { return Process.GetProcessesByName("RocketLeague").Length > 0; }
}

static class Autostart {
    const string Key = @"Software\Microsoft\Windows\CurrentVersion\Run", Name = "RL Bridge";
    static string Cmd { get { return "\"" + Application.ExecutablePath + "\" --tray"; } }
    public static bool Get() {
        using (RegistryKey k = Registry.CurrentUser.OpenSubKey(Key)) return k != null && k.GetValue(Name) != null;
    }
    public static void Set(bool on) {
        using (RegistryKey k = Registry.CurrentUser.CreateSubKey(Key)) {
            if (on) k.SetValue(Name, Cmd); else k.DeleteValue(Name, false);
        }
    }
    public static void Refresh() { if (Get()) Set(true); }     // l'application a peut-être été déplacée
}

class MainForm : Form {
    readonly Config cfg;
    readonly Screens screen;
    readonly Match match;
    readonly GameLink game;
    readonly NotifyIcon tray = new NotifyIcon();
    readonly Icon[] icons = new Icon[3];
    readonly Label lGame = new Label(), lScreen = new Label(), lApi = new Label(), lLast = new Label();
    readonly TextBox tPseudo = new TextBox(), tUrl = new TextBox(), tLog = new TextBox();
    readonly CheckBox cBoot = new CheckBox(), cLog = new CheckBox();
    readonly ToolStripMenuItem mBoot = new ToolStripMenuItem("Démarrer avec Windows");
    readonly Button bSave = new Button(), bTest = new Button(), bApi = new Button();
    readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();
    bool quitting, loading, testing;
    int logV = -1, state = -1;
    public volatile bool ShowAsked, QuitAsked;

    public MainForm(Config c, bool hidden) {
        cfg = c;
        screen = new Screens(cfg);
        match = new Match(screen, cfg);
        game = new GameLink(cfg, match);

        Text = "RL Bridge";
        Font = new Font("Segoe UI", 9.5f);
        AutoScaleMode = AutoScaleMode.Dpi;
        AutoScaleDimensions = new SizeF(96, 96);
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(470, 300);
        MinimumSize = new Size(440, 310);
        MaximizeBox = false;
        Icon baseIcon = Icon.ExtractAssociatedIcon(Application.ExecutablePath) ?? SystemIcons.Application;
        Icon = baseIcon;
        Color[] dots = { Color.Silver, Color.FromArgb(60, 210, 90), Color.FromArgb(240, 60, 60) };
        for (int i = 0; i < 3; i++) icons[i] = WithDot(baseIcon, dots[i]);
        Build();

        ContextMenuStrip m = new ContextMenuStrip();
        ToolStripMenuItem open = new ToolStripMenuItem("Ouvrir RL Bridge", null, (s, e) => Open());
        open.Font = new Font(open.Font, FontStyle.Bold);
        m.Items.Add(open);
        m.Items.Add("Page web de l'écran", null, (s, e) => Web());
        m.Items.Add(new ToolStripSeparator());
        mBoot.Click += (s, e) => cBoot.Checked = !cBoot.Checked;
        m.Items.Add(mBoot);
        m.Items.Add(new ToolStripSeparator());
        m.Items.Add("Quitter", null, (s, e) => Quit());
        tray.ContextMenuStrip = m;
        tray.Icon = icons[0];
        tray.Text = "RL Bridge";
        tray.MouseClick += (s, e) => { if (e.Button == MouseButtons.Left) Open(); };
        tray.Visible = true;

        if (cfg.Pseudo == "") Log.Write("Bienvenue ! Écris ton pseudo en jeu, puis Enregistrer.");
        timer.Interval = 400;
        timer.Tick += (s, e) => Tick();
        timer.Start();
        if (hidden) { WindowState = FormWindowState.Minimized; ShowInTaskbar = false; }
        Load += (s, e) => ShowLog(cfg.LogOn);
        Shown += (s, e) => { if (hidden) Hide(); };
    }

    void Build() {
        TableLayoutPanel t = new TableLayoutPanel();
        t.Dock = DockStyle.Fill;
        t.Padding = new Padding(14, 12, 14, 12);
        t.ColumnCount = 3;
        t.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        t.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        t.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        int r = 0;
        Action<string, Control> line = (name, c) => {
            Label l = new Label { Text = name, AutoSize = true, Anchor = AnchorStyles.Left, Margin = new Padding(3, 6, 10, 6) };
            t.Controls.Add(l, 0, r);
            c.Anchor = AnchorStyles.Left | AnchorStyles.Right;
            t.Controls.Add(c, 1, r);
        };
        foreach (Label l in new[] { lGame, lScreen, lApi }) { l.AutoSize = true; l.Font = new Font(Font, FontStyle.Bold); }
        line("Rocket League", lGame); t.SetColumnSpan(lGame, 2); r++;
        line("Écran", lScreen); t.SetColumnSpan(lScreen, 2); r++;
        line("Données du jeu", lApi);
        bApi.Text = "Activer"; bApi.AutoSize = true; bApi.Click += (s, e) => EnableApi();
        t.Controls.Add(bApi, 2, r); r++;
        ShowApi(GameSetup.Find().Exists(GameSetup.IsOnAt));
        tPseudo.Text = cfg.Pseudo; tUrl.Text = cfg.Url.Substring(7);
        line("Pseudo en jeu", tPseudo); r++;
        line("Adresse de l'écran", tUrl);
        bSave.Text = "Enregistrer"; bSave.AutoSize = true; bSave.Enabled = false;
        bSave.Click += (s, e) => SaveFields();
        t.Controls.Add(bSave, 2, r); r++;
        EventHandler ch = (s, e) => bSave.Enabled = true;
        tPseudo.TextChanged += ch; tUrl.TextChanged += ch;
        KeyEventHandler enter = (s, e) => { if (e.KeyCode == Keys.Enter) { SaveFields(); e.SuppressKeyPress = true; } };
        tPseudo.KeyDown += enter; tUrl.KeyDown += enter;

        cBoot.Text = "Démarrer avec Windows"; cBoot.AutoSize = true; cBoot.Margin = new Padding(3, 12, 3, 2);
        cBoot.CheckedChanged += (s, e) => BootChanged();
        t.Controls.Add(cBoot, 0, r); t.SetColumnSpan(cBoot, 3); r++;

        FlowLayoutPanel f = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0, 8, 0, 8), WrapContents = true };
        bTest.Text = "Tester l'écran"; bTest.AutoSize = true; bTest.Padding = new Padding(6, 2, 6, 2);
        bTest.Click += (s, e) => Test();
        Button web = new Button { Text = "Page web de l'écran", AutoSize = true, Padding = new Padding(6, 2, 6, 2) };
        web.Click += (s, e) => Web();
        cLog.Text = "Journal"; cLog.Appearance = Appearance.Button; cLog.AutoSize = true; cLog.Padding = new Padding(6, 2, 6, 2);
        cLog.TextAlign = ContentAlignment.MiddleCenter; cLog.Checked = cfg.LogOn;
        cLog.CheckedChanged += (s, e) => { cfg.LogOn = cLog.Checked; cfg.Save(); Log.Enable(cLog.Checked); ShowLog(true); };
        f.Controls.Add(bTest); f.Controls.Add(web); f.Controls.Add(cLog);
        cLog.MinimumSize = new Size(0, web.PreferredSize.Height);
        t.Controls.Add(f, 0, r); t.SetColumnSpan(f, 3); r++;

        lLast.Dock = DockStyle.Fill; lLast.AutoEllipsis = true; lLast.ForeColor = Color.DimGray; lLast.Height = 22;
        t.Controls.Add(lLast, 0, r); t.SetColumnSpan(lLast, 3); r++;

        tLog.Multiline = true; tLog.ReadOnly = true; tLog.ScrollBars = ScrollBars.Vertical; tLog.Dock = DockStyle.Fill;
        tLog.BackColor = Color.FromArgb(16, 24, 52); tLog.ForeColor = Color.Gainsboro;
        tLog.Font = new Font("Consolas", 9f);
        t.Controls.Add(tLog, 0, r); t.SetColumnSpan(tLog, 3);
        for (int i = 0; i < r; i++) t.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        t.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        Controls.Add(t);
        loading = true;
        try { cBoot.Checked = Autostart.Get(); } catch (Exception) { }
        mBoot.Checked = cBoot.Checked;
        loading = false;
    }

    static Icon WithDot(Icon src, Color c) {
        using (Bitmap b = new Bitmap(32, 32))
        using (Graphics g = Graphics.FromImage(b)) {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            using (Bitmap s = src.ToBitmap()) g.DrawImage(s, new Rectangle(0, 0, 32, 32));
            using (SolidBrush k = new SolidBrush(Color.White)) g.FillEllipse(k, 17, 17, 15, 15);
            using (SolidBrush k = new SolidBrush(c)) g.FillEllipse(k, 19, 19, 11, 11);
            return Icon.FromHandle(b.GetHicon());
        }
    }

    // Journal coupé : petite fenêtre, avec seulement le dernier message
    void ShowLog(bool resize) {
        tLog.Visible = cfg.LogOn;
        lLast.Visible = !cfg.LogOn;
        logV = -1;
        if (!resize || WindowState != FormWindowState.Normal) return;
        float k;
        using (Graphics g = CreateGraphics()) k = g.DpiY / 96f;
        Height += (int)((cfg.LogOn ? 250 : -250) * k);
    }
    void ShowApi(bool on) {
        lApi.Text = on ? "activées" : "à activer";
        lApi.ForeColor = on ? Color.FromArgb(20, 140, 60) : Color.Firebrick;
        bApi.Visible = !on;
    }
    void EnableApi() {
        if (GameSetup.Running()) {
            MessageBox.Show(this, "Ferme Rocket League, puis clique à nouveau sur Activer.", "RL Bridge");
            return;
        }
        List<string> dirs = GameSetup.Find();
        if (dirs.Count == 0) {
            using (FolderBrowserDialog d = new FolderBrowserDialog()) {
                d.Description = "Rocket League est introuvable. Choisis son dossier d'installation, celui qui contient TAGame.";
                if (d.ShowDialog(this) != DialogResult.OK) return;
                if (!GameSetup.IsGame(d.SelectedPath)) {
                    MessageBox.Show(this, "Ce dossier ne contient pas TAGame\\Config. Choisis le dossier principal du jeu.", "RL Bridge");
                    return;
                }
                dirs.Add(d.SelectedPath);
            }
        }
        try {
            foreach (string dir in dirs) {
                int port = GameSetup.Apply(dir);
                if (port != cfg.GamePort) { cfg.GamePort = port; cfg.Save(); }
                Log.Write("Données du jeu activées dans " + dir);
            }
            ShowApi(true);
            MessageBox.Show(this, "C'est activé. Tu peux lancer Rocket League.", "RL Bridge");
        } catch (UnauthorizedAccessException) {
            MessageBox.Show(this, "Windows protège le dossier du jeu. Quitte RL Bridge (clic droit sur l'icône), puis relance-le avec un clic droit > Exécuter en tant qu'administrateur, juste pour cette étape.", "RL Bridge");
        } catch (Exception e) {
            MessageBox.Show(this, "L'activation a échoué : " + e.Message, "RL Bridge");
        }
    }

    void SaveFields() {
        string u = Config.CleanUrl(tUrl.Text);
        if (u == null || tPseudo.Text.Trim() == "") {
            MessageBox.Show(this, "Vérifiez le pseudo et l'adresse de l'écran, par exemple rocket.local ou 192.168.1.42.",
                "RL Bridge", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return;
        }
        bool renamed = cfg.Pseudo != tPseudo.Text.Trim();
        cfg.Pseudo = tPseudo.Text.Trim(); cfg.Url = u; cfg.Save();
        if (renamed) screen.SendPseudo(cfg.Pseudo);
        tUrl.Text = u.Substring(7);
        bSave.Enabled = false;
        screen.AddressChanged();
        Log.Write("Réglages enregistrés");
    }
    void BootChanged() {
        if (loading) return;
        try { Autostart.Set(cBoot.Checked); Log.Write(cBoot.Checked ? "Démarrage avec Windows activé" : "Démarrage avec Windows désactivé"); }
        catch (Exception e) {
            loading = true; cBoot.Checked = !cBoot.Checked; loading = false;
            MessageBox.Show(this, "Windows a refusé le changement : " + e.Message, "RL Bridge");
        }
        mBoot.Checked = cBoot.Checked;
    }
    void Web() { try { Process.Start(cfg.Url); } catch (Exception e) { Log.Write("Navigateur : " + e.Message); } }

    void Test() {                                              // faux match, rien n'est enregistré
        if (testing) return;
        if (match.Playing) { Log.Write("Test impossible pendant un match"); return; }
        testing = true;
        Log.Write("Test de l'écran (30 s environ)…");
        string me = cfg.Pseudo;
        ThreadPool.QueueUserWorkItem(_ => {
            Action<int, int, int, int, int> live = (n, b, o, sec, ot) => {
                for (int i = 0; i < n && !match.Playing; i++) {
                    screen.Score(new Params("live").Add("b", b).Add("o", o).Add("t", ot == 1 ? sec + i : sec - i).Add("ot", ot).Add("me", 0));
                    Thread.Sleep(1000);
                }
            };
            live(3, 0, 0, 300, 0);
            if (!match.Playing) screen.Event(new Params("goal").Add("mine", 1).Add("team", 0).Add("name", me).Add("speed", 104).Add("self", 1), false);
            live(5, 1, 0, 120, 0);
            if (!match.Playing) screen.Event(new Params("save").Add("n", 1), false);
            live(3, 1, 0, 80, 0);
            if (!match.Playing) screen.Event(new Params("post").Add("name", "Adversaire").Add("speed", 92)
                .Add("g", 0).Add("x", -60).Add("z", 108).Add("bar", 1), false);
            live(3, 1, 0, 60, 0);
            if (!match.Playing) screen.Event(new Params("demo").Add("n", 1), false);
            live(4, 1, 0, 33, 0);
            if (!match.Playing) screen.Event(new Params("goal").Add("mine", 0).Add("team", 1).Add("name", "Adversaire").Add("speed", 76), false);
            live(6, 1, 1, 0, 1);
            if (!match.Playing) screen.Event(new Params("win").Add("b", 2).Add("o", 1), true);
            testing = false;
        });
    }

    void Tick() {
        if (QuitAsked) { Quit(); return; }
        if (ShowAsked) { ShowAsked = false; Open(); }
        int st = screen.State == 2 ? 2 : game.Connected && screen.State == 1 ? 1 : 0;
        string sc = match.Summary;
        string g = !game.Connected ? "en attente du jeu" : sc != null ? "match en cours (bleu " + sc + " orange)" : "connecté";
        string e = screen.State == 1 ? "connecté (" + screen.Ip + ")" : screen.State == 2 ? "injoignable" : "recherche…";
        if (st != state) { state = st; tray.Icon = icons[st]; }
        string tip = "RL Bridge\nJeu : " + (game.Connected ? "connecté" : "en attente") + "\nÉcran : " + (screen.State == 2 ? "injoignable" : screen.State == 1 ? "connecté" : "recherche…");
        if (tray.Text != tip) tray.Text = tip;
        if (!Visible) return;
        Color ok = Color.FromArgb(20, 140, 60), grey = Color.DimGray;
        if (lGame.Text != g) { lGame.Text = g; lGame.ForeColor = game.Connected ? ok : grey; }
        if (lScreen.Text != e) { lScreen.Text = e; lScreen.ForeColor = screen.State == 1 ? ok : screen.State == 2 ? Color.Firebrick : grey; }
        bTest.Enabled = !testing;
        if (!bSave.Enabled && tPseudo.Text != cfg.Pseudo) { tPseudo.Text = cfg.Pseudo; bSave.Enabled = false; }
        if (game.Connected && bApi.Visible) ShowApi(true);     // le jeu répond : c'est forcément activé
        if (logV != Log.Version) {
            logV = Log.Version;
            lLast.Text = Log.Last;
            if (!cfg.LogOn) return;
            tLog.Text = Log.Text();
            tLog.SelectionStart = tLog.TextLength;
            tLog.ScrollToCaret();
        }
    }
    void Open() {
        Show();
        ShowInTaskbar = true;
        WindowState = FormWindowState.Normal;
        Activate();
    }
    void Quit() { quitting = true; tray.Visible = false; Close(); }
    protected override void OnFormClosing(FormClosingEventArgs e) {
        if (!quitting && e.CloseReason == CloseReason.UserClosing) {           // la croix : reste près de l'horloge
            e.Cancel = true;
            Hide();
            if (!cfg.TipShown) {
                cfg.TipShown = true; cfg.Save();
                tray.ShowBalloonTip(4000, "RL Bridge continue de tourner", "Clic droit sur l'icône pour quitter.", ToolTipIcon.Info);
            }
            return;
        }
        tray.Visible = false;
        base.OnFormClosing(e);
    }
}

static class Program {
    const int LockPort = 49177;                                // aussi utilisé par l'ancien rl_bridge.py
    static MainForm form;
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    // Renvoie null si rien n'écoute, "app" si c'est cette application, "" si c'est l'ancien script
    static string Tell(string what) {
        try {
            using (TcpClient c = new TcpClient()) {
                c.Connect(IPAddress.Loopback, LockPort);
                byte[] b = Encoding.ASCII.GetBytes("rl_bridge " + what);
                c.GetStream().Write(b, 0, b.Length);
                c.ReceiveTimeout = 1500;
                try { b = new byte[16]; return Encoding.ASCII.GetString(b, 0, c.GetStream().Read(b, 0, 16)); }
                catch (Exception) { return ""; }
            }
        } catch (Exception) { return null; }
    }
    static void Listen() {
        TcpListener l = new TcpListener(IPAddress.Loopback, LockPort);
        for (int i = 0; ; i++) {
            try { l.Start(); break; } catch (SocketException) { if (i == 10) { Log.Write("Un autre relais semble tourner"); return; } Thread.Sleep(500); }
        }
        while (true) {
            try {
                using (TcpClient c = l.AcceptTcpClient()) {
                    c.ReceiveTimeout = 1000;
                    byte[] b = new byte[64];
                    string s = Encoding.ASCII.GetString(b, 0, c.GetStream().Read(b, 0, 64));
                    byte[] me = Encoding.ASCII.GetBytes("app");
                    c.GetStream().Write(me, 0, me.Length);
                    if (form == null) continue;
                    if (s == "rl_bridge show") form.ShowAsked = true;
                    else if (s == "rl_bridge stop") form.QuitAsked = true;
                }
            } catch (Exception) { }
        }
    }
    static void RemoveOld() {                                  // l'ancien démarrage automatique en Python
        if (Tell("stop") != null) { Log.Write("Ancien script Python arrêté"); Thread.Sleep(700); }
        string f = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Startup), "RL_Bridge.cmd");
        try { if (File.Exists(f)) { File.Delete(f); Log.Write("Ancien démarrage automatique retiré"); } }
        catch (Exception e) { Log.Write("Ancien démarrage automatique à retirer à la main : " + e.Message); }
    }

    [STAThread]
    static void Main(string[] args) {
        bool first;
        using (Mutex mx = new Mutex(true, "RLBridgeApp", out first)) {
            if (Tell("show") == "app" || !first) return;       // déjà lancée : on affiche sa fenêtre
            try { SetProcessDPIAware(); } catch (Exception) { }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Config cfg = new Config();
            Log.Init(Path.Combine(cfg.Dir, "rl_bridge.log"), cfg.LogOn);
            RemoveOld();
            try { Autostart.Refresh(); } catch (Exception) { }
            form = new MainForm(cfg, Array.IndexOf(args, "--tray") >= 0);
            Thread t = new Thread(Listen);
            t.IsBackground = true;
            t.Start();
            Application.Run(form);
        }
    }
}
