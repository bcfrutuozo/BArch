using System.Text.Json;
using System.Text.Json.Serialization;

namespace Dictation;

/// <summary>Settings, in %LOCALAPPDATA%\Dictation\config.json (read at startup).</summary>
sealed class Config
{
    [JsonPropertyName("language")] public string Language { get; set; } = "pt";         // whisper code, or "auto"
    [JsonPropertyName("microphone")] public string Microphone { get; set; } = "fifine"; // part of the device name; "" = Windows default
    [JsonPropertyName("output")] public string Output { get; set; } = "both";           // type | clipboard | both
    [JsonPropertyName("prompt")] public string Prompt { get; set; } = "";               // names and jargon whisper should spell your way
    [JsonPropertyName("end_ms")] public int EndMs { get; set; } = 0;                    // 0 = only Win+D ends it; BArch uses 2500
    [JsonPropertyName("max_s")] public int MaxSeconds { get; set; } = 1800;             // a forgotten recording ends here
    [JsonPropertyName("sounds")] public bool Sounds { get; set; } = true;
    [JsonPropertyName("model")] public string Model { get; set; } = "ggml-large-v3-turbo-q5_0.bin";

    public static readonly string Dir = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Dictation");
    static readonly string ConfigFile = Path.Combine(Dir, "config.json");
    static readonly JsonSerializerOptions Opts = new() { WriteIndented = true };

    public static Config Load()
    {
        Config c = new();
        try
        {
            if (File.Exists(ConfigFile)) c = JsonSerializer.Deserialize<Config>(File.ReadAllText(ConfigFile)) ?? c;
            else c.Save();
        }
        catch (Exception e) { Log.Write("config.json unreadable, using defaults: " + e.Message); }
        return c;
    }

    public void Save()
    {
        Directory.CreateDirectory(Dir);
        File.WriteAllText(ConfigFile, JsonSerializer.Serialize(this, Opts));
    }
}

/// <summary>Timings and errors only: what is dictated is never written to disk.</summary>
static class Log
{
    static readonly object Gate = new();

    public static void Write(string s)
    {
        try
        {
            lock (Gate)
            {
                Directory.CreateDirectory(Config.Dir);
                var p = Path.Combine(Config.Dir, "dictation.log");
                if (File.Exists(p) && new FileInfo(p).Length > 1_000_000) File.Delete(p);
                File.AppendAllText(p, $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} {s}{Environment.NewLine}");
            }
        }
        catch { }
    }
}
