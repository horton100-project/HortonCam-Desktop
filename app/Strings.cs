// Horton Cam Desktop – felületi szövegek (magyar, angol; a Windows nyelve szerint)
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Globalization;

namespace HortonCam.Desktop;

public static class T
{
    public static readonly bool Hu = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "hu";

    private static string S(string hu, string en) => Hu ? hu : en;

    public static string AppName => "Horton Cam Desktop";
    public static string TrayOpen => S("Megnyitás", "Open");
    public static string TrayExit => S("Kilépés", "Exit");
    public static string Phones => S("Telefonok", "Phones");
    public static string AddPhone => S("+ Új telefon párosítása", "+ Pair a new phone");
    public static string NoPhones => S("Még nincs párosított telefon. Kattints az „Új telefon párosítása” gombra.",
        "No paired phones yet. Click “Pair a new phone”.");
    public static string Autostart => S("Indítás a Windowszal (csak az óra melletti ikon)", "Start with Windows (notification area icon only)");
    public static string CameraName => S("Kamera neve (Teams, Zoom…)", "Camera name (Teams, Zoom…)");
    public static string Rename => S("Átnevezés", "Rename");
    public static string Rotation => S("Képirány", "Rotation");
    public static string RotAuto => S("Automatikus (a telefon helyzete)", "Automatic (phone orientation)");
    public static string FlipH => S("Vízszintes tükrözés", "Mirror horizontally");
    public static string FlipV => S("Függőleges tükrözés", "Mirror vertically");
    public static string Lens => S("Kamera a telefonon", "Phone camera");
    public static string LensAuto => S("A telefon döntse el", "Let the phone decide");
    public static string Light => S("Fény (LED vagy képernyő-fény)", "Light (LED or screen light)");
    public static string ImageTitle => S("Képbeállítások (a telefonon is állíthatók)", "Image settings (also on the phone)");
    public static string Exposure(double ev) => S($"Expozíció: {ev:+0.0;-0.0;0.0} EV", $"Exposure: {ev:+0.0;-0.0;0.0} EV");
    public static string EvReset => S("Alaphelyzet", "Reset");
    public static string AeLock => S("Expozíció rögzítése", "Lock exposure");
    public static string AwbLock => S("Fehéregyensúly rögzítése", "Lock white balance");
    public static string FocusLock => S("Fókusz rögzítése", "Lock focus");
    public static string Stabilization => S("Képstabilizálás", "Stabilization");
    public static string ImageNote => S("A rögzítés megtartja a mostani fényerőt, színeket és fókuszt. Csak az látszik, amit a telefon kiválasztott kamerája tud.",
        "Locks keep the current brightness, colours and focus. Only what the selected phone camera supports is shown.");
    public static string ImageOldApp => S("A képbeállításokhoz frissítsd a telefonon a Horton Cam appot (0.6 vagy újabb).",
        "Update the Horton Cam app on the phone (0.6 or newer) for image settings.");
    public static string Fill => S("Álló kép kitöltése (a széleket levágja)", "Fill the frame (crops the edges)");
    public static string Unpair => S("Párosítás törlése", "Remove pairing");
    public static string UnpairConfirm(string n) => S(
        $"Biztosan törlöd a(z) „{n}” telefont? A kamerája is eltűnik. A telefonon is töröld ezt a gépet a listából.",
        $"Remove “{n}”? Its camera disappears too. Also remove this PC from the list on the phone.");
    public static string Yes => S("Igen", "Yes");
    public static string No => S("Mégse", "Cancel");
    public static string PreviewNote => S("Előnézet: amíg ez az ablak nyitva van, a telefon közvetít.",
        "Preview: while this window is open, the phone keeps streaming.");

