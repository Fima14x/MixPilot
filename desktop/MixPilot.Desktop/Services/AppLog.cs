using System.IO;
using System.Text;

namespace MixPilot.Desktop.Services;

/// <summary>
/// Best-effort application diagnostics. Logs are local and never include the pairing code.
/// </summary>
public static class AppLog
{
    private const long MaxLogBytes = 5 * 1024 * 1024;
    private static readonly object Gate = new();

    public static string LogDirectory =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "MixPilot", "logs");

    public static void Info(string context, string message) => Write("INFO", context, message);

    public static void Error(string context, Exception exception) =>
        Write("ERROR", context, exception.ToString());

    public static void Error(string context, string message) => Write("ERROR", context, message);

    private static void Write(string level, string context, string message)
    {
        try
        {
            lock (Gate)
            {
                Directory.CreateDirectory(LogDirectory);
                var path = Path.Combine(LogDirectory, $"mixpilot-{DateTime.UtcNow:yyyyMMdd}.log");
                if (File.Exists(path) && new FileInfo(path).Length >= MaxLogBytes)
                    File.Move(path, path + ".1", true);

                var line = $"[{DateTimeOffset.UtcNow:O}] [{level}] [{context}] {message}{Environment.NewLine}";
                File.AppendAllText(path, line, new UTF8Encoding(false));
            }
        }
        catch
        {
            // Diagnostics must never take down the mixer.
        }
    }
}
