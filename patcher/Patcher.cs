// GX Practice Patcher: makes the practice ISO from the player's own F-Zero GX (US) ISO, and keeps itself up to date.
// It carries our own module, the few instructions that load it, and checksums. Nothing of the game is in here.
// C# 5 and .NET Framework 4, which every Windows 10 and 11 has. Built by tools/make_patcher.py.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;

class Problem : Exception { public Problem(string s) : base(s) { } }

// What belongs to this version: patch.txt and the module, both inside the program.
static class Data {
    public static string Version, Id, LineSum, MainSum, PackedSum, Update, Page;
    public static List<KeyValuePair<int, byte[]>> Edits = new List<KeyValuePair<int, byte[]>>();
    public static KeyValuePair<string, byte[]>[] Files; // what is added to the disc
    static byte[] Inside(string name) {
        using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)) { var m = new MemoryStream(); s.CopyTo(m); return m.ToArray(); }
    }
    public static void Load() {
        Files = new[] { new KeyValuePair<string, byte[]>("fz.practice.rel", Inside("module")), new KeyValuePair<string, byte[]>("fz.brave.pak", Inside("brave")) };
        foreach (string l in Encoding.ASCII.GetString(Inside("patch")).Split('\n')) {
            string[] w = l.Trim().Split(' ');
            switch (w[0]) {
                case "version": Version = w[1]; break;
                case "id": Id = w[1]; break;
                case "line": LineSum = w[1]; break;
                case "main": MainSum = w[1]; break;
                case "packed": PackedSum = w[1]; break;
                case "update": Update = w[1]; break;
                case "page": Page = w[1]; break;
                case "edit": Edits.Add(new KeyValuePair<int, byte[]>(Convert.ToInt32(w[1], 16), Hex(w[2]))); break;
            }
        }
    }
    static byte[] Hex(string s) { var b = new byte[s.Length / 2]; for (int i = 0; i < b.Length; i++) b[i] = Convert.ToByte(s.Substring(2 * i, 2), 16); return b; }
    public static string Sum(byte[] b) { using (var h = SHA256.Create()) return BitConverter.ToString(h.ComputeHash(b)).Replace("-", "").ToLowerInvariant(); }
}

