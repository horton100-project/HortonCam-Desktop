// Horton Cam Desktop – a telefonok kezelése (natív réteg + beállítások), a felületi szálon
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Linq;
using System.Runtime.InteropServices;
using Avalonia.Threading;

namespace HortonCam.Desktop;

public sealed class Controller
{
    private const int E_ACCESSDENIED = unchecked((int)0x80070005);

    public Settings Settings { get; private set; } = new();
    /// <summary>A párosítás alatt álló hely (-1 = nincs).</summary>
    public int PairingSlot { get; private set; } = -1;

    public event Action? PhonesChanged;
    public event Action<string>? QrShow;   // a párosító URL TITKOT tartalmaz: csak megjeleníthető
    public event Action? QrHide;
    public event Action<Phone>? Paired;
    public event Action<string>? Error;

    public int Start()
    {
        bool first = !System.IO.File.Exists(System.IO.Path.Combine(Store.Dir, "telefonok.json"));
        Settings = Store.Load();
        int rc;
        try
        {
            rc = Native.Init(Store.Dir, OnNativeEvent);
            if (rc == 0)
                Native.SetLang(T.Hu ? "hu" : "en");
        }
        catch (Exception e) when (e is DllNotFoundException or EntryPointNotFoundException or BadImageFormatException)
        {
            Log.Write($"A natív réteg (hortoncam-desktop) nem tölthető be: {e.Message}");
            return -200;
        }
        if (rc != 0)
        {
            Log.Write($"A natív réteg nem indult: {rc}");
            return rc;
        }
        if (first && !Autostart.IsEnabled())
            Autostart.Set(true); // alapból bekapcsolva (kikapcsolható)
        else if (Autostart.IsEnabled())
            Autostart.Set(true); // az útvonal frissítése (pl. telepítés vagy áthelyezés után)
        foreach (var p in Settings.Phones)
            StartPhone(p, false);
        return 0;
    }

    public void Shutdown()
    {
        Native.hcd_shutdown();
    }

    private void StartPhone(Phone p, bool newCamera)
    {
        Native.CamStart(p.Slot, p.Fingerprint, p.Name, false);
        Native.SetView(p.Slot, p.View);
        Native.hcd_cam_set_fill(p.Slot, p.Fill ? 1 : 0);
        int hr = Native.VcamAdd(p.Slot, p.CameraName);
        // A már meglévő (tartós) kamerát a Windows nem engedi újra felvenni: ez indításkor rendben van.
        // (Linuxon a natív réteg név alapján megtalálja a meglévőt, ott ez nem fordul elő.)
        if (hr < 0 && !(OperatingSystem.IsWindows() && hr == E_ACCESSDENIED && !newCamera))
        {
            Log.Write($"[{p.Slot}] kamera felvétele sikertelen: 0x{hr:X8}");
            Error?.Invoke(T.ErrCamera(hr));
        }
    }

    // ---------------------------------------------------------------- párosítás

    public bool BeginPairing()
    {
        CancelPairing();
        int slot = Enumerable.Range(0, Native.MaxSlots).FirstOrDefault(s => Settings.Phones.All(p => p.Slot != s), -1);
        if (slot < 0)
        {
            Error?.Invoke(T.PairNoSlot);
            return false;
        }
        PairingSlot = slot;
        Native.CamStart(slot, "", "", true);
        return true;
    }

    public void NewPairingCode()
    {
        if (PairingSlot >= 0)
            Native.hcd_cam_request_pairing(PairingSlot);
    }

    public void CancelPairing()
    {
        if (PairingSlot < 0)
            return;
        Native.hcd_cam_stop(PairingSlot);
        PairingSlot = -1;
    }