    public static string PairTitle => S("Új telefon párosítása", "Pair a new phone");
    public static string PairHelp => S(
        "1. Nyisd meg a telefonon a Horton Cam appot (ugyanazon a Wi-Fi-n).\n2. Párosítás → olvasd be ezt a QR-kódot.\n3. Hagyd jóvá a telefonon.",
        "1. Open the Horton Cam app on the phone (same Wi-Fi).\n2. Pairing → scan this QR code.\n3. Confirm on the phone.");
    public static string PairMachineId(string id) => S($"A gép azonosítója: {id} (a telefon is ezt mutatja jóváhagyáskor)",
        $"This PC's ID: {id} (the phone shows the same when you confirm)");
    public static string PairWaiting => S("Várakozás a telefonra…", "Waiting for the phone…");
    public static string PairExpired => S("A QR-kód lejárt. Új kódhoz kattints az „Új kód” gombra.",
        "The QR code expired. Click “New code”.");
    public static string PairNewCode => S("Új kód", "New code");
    public static string PairNoSlot => S("Legfeljebb 8 telefon párosítható.", "At most 8 phones can be paired.");

    public static string StNotConnected => S("Nincs kapcsolat – nyisd meg a telefonon a Horton Cam appot",
        "Not connected – open the Horton Cam app on the phone");
    public static string StIdle => S("Készenlét – egy alkalmazás sem használja a kamerát, a telefon pihen",
        "Standby – no app is using the camera, the phone is resting");
    public static string StStarting => S("A telefon kamerája indul…", "The phone camera is starting…");
    public static string StLive(float fps) => S($"Élő – {fps:0} FPS", $"Live – {fps:0} FPS");
    public static string StInUse => S(" · egy alkalmazás használja a kamerát", " · an app is using the camera");
    public static string StElsewhere => S("A telefont most egy másik program használja (pl. OBS)",
        "The phone is used by another program (e.g. OBS)");
    public static string Thermal => S("Hőállapot", "Thermal");

    // ---- nézet: elrendezés, téma
    public static string MenuView => S("_Nézet", "_View");
    public static string MenuLayout => S("Elrendezés", "Layout");
    public static string MenuTheme => S("Téma", "Theme");
    public static string ThemeName(string m) => m switch
    {
        "Dark" => S("Sötét", "Dark"),
        "Light" => S("Világos", "Light"),
        _ => S("A Windows szerint", "Follow Windows"),
    };
    public static string LayoutName(string id) => id switch
    {
        "cards" => S("Kártyás (levegős)", "Cards (airy)"),
        "compact" => S("Kompakt (sűrű)", "Compact (dense)"),
        "classic" => S("Klasszikus", "Classic"),
        _ => S("Fluent (Windows 11 stílus)", "Fluent (Windows 11 style)"),
    };
    public static string LayoutDesc(string id) => id switch
    {
        "cards" => S("Levegős: a telefonok kártyákon, sötét ikonsáv bal oldalt, nagy lekerekített panelek.",
            "Airy: phones on cards, a dark icon rail on the left, large rounded panels."),
        "compact" => S("Sűrű, mint egy fejlesztői környezet: keskeny oldalpanel, állapotsor alul.",
            "Dense, like a developer tool: narrow side panel, status bar at the bottom."),
        "classic" => S("Az első változat egyszerű kinézete: lista bal oldalt, részletek jobbra.",
            "The simple look of the first version: list on the left, details on the right."),
        _ => S("Modern, lekerekített panelek egy felső sávval. Jó alapértelmezés.",
            "Modern rounded panels with a top bar. A good default."),
    };
    public static string LpTitle => S("Válassz elrendezést", "Choose a layout");
    public static string LpText => S("Melyik kinézetben szeretnéd használni a Horton Cam Desktopot? Kattints arra, amelyik tetszik. Bármikor megváltoztathatod: Nézet → Elrendezés.",
        "Which look would you like for Horton Cam Desktop? Click the one you like. You can change it any time: View → Layout.");
    public static string SecPicture => S("Kép", "Picture");
    public static string SecPhone => S("Telefon", "Phone");
    public static string SecCamera => S("Windows-kamera", "Windows camera");
    public static string ChipLive => S("Élő", "Live");
    public static string ChipStandby => S("Készenlét", "Standby");
    public static string ChipOffline => S("Nincs kapcsolat", "Offline");
    public static string ChipStarting => S("Indul", "Starting");
    public static string ChipBusy => S("Máshol használva", "In use elsewhere");