// A GameCube disc image, only ever read.
class Disc : IDisposable {
    public class Entry { public bool Dir; public uint At, Size; public string Path; public byte[] Name; }
    public readonly FileStream F; public readonly uint Fst, FstSize; public readonly byte[] Table; public readonly Entry[] E; public readonly string Id;
    public static uint U(byte[] b, int i) { return (uint)(b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]); }
    public static void W(byte[] b, int i, uint v) { b[i] = (byte)(v >> 24); b[i + 1] = (byte)(v >> 16); b[i + 2] = (byte)(v >> 8); b[i + 3] = (byte)v; }
    public Disc(string path) {
        F = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
        try {
            if (F.Length < 0x2440) throw new Problem("This file is too small to be a GameCube disc.");
            byte[] h = At(0, 0x440); string magic = Encoding.ASCII.GetString(h, 0, 4);
            if (magic.StartsWith("RVZ") || magic.StartsWith("WIA") || magic == "CISO" || U(h, 0) == 0x01C00BB1 || Encoding.ASCII.GetString(h, 0x200, 4) == "NKIT")
                throw new Problem("This disc image is compressed. In Dolphin, right-click the game, choose Convert File and the format ISO, then use that file.");
            if (U(h, 0x1C) != 0xC2339F3D) throw new Problem("This is not a GameCube disc image (ISO or GCM).");
            Id = Encoding.ASCII.GetString(h, 0, 6); Fst = U(h, 0x424); FstSize = U(h, 0x428);
            if (FstSize < 12 || FstSize > 0x1000000 || Fst + (long)FstSize > F.Length) throw new Problem("This disc image is damaged: its list of files cannot be read.");
            Table = At(Fst, (int)FstSize); uint n = U(Table, 8); if (n < 1 || n * 12L > FstSize) throw new Problem("This disc image is damaged: its list of files cannot be read.");
            E = new Entry[n]; var up = new Stack<KeyValuePair<uint, string>>(); up.Push(new KeyValuePair<uint, string>(n, "")); E[0] = new Entry { Dir = true, Path = "", Name = new byte[0] };
            for (int i = 1; i < n; i++) {
                while (up.Count > 1 && i >= up.Peek().Key) up.Pop();
                uint a = U(Table, 12 * i); int q = (int)(n * 12 + (a & 0xFFFFFF)), z = q; if (q >= Table.Length) throw new Problem("This disc image is damaged: its list of files cannot be read.");
                while (z < Table.Length && Table[z] != 0) z++;
                byte[] name = Table.Skip(q).Take(z - q).ToArray();
                // one character a byte: the names only have to be told apart
                var e = new Entry { Dir = a >> 24 != 0, At = U(Table, 12 * i + 4), Size = U(Table, 12 * i + 8), Name = name, Path = up.Peek().Value + Encoding.GetEncoding(28591).GetString(name) };
                E[i] = e; if (e.Dir) up.Push(new KeyValuePair<uint, string>(e.Size, e.Path + "/"));
            }
        } catch { F.Dispose(); throw; }
    }
    public byte[] At(long o, int n) {
        var b = new byte[n]; F.Position = o; int k = 0;
        while (k < n) { int r = F.Read(b, k, n - k); if (r <= 0) throw new Problem("This disc image is cut off: a part of it is missing."); k += r; }
        return b;
    }
    public Entry Find(string p) { return E.FirstOrDefault(e => !e.Dir && e.Path == p); }
    public byte[] Read(string p) { Entry e = Find(p); if (e == null) throw new Problem("A file of the game is missing on this disc image."); return At(e.At, (int)e.Size); }
    public void Dispose() { F.Dispose(); }
}

static class Maker {
    const string LINE = "enemy_line/line__.bin", MODULE = "fz.practice.rel";

    static byte[] Crypt(byte[] b) { // the game's own cipher for its race program (US)
        uint s = 0xAF8910BE; var o = new byte[b.Length];
        for (int i = 0; i < b.Length; i += 4) { s = unchecked(s * 0x9B36BB94 + 0xCD8F3); for (int j = 0; j < 4 && i + j < b.Length; j++) o[i + j] = (byte)(b[i + j] ^ s >> 24 - 8 * j); }
        return o;
    }
    static byte[] Unpack(byte[] b) { // the game's LZ: a ring of 4096 bytes from 0xFEE, 3 to 18 bytes a match
        int size = BitConverter.ToInt32(b, 4), n = 0, i = 8, p = 0xFEE; var o = new byte[size]; var r = new byte[4096];
        while (n < size) {
            int f = b[i++];
            for (int k = 0; k < 8 && n < size; k++) {
                if ((f >> k & 1) != 0) { byte c = b[i++]; o[n++] = c; r[p] = c; p = p + 1 & 4095; }
                else { int a = b[i], l = b[i + 1], q = a | (l & 0xF0) << 4; i += 2; for (int j = 0; j < (l & 15) + 3 && n < size; j++) { byte c = r[q + j & 4095]; o[n++] = c; r[p] = c; p = p + 1 & 4095; } }
            }
        }
        return o;
    }
    static byte[] Pack(byte[] d) { // the same way as tools/squash.c, so that the result is the same byte for byte
        int n = d.Length; var head = new int[1 << 24]; for (int i = 0; i < head.Length; i++) head[i] = -1;
        int[] prev = new int[n], ml = new int[n], mo = new int[n], cost = new int[n + 1], pick = new int[n];
        for (int i = 0; i + 2 < n; i++) {
            int h = d[i] << 16 | d[i + 1] << 8 | d[i + 2];
            for (int j = head[h]; j >= 0 && i - j <= 4078; j = prev[j]) { int l = 3; while (l < 18 && i + l < n && d[i + l] == d[j + l]) l++; if (l > ml[i]) { ml[i] = l; mo[i] = j; if (l == 18) break; } }
            prev[i] = head[h]; head[h] = i;
        }
        for (int i = n - 1; i >= 0; i--) { int b = cost[i + 1] + 9, k = 1; for (int l = 3; l <= ml[i]; l++) if (cost[i + l] + 17 < b) { b = cost[i + l] + 17; k = l; } cost[i] = b; pick[i] = k; }
        var o = new byte[n + n / 8 + 64]; int p = 8, fl = 0, bit = 8;
        for (int i = 0; i < n; ) {
            if (bit == 8) { fl = p++; bit = 0; }
            if (pick[i] == 1) { o[fl] |= (byte)(1 << bit); o[p++] = d[i++]; }
            else { int q = mo[i] + 0xFEE & 4095; o[p++] = (byte)q; o[p++] = (byte)(q >> 4 & 0xF0 | pick[i] - 3); i += pick[i]; }
            bit++;
        }
        BitConverter.GetBytes(p - 8).CopyTo(o, 0); BitConverter.GetBytes(n).CopyTo(o, 4); Array.Resize(ref o, p); return o;
    }

