using System.Diagnostics;
using Microsoft.Win32;

namespace Dictation;

static class Program
{
    [STAThread]
    static void Main()
    {
        using var mutex = new Mutex(true, @"Local\Dictation-win-d", out bool first);
        if (!first) return;
        ApplicationConfiguration.Initialize();
        Application.Run(new App());
    }
}

sealed class App : ApplicationContext
{
    enum State { Idle, Recording, Transcribing }

    static readonly Color Red = Color.FromArgb(239, 68, 68), Amber = Color.FromArgb(245, 158, 11),
        Green = Color.FromArgb(34, 197, 94), Gray = Color.FromArgb(113, 113, 122), Ink = Color.FromArgb(30, 30, 30);
    static readonly (string code, string name)[] Languages = [("pt", "Portuguese"), ("en", "English"), ("es", "Spanish"), ("auto", "Automatic")];
    const string TaskName = "Dictation";           // at logon, elevated: created by install.ps1

    readonly Config cfg = Config.Load();
    readonly Whisper whisper;
    readonly Chimes chimes = new();
    readonly Overlay overlay = new();
    readonly Hotkey hotkey = new();
    readonly NotifyIcon tray;
    readonly Dictionary<string, Icon> icons = [];
    readonly System.Windows.Forms.Timer tick = new() { Interval = 60 }, hide = new();
    State state = State.Idle;
    Recorder? rec;
    bool locked, dropped;
    volatile bool light;                           // the taskbar's theme, not the apps'
    string icon = "idle";

    public App()
    {
        whisper = new Whisper(cfg);
        chimes.On = cfg.Sounds;
        _ = overlay.Handle;                        // BeginInvoke needs it
        tray = new NotifyIcon { ContextMenuStrip = Menu() };
        light = LightTaskbar();
        SetIcon("idle");
        tray.Visible = true;
        new Thread(WatchTheme) { IsBackground = true, Name = "theme" }.Start();
        tick.Tick += (_, _) => Tick();
        hide.Tick += (_, _) => { hide.Stop(); overlay.Hide(); };
        hotkey.Toggle += () => overlay.BeginInvoke(Toggle);
        hotkey.Cancel += () => overlay.BeginInvoke(Cancel);
        hotkey.Start();
        SystemEvents.SessionSwitch += (_, e) => overlay.BeginInvoke(() =>
        {
            if (e.Reason == SessionSwitchReason.SessionLock) { locked = true; Cancel(); }
            else if (e.Reason == SessionSwitchReason.SessionUnlock) locked = false;
        });
        Log.Write("started");
        overlay.BeginInvoke(async () =>            // on the UI context, once the message loop runs
        {
            try { await whisper.WarmUp(); Log.Write("warm"); }
            catch (Exception e) { Log.Write("warm-up failed: " + e.Message); Error(e.Message); }
        });
    }

