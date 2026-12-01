using System.Diagnostics;
using System.Globalization;
using System.Net;
using System.Net.Http.Headers;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Dictation;

/// <summary>whisper-server (CUDA), kept warm. Local only: a free port of 127.0.0.1 and a random
/// path, so that a page open in the browser cannot find it.</summary>
sealed class Whisper(Config cfg)
{
    static readonly HttpClient Http = new(new SocketsHttpHandler { UseProxy = false }) { Timeout = Timeout.InfiniteTimeSpan };
    readonly SemaphoreSlim gate = new(1, 1);
    Process? server;
    string url = "";

    public async Task WarmUp() => await Transcribe(new byte[32000], "pt");   // compiles the GPU kernels

    async Task Ensure()
    {
        if (server is { HasExited: false }) return;
        var exe = Path.Combine(AppContext.BaseDirectory, "whisper", "whisper-server.exe");   // runs elevated: only from the protected folder
        var model = Path.Combine(Config.Dir, "models", cfg.Model);
        if (!File.Exists(exe)) throw new FileNotFoundException("whisper-server.exe not found", exe);
        if (!File.Exists(model)) throw new FileNotFoundException("Model not found", model);
        var l = new TcpListener(IPAddress.Loopback, 0);
        l.Start();
        int port = ((IPEndPoint)l.LocalEndpoint).Port;
        l.Stop();
        var path = "/" + Guid.NewGuid().ToString("N");
        var si = new ProcessStartInfo(exe) { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.GetDirectoryName(exe)! };
        foreach (var a in new[] { "-m", model, "-l", "pt", "--host", "127.0.0.1", "--port", port.ToString(), "-t", "4", "--no-timestamps", "--request-path", path })
            si.ArgumentList.Add(a);
        var sw = Stopwatch.StartNew();
        server = Process.Start(si)!;
        Native.KillWithParent(server);
        while (true)
        {
            if (server.HasExited) throw new InvalidOperationException($"whisper-server exited (code {server.ExitCode})");
            if (sw.Elapsed.TotalSeconds > 120) { server.Kill(); throw new TimeoutException("whisper-server did not answer"); }
            try { using var c = new TcpClient(); await c.ConnectAsync(IPAddress.Loopback, port); break; }
            catch (SocketException) { await Task.Delay(100); }
        }
        url = $"http://127.0.0.1:{port}{path}/inference";
        Log.Write($"whisper-server ready in {sw.Elapsed.TotalSeconds:F1}s ({cfg.Model})");
    }

    public async Task<string> Transcribe(byte[] pcm, string lang)
    {
        await gate.WaitAsync();
        try
        {
            await Ensure();
            using var form = new MultipartFormDataContent();
            var wav = new ByteArrayContent(Recorder.Wav(pcm));
            wav.Headers.ContentType = new MediaTypeHeaderValue("audio/wav");
            form.Add(wav, "\"file\"", "\"a.wav\"");
            foreach (var (k, v) in new[] { ("temperature", "0.0"), ("response_format", "json"), ("language", lang), ("prompt", cfg.Prompt), ("suppress_nst", "true") })
                form.Add(new ByteArrayContent(Encoding.UTF8.GetBytes(v)), $"\"{k}\"");
            using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(Math.Max(120, pcm.Length / 32000.0 * 2)));
            using var r = await Http.PostAsync(url, form, cts.Token);
            r.EnsureSuccessStatusCode();
            using var d = JsonDocument.Parse(await r.Content.ReadAsByteArrayAsync(cts.Token));
            if (!d.RootElement.TryGetProperty("text", out var t)) throw new InvalidOperationException("unexpected answer from whisper-server");
            return string.Join(' ', (t.GetString() ?? "").Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries));
        }
        finally { gate.Release(); }
    }

    public void Stop() { try { if (server is { HasExited: false }) server.Kill(); } catch { } }

    // what whisper writes when there is no speech (same list as barch-voice)
    static readonly HashSet<string> Hallucinations = [
        "obrigado", "obrigada", "tchau", "e ai", "legendas pela comunidade amara org", "amara org",
        "legendas", "inscreva-se", "inscreva se no canal", "ate a proxima", "ate mais",
        "thank you", "thanks", "thanks for watching", "thank you for watching", "bye", "you"];

    public static bool Nothing(string text)
    {
        var sb = new StringBuilder();
        foreach (var c in text.ToLowerInvariant().Normalize(NormalizationForm.FormD))
            if (CharUnicodeInfo.GetUnicodeCategory(c) != UnicodeCategory.NonSpacingMark) sb.Append(c);
        var n = Regex.Replace(sb.ToString(), @"[^\p{L}\p{Nd}%+\-]+", " ").Trim();
        return n == "" || Hallucinations.Contains(n);
    }
}