    // Is this the right ISO? Throws a Problem that says what is wrong. Quick: reads about 1 MB.
    public static void Check(string iso) { using (var d = new Disc(iso)) CheckDisc(d); }
    static byte[] CheckDisc(Disc d) {
        if (d.Id != Data.Id) {
            if (d.Id == "GFZJ01") throw new Problem("This is the Japanese F-Zero GX. The practice ROM needs the US version (GFZE01).");
            if (d.Id == "GFZP01") throw new Problem("This is the European F-Zero GX. The practice ROM needs the US version (GFZE01).");
            throw new Problem("This is another game (" + new string(d.Id.Select(c => c >= ' ' && c < 127 ? c : '?').ToArray()) + "). Choose the US version of F-Zero GX (GFZE01).");
        }
        if (d.Find(MODULE) != null) throw new Problem("This is already a practice ISO. Choose your original F-Zero GX ISO.");
        byte[] line = d.Read(LINE);
        if (Data.Sum(line) != Data.LineSum) throw new Problem("This F-Zero GX was changed by another mod. Choose your original ISO.");
        return line;
    }

    // The list of files with ours added at its end. The list keeps its place and length: it lies at the top of the game's memory, and cheat
    // codes write to fixed places in it. Room comes from names that are the end of another name.
    static byte[] List(Disc d, Disc.Entry line, int size, uint[] pos) {
        int n = d.E.Length; var latin = Encoding.GetEncoding(28591); var names = new string[n]; for (int i = 1; i < n; i++) names[i] = latin.GetString(d.E[i].Name);
        Comparison<string> order = (a, b) => string.CompareOrdinal(a, b);
        var have = names.Skip(1).Distinct().ToList(); have.Sort((a, b) => a.Length != b.Length ? a.Length - b.Length : order(a, b)); var all = new HashSet<string>(have); var host = new Dictionary<string, string>();
        foreach (string x in have) for (int k = 1; k < x.Length; k++) { string e = x.Substring(k); if (all.Contains(e) && !host.ContainsKey(e)) host[e] = x; }
        var can = host.Keys.ToList(); can.Sort((a, b) => a.Length != b.Length ? b.Length - a.Length : order(a, b)); var gone = new Dictionary<string, string>(); int need = Data.Files.Sum(f => 12 + f.Key.Length + 1);
        foreach (string x in can) { if (need <= 0) break; if (!gone.ContainsValue(x) && !gone.ContainsKey(host[x])) { gone[x] = host[x]; need -= x.Length + 1; } }
        if (need > 0) throw new Problem("There is no room left in this disc's list of files.");
        var pool = new MemoryStream(); var where = new Dictionary<string, int>();
        for (int i = 1; i < n; i++) if (!gone.ContainsKey(names[i]) && !where.ContainsKey(names[i])) { where[names[i]] = (int)pool.Length; byte[] b = latin.GetBytes(names[i]); pool.Write(b, 0, b.Length); pool.WriteByte(0); }
        foreach (var g in gone) where[g.Key] = where[g.Value] + g.Value.Length - g.Key.Length;
        int more = Data.Files.Length; var t = new byte[d.FstSize];
        for (int i = 0; i < more && 12 * (n + i + 1) <= t.Length; i++) { Disc.W(t, 12 * (n + i), (uint)pool.Length); Disc.W(t, 12 * (n + i) + 4, pos[i]); Disc.W(t, 12 * (n + i) + 8, (uint)Data.Files[i].Value.Length); byte[] m = Encoding.ASCII.GetBytes(Data.Files[i].Key); pool.Write(m, 0, m.Length); pool.WriteByte(0); }
        if (12 * (n + more) + pool.Length > t.Length) throw new Problem("There is no room left in this disc's list of files.");
        Array.Copy(d.Table, t, 12 * n); Disc.W(t, 8, (uint)(n + more));
        for (int i = 1; i < n; i++) { Disc.W(t, 12 * i, (d.E[i].Dir ? 1u << 24 : 0) | (uint)where[names[i]]); if (d.E[i] == line) Disc.W(t, 12 * i + 8, (uint)size); }
        pool.ToArray().CopyTo(t, 12 * (n + more)); return t;
    }
    // For each of our files the free place on the disc nearest to the race program.
    static uint[] Room(Disc d, Disc.Entry line, int size) {
        var used = d.E.Where(e => !e.Dir && e.Size > 0 && e != line).Select(e => new long[] { e.At, (long)e.At + e.Size }).ToList();
        byte[] h = d.At(0x420, 4); long dol = Disc.U(h, 0), last = 0; byte[] g = d.At(dol, 0x100); for (int i = 0; i < 18; i++) last = Math.Max(last, (long)Disc.U(g, 4 * i) + Disc.U(g, 0x90 + 4 * i));
        used.Add(new long[] { dol, dol + last }); used.Add(new long[] { line.At, (long)line.At + size }); used.Add(new long[] { 0, 0x2440 }); used.Add(new long[] { d.Fst, (long)d.Fst + d.FstSize }); used.Add(new long[] { d.F.Length, d.F.Length });
        return Data.Files.Select(f => {
        long need = f.Value.Length, best = -1, end = 0;
        foreach (var u in used.OrderBy(x => x[0]).ThenBy(x => x[1])) { long q = (end + 31) / 32 * 32; if (end > 0 && q + need <= u[0] && (best < 0 || Math.Abs(q - line.At) < Math.Abs(best - line.At))) best = q; end = Math.Max(end, u[1]); }
        if (best < 0) throw new Problem("There is no room left on this disc image."); used.Add(new long[] { best, best + need }); return (uint)best; }).ToArray();
    }
    public static bool IsPractice(string p) { try { using (var d = new Disc(p)) return d.Id == Data.Id && d.Find(MODULE) != null; } catch { return false; } }

