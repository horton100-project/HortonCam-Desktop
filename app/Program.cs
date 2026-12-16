// Horton Cam Desktop – belépési pont
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Threading;
using Avalonia;

namespace HortonCam.Desktop;

internal static class Program
{
    public const string ShowEventName = @"Local\HortonCamDesktop.Show";
    private static Mutex? _single;

    /// <summary>--tray: indulás a tálcán, ablak nélkül (automatikus indításkor).</summary>
    public static bool StartInTray { get; private set; }

    [STAThread]
    public static int Main(string[] args)
    {
        // Eltávolításkor a telepítő hívja (a felhasználó nevében): a kamerák és az automatikus indítás törlése.
        if (Array.Exists(args, a => a.Equals("--remove-cameras", StringComparison.OrdinalIgnoreCase)))
            return RemoveCameras();
        StartInTray = Array.Exists(args, a => a.Equals("--tray", StringComparison.OrdinalIgnoreCase));
        // Egy példány: a második indítás csak előhozza az elsőt.
        _single = new Mutex(true, @"Local\HortonCamDesktop.Single", out bool first);
        if (!first)
        {
            try
            {
                using var ev = EventWaitHandle.OpenExisting(ShowEventName);
                ev.Set();
            }
            catch (Exception) { }
            return 0;
        }
        try
        {
            return BuildAvaloniaApp().StartWithClassicDesktopLifetime(args, Avalonia.Controls.ShutdownMode.OnExplicitShutdown);
        }
        finally
        {
            _single.ReleaseMutex();
            _single.Dispose();
        }
    }

    private static int RemoveCameras()
    {
        try
        {
            foreach (var p in Store.Load().Phones)
            {
                int hr = Native.VcamRemove(p.Slot, p.CameraName);
                Log.Write($"Eltávolítás: [{p.Slot}] {p.CameraName} törlése: 0x{hr:X8}");
            }
        }
        catch (Exception e)
        {
            Log.Write($"Eltávolítás: a kamerák törlése sikertelen: {e.Message}");
        }
        Autostart.Set(false);
        return 0;
    }

    public static AppBuilder BuildAvaloniaApp() =>
        AppBuilder.Configure<App>().UsePlatformDetect().LogToTrace();
}
