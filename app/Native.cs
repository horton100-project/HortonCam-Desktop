// Horton Cam Desktop – a natív réteg (Windows: hortoncam-desktop.dll, Linux: libhortoncam-desktop.so) hívása. Lásd: native/hcd.h
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Runtime.InteropServices;
using System.Text;

namespace HortonCam.Desktop;

internal static unsafe class Native
{
    private const string Dll = "hortoncam-desktop"; // a .NET a platform szerinti fájlnevet keresi
    public const int MaxSlots = 8;
    public const int MaxCams = 12;
    public const int PreviewW = 640;
    public const int PreviewH = 360;

    public const int EvLog = 1, EvQrShow = 2, EvQrHide = 3, EvPaired = 4, EvView = 5;

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    public delegate void EventFn(IntPtr ctx, int slot, int ev, int arg, IntPtr text, IntPtr data, int dataLen);

    [StructLayout(LayoutKind.Sequential)]
    public struct CamSettings
    {
        public fixed byte FpHex[65];
        public fixed byte Name[64];
        public fixed byte ManualAddr[64];
        public int Width, Height, Fps, BitrateMbps;
        public fixed byte Codec[8];
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct View
    {
        public int Mode;
        public int FlipH;
        public int FlipV;
        public fixed byte Camera[16];
        public int Light;
        public int LightLevel;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Image
    {
        public int Ev10;
        public int AeLock;
        public int AwbLock;
        public int FocusLock;
        public int Stabilization;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct ImageCaps
    {
        public int Known;
        public int EvMin10;
        public int EvMax10;
        public int EvStep100;
        public int AeLock;
        public int AwbLock;
        public int FocusLock;
        public int Stabilization;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CamInfo
    {
        public fixed byte Id[16];
        public fixed byte Label[96];
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Status
    {
        public int Running;
        public int Paired;
        public int Connected;
        public int Streaming;
        public int Consumer;
        public int VcamConnected;
        public int InUseElsewhere;
        public int Idle;
        public float Fps;
        public fixed byte Name[64];
        public fixed byte Thermal[128];
        public fixed byte LightKind[16];
        public int LightMax;
        public int CamCount;
        public fixed byte Cams[MaxCams * 112];
    }

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_init(byte[] configDir, EventFn cb, IntPtr ctx);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void hcd_shutdown();
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_machine_fingerprint(byte* out65);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_cam_start(int slot, CamSettings* st, int pairRequest);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void hcd_cam_stop(int slot);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void hcd_cam_request_pairing(int slot);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void hcd_cam_set_view(int slot, View* v);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void hcd_cam_set_fill(int slot, int fill);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern void hcd_cam_set_preview(int slot, int on);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    public static extern long hcd_cam_preview(int slot, IntPtr bgra, int stride, long lastSeq);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_cam_status(int slot, Status* st);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_cam_image(int slot, Image* img, ImageCaps* caps);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void hcd_cam_set_image(int slot, Image* img);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_vcam_add(int slot, byte[] utf8Name);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern int hcd_vcam_remove(int slot, byte[] utf8Name);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
    private static extern void hcd_set_lang(byte[] lang);

    // A delegáltat életben kell tartani, amíg a natív réteg hívhatja.
    private static EventFn? _cb;

    public static int Init(string configDir, EventFn cb)
    {
        // A szerkezetek mérete egyezzen a natív oldaléval (native/hcd.c _Static_assert).
        if (sizeof(CamSettings) != 220 || sizeof(View) != 36 || sizeof(Status) != 1596)
            return -100;
        _cb = cb;
        return hcd_init(Z(configDir), _cb, IntPtr.Zero);
    }

    public static string MachineFingerprint()
    {
        byte* b = stackalloc byte[65];
        return hcd_machine_fingerprint(b) == 0 ? Str(b, 65) : "";
    }

    public static int CamStart(int slot, string fpHex, string name, bool pair)
    {
        CamSettings st = default;
        Put(st.FpHex, 65, fpHex);
        Put(st.Name, 64, name);
        st.Width = 1920;
        st.Height = 1080;
        st.Fps = 30;
        st.BitrateMbps = 10;
        Put(st.Codec, 8, "h265");
        return hcd_cam_start(slot, &st, pair ? 1 : 0);
    }

    public static void SetView(int slot, PhoneView v)
    {
        View n = default;
        n.Mode = v.Mode;
        n.FlipH = v.FlipH ? 1 : 0;
        n.FlipV = v.FlipV ? 1 : 0;
        Put(n.Camera, 16, v.Camera ?? "");
        n.Light = v.Light ? 1 : 0;
        n.LightLevel = v.LightLevel;
        hcd_cam_set_view(slot, &n);
    }

    public static PhoneView ReadView(IntPtr data)
    {
        View* n = (View*)data;
        return new PhoneView
        {
            Mode = n->Mode,
            FlipH = n->FlipH != 0,
            FlipV = n->FlipV != 0,
            Camera = Str(n->Camera, 16),
            Light = n->Light != 0,
            LightLevel = n->LightLevel,
        };
    }

    public sealed class StatusInfo
    {
        public bool Running, Paired, Connected, Streaming, Consumer, VcamConnected, InUseElsewhere, Idle;
        public float Fps;
        public string Name = "", Thermal = "", LightKind = "";
        public int LightMax;
        public (string Id, string Label)[] Cams = Array.Empty<(string, string)>();
    }

    public static StatusInfo GetStatus(int slot)
    {
        Status s = default;
        hcd_cam_status(slot, &s);
        var r = new StatusInfo
        {
            Running = s.Running != 0,
            Paired = s.Paired != 0,
            Connected = s.Connected != 0,
            Streaming = s.Streaming != 0,
            Consumer = s.Consumer != 0,
            VcamConnected = s.VcamConnected != 0,
            InUseElsewhere = s.InUseElsewhere != 0,
            Idle = s.Idle != 0,
            Fps = s.Fps,
            Name = Str(s.Name, 64),
            Thermal = Str(s.Thermal, 128),
            LightKind = Str(s.LightKind, 16),
            LightMax = s.LightMax,
        };
        int n = Math.Clamp(s.CamCount, 0, MaxCams);
        var cams = new (string, string)[n];
        for (int i = 0; i < n; i++)
        {
            byte* p = s.Cams + i * 112;
            cams[i] = (Str(p, 16), Str(p + 16, 96));
        }
        r.Cams = cams;
        return r;
    }

    /// <summary>A telefon képbeállításai (telefon-app 0.6+). EV tizedekben.</summary>
    public sealed class ImageInfo
    {
        public int Ev10;
        public bool AeLock, AwbLock, FocusLock, Stabilization;
    }

    /// <summary>Mit tud a telefon épp kiválasztott kamerája. Known = false: régi telefon-app vagy még nincs adat.</summary>
    public sealed class ImageCapsInfo
    {
        public bool Known, AeLock, AwbLock, FocusLock, Stabilization;
        public int EvMin10, EvMax10, EvStep100;
        public bool HasEv => EvStep100 > 0 && EvMax10 > EvMin10;
    }

    public static (ImageInfo Image, ImageCapsInfo Caps) GetImage(int slot)
    {
        Image i = default;
        ImageCaps c = default;
        hcd_cam_image(slot, &i, &c);
        return (new ImageInfo
        {
            Ev10 = i.Ev10,
            AeLock = i.AeLock != 0,
            AwbLock = i.AwbLock != 0,
            FocusLock = i.FocusLock != 0,
            Stabilization = i.Stabilization != 0,
        }, new ImageCapsInfo
        {
            Known = c.Known != 0,
            EvMin10 = c.EvMin10,
            EvMax10 = c.EvMax10,
            EvStep100 = c.EvStep100,
            AeLock = c.AeLock != 0,
            AwbLock = c.AwbLock != 0,
            FocusLock = c.FocusLock != 0,
            Stabilization = c.Stabilization != 0,
        });
    }

    public static void SetImage(int slot, ImageInfo v)
    {
        Image i = default;
        i.Ev10 = Math.Clamp(v.Ev10, -40, 40);
        i.AeLock = v.AeLock ? 1 : 0;
        i.AwbLock = v.AwbLock ? 1 : 0;
        i.FocusLock = v.FocusLock ? 1 : 0;
        i.Stabilization = v.Stabilization ? 1 : 0;
        hcd_cam_set_image(slot, &i);
    }

    public static int VcamAdd(int slot, string name) => hcd_vcam_add(slot, Z(name));
    public static int VcamRemove(int slot, string name) => hcd_vcam_remove(slot, Z(name));
    /// <summary>A kamera-képeken megjelenő szövegek nyelve ("hu" / "en").</summary>
    public static void SetLang(string lang) => hcd_set_lang(Z(lang));

    // ---- segédek (UTF-8, nullával lezárt)

    private static byte[] Z(string s)
    {
        var b = Encoding.UTF8.GetBytes(s);
        Array.Resize(ref b, b.Length + 1);
        return b;
    }

    private static void Put(byte* dst, int size, string s)
    {
        var b = Encoding.UTF8.GetBytes(s);
        int n = Math.Min(b.Length, size - 1);
        // ne vágjunk ketté UTF-8 karaktert
        while (n > 0 && n < b.Length && (b[n] & 0xC0) == 0x80)
            n--;
        for (int i = 0; i < n; i++)
            dst[i] = b[i];
        dst[n] = 0;
    }

    public static string Str(byte* p, int max)
    {
        int n = 0;
        while (n < max && p[n] != 0)
            n++;
        return Encoding.UTF8.GetString(p, n);
    }

    public static string Str(IntPtr p) => p == IntPtr.Zero ? "" : Marshal.PtrToStringUTF8(p) ?? "";
}