    private void OnPaired(int slot, string fp, string name)
    {
        if (slot != PairingSlot)
            return;
        PairingSlot = -1;
        // Ugyanaz a telefon egy másik helyen: az a hely megszűnik (a telefon ide költözik).
        foreach (var old in Settings.Phones.Where(p => p.Fingerprint == fp).ToList())
            RemovePhone(old);
        var phone = new Phone
        {
            Slot = slot,
            Fingerprint = fp,
            Name = name,
            CameraName = Store.DefaultCameraName(name),
        };
        Settings.Phones.Add(phone);
        Settings.Phones.Sort((a, b) => a.Slot.CompareTo(b.Slot));
        Store.Save(Settings);
        Log.Write($"[{slot}] párosítva: {name}");
        StartPhone(phone, true);
        PhonesChanged?.Invoke();
        Paired?.Invoke(phone);
    }

    // ---------------------------------------------------------------- telefon beállításai

    public void Unpair(Phone p)
    {
        RemovePhone(p);
        Store.Save(Settings);
        Log.Write($"[{p.Slot}] párosítás törölve: {p.Name}");
        PhonesChanged?.Invoke();
    }

    private void RemovePhone(Phone p)
    {
        Native.hcd_cam_stop(p.Slot);
        int hr = Native.VcamRemove(p.Slot, p.CameraName);
        if (hr < 0)
            Log.Write($"[{p.Slot}] kamera törlése: 0x{hr:X8}");
        Settings.Phones.Remove(p);
    }

    public bool Rename(Phone p, string newName)
    {
        newName = Store.CleanCameraName(newName);
        if (newName.Length == 0 || newName == p.CameraName)
            return false;
        Native.VcamRemove(p.Slot, p.CameraName);
        int hr = Native.VcamAdd(p.Slot, newName);
        if (hr < 0)
        {
            Native.VcamAdd(p.Slot, p.CameraName); // vissza a régire
            Error?.Invoke(T.ErrCamera(hr));
            return false;
        }
        Log.Write($"[{p.Slot}] kamera átnevezve: {p.CameraName} → {newName}");
        p.CameraName = newName;
        Store.Save(Settings);
        PhonesChanged?.Invoke();
        return true;
    }

    public void SetView(Phone p, PhoneView v)
    {
        p.View = v.Clone();
        Native.SetView(p.Slot, p.View);
        Store.Save(Settings);
    }

    public void SetLayout(string id)
    {
        Settings.Layout = id;
        Store.Save(Settings);
    }

    public void SetUpdateCheck(bool on)
    {
        Settings.UpdateCheckAsked = true;
        Settings.UpdateCheck = on;
        Store.Save(Settings);
    }

    public void SetLastUpdateCheck(DateTime t)
    {
        Settings.LastUpdateCheck = t;
        Store.Save(Settings);
    }

    public void SetTheme(string mode)
    {
        Settings.Theme = mode;
        Store.Save(Settings);
    }

    public void SetFill(Phone p, bool fill)
    {
        p.Fill = fill;
        Native.hcd_cam_set_fill(p.Slot, fill ? 1 : 0);
        Store.Save(Settings);
    }

    // ---------------------------------------------------------------- natív események (a mag szálairól)