    public static void Make(string iso, string target, Action<int, string> tell) {
        iso = Path.GetFullPath(iso); target = Path.GetFullPath(target); string part = target + ".part"; bool mine = false;
        if (string.Equals(iso, target, StringComparison.OrdinalIgnoreCase)) throw new Problem("The new ISO needs another name or folder than your original.");
        try {
            tell(0, "Checking your ISO...");
            using (var d = new Disc(iso)) {
                byte[] old = CheckDisc(d); Disc.Entry line = d.Find(LINE);
                tell(2, "Adding the practice program...");
                byte[] main = Unpack(Crypt(old)); foreach (var e in Data.Edits) e.Value.CopyTo(main, e.Key);
                if (Data.Sum(main) != Data.MainSum) throw new Problem("The race program did not come out right. Nothing was made.");
                byte[] race = Crypt(Pack(main)); if (Data.Sum(race) != Data.PackedSum || race.Length > line.Size) throw new Problem("The race program did not come out right. Nothing was made.");
                uint[] pos = Room(d, line, race.Length); byte[] list = List(d, line, race.Length, pos); Array.Resize(ref race, (int)line.Size);
                var drive = new DriveInfo(Path.GetPathRoot(target)); long free = long.MaxValue; try { free = drive.AvailableFreeSpace; } catch { }
                if (free < d.F.Length + (1 << 20)) throw new Problem("There is not enough free space: " + (d.F.Length >> 20) + " MB are needed on " + drive.Name);
                using (var o = new FileStream(part, FileMode.Create, FileAccess.ReadWrite, FileShare.None, 1 << 20)) {
                    mine = true; var b = new byte[1 << 22]; long at = 0; int r; d.F.Position = 0;
                    while ((r = d.F.Read(b, 0, b.Length)) > 0) { o.Write(b, 0, r); at += r; tell(5 + (int)(at * 90 / d.F.Length), "Writing the new ISO..."); }
                    if (at != d.F.Length) throw new Problem("Your ISO could not be read to its end.");
                    o.Position = d.Fst; o.Write(list, 0, list.Length); o.Position = line.At; o.Write(race, 0, race.Length); for (int i = 0; i < pos.Length; i++) { byte[] f = Data.Files[i].Value; o.Position = pos[i]; o.Write(f, 0, f.Length); } o.Flush(true);
                }
                tell(96, "Checking the new ISO...");
                using (var n = new Disc(part)) { // every file but the changed ones in the same place, the new ones readable
                    var was = d.E.Where(e => !e.Dir && e != line).Select(e => e.Path + "|" + e.At + "|" + e.Size); var now = n.E.Where(e => !e.Dir && e.Path != LINE && !Data.Files.Any(f => f.Key == e.Path)).Select(e => e.Path + "|" + e.At + "|" + e.Size);
                    if (n.F.Length != d.F.Length || !was.SequenceEqual(now) || Data.Sum(n.Read(LINE)) != Data.PackedSum || Data.Files.Any(f => Data.Sum(n.Read(f.Key)) != Data.Sum(f.Value))) throw new Problem("The new ISO did not pass its check. Please try again.");
                }
            }
            if (File.Exists(target)) File.Delete(target); File.Move(part, target); mine = false; tell(100, "Done");
        } finally { if (mine) try { File.Delete(part); } catch { } }
    }
}

