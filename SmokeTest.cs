using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Reflection;
using System.Windows.Forms;

static class SmokeTest
{
    static void Require(bool ok, string name)
    {
        if (!ok) throw new Exception(name);
        Console.WriteLine("PASS " + name);
    }

    static void CheckCorners(BreakWindow form, Button button, string state)
    {
        var scene = (Bitmap)typeof(BreakWindow).GetField("scene", BindingFlags.NonPublic | BindingFlags.Instance).GetValue(form);
        using (var image = new Bitmap(button.Width, button.Height))
        {
            button.DrawToBitmap(image, button.ClientRectangle);
            foreach (int x in new[] { 1, button.Width - 2 })
            foreach (int y in new[] { 1, button.Height - 2 })
            {
                var actual = image.GetPixel(x, y);
                var expected = scene.GetPixel(button.Left + x, button.Top + y);
                if (actual != expected)
                    throw new Exception(state + " button corner " + actual + " should be " + expected);
            }
        }
        Require(true, state + " button corners match scene");
    }

    static void CheckDrawing()
    {
        using (var form = new BreakWindow(new Rectangle(0, 0, 1280, 720), 12, 20, false, delegate {}, delegate {}))
        {
            form.TopMost = false;
            form.Opacity = 0;
            form.Show();
            var button = form.SkipButton;
            CheckCorners(form, button, "normal");
            button.GetType().GetMethod("OnMouseEnter", BindingFlags.NonPublic | BindingFlags.Instance)
                .Invoke(button, new object[] { EventArgs.Empty });
            CheckCorners(form, button, "hover");
            form.LaterButton.Focus();
            CheckCorners(form, form.LaterButton, "focus");

            // Between integer ticks only the arc should get shorter.
            int previous = int.MaxValue;
            using (var image = new Bitmap(form.Width, form.Height))
            {
                foreach (int ms in new[] { 12000, 11700, 11400, 11100 })
                {
                    form.SetRemaining(ms);
                    form.DrawToBitmap(image, form.ClientRectangle);
                    int pixels = 0;
                    for (int y = 175; y < 315; y++)
                    for (int x = 570; x < 710; x++)
                        if (image.GetPixel(x, y).G > 180) pixels++;
                    Require(form.Seconds == 12 && pixels > 0 && pixels < previous,
                        "12s dial shrinks at " + ms + "ms, bright pixels " + pixels);
                    previous = pixels;
                }
            }
        }
    }

    static void Preview(int w, int h, string name, bool longBreak = false)
    {
        using (var form = new BreakWindow(new Rectangle(0, 0, w, h), longBreak ? 300 : 14,
            longBreak ? Reminder.LongRest : Reminder.Rest, longBreak, delegate {}, delegate {}))
        using (var image = new Bitmap(w, h))
        {
            form.Opacity = 0;
            form.TopMost = false;
            form.Show();
            form.ClientSize = image.Size;
            form.DrawToBitmap(image, new Rectangle(0, 0, w, h));
            image.Save(name, ImageFormat.Png);
        }
    }

    [STAThread]
    static int Main(string[] args)
    {
        Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        CheckDrawing();
        if (args.Length > 0)
        {
            Preview(1440, 900, "preview.png");
            Preview(1440, 900, "long-break.png", true);
            Preview(540, 960, "portrait.png", true);
            Preview(1280, 540, "wide.png");
            return 0;
        }
        using (var app = new Reminder())
        {
            Require(app.Remaining == 1200 && Reminder.Rest == 20 && Reminder.LongRest == 300 && !app.IsLong,
                "default 20 minutes, 20 seconds and 5 minutes");
            app.menu.Items[3].PerformClick();
            Require(app.Remaining == 1800, "pause from tray");
            app.menu.Items[3].PerformClick();
            Require(app.Remaining == 1200, "resume from tray");
        }
        using (var app = new Reminder(1, 2, 1))
        using (var check = new Timer { Interval = 80 })
        {
            var watch = System.Diagnostics.Stopwatch.StartNew();
            int phase = 0;
            int frames = 0;
            check.Tick += delegate {
                if (watch.ElapsedMilliseconds > 16000) throw new Exception("Test timeout");
                if (phase == 0 && app.windows.Count > 0)
                {
                    Require(app.windows.Count == Screen.AllScreens.Length, "screen count " + app.windows.Count);
                    foreach (var window in app.windows)
                        Require(window.Visible && window.TopMost && window.Bounds == Screen.FromControl(window).Bounds,
                            "topmost full screen " + window.Bounds);
                    Require(!app.IsLong && app.windows[0].Seconds == 2, "first short break");
                    app.windows[0].Invalidated += delegate { frames++; };
                    phase++;
                }
                else if (phase == 1 && app.windows[0].Seconds == 1)
                {
                    Require(frames > 5, "subsecond dial updates: " + frames);
                    phase++;
                }
                else if (phase == 2 && app.windows.Count == 0)
                {
                    Require(watch.ElapsedMilliseconds >= 2900 && app.Remaining == 1, "auto-dismiss and restart");
                    phase++;
                }
                else if (phase == 3 && app.windows.Count > 0)
                {
                    Require(!app.IsLong && app.windows[0].Seconds == 2, "second short break");
                    app.windows[0].LaterButton.PerformClick();
                    Require(!app.IsLong && app.windows.Count == 0 && app.Remaining == 300, "short snooze");
                    app.menu.Items[2].PerformClick();
                    Require(app.windows.Count > 0, "rest now from tray");
                    typeof(BreakWindow).GetMethod("ProcessCmdKey", BindingFlags.Instance | BindingFlags.NonPublic)
                        .Invoke(app.windows[0], new object[] { new Message(), Keys.Escape });
                    Require(app.IsLong && app.windows.Count == 0 && app.Remaining == 1, "Escape advances to long break");
                    phase++;
                }
                else if (phase == 4 && app.windows.Count > 0)
                {
                    Require(app.IsLong && app.windows[0].Seconds == 1 && app.windows[0].Text.Contains("长休息"), "third break is long");
                    app.windows[0].LaterButton.PerformClick();
                    Require(app.IsLong && app.windows.Count == 0 && app.Remaining == 300, "long snooze keeps long break");
                    app.BeginRest();
                    Require(app.IsLong && app.windows[0].Seconds == 1, "long break restarts");
                    phase++;
                }
                else if (phase == 5 && app.windows.Count == 0)
                {
                    Require(!app.IsLong && app.Remaining == 1, "long break auto-dismiss resets cycle");
                    phase++;
                }
                else if (phase == 6 && app.windows.Count > 0)
                {
                    Require(!app.IsLong && app.windows[0].Seconds == 2, "next cycle starts short");
                    app.windows[0].SkipButton.PerformClick();
                    Require(!app.IsLong && app.windows.Count == 0 && app.Remaining == 1, "second slot still short");
                    app.Schedule(1, true);
                    watch.Restart();
                    phase++;
                }
                else if (phase == 7 && watch.ElapsedMilliseconds > 1300)
                {
                    Require(app.windows.Count == 0 && app.Remaining == 1, "pause then resume timer");
                    phase++;
                    app.menu.Items[app.menu.Items.Count - 1].PerformClick();
                }
            };
            check.Start();
            Application.Run(app);
            Require(phase == 8, "exit");
        }
        return 0;
    }
}
