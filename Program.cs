using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: System.Reflection.AssemblyTitle("远眺")]
[assembly: System.Reflection.AssemblyDescription("远眺 · 护眼休息提醒")]
[assembly: System.Reflection.AssemblyVersion("1.1.0.0")]

static class Program
{
    [STAThread]
    static void Main(string[] args)
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        bool first;
        using (var mutex = new System.Threading.Mutex(true, @"Local\Yuantiao.EyeBreak.1", out first))
        {
            if (!first)
            {
                MessageBox.Show("远眺已在运行。点击任务栏通知区域的绿色眼睛图标，可查看倒计时或暂停提醒。", "远眺");
                return;
            }
            using (var app = new Reminder())
            {
                if (args.Length == 0) app.NotifyStarted();
                Application.Run(app);
            }
        }
    }
}

sealed class Reminder : ApplicationContext
{
    internal const int Work = 20 * 60, Rest = 20, LongRest = 5 * 60, Later = 5 * 60, Pause = 30 * 60;
    const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    const string RunName = "Yuantiao.EyeBreak";
    readonly Stopwatch clock = Stopwatch.StartNew();
    readonly Timer timer = new Timer();
    readonly Control dispatcher = new Control();
    internal readonly ContextMenuStrip menu = new ContextMenuStrip();
    readonly NotifyIcon tray = new NotifyIcon();
    readonly Icon icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
    readonly ToolStripMenuItem status = new ToolStripMenuItem { Enabled = false };
    readonly ToolStripMenuItem pause = new ToolStripMenuItem();
    readonly ToolStripMenuItem startup = new ToolStripMenuItem("登录时自动启动");
    internal readonly List<BreakWindow> windows = new List<BreakWindow>();
    readonly int workSeconds, restSeconds, longRestSeconds;
    int shortBreaks;
    internal bool IsLong { get { return shortBreaks == 2; } }
    int Duration { get { return IsLong ? longRestSeconds : restSeconds; } }
    string BreakName { get { return IsLong ? "长休息" : "短休息"; } }
    long due;
    bool paused, locked, sleeping, exiting;

    internal Reminder(int workSeconds = Work, int restSeconds = Rest, int longRestSeconds = LongRest)
    {
        this.workSeconds = workSeconds;
        this.restSeconds = restSeconds;
        this.longRestSeconds = longRestSeconds;
        dispatcher.CreateControl();
        SystemEvents.SessionSwitch += SessionChanged;
        SystemEvents.PowerModeChanged += PowerChanged;
        SystemEvents.DisplaySettingsChanged += ScreenChanged;
        timer.Tick += Tick;

        menu.Items.Add(status);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("立即休息", null, delegate { BeginRest(); });
        pause.Click += delegate { Schedule(paused ? workSeconds : Pause, !paused); };
        menu.Items.Add(pause);
        startup.Click += ToggleStartup;
        menu.Items.Add(startup);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("退出远眺", null, delegate { ExitThread(); });
        menu.Opening += delegate {
            UpdateMenu();
            if (timer.Enabled && windows.Count == 0) timer.Interval = 1000;
            startup.Checked = IsStartupEnabled();
        };
        tray.Icon = icon;
        tray.ContextMenuStrip = menu;
        tray.MouseClick += delegate(object sender, MouseEventArgs e) {
            if (e.Button == MouseButtons.Left) menu.Show(Cursor.Position);
        };
        Schedule(workSeconds);
        tray.Visible = true;
    }

    internal void NotifyStarted()
    {
        tray.ShowBalloonTip(3000, "远眺已开始计时", "每 20 分钟提醒一次，前两次远眺 20 秒，第三次离屏休息 5 分钟。", ToolTipIcon.None);
    }

    void UpdateMenu()
    {
        string label = windows.Count > 0 ? BreakName + "还剩 " : (paused ? "恢复计时还需 " : "距离" + BreakName + "还有 ");
        status.Text = label + TimeSpan.FromSeconds(Remaining).ToString(@"mm\:ss");
        pause.Text = paused ? "恢复计时" : "暂停 30 分钟";
    }

    int RemainingMs { get { return (int)Math.Max(0, due - clock.ElapsedMilliseconds); } }
    internal int Remaining { get { return (RemainingMs + 999) / 1000; } }

