using System.Drawing.Drawing2D;

namespace Dictation;

/// <summary>The pill at the bottom of the screen. Never takes the focus nor the mouse.</summary>
sealed class Overlay : Form
{
    string text = "";
    Color color = Color.Red;
    float level;

    public Overlay()
    {
        FormBorderStyle = FormBorderStyle.None;
        ShowInTaskbar = false;
        TopMost = true;
        DoubleBuffered = true;
        StartPosition = FormStartPosition.Manual;
        BackColor = Color.FromArgb(24, 24, 27);
        Opacity = 0.94;
        Font = new Font("Segoe UI", 11);
    }

    protected override bool ShowWithoutActivation => true;

    protected override CreateParams CreateParams
    {
        get
        {
            var p = base.CreateParams;
            p.ExStyle |= 0x08000000 | 0x20 | 0x80 | 0x80000 | 0x8; // NOACTIVATE TRANSPARENT TOOLWINDOW LAYERED TOPMOST
            return p;
        }
    }

    public void Display(string s, Color c, float lvl = 0)
    {
        if (!Visible)
        {
            var fg = Native.GetForegroundWindow();
            var area = (fg != 0 ? Screen.FromHandle(fg) : Screen.PrimaryScreen!).WorkingArea;
            Location = new Point(area.X + area.Width / 2, area.Bottom - 100);   // moves it to that monitor's DPI
            float k = DeviceDpi / 96f;
            Size = new Size((int)(250 * k), (int)(44 * k));
            Location = new Point(area.X + (area.Width - Width) / 2, area.Bottom - Height - (int)(28 * k));
            using var path = new GraphicsPath();
            path.AddArc(0, 0, Height, Height, 90, 180);
            path.AddArc(Width - Height, 0, Height, Height, 270, 180);
            path.CloseFigure();
            Region = new Region(path);
        }
        text = s;
        color = c;
        level = lvl;
        if (!Visible) Show();
        Invalidate();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        float k = DeviceDpi / 96f;
        float r = (6 + 7 * level) * k, cx = 24 * k, cy = Height / 2f;
        using var b = new SolidBrush(color);
        g.FillEllipse(b, cx - r, cy - r, 2 * r, 2 * r);
        TextRenderer.DrawText(g, text, Font, new Rectangle((int)(46 * k), 0, Width - (int)(56 * k), Height), Color.White,
            TextFormatFlags.VerticalCenter | TextFormatFlags.Left | TextFormatFlags.EndEllipsis);
    }
}