    // ---- névjegy
    public static string MenuAbout => S("Névjegy", "About");
    public static string About(string v) => S(
        $"Horton Cam Desktop {v}\n\nAndroid telefonok webkameraként Windows 11-en.\nIngyenes, nyílt forráskódú (GPL-2.0-or-later) – horton100-project.",
        $"Horton Cam Desktop {v}\n\nAndroid phones as webcams on Windows 11.\nFree and open source (GPL-2.0-or-later) – horton100-project.");
    public static string OpenGitHub => S("GitHub-oldal", "GitHub page");
    public static string Close => S("Bezárás", "Close");

    // ---- frissítés
    public static string MenuCheckUpdate => S("Frissítés keresése most", "Check for updates now");
    public static string MenuAutoUpdate => S("Frissítés automatikus keresése", "Check for updates automatically");
    public static string UpdAsk => S(
        "Megnézheti a Horton Cam Desktop naponta egyszer a GitHubon, hogy van-e új verzió?\n\nCsak a verziószámot kérdezi le (a GitHub látja az IP-címedet); a frissítés csak a te gombnyomásodra települ. Később a Nézet menüben kikapcsolható.",
        "May Horton Cam Desktop check GitHub once a day for a new version?\n\nIt only asks for the version number (GitHub sees your IP address); updates install only when you click. You can turn it off later in the View menu.");
    public static string UpdAvailable(string v) => S($"Új verzió érhető el: {v}", $"A new version is available: {v}");
    public static string UpdInstall => S("Frissítés", "Update");
    public static string UpdDetails => S("Részletek", "Details");
    public static string UpdLater => S("Később", "Later");
    public static string UpdDownloading(int pct) => S($"Letöltés… {pct}%", $"Downloading… {pct}%");
    public static string UpdNone => S("A Horton Cam Desktop naprakész.", "Horton Cam Desktop is up to date.");
    public static string UpdFailed(string m) => S($"A frissítés nem sikerült: {m}", $"The update failed: {m}");
    public static string UpdNoKey => S("Ez a változat nem tud frissíteni (nincs beépített aláíró kulcs). Töltsd le kézzel a kiadások oldaláról.",
        "This build cannot update itself (no built-in signing key). Download it manually from the releases page.");
    public static string UpdNotSigned => S("A kiadás nincs aláírva, ezért a program nem telepíti. Kézzel letölthető a kiadások oldaláról.",
        "The release is not signed, so the program does not install it. You can download it manually from the releases page.");
    public static string UpdBadSignature => S("A kiadás aláírása érvénytelen – a letöltött fájlt nem telepítem.",
        "The release signature is invalid – the downloaded file will not be installed.");
    public static string UpdBadSums => S("Hiányzik vagy hibás az ellenőrzőösszeg-fájl.", "The checksum file is missing or bad.");
    public static string UpdDamaged => S("A letöltött fájl sérült (ellenőrzőösszeg-eltérés).", "The downloaded file is damaged (checksum mismatch).");
    public static string UpdUacDeclined => OperatingSystem.IsWindows()
        ? S("A telepítéshez rendszergazdai jóváhagyás kell.", "Installing needs administrator approval.")
        : S("A frissítés nem települt (elutasított jóváhagyás vagy apt-hiba – részletek a naplóban).",
            "The update was not installed (approval declined or apt error – see the log).");
    public static string UpdNoPkexec => S("A frissítés telepítéséhez a pkexec és az apt-get kell. Töltsd le kézzel a .deb csomagot a kiadások oldaláról.",
        "Installing the update needs pkexec and apt-get. Download the .deb package from the releases page.");

    public static string ErrInit(int rc) => S($"A Horton Cam Desktop nem tudott elindulni (hiba: {rc}). Részletek: naplo.txt",
        $"Horton Cam Desktop could not start (error: {rc}). Details: naplo.txt");
    public static string ErrCamera(int hr) => S(
        $"A Windows-kamera nem hozható létre (0x{hr:X8}). Telepítve van a Horton Cam Desktop kamera-összetevője?",
        $"The Windows camera could not be created (0x{hr:X8}). Is the Horton Cam Desktop camera component installed?");
}
