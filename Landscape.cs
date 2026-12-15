using System;
using System.Drawing;
using System.Drawing.Drawing2D;

// Draw once per break, at the monitor's native resolution.
static class Landscape
{
    static Color Ink(int rgb) { return Color.FromArgb(255, Color.FromArgb(rgb)); }

    public static void Paint(Graphics g, int w, int h)
    {
        var random = new Random(71);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        float unit = Math.Min(w, h) / 900f;
        int shore = (int)(h * .741);
        using (var sky = new LinearGradientBrush(new Rectangle(0, 0, w, shore + 1), Ink(0x081F2C), Ink(0x59857C), 90f))
        {
            sky.InterpolationColors = new ColorBlend {
                Colors = new[] { Ink(0x071F2B), Ink(0x133945), Ink(0x285754), Ink(0x79A390) },
                Positions = new[] { 0f, .52f, .83f, 1f }
            };
            g.FillRectangle(sky, 0, 0, w, shore + 1);
        }
        for (int i = 0; i < 160; i++)
        {
            float x = (float)random.NextDouble(), y = (float)random.NextDouble() * .59f;
            if (Math.Abs(x - .5f) < .16f && y > .11f) continue;
            float size = (float)(random.NextDouble() * 1.9 + .45) * unit;
            using (var dot = new SolidBrush(Color.FromArgb(random.Next(40, 154), 226, 248, 215)))
                g.FillEllipse(dot, x * w, y * h, size, size);
        }

        float moonX = w * .202f, moonY = h * .359f;
        float radius = 36 * unit;
        using (var path = new GraphicsPath())
        {
            path.AddEllipse(moonX - radius * 7, moonY - radius * 7, radius * 14, radius * 14);
            using (var glow = new PathGradientBrush(path))
            {
                glow.CenterColor = Color.FromArgb(80, 255, 233, 164);
                glow.SurroundColors = new[] { Color.Transparent };
                glow.Blend = new Blend { Factors = new[] { 0f, .13f, .48f, 1f }, Positions = new[] { 0f, .52f, .8f, 1f } };
                g.FillPath(glow, path);
            }
        }
        using (var moon = new SolidBrush(Ink(0xF8EBC0)))
            g.FillEllipse(moon, moonX - radius, moonY - radius, radius * 2, radius * 2);
        using (var bird = new Pen(Ink(0x0B2D33), 1.7f * unit))
        {
            for (int i = 0; i < 3; i++)
            {
                float x = w * .75f + i * unit * 27, y = h * .42f + (i == 1 ? -16 : i * 3) * unit;
                float s = unit * (i == 1 ? 10 : 7);
                g.DrawBezier(bird, x - s, y - s * .55f, x - s / 2, y - s * .55f, x - 2, y, x, y + 2);
                g.DrawBezier(bird, x, y + 2, x + 1, y - 2, x + s / 2, y - s * .7f, x + s, y - s * .8f);
            }
        }

        Ridge(g, random, w, h, 0x416E68, .56f, .52f, .60f, .57f, .67f, .69f, .68f, .61f, .49f, .55f, .45f);
        Ridge(g, random, w, h, 0x305C59, .49f, .57f, .59f, .65f, .68f, .72f, .69f, .65f, .58f, .52f, .57f);
        Ridge(g, random, w, h, 0x1F4749, .56f, .62f, .67f, .69f, .73f, .75f, .71f, .67f, .64f, .57f, .50f);
        Ridge(g, random, w, h, 0x12383C, .59f, .66f, .69f, .73f, .75f, .76f, .75f, .71f, .69f, .64f, .61f);

        using (var lake = new LinearGradientBrush(new Rectangle(0, shore, w, h - shore + 1), Ink(0x48766D), Ink(0x071F25), 90f))
            g.FillRectangle(lake, 0, shore, w, h - shore + 1);
        for (int i = 0; i < 420; i++)
        {
            float t = (float)random.NextDouble(), y = shore + t * (h - shore);
            bool light = i < 130;
            float x = light ? moonX + ((float)random.NextDouble() - .5f) * (80 + t * 150) * unit : random.Next(w);
            using (var pen = new Pen(Color.FromArgb(random.Next(12, light ? 97 : 45), light ? Ink(0xFFF2BE) : Ink(0x97CBB3)), unit))
                g.DrawLine(pen, x, y, x + random.Next(3, 44) * unit, y);
        }
        for (int side = 0; side < 2; side++)
        {
            if (side == 1) { g.TranslateTransform(w, 0); g.ScaleTransform(-1, 1); }
            using (var trees = new SolidBrush(Ink(0x0B2C31)))
            {
                float end = w * (side == 0 ? .33f : .42f);
                g.FillPolygon(trees, new[] { new PointF(0, h * .676f), new PointF(end, h * .761f), new PointF(0, h * .781f) });
                for (int i = 0; i < 240; i++)
                {
                    float t = (float)random.NextDouble();
                    Pine(g, trees, end * t, h * (.688f + .074f * t), (.99f - t) * random.Next(18, 79) * unit);
                }
            }
            using (var near = new SolidBrush(Ink(0x061D23)))
            {
                g.FillClosedCurve(near, new[] { new PointF(-w * .05f, h * .78f), new PointF(w * .16f, h * .88f),
                    new PointF(w * .39f, h * 1.02f), new PointF(0, h * 1.09f) });
                for (int i = 0; i < 52; i++)
                {
                    float t = (float)random.NextDouble();
                    Pine(g, near, w * .27f * t, h * (.85f + .136f * t), (1 - t) * random.Next(45, 195) * unit);
                }
                Pine(g, near, .058f * w, .87f * h, (side == 0 ? 232 : 298) * unit);
            }
            g.ResetTransform();
        }
    }

    static void Ridge(Graphics g, Random random, int w, int h, int color, params float[] heights)
    {
        var points = new PointF[803];
        double noise = 0;
        for (int i = 0; i <= 800; i++)
        {
            float x = i / 800f * (heights.Length - 1);
            int k = Math.Min((int)x, heights.Length - 2);
            noise = noise * .94 + (random.NextDouble() - .5) * .008;
            float y = heights[k] + (x - k) * (heights[k + 1] - heights[k]) + (float)noise;
            points[i] = new PointF(w * i / 800f, h * y);
        }
        points[801] = new PointF(w, h);
        points[802] = new PointF(0, h);
        using (var fill = new SolidBrush(Ink(color))) g.FillPolygon(fill, points);
    }

    static void Pine(Graphics g, Brush brush, float x, float y, float size)
    {
        if (size < 2) return;
        g.FillRectangle(brush, x - .012f * size, y - .87f * size, .024f * size, size * .88f);
        for (int i = 0; i < 7; i++)
        {
            float top = y - size * (1 - .103f * i);
            float r = size * (.04f + .017f * i), bottom = top + size * (.23f + .012f * i);
            g.FillPolygon(brush, new[] { new PointF(x, top), new PointF(x - .56f * r, bottom - .066f * size),
                new PointF(x - r, bottom), new PointF(x, bottom - .022f * size), new PointF(x + r, bottom),
                new PointF(x + .56f * r, bottom - .06f * size) });
        }
    }
}