// Looks for a newer patcher at every start, fetches it, checks it, takes its place and starts again.
static class Updater {
    public static string Me { get { return Application.ExecutablePath; } }
    static string Base { get { string t = Environment.GetEnvironmentVariable("GX_PATCHER_TEST"); return t != null && t.StartsWith("http://127.0.0.1:") ? t : Data.Update; } } // only this PC itself, for tests
    static byte[] Get(string url, int most) {
        ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; // TLS 1.2
        var q = (HttpWebRequest)WebRequest.Create(url); q.UserAgent = "GX-Practice-Patcher"; q.Timeout = q.ReadWriteTimeout = 15000; q.CachePolicy = new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
        using (var a = q.GetResponse()) using (var s = a.GetResponseStream()) { var m = new MemoryStream(); var b = new byte[65536]; int r; while ((r = s.Read(b, 0, b.Length)) > 0) { m.Write(b, 0, r); if (m.Length > most) throw new Problem("too long"); } return m.ToArray(); }
    }
    public static string Newer, Sum; // after Look: the newer version, or null
    public static void Look() {
        Newer = null; string v = null, sum = null;
        foreach (string l in Encoding.ASCII.GetString(Get(Base + "latest.txt", 65536)).Split('\n')) { string[] w = l.Trim().Split(' '); if (w.Length == 2 && w[0] == "version") v = w[1]; if (w.Length == 2 && w[0] == "sha256") sum = w[1].ToLowerInvariant(); }
        if (v == null || sum == null || sum.Length != 64) throw new Problem("no version");
        if (new Version(v) > new Version(Data.Version)) { Newer = v; Sum = sum; }
    }
    public static void Fetch() { // the running program cannot be overwritten, but it can be renamed
        byte[] b = Get(Base + "GX-Practice-Patcher.exe", 50 << 20); if (Data.Sum(b) != Sum) throw new Problem("The download was damaged.");
        string n = Me + ".new", o = Me + ".old"; File.WriteAllBytes(n, b); if (File.Exists(o)) File.Delete(o); File.Move(Me, o);
        try { File.Move(n, Me); } catch { File.Move(o, Me); throw; }
    }
    public static void Tidy() { // what the last update left: the program before it may take a moment to end
        for (int i = 0; i < 20 && File.Exists(Me + ".old"); i++) { try { File.Delete(Me + ".old"); } catch { Thread.Sleep(250); } }
    }
}

