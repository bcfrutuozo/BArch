using System.Diagnostics;
using System.Runtime.InteropServices;

namespace Dictation;

static unsafe class Native
{
    public const int VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12, VK_LWIN = 0x5B, VK_RWIN = 0x5C, VK_D = 0x44;
    public const nuint Marker = 0x44494354; // "DICT": events this program injects

    [StructLayout(LayoutKind.Sequential)]
    public struct KBDLLHOOKSTRUCT { public uint vk, scan, flags, time; public nuint extra; }
    [StructLayout(LayoutKind.Sequential)]
    public struct KEYBDINPUT { public ushort vk, scan; public uint flags, time; public nuint extra; }
    [StructLayout(LayoutKind.Explicit, Size = 40)]
    public struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
    [StructLayout(LayoutKind.Sequential)]
    public struct MSG { public nint hwnd; public uint message; public nint w, l; public uint time; public int x, y; public uint priv; }

    public delegate nint HookProc(int code, nint w, KBDLLHOOKSTRUCT* l);
    [DllImport("user32.dll", SetLastError = true)] public static extern nint SetWindowsHookExW(int id, HookProc proc, nint mod, uint thread);
    [DllImport("user32.dll")] public static extern nint CallNextHookEx(nint h, int code, nint w, KBDLLHOOKSTRUCT* l);
    [DllImport("user32.dll")] public static extern int GetMessageW(MSG* m, nint hwnd, uint min, uint max);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern nint GetModuleHandleW(string? name);
    [DllImport("user32.dll")] public static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll", SetLastError = true)] public static extern uint SendInput(uint n, INPUT* inputs, int size);
    [DllImport("user32.dll")] public static extern nint GetForegroundWindow();
    [DllImport("advapi32.dll")] public static extern int RegNotifyChangeKeyValue(Microsoft.Win32.SafeHandles.SafeRegistryHandle key, bool subtree, uint filter, Microsoft.Win32.SafeHandles.SafeWaitHandle ev, bool async);

    public static bool Down(int vk) => (GetAsyncKeyState(vk) & 0x8000) != 0;
    public static bool WinDown => Down(VK_LWIN) || Down(VK_RWIN);

    static INPUT Key(ushort vk, ushort scan, uint flags) =>
        new() { type = 1, ki = new KEYBDINPUT { vk = vk, scan = scan, flags = flags, extra = Marker } };

    /// <summary>An unassigned key while Win is held: without it, releasing Win would open the Start menu.</summary>
    public static void MaskWinKey()
    {
        var i = stackalloc INPUT[2];
        i[0] = Key(0xE8, 0, 0);
        i[1] = Key(0xE8, 0, 2);
        SendInput(2, i, sizeof(INPUT));
    }

    /// <summary>Types the text in the focused window, as Unicode (independent of the keyboard layout).</summary>
    public static bool TypeText(string text)
    {
        const int chunk = 8;                    // small bursts: some apps drop characters otherwise
        var buf = stackalloc INPUT[chunk * 2];
        for (int p = 0; p < text.Length; p += chunk)
        {
            int n = Math.Min(chunk, text.Length - p);
            for (int k = 0; k < n; k++)
            {
                buf[k * 2] = Key(0, text[p + k], 4);
                buf[k * 2 + 1] = Key(0, text[p + k], 4 | 2);
            }
            if (SendInput((uint)(n * 2), buf, sizeof(INPUT)) != n * 2) return false;
            Thread.Sleep(8);
        }
        return true;
    }

    // -- child processes die with this one
    [StructLayout(LayoutKind.Sequential)]
    struct JOBLIMIT
    {
        public long a, b; public uint LimitFlags; public nuint c, d; public uint e; public nuint f; public uint g, h;
        public ulong i1, i2, i3, i4, i5, i6; public nuint m1, m2, m3, m4;
    }
    [DllImport("kernel32.dll")] static extern nint CreateJobObjectW(nint a, nint name);
    [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(nint job, int cls, JOBLIMIT* info, int size);
    [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(nint job, nint proc);
    static nint job;

    public static void KillWithParent(Process p)
    {
        if (job == 0)
        {
            job = CreateJobObjectW(0, 0);
            var l = new JOBLIMIT { LimitFlags = 0x2000 };
            if (!SetInformationJobObject(job, 9, &l, sizeof(JOBLIMIT))) Log.Write("job object: limit failed");
        }
        if (!AssignProcessToJobObject(job, p.Handle)) Log.Write("job object: assign failed");
    }
}

/// <summary>Win+D / Win+Shift+D. Explorer owns Win+D, so RegisterHotKey cannot have it: a low-level
/// hook takes the key first, on its own thread (a slow hook is removed by Windows).</summary>
sealed unsafe class Hotkey
{
    public event Action? Toggle, Cancel;
    Native.HookProc? proc;
    bool held;
    long lastDown;

    public void Start()
    {
        var t = new Thread(() =>
        {
            proc = Hook;
            if (Native.SetWindowsHookExW(13, proc, Native.GetModuleHandleW(null), 0) == 0)
                Log.Write("keyboard hook failed: " + Marshal.GetLastWin32Error());
            Native.MSG m;
            while (Native.GetMessageW(&m, 0, 0, 0) > 0) { }
        }) { IsBackground = true, Priority = ThreadPriority.Highest, Name = "hotkey" };
        t.Start();
    }

    nint Hook(int code, nint w, Native.KBDLLHOOKSTRUCT* k)
    {
        if (code == 0 && k->vk == Native.VK_D && k->extra != Native.Marker)
        {
            bool up = (k->flags & 0x80) != 0;
            if (up)
            {
                if (held) { held = false; return 1; }
            }
            else
            {
                long now = Environment.TickCount64;
                bool repeat = held && now - lastDown < 1200;   // a lost key-up must not jam the hotkey
                if (Native.WinDown && !Native.Down(Native.VK_CONTROL) && !Native.Down(Native.VK_MENU))
                {
                    lastDown = now;
                    if (!repeat)
                    {
                        held = true;
                        Native.MaskWinKey();
                        if (Native.Down(Native.VK_SHIFT)) Cancel?.Invoke(); else Toggle?.Invoke();
                    }
                    return 1;
                }
                if (repeat) { lastDown = now; return 1; }      // Win released first, D still repeating
                held = false;
            }
        }
        return Native.CallNextHookEx(0, code, w, k);
    }
}
