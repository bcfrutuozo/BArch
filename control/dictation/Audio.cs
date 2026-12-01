using System.Media;
using NAudio.Wave;

namespace Dictation;

/// <summary>The microphone, open only while dictating: 16 kHz mono PCM, kept in memory.</summary>
sealed class Recorder : IDisposable
{
    readonly MemoryStream pcm = new();
    readonly object gate = new();
    WaveInEvent? wave;
    bool closed, spoke;
    long lastLoud = Environment.TickCount64;
    double floor = -1;

    public volatile float Level;                  // RMS of the last buffer
    public float Peak { get; private set; }
    public string? Failed { get; private set; }
    public string Device { get; private set; } = "";
    public double Seconds { get { lock (gate) return closed ? 0 : pcm.Length / 32000.0; } }
    public bool SilentFor(int ms) => spoke && Environment.TickCount64 - lastLoud >= ms;

    public void Start(string wanted)
    {
        var test = Environment.GetEnvironmentVariable("DICTATION_TEST_WAV");   // a 16 kHz mono wav instead of the microphone
        if (!string.IsNullOrEmpty(test))
        {
            using var r = new WaveFileReader(test);
            r.CopyTo(pcm);
            Peak = 9999;
            Device = "test";
            return;
        }
        int dev = -1;
        for (int i = 0; i < WaveInEvent.DeviceCount && wanted != ""; i++)
            if (WaveInEvent.GetCapabilities(i).ProductName.Contains(wanted, StringComparison.OrdinalIgnoreCase)) { dev = i; break; }
        if (WaveInEvent.DeviceCount == 0) throw new InvalidOperationException("no microphone");
        Device = dev < 0 ? "default" : WaveInEvent.GetCapabilities(dev).ProductName;
        wave = new WaveInEvent { DeviceNumber = dev, WaveFormat = new WaveFormat(16000, 16, 1), BufferMilliseconds = 40, NumberOfBuffers = 4 };
        wave.DataAvailable += (_, e) => Data(e.Buffer, e.BytesRecorded);
        wave.RecordingStopped += (_, e) => { if (e.Exception != null) Failed = e.Exception.Message; };
        wave.StartRecording();
    }

    void Data(byte[] b, int n)
    {
        lock (gate)
        {
            if (closed) return;
            pcm.Write(b, 0, n);
        }
        if (n < 2) return;
        double s = 0;
        for (int i = 0; i + 1 < n; i += 2) { double v = BitConverter.ToInt16(b, i); s += v * v; }
        float rms = (float)Math.Sqrt(s / (n / 2));
        Level = rms;
        if (rms > Peak) Peak = rms;
        floor = floor < 0 ? Math.Max(rms, 30) : rms < floor ? rms : floor * 0.998 + rms * 0.002;
        if (rms > Math.Max(Math.Min(floor * 4, 1500), 220)) { lastLoud = Environment.TickCount64; spoke = true; }
    }

    public byte[] Stop()
    {
        try { wave?.StopRecording(); } catch (Exception e) { Log.Write("stop: " + e.Message); }
        lock (gate) { closed = true; return pcm.ToArray(); }
    }

    public void Dispose()
    {
        lock (gate) closed = true;
        try { wave?.Dispose(); } catch (Exception e) { Log.Write("dispose: " + e.Message); }
        wave = null;
    }

    public static byte[] Wav(byte[] data)
    {
        var m = new MemoryStream();
        using var w = new BinaryWriter(m);
        w.Write("RIFF"u8); w.Write(36 + data.Length); w.Write("WAVEfmt "u8);
        w.Write(16); w.Write((short)1); w.Write((short)1); w.Write(16000); w.Write(32000); w.Write((short)2); w.Write((short)16);
        w.Write("data"u8); w.Write(data.Length); w.Write(data);
        w.Flush();
        return m.ToArray();
    }
}

/// <summary>The same chimes as barch-voice.</summary>
sealed class Chimes
{
    readonly SoundPlayer start = Tone((880, 70), (1320, 110)), ok = Tone((1320, 60)), fail = Tone((440, 90), (330, 140));
    public bool On = true;
    public void Start() { if (On) start.Play(); }
    public void Ok() { if (On) ok.Play(); }
    public void Fail() { if (On) fail.Play(); }

    static SoundPlayer Tone(params (int hz, int ms)[] notes)
    {
        var m = new MemoryStream();
        foreach (var (hz, ms) in notes)
        {
            int n = 16 * ms;
            for (int i = 0; i < n; i++)
            {
                double env = Math.Min(1, Math.Min(i, n - i) / 120.0);
                m.Write(BitConverter.GetBytes((short)(Math.Sin(2 * Math.PI * hz * i / 16000) * env * 5000)));
            }
        }
        var p = new SoundPlayer(new MemoryStream(Recorder.Wav(m.ToArray())));
        p.Load();
        return p;
    }
}
