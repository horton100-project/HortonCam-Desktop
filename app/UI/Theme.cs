// Horton Cam Desktop – világos / sötét téma (vagy a Windows szerint) és a Horton-kiemelőszín
// A Horton SSH témakezelése alapján. SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Linq;
using Avalonia;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.Themes.Fluent;

namespace HortonCam.Desktop.UI;

public static class AppTheme
{
    public static readonly string[] Modes = { "System", "Dark", "Light" };

    public static string Current { get; private set; } = "System";

    /// <summary>A felületi szálon jelez, ha a tényleges téma változhatott.</summary>
    public static event Action? Changed;

    public static bool IsDark => Application.Current?.ActualThemeVariant == ThemeVariant.Dark;

    /// <summary>Fluent téma a Horton acélkékjével (világosban sötétebb, sötétben világosabb árnyalat).</summary>
    public static FluentTheme Create()
    {
        var t = new FluentTheme();
        t.Palettes[ThemeVariant.Light] = new ColorPaletteResources { Accent = Color.Parse("#3F6680") };
        t.Palettes[ThemeVariant.Dark] = new ColorPaletteResources { Accent = Color.Parse("#6A93AB") };
        return t;
    }

    public static void Watch(Application app) =>
        app.ActualThemeVariantChanged += (_, _) => Changed?.Invoke();

    public static void Apply(string? mode)
    {
        if (mode == null || !Modes.Contains(mode))
            mode = "System";
        Current = mode;
        Application.Current!.RequestedThemeVariant = mode switch
        {
            "Dark" => ThemeVariant.Dark,
            "Light" => ThemeVariant.Light,
            _ => ThemeVariant.Default,
        };
        Changed?.Invoke();
    }

    // Állapotszínek (mindkét témában jól láthatók)
    public static readonly Color Live = Color.Parse("#2EA043");
    public static readonly Color Standby = Color.Parse("#D29922");
    public static readonly Color Offline = Color.Parse("#8B949E");
    public static readonly Color Problem = Color.Parse("#E5534B");
}
