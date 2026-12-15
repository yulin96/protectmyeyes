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

    static void Preview(int w, int h, string name)
    {
        using (var form = new BreakWindow(new Rectangle(0, 0, w, h), 14, 20, delegate {}, delegate {}))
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
        if (args.Length > 0)
        {
            Preview(1440, 900, "preview.png");
            Preview(540, 960, "portrait.png");
            Preview(1280, 540, "wide.png");
            return 0;
        }
        using (var app = new Reminder())
        {
            Require(app.Remaining == 1200 && Reminder.Rest == 20, "default work and rest intervals");
            app.menu.Items[3].PerformClick();
            Require(app.Remaining == 1800, "pause from tray");
            app.menu.Items[3].PerformClick();
            Require(app.Remaining == 1200, "resume from tray");
        }
        using (var app = new Reminder(1, 2))
        using (var check = new Timer { Interval = 80 })
        {
            var watch = System.Diagnostics.Stopwatch.StartNew();
            int phase = 0;
            check.Tick += delegate {
                if (watch.ElapsedMilliseconds > 9000) throw new Exception("Test timeout");
                if (phase == 0 && app.windows.Count > 0)
                {
                    Require(app.windows.Count == Screen.AllScreens.Length, "screen count " + app.windows.Count);
                    foreach (var window in app.windows)
                        Require(window.Visible && window.TopMost && window.Bounds == Screen.FromControl(window).Bounds,
                            "topmost full screen " + window.Bounds);
                    Require(app.windows[0].Seconds == 2, "timed start");
                    phase++;
                }
                else if (phase == 1 && app.windows[0].Seconds == 1)
                {
                    Require(true, "countdown");
                    phase++;
                }
                else if (phase == 2 && app.windows.Count == 0)
                {
                    Require(watch.ElapsedMilliseconds >= 2900 && app.Remaining == 1, "auto-dismiss and restart");
                    phase++;
                }
                else if (phase == 3 && app.windows.Count > 0)
                {
                    app.windows[0].LaterButton.PerformClick();
                    Require(app.windows.Count == 0 && app.Remaining == 300, "second break and snooze");
                    app.menu.Items[2].PerformClick();
                    Require(app.windows.Count > 0, "rest now from tray");
                    typeof(BreakWindow).GetMethod("ProcessCmdKey", BindingFlags.Instance | BindingFlags.NonPublic)
                        .Invoke(app.windows[0], new object[] { new Message(), Keys.Escape });
                    Require(app.windows.Count == 0 && app.Remaining == 1, "Escape");
                    app.BeginRest();
                    app.windows[0].SkipButton.PerformClick();
                    Require(app.windows.Count == 0 && app.Remaining == 1, "skip button");
                    app.Schedule(1, true);
                    watch.Restart();
                    phase++;
                }
                else if (phase == 4 && watch.ElapsedMilliseconds > 1300)
                {
                    Require(app.windows.Count == 0 && app.Remaining == 1, "pause then resume timer");
                    phase++;
                    app.menu.Items[app.menu.Items.Count - 1].PerformClick();
                }
            };
            check.Start();
            Application.Run(app);
            Require(phase == 5, "exit");
        }
        return 0;
    }
}