    ContextMenuStrip Menu()
    {
        var m = new ContextMenuStrip();
        m.Items.Add("Win+D: start / stop    Win+Shift+D: cancel").Enabled = false;
        m.Items.Add(new ToolStripSeparator());
        var lang = new ToolStripMenuItem("Language");
        foreach (var (code, name) in Languages)
            lang.DropDownItems.Add(new ToolStripMenuItem(name, null, (_, _) => { cfg.Language = code; cfg.Save(); }) { Tag = code });
        m.Items.Add(lang);
        var auto = new ToolStripMenuItem("Start with Windows", null, (_, _) =>
        {
            if (StartsAtLogon() is not bool on) Error("Run install.ps1 first");
            else if (Schtasks("/Change", "/TN", TaskName, on ? "/DISABLE" : "/ENABLE") == null) Error("Could not change the startup task");
        });
        m.Items.Add(auto);
        m.Items.Add("Open settings folder", null, (_, _) => Process.Start(new ProcessStartInfo(Config.Dir) { UseShellExecute = true }));
        m.Items.Add("Restart (reload config.json)", null, (_, _) =>
        {
            Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"), $"/c ping -n 3 127.0.0.1 >nul & start \"\" \"{Environment.ProcessPath}\"") { CreateNoWindow = true, UseShellExecute = false, WorkingDirectory = Environment.SystemDirectory });
            Quit();
        });
        m.Items.Add("Quit", null, (_, _) => Quit());
        m.Opening += (_, _) =>
        {
            foreach (ToolStripMenuItem i in lang.DropDownItems) i.Checked = (string)i.Tag! == cfg.Language;
            auto.Checked = StartsAtLogon() == true;
        };
        return m;
    }

    // null = there is no task
    static bool? StartsAtLogon()
    {
        var xml = Schtasks("/Query", "/TN", TaskName, "/XML");
        if (xml == null) return null;
        int s = xml.IndexOf("<Settings>", StringComparison.Ordinal);   // triggers have an <Enabled> too
        return s < 0 || !xml[s..].Contains("<Enabled>false</Enabled>");
    }

    // the output, or null when it failed
    static string? Schtasks(params string[] args)
    {
        try
        {
            var si = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "schtasks.exe")) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true };
            foreach (var a in args) si.ArgumentList.Add(a);
            using var p = Process.Start(si)!;
            var o = p.StandardOutput.ReadToEnd();
            p.WaitForExit();
            return p.ExitCode == 0 ? o : null;
        }
        catch (Exception e) { Log.Write("schtasks: " + e.Message); return null; }
    }

    void Quit()
    {
        rec?.Dispose();
        whisper.Stop();
        tray.Visible = false;
        ExitThread();
    }

    const string ThemeKey = @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize";

    static bool LightTaskbar()
    {
        using var k = Registry.CurrentUser.OpenSubKey(ThemeKey);
        return k?.GetValue("SystemUsesLightTheme") is 1;
    }

    // the registry, not WM_SETTINGCHANGE: the broadcast may not reach an elevated window (UIPI)
    void WatchTheme()
    {
        try
        {
            using var k = Registry.CurrentUser.OpenSubKey(ThemeKey);
            if (k == null) return;
            using var changed = new AutoResetEvent(false);
            while (Native.RegNotifyChangeKeyValue(k.Handle, false, 4 /* values */, changed.SafeWaitHandle, true) == 0)
            {
                bool now = LightTaskbar();         // after arming, so no change is missed
                if (now != light)
                {
                    light = now;
                    overlay.BeginInvoke(() => SetIcon(icon));
                }
                changed.WaitOne();
            }
        }
        catch (Exception e) { Log.Write("theme: " + e.Message); }
    }

    void SetIcon(string s)
    {
        icon = s;
        var idle = light ? Ink : Color.White;
        var key = s == "idle" ? s + idle.Name : s;
        if (!icons.TryGetValue(key, out var ic))
        {
            using var bmp = new Bitmap(32, 32);
            using (var g = Graphics.FromImage(bmp))
            {
                g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                var c = s == "rec" ? Red : s == "busy" ? Amber : idle;
                using var b = new SolidBrush(c);
                using var p = new Pen(c, 3);
                g.FillRectangle(b, 11, 6, 10, 10);
                g.FillEllipse(b, 11, 1, 10, 10);
                g.FillEllipse(b, 11, 11, 10, 10);
                g.DrawArc(p, 6, 6, 20, 20, 10, 160);
                g.DrawLine(p, 16, 26, 16, 30);
                g.DrawLine(p, 10, 30, 22, 30);
            }
            icons[key] = ic = Icon.FromHandle(bmp.GetHicon());
        }
        tray.Icon = ic;
        tray.Text = s == "rec" ? "Dictation: recording" : s == "busy" ? "Dictation: transcribing" : "Dictation (Win+D)";
    }

    void Flash(string s, Color c, int ms)
    {
        overlay.Display(s, c);
        hide.Stop();
        hide.Interval = ms;
        hide.Start();
    }

    void Error(string s) { chimes.Fail(); Flash(s, Gray, 2500); }

    void Toggle()
    {
        if (state == State.Recording) { Finish(); return; }
        if (state != State.Idle || locked) return;
        try
        {
            rec = new Recorder();
            rec.Start(cfg.Microphone);
        }
        catch (Exception e)
        {
            Log.Write("microphone: " + e.Message);
            rec?.Dispose();
            rec = null;
            Error("Microphone unavailable");
            return;
        }
        state = State.Recording;
        hide.Stop();
        overlay.Hide();                            // reposition on the monitor of the focused window
        chimes.Start();
        SetIcon("rec");
        overlay.Display("Recording  0:00", Red);
        tick.Start();
        Log.Write("recording: " + rec.Device);
    }

    void Tick()
    {
        if (rec == null || state != State.Recording) return;
        var s = (int)rec.Seconds;
        overlay.Display($"Recording  {s / 60}:{s % 60:00}", Red, Math.Clamp((float)Math.Log10(1 + rec.Level / 100) / 1.5f, 0, 1));
        if (rec.Failed != null || s >= cfg.MaxSeconds || (cfg.EndMs > 0 && rec.SilentFor(cfg.EndMs))) Finish();
    }

    void Cancel()
    {
        if (state == State.Recording)
        {
            tick.Stop();
            rec!.Dispose();
            rec = null;
            state = State.Idle;
            SetIcon("idle");
            Error("Canceled");
        }
        else if (state == State.Transcribing) dropped = true;
    }

    async void Finish()
    {
        state = State.Transcribing;
        dropped = false;
        tick.Stop();
        SetIcon("busy");
        overlay.Display("Transcribing…", Amber);
        try
        {
            var r = rec!;
            rec = null;
            byte[] pcm;
            try
            {
                await Task.Delay(150);             // the end of the last word is still in the driver's buffer
                pcm = r.Stop();
                if (r.Failed != null) Log.Write("recording failed: " + r.Failed);
            }
            finally { r.Dispose(); }
            double secs = pcm.Length / 32000.0;
            if (dropped) { Error("Canceled"); return; }
            if (secs < 0.4) { Error("Nothing heard"); return; }
            if (r.Peak < 5) { Log.Write("only silence"); Error("Microphone muted?"); return; }
            var sw = Stopwatch.StartNew();
            var text = await whisper.Transcribe(pcm, cfg.Language);
            Log.Write($"{secs:F1}s of audio, {text.Length} chars in {sw.Elapsed.TotalSeconds:F2}s");
            if (dropped || locked) { Error("Canceled"); return; }
            if (Whisper.Nothing(text)) { Error("Nothing heard"); return; }
            if (cfg.Output != "type") Copy(text);
            bool typed = cfg.Output != "clipboard" && await Type(text);
            if (!typed && cfg.Output == "type") Copy(text);
            chimes.Ok();
            Flash(typed ? "Done" : "Copied (Ctrl+V)", Green, typed ? 900 : 2500);
        }
        catch (Exception e) { Log.Write("failed: " + e); Error("Transcription failed"); }
        finally { state = State.Idle; SetIcon("idle"); }
    }

    static async Task<bool> Type(string text)
    {
        for (int i = 0; i < 60; i++)               // a held modifier would turn the text into shortcuts
        {
            if (!Native.WinDown && !Native.Down(Native.VK_SHIFT) && !Native.Down(Native.VK_CONTROL) && !Native.Down(Native.VK_MENU))
                return await Task.Run(() => Native.TypeText(text));
            await Task.Delay(50);
        }
        return false;
    }

    static void Copy(string text)
    {
        try { Clipboard.SetDataObject(text, true, 10, 50); }
        catch (Exception e) { Log.Write("clipboard: " + e.Message); }
    }
}