    // Use a deadline so delayed window messages never accumulate as clock drift.
    internal void Schedule(int seconds, bool pauseTimer = false)
    {
        timer.Stop();
        foreach (var window in windows) window.Dispose();
        windows.Clear();
        paused = pauseTimer;
        if (paused) shortBreaks = 0;
        due = clock.ElapsedMilliseconds + seconds * 1000L;
        tray.Text = "远眺 · " + (paused ? "恢复计时 " : BreakName + " ") + DateTime.Now.AddSeconds(seconds).ToString("HH:mm") + " · 点击查看";
        if (menu.Visible) UpdateMenu();
        timer.Interval = menu.Visible ? 1000 : seconds * 1000;
        if (!locked && !sleeping) timer.Start();
    }

    internal void BeginRest()
    {
        if (locked || sleeping || windows.Count != 0) return;
        menu.Close();
        paused = false;
        timer.Stop();
        ShowScreens(Duration);
        due = clock.ElapsedMilliseconds + Duration * 1000L;
        // The long arc moves 15 times more slowly, so it needs fewer repaints.
        timer.Interval = IsLong ? 80 : 30;
        timer.Start();
    }

    void ShowScreens(int seconds)
    {
        BreakWindow active = null;
        foreach (var screen in Screen.AllScreens)
        {
            var view = new BreakWindow(screen.Bounds, seconds, Duration, IsLong,
                FinishRest, delegate { Schedule(Later); });
            windows.Add(view);
            view.Show();
            if (screen.Bounds.Contains(Cursor.Position)) active = view;
        }
        if (active != null) active.Activate();
    }

    // A skipped break counts as this slot. Snoozing keeps the same slot.
    void FinishRest()
    {
        shortBreaks = IsLong ? 0 : shortBreaks + 1;
        Schedule(workSeconds);
    }

    void Tick(object sender, EventArgs e)
    {
        int leftMs = RemainingMs;
        if (menu.Visible) UpdateMenu();
        if (windows.Count > 0)
        {
            if (leftMs == 0) FinishRest();
            else foreach (var window in windows) window.SetRemaining(leftMs);
        }
        else if (leftMs > 0) timer.Interval = menu.Visible ? Math.Min(1000, leftMs) : leftMs;
        else if (paused) Schedule(workSeconds);
        else BeginRest();
    }

    void SessionChanged(object sender, SessionSwitchEventArgs e)
    {
        if (e.Reason != SessionSwitchReason.SessionLock && e.Reason != SessionSwitchReason.SessionUnlock) return;
        Post(delegate { locked = e.Reason == SessionSwitchReason.SessionLock; ResetAfterAway(); });
    }

    void PowerChanged(object sender, PowerModeChangedEventArgs e)
    {
        if (e.Mode == PowerModes.StatusChange) return;
        Post(delegate { sleeping = e.Mode == PowerModes.Suspend; ResetAfterAway(); });
    }

    void ResetAfterAway()
    {
        shortBreaks = 0;
        if (paused && Remaining > 0) Schedule(Remaining, true);
        else Schedule(workSeconds);
    }

    void ScreenChanged(object sender, EventArgs e)
    {
        Post(delegate {
            if (windows.Count == 0) return;
            foreach (var window in windows) window.Dispose();
            windows.Clear();
            ShowScreens(Remaining);
        });
    }

    void Post(MethodInvoker action)
    {
        if (exiting) return;
        try { dispatcher.BeginInvoke(new MethodInvoker(delegate { if (!exiting) action(); })); }
        catch (InvalidOperationException) { } // Window handle destroyed during shutdown.
    }

    static string StartupCommand { get { return "\"" + Application.ExecutablePath + "\" /startup"; } }

    static bool IsStartupEnabled()
    {
        try { return (string)Registry.GetValue(@"HKEY_CURRENT_USER\" + RunKey, RunName, null) == StartupCommand; }
        catch (Exception) { return false; }
    }

    void ToggleStartup(object sender, EventArgs e)
    {
        try
        {
            using (var key = Registry.CurrentUser.CreateSubKey(RunKey))
            {
                if (IsStartupEnabled()) key.DeleteValue(RunName, false);
                else key.SetValue(RunName, StartupCommand);
            }
        }
        catch (Exception ex) { MessageBox.Show("无法更改自动启动设置。\n" + ex.Message, "远眺"); }
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing && !exiting)
        {
            exiting = true;
            SystemEvents.SessionSwitch -= SessionChanged;
            SystemEvents.PowerModeChanged -= PowerChanged;
            SystemEvents.DisplaySettingsChanged -= ScreenChanged;
            timer.Dispose();
            foreach (var window in windows) window.Dispose();
            tray.Visible = false;
            tray.Dispose();
            menu.Dispose();
            icon.Dispose();
            dispatcher.Dispose();
        }
        base.Dispose(disposing);
    }
}