    private void OnNativeEvent(IntPtr ctx, int slot, int ev, int arg, IntPtr text, IntPtr data, int len)
    {
        // Itt nem szabad hcd_* függvényt hívni (holtpont): csak átmásoljuk és továbbítjuk.
        switch (ev)
        {
            case Native.EvLog:
            {
                if (arg >= 400)
                    break; // részletes (debug) üzenet: nem kerül a naplóba
                string msg = Native.Str(text);
                Log.Write(msg);
                break;
            }
            case Native.EvQrShow:
            {
                string url = Native.Str(text);
                Dispatcher.UIThread.Post(() =>
                {
                    if (slot == PairingSlot)
                        QrShow?.Invoke(url);
                });
                break;
            }
            case Native.EvQrHide:
                Dispatcher.UIThread.Post(() =>
                {
                    if (slot == PairingSlot)
                        QrHide?.Invoke();
                });
                break;
            case Native.EvPaired:
            {
                if (data == IntPtr.Zero || len != 32)
                    break;
                var fp = new byte[32];
                Marshal.Copy(data, fp, 0, 32);
                string hex = Convert.ToHexString(fp).ToLowerInvariant();
                string name = Native.Str(text);
                Dispatcher.UIThread.Post(() => OnPaired(slot, hex, name));
                break;
            }
            case Native.EvView:
            {
                if (data == IntPtr.Zero || len != 36)
                    break;
                var v = Native.ReadView(data);
                Dispatcher.UIThread.Post(() =>
                {
                    var p = Settings.Phones.FirstOrDefault(x => x.Slot == slot);
                    if (p == null)
                        return;
                    p.View = v; // a telefon a gazda: amit jelent, azt tároljuk (nem küldjük vissza)
                    Store.Save(Settings);
                    PhoneViewChanged?.Invoke(p);
                });
                break;
            }
        }
    }

    public event Action<Phone>? PhoneViewChanged;
}

/// <summary>
/// Automatikus indítás bejelentkezéskor, rendszergazdai jog nélkül, csak ennek a felhasználónak.
/// Windows: HKCU\...\Run. Linux: ~/.config/autostart/horton-cam-desktop.desktop (XDG).
/// </summary>
public static class Autostart
{
    private const string Key = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string Value = "Horton Cam Desktop";

    private static string XdgFile()
    {
        var cfg = Environment.GetEnvironmentVariable("XDG_CONFIG_HOME");
        if (string.IsNullOrEmpty(cfg) || !System.IO.Path.IsPathRooted(cfg))
            cfg = System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".config");
        return System.IO.Path.Combine(cfg, "autostart", "horton-cam-desktop.desktop");
    }

    /// <summary>Linuxon a csomag indítója (/usr/bin), ha van; különben a futó program.</summary>
    private static string LinuxExe() =>
        System.IO.File.Exists("/usr/bin/horton-cam-desktop") ? "/usr/bin/horton-cam-desktop" : Environment.ProcessPath ?? "";

    public static bool IsEnabled()
    {
        if (OperatingSystem.IsWindows())
        {
            using var k = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(Key);
            return k?.GetValue(Value) is string;
        }
        return System.IO.File.Exists(XdgFile());
    }

    public static void Set(bool on)
    {
        try
        {
            if (OperatingSystem.IsWindows())
            {
                using var k = Microsoft.Win32.Registry.CurrentUser.CreateSubKey(Key);
                if (on)
                {
                    string exe = Environment.ProcessPath ?? "";
                    if (exe.Length > 0)
                        k.SetValue(Value, $"\"{exe}\" --tray");
                }
                else
                {
                    k.DeleteValue(Value, false);
                }
                return;
            }
            var file = XdgFile();
            if (!on)
            {
                System.IO.File.Delete(file);
                return;
            }
            string path = LinuxExe();
            // A .desktop Exec sorában az idézőjel, a \ és a $ ` különleges: ilyen útvonalat nem írunk be.
            if (path.Length == 0 || path.IndexOfAny(new[] { '"', '\\', '$', '`', '\n', '\r' }) >= 0)
                return;
            System.IO.Directory.CreateDirectory(System.IO.Path.GetDirectoryName(file)!);
            var text = "[Desktop Entry]\nType=Application\nName=Horton Cam Desktop\n" +
                       $"Exec=\"{path}\" --tray\nIcon=horton-cam-desktop\nTerminal=false\n" +
                       "X-GNOME-Autostart-enabled=true\nNoDisplay=false\n";
            var tmp = file + ".tmp";
            System.IO.File.WriteAllText(tmp, text);
            System.IO.File.Move(tmp, file, true);
        }
        catch (Exception e)
        {
            Log.Write($"Automatikus indítás beállítása sikertelen: {e.Message}");
        }
    }
}
