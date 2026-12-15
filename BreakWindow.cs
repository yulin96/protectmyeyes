using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Windows.Forms;

sealed class BreakWindow : Form
{
    readonly Action skip;
    readonly int duration;
    readonly bool longBreak;
    readonly float scale;
    readonly Bitmap scene;
    readonly Rectangle dial;
    int remainingMs;
    internal int Seconds { get { return (remainingMs + 999) / 1000; } }
    internal readonly Button LaterButton, SkipButton;

    internal BreakWindow(Rectangle bounds, int seconds, int duration, bool longBreak, Action skip, Action later)
    {
        this.skip = skip;
        this.duration = duration;
        this.longBreak = longBreak;
        remainingMs = seconds * 1000;
        Text = longBreak ? "远眺 · 长休息" : "远眺 · 短休息";
        AutoScaleMode = AutoScaleMode.None;
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.Manual;
        ShowInTaskbar = false;
        TopMost = true;
        DoubleBuffered = true;
        BackColor = Color.FromArgb(11, 39, 43);
        Bounds = bounds;
        int w = bounds.Width, h = bounds.Height;
        scale = Math.Min(w / 620f, h / 820f);
        int middle = w / 2, y = (int)(h * .43f);
        dial = Box(middle, y - 75 * scale, 142, 142);
        scene = new Bitmap(w, h);
        using (var g = Graphics.FromImage(scene))
        {
            Landscape.Paint(g, w, h);
            g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            using (var logo = Icon.ExtractAssociatedIcon(Application.ExecutablePath))
                g.DrawIcon(logo, Box(45 * scale, 44 * scale, 28, 28));
            LabelAt(g, "远眺", 89 * scale, 43 * scale, 18, Color.FromArgb(208, 237, 225), FontStyle.Bold);
            LabelAt(g, longBreak ? "起来走走吧" : "看看远方", middle, y + 55 * scale, 44, Color.FromArgb(243, 250, 239), FontStyle.Bold);
            LabelAt(g, longBreak ? "离开屏幕，放下手机，看看远处" : "望向 6 米以外的物体，轻轻眨眨眼",
                middle, y + 112 * scale, 20, Color.FromArgb(218, 238, 228));
        }
        float bottom = h - 74 * scale;
        LaterButton = new RestButton("5 分钟后提醒", Box(middle - 88 * scale, bottom, 162, 44), scale, scene, later);
        SkipButton = new RestButton("跳过本次  Esc", Box(middle + 88 * scale, bottom, 162, 44), scale, scene, skip);
        Controls.AddRange(new Control[] { LaterButton, SkipButton });
    }

    Rectangle Box(float x, float y, int width, int height)
    {
        return Rectangle.Round(new RectangleF(x - width * scale / 2, y - height * scale / 2, width * scale, height * scale));
    }

    void LabelAt(Graphics g, string text, float x, float y, float size, Color color, FontStyle style = FontStyle.Regular)
    {
        using (var font = new Font("Microsoft YaHei UI", size * scale, style, GraphicsUnit.Pixel))
        using (var brush = new SolidBrush(color))
        using (var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
            g.DrawString(text, font, brush, x, y, format);
    }

    internal void SetRemaining(int milliseconds)
    {
        remainingMs = milliseconds;
        Invalidate(dial);
    }

    protected override void OnPaintBackground(PaintEventArgs e)
    {
        if (scene != null) e.Graphics.DrawImage(scene, e.ClipRectangle, e.ClipRectangle, GraphicsUnit.Pixel);
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        var ring = RectangleF.Inflate(dial, -5 * scale, -5 * scale);
        using (var track = new Pen(Color.FromArgb(52, 189, 233, 212), 3 * scale))
        using (var progress = new Pen(Color.FromArgb(161, 235, 201), 3 * scale))
        {
            progress.StartCap = progress.EndCap = LineCap.Round;
            g.DrawEllipse(track, ring);
            float sweep = 360f * remainingMs / (duration * 1000);
            if (sweep > 0) g.DrawArc(progress, ring, -90, sweep);
        }
        float x = ring.Left + ring.Width / 2, y = ring.Top + ring.Height / 2;
        string time = longBreak ? TimeSpan.FromSeconds(Seconds).ToString(@"m\:ss") : Seconds.ToString();
        LabelAt(g, time, x, y - 10 * scale, longBreak ? 40 : 52, Color.FromArgb(236, 251, 240));
        LabelAt(g, longBreak ? "长休息" : "秒", x, y + 30 * scale, 15, Color.FromArgb(189, 222, 208));
    }

    protected override bool ProcessCmdKey(ref Message msg, Keys key)
    {
        if (key == Keys.Escape || key == (Keys.Alt | Keys.F4)) { skip(); return true; }
        return base.ProcessCmdKey(ref msg, key);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing && scene != null) scene.Dispose();
        base.Dispose(disposing);
    }

    sealed class RestButton : Button
    {
        readonly Bitmap scene;
        bool hover;
        public RestButton(string caption, Rectangle bounds, float scale, Bitmap scene, Action clicked)
        {
            this.scene = scene;
            Text = caption;
            Bounds = bounds;
            Cursor = Cursors.Hand;
            Font = new Font("Microsoft YaHei UI", 15 * scale, GraphicsUnit.Pixel);
            FlatStyle = FlatStyle.Flat;
            FlatAppearance.BorderSize = 0;
            SetStyle(ControlStyles.Opaque | ControlStyles.OptimizedDoubleBuffer, true);
            Click += delegate { clicked(); };
        }

        protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            // WinForms paints each button into its own rectangular buffer.
            g.DrawImage(scene, ClientRectangle, Bounds, GraphicsUnit.Pixel);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            bool highlight = hover || (Focused && ShowFocusCues);
            int d = Height - 3;
            using (var shape = new GraphicsPath())
            using (var fill = new SolidBrush(highlight ? Color.FromArgb(197, 236, 215) : Color.FromArgb(216, 13, 44, 46)))
            using (var line = new Pen(Color.FromArgb(115, 188, 224, 209)))
            {
                shape.AddArc(1, 1, d, d, 90, 180);
                shape.AddArc(Width - d - 2, 1, d, d, -90, 180);
                shape.CloseFigure();
                g.FillPath(fill, shape);
                g.DrawPath(line, shape);
            }
            TextRenderer.DrawText(g, Text, Font, ClientRectangle, highlight ? Color.FromArgb(13, 47, 44) : Color.FromArgb(214, 235, 226),
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
        }
    }
}
