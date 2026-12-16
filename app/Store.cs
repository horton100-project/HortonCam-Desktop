// Horton Cam Desktop – a párosított telefonok és a beállítások tárolása (JSON, %LOCALAPPDATA%)
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace HortonCam.Desktop;

public sealed class PhoneView
{
    public int Mode { get; set; } = -1; // -1 = automatikus, 0/90/180/270
    public bool FlipH { get; set; }
    public bool FlipV { get; set; }
    public string Camera { get; set; } = "";
    public bool Light { get; set; }
    public int LightLevel { get; set; }

    public PhoneView Clone() => (PhoneView)MemberwiseClone();
}

public sealed class Phone
{
    public int Slot { get; set; }
    public string Fingerprint { get; set; } = ""; // 64 hex
    public string Name { get; set; } = "";        // a telefon neve
    public string CameraName { get; set; } = "";  // a Windows-kamera neve
    public bool Fill { get; set; }
    public PhoneView View { get; set; } = new();
}

public sealed class Settings
{
    public int Version { get; set; } = 1;
    public List<Phone> Phones { get; set; } = new();
    /// <summary>Elrendezés (fluent, cards, compact, classic); null = még nem választott (első indításkor kérdezzük).</summary>
    public string? Layout { get; set; }
    /// <summary>Téma: System, Dark, Light.</summary>
    public string Theme { get; set; } = "System";
    /// <summary>Frissítéskeresés: első indításkor megkérdezzük; engedély után naponta legfeljebb egyszer.</summary>
    public bool UpdateCheckAsked { get; set; }
    public bool UpdateCheck { get; set; }
    public DateTime? LastUpdateCheck { get; set; }
}

[JsonSerializable(typeof(Settings))]
[JsonSourceGenerationOptions(WriteIndented = true)]
internal partial class SettingsJson : JsonSerializerContext { }

public static class Store
{
    public static string Dir { get; } =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Horton Cam Desktop");
    private static string FilePath => Path.Combine(Dir, "telefonok.json");

    public static Settings Load()
    {
        try
        {
            if (File.Exists(FilePath))
            {
                var s = JsonSerializer.Deserialize(File.ReadAllText(FilePath), SettingsJson.Default.Settings);
                if (s != null)
                    return Sanitize(s);
            }
        }
        catch (Exception e)
        {
            Log.Write($"A beállítások nem olvashatók, alapértékkel indulok: {e.Message}");
        }
        return new Settings();
    }

    /// <summary>Csak érvényes, egyedi helyű és ujjlenyomatú telefonok maradnak.</summary>
    private static Settings Sanitize(Settings s)
    {
        var ok = new List<Phone>();
        foreach (var p in s.Phones ?? new())
        {
            if (p == null || p.Slot < 0 || p.Slot >= Native.MaxSlots)
                continue;
            if (!Regex.IsMatch(p.Fingerprint ?? "", "^[0-9a-f]{64}$"))
                continue;
            if (ok.Any(o => o.Slot == p.Slot || o.Fingerprint == p.Fingerprint))
                continue;
            p.Name = Clip(p.Name, 63);
            p.CameraName = CleanCameraName(p.CameraName);
            if (p.CameraName.Length == 0)
                p.CameraName = DefaultCameraName(p.Name);
            p.View ??= new PhoneView();
            if (p.View.Mode is not (-1 or 0 or 90 or 180 or 270))
                p.View.Mode = -1;
            if (!Regex.IsMatch(p.View.Camera ?? "", "^[0-9]{0,15}$"))
                p.View.Camera = "";
            p.View.LightLevel = Math.Clamp(p.View.LightLevel, 0, 100);
            ok.Add(p);
        }
        s.Phones = ok;
        if (s.Layout != null && !Views.MainLayout.Ids.Contains(s.Layout))
            s.Layout = null;
        if (!UI.AppTheme.Modes.Contains(s.Theme ?? ""))
            s.Theme = "System";
        return s;
    }

    public static void Save(Settings s)
    {
        try
        {
            Directory.CreateDirectory(Dir);
            var tmp = FilePath + ".tmp";
            File.WriteAllText(tmp, JsonSerializer.Serialize(s, SettingsJson.Default.Settings));
            File.Move(tmp, FilePath, true); // csere: félbeszakadáskor sem sérül a régi
        }
        catch (Exception e)
        {
            Log.Write($"A beállítások mentése sikertelen: {e.Message}");
        }
    }

    public static string DefaultCameraName(string phone) => CleanCameraName("Horton Cam - " + phone);

    /// <summary>Kameranév: vezérlőkarakter nélkül, legfeljebb 60 karakter.</summary>
    public static string CleanCameraName(string? s)
    {
        s = new string((s ?? "").Where(c => !char.IsControl(c)).ToArray()).Trim();
        return Clip(s, 60);
    }

    private static string Clip(string? s, int max) => (s ?? "").Length <= max ? (s ?? "") : (s ?? "")[..max];
}

/// <summary>Egyszerű napló a beállítások mappájában (a párosító titkot sosem írjuk bele).</summary>
public static class Log
{
    private static readonly object Lock = new();
    private static string FilePath => Path.Combine(Store.Dir, "naplo.txt");

    public static void Write(string msg)
    {
        try
        {
            lock (Lock)
            {
                Directory.CreateDirectory(Store.Dir);
                var fi = new FileInfo(FilePath);
                if (fi.Exists && fi.Length > 2 * 1024 * 1024)
                    File.Move(FilePath, FilePath + ".old", true);
                File.AppendAllText(FilePath, $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} {msg}{Environment.NewLine}");
            }
        }
        catch (Exception) { }
    }
}