static class Settings { // the two paths and the version last made, so that an update is one click
    static string file = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "GX Practice Patcher", "settings.txt");
    public static string Iso = "", Target = "", Made = "";
    public static void Load() { try { string[] l = File.ReadAllLines(file); Iso = l[0]; Target = l[1]; Made = l[2]; } catch { } }
    public static void Save() { try { Directory.CreateDirectory(Path.GetDirectoryName(file)); File.WriteAllLines(file, new[] { Iso, Target, Made }); } catch { } }
}

class Bar : Control {
    int v; public int Value { get { return v; } set { v = value; Invalidate(); } }
    public Bar() { DoubleBuffered = true; SetStyle(ControlStyles.ResizeRedraw, true); TabStop = false; }
    protected override void OnPaint(PaintEventArgs e) {
        e.Graphics.Clear(Window.Panel); int w = Width * v / 100; if (w < 1) return;
        using (var b = new LinearGradientBrush(new Rectangle(0, 0, Width, Height), Color.FromArgb(20, 110, 255), Window.Cyan, 0f)) e.Graphics.FillRectangle(b, 0, 0, w, Height);
    }
}

class Key : Button { // Windows writes the words of a button that is switched off nearly black
    protected override void OnPaint(PaintEventArgs e) {
        base.OnPaint(e); if (Enabled) return; var r = ClientRectangle; r.Inflate(-2, -2); using (var b = new SolidBrush(BackColor)) e.Graphics.FillRectangle(b, r);
        TextRenderer.DrawText(e.Graphics, Text, Font, r, Window.Soft, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
    }
}

class Window : Form {
    public static readonly Color Back = Color.FromArgb(12, 16, 32), Panel = Color.FromArgb(28, 36, 64), Cyan = Color.FromArgb(110, 225, 255), Gold = Color.FromArgb(255, 214, 40), Soft = Color.FromArgb(168, 180, 208), Bad = Color.FromArgb(255, 128, 118);
    readonly Button drop = new Key(), make = new Key(), change = new Key(); readonly Label save = new Label(), say = new Label(), news = new Label(); readonly Bar bar = new Bar();
    string iso = "", target = ""; bool busy, asked /* the player chose the target in the dialog */, waiting /* an update that waits for the work to end */, done; int checks;

    public Window(string first) {
        Text = "GX Practice Patcher"; Icon = Icon.ExtractAssociatedIcon(Updater.Me); BackColor = Back; ForeColor = Color.White; Font = new Font("Segoe UI", 10f);
        AutoScaleDimensions = new SizeF(96, 96); AutoScaleMode = AutoScaleMode.Dpi; ClientSize = new Size(560, 410); FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen; AllowDrop = true;
        var title = new Label { Text = "GX PRACTICE ROM", Font = new Font("Segoe UI", 20f, FontStyle.Bold | FontStyle.Italic), ForeColor = Cyan, AutoSize = true, Location = new Point(18, 12) };
        var ver = new Label { Text = "v" + Data.Version, ForeColor = Gold, TextAlign = ContentAlignment.MiddleRight, Bounds = new Rectangle(440, 22, 98, 24) };
        Style(drop, Panel, Color.White); drop.Bounds = new Rectangle(22, 66, 516, 110); drop.FlatAppearance.BorderColor = Cyan; drop.FlatAppearance.BorderSize = 1; drop.Font = new Font("Segoe UI", 12f); drop.AutoEllipsis = true; drop.UseMnemonic = false; drop.Click += delegate { Choose(); };
        save.Bounds = new Rectangle(22, 190, 412, 40); save.ForeColor = Soft; save.AutoEllipsis = true; save.UseMnemonic = false;
        Style(change, Panel, Color.White); change.Text = "Save as..."; change.Bounds = new Rectangle(442, 190, 96, 32); change.Click += delegate { Where(); };
        Style(make, Gold, Color.Black); make.Bounds = new Rectangle(22, 240, 516, 50); make.Font = new Font("Segoe UI", 14f, FontStyle.Bold); make.Click += delegate { if (done) Show(target); else Go(); };
        bar.Bounds = new Rectangle(22, 302, 516, 8); say.Bounds = new Rectangle(22, 316, 516, 46); say.ForeColor = Soft; say.UseMnemonic = false; news.Bounds = new Rectangle(22, 374, 516, 24); news.ForeColor = Soft; news.Font = new Font("Segoe UI", 9f); news.UseMnemonic = false;
        Controls.AddRange(new Control[] { title, ver, drop, save, change, make, bar, say, news });
        DragEnter += (s, e) => { if (!busy && e.Data.GetDataPresent(DataFormats.FileDrop)) e.Effect = DragDropEffects.Copy; };
        DragDrop += (s, e) => { var f = e.Data.GetData(DataFormats.FileDrop) as string[]; if (!busy && f != null && f.Length > 0) Take(f[0]); };
        FormClosing += (s, e) => { if (busy && e.CloseReason == CloseReason.UserClosing) { e.Cancel = true; Tell("Please wait until the ISO is finished.", Gold); } };
        Settings.Load(); Refresh_(); Tell("Your ISO is only read, never changed.", Soft);
        Shown += delegate {
            if (first != null) Take(first); else if (File.Exists(Settings.Iso)) { target = Settings.Target; asked = target != ""; Take(Settings.Iso); }
            Work(Updater.Tidy, null); Look();
        };
    }
    static void Style(Button b, Color back, Color fore) { b.FlatStyle = FlatStyle.Flat; b.FlatAppearance.BorderSize = 0; b.BackColor = back; b.ForeColor = fore; b.Cursor = Cursors.Hand; }
    void Tell(string s, Color c) { say.Text = s; say.ForeColor = c; }
    void Refresh_() {
        drop.Text = iso == "" ? "Drop your F-Zero GX ISO here\nor click to choose it" : Path.GetFileName(iso) + "\n(click to choose another)"; drop.Enabled = change.Enabled = !busy; change.Visible = save.Visible = iso != "";
        save.Text = "New ISO:\n" + target; make.Enabled = !busy && iso != ""; make.BackColor = make.Enabled ? Gold : Panel;
        make.Text = busy ? "Working..." : done ? "Show it in its folder" : Older() ? "Update Practice ISO to v" + Data.Version : "Make Practice ISO";
    }
    bool Older() { return Settings.Made != "" && Settings.Made != Data.Version && target == Settings.Target && File.Exists(target); }
    void Work(Action what, Action<Exception> then) { // beside the window; `then` runs in the window again
        var t = new Thread(() => { Exception bad = null; try { what(); } catch (Exception e) { bad = e; } if (then != null) try { BeginInvoke(then, bad); } catch (InvalidOperationException) { } }); t.IsBackground = true; t.Start();
    }
    void Choose() { using (var d = new OpenFileDialog { Title = "Choose your original F-Zero GX ISO (US version)", Filter = "GameCube disc (*.iso;*.gcm)|*.iso;*.gcm|All files|*.*" }) if (d.ShowDialog(this) == DialogResult.OK) Take(d.FileName); }
    void Take(string p) {
        int my = ++checks; Tell("Checking your ISO...", Soft); bar.Value = 0; done = false; iso = ""; Refresh_();
        Work(() => Maker.Check(p), e => {
            if (my != checks || busy) return; if (e != null) { Tell(Words(e), Bad); return; }
            iso = p; if (!asked) target = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(p)), "F-Zero GX Practice.iso"); Refresh_();
            if (Older()) Tell("Your practice ISO is v" + Settings.Made + ". This patcher makes v" + Data.Version + ".", Gold); else Tell("This is the right ISO. It is only read, never changed.", Cyan);
        });
    }
    void Where() {
        using (var d = new SaveFileDialog { Title = "Where should the practice ISO go?", Filter = "GameCube disc (*.iso)|*.iso", FileName = Path.GetFileName(target), InitialDirectory = Path.GetDirectoryName(target), OverwritePrompt = false })
            if (d.ShowDialog(this) == DialogResult.OK) { target = d.FileName; asked = true; done = false; bar.Value = 0; Refresh_(); }
    }
    void Go() {
        if (File.Exists(target) && !string.Equals(Path.GetFullPath(target), Path.GetFullPath(iso), StringComparison.OrdinalIgnoreCase) && !Maker.IsPractice(target) && MessageBox.Show(this, "This file is there already and is not a practice ISO:\n\n" + target + "\n\nReplace it?", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
        busy = true; Refresh_(); int last = -1;
        Work(() => Maker.Make(iso, target, (n, s) => { if (n != last) { last = n; BeginInvoke((Action)(() => { bar.Value = n; Tell(s, Soft); })); } }), e => {
            busy = false; if (e != null) { bar.Value = 0; Tell(Words(e), Bad); } else { done = true; Settings.Iso = iso; Settings.Target = target; Settings.Made = Data.Version; Settings.Save(); Tell("Done! Open the new ISO in Dolphin, or copy it to your SD card. Keep it for yourself: it holds your game.", Cyan); }
            Refresh_(); if (waiting) { waiting = false; Install(); }
        });
    }
    static string Words(Exception e) {
        if (e is Problem) return e.Message; if (e is UnauthorizedAccessException) return "Windows does not allow writing there. Choose another folder with Save as.";
        if (e is IOException) return "The file could not be read or written. Is the game open in Dolphin? (" + e.Message + ")"; return "Something went wrong: " + e.Message;
    }
    void Show(string p) { try { Process.Start("explorer.exe", "/select,\"" + p + "\""); } catch { } }
    void Look() {
        news.Text = "Looking for updates...";
        Work(Updater.Look, e => { if (e != null) news.Text = "Could not look for updates. You can go on without."; else if (Updater.Newer == null) news.Text = "This is the newest version."; else if (busy) { waiting = true; news.Text = "v" + Updater.Newer + " is out. It is installed when your ISO is finished."; } else Install(); });
    }
    void Install() {
        busy = true; Refresh_(); news.ForeColor = Gold; news.Text = "Updating to v" + Updater.Newer + "...";
        Work(Updater.Fetch, e => {
            busy = false; Refresh_();
            if (e != null) { news.Text = "v" + Updater.Newer + " is out, but it could not be installed. Get it here: " + Data.Page; news.Cursor = Cursors.Hand; news.Click += delegate { try { Process.Start(Data.Page); } catch { } }; return; }
            if (iso != "") { Settings.Iso = iso; if (Settings.Target == "") Settings.Target = target; Settings.Save(); } // the new one goes on with the same ISO
            try { Process.Start(new ProcessStartInfo(Updater.Me) { UseShellExecute = false }); Close(); } catch { news.Text = "Updated. Close this window and open the patcher again."; }
        });
    }
}

static class Start {
    [STAThread]
    static int Main(string[] a) {
        Data.Load();
        if (a.Length == 3 && a[0] == "--make") { try { Maker.Make(a[1], a[2], (n, s) => { }); return 0; } catch (Exception e) { File.WriteAllText(a[2] + ".error.txt", e.Message); return 1; } } // without a window
        Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new Window(a.Length == 1 ? a[0] : null)); return 0;
    }
}
