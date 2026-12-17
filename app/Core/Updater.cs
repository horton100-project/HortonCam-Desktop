// Horton Cam Desktop – frissítés a GitHubról: új kiadás keresése, a telepítő letöltése, ellenőrzése
// (SHA-256 + kiadás-aláírás a beépített nyilvános kulccsal), majd indítása. A Horton SSH frissítője alapján.
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Reflection;
using System.Security.Cryptography;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace HortonCam.Desktop.Core;

public static class Updater
{
    public const string Repo = "horton100-project/HortonCam-Desktop";
    public const string ReleasesPage = "https://github.com/" + Repo + "/releases";
    private const string ApiReleases = "https://api.github.com/repos/" + Repo + "/releases?per_page=20";
    private const string AssetPrefix = "HortonCam-Desktop-";
    // Windows: Inno Setup telepítő; Linux: .deb csomag (pkexec + apt telepíti)
    private static readonly string AssetSuffix = OperatingSystem.IsWindows() ? "-setup.exe" : "-amd64.deb";

    public sealed record Release(AppVersion Version, string Tag, string PageUrl, string SetupName, string SetupUrl,
        string? SumsUrl, string? SigUrl);

    /// <summary>A kiadás nem telepíthető a programból (nincs vagy rossz az aláírása): a kiadás oldalát ajánljuk.</summary>
    public sealed class NotSignedException(string message) : Exception(message);

    // FIGYELEM: a statikus mezők a leírás sorrendjében kapnak értéket – a Current-nek a Http ELŐTT kell állnia,
    // mert a CreateClient használja (fordított sorrendben a 0.1.0/0.1.1-ben a frissítő el sem indult).
    public static AppVersion Current { get; } = AppVersion.Parse(
        typeof(Updater).Assembly.GetCustomAttribute<AssemblyInformationalVersionAttribute>()?.InformationalVersion
        ?? "0.0.0") ?? new AppVersion(0, 0, 0, "");

    private static readonly HttpClient Http = CreateClient();

    private static HttpClient CreateClient()
    {
        var h = new HttpClient { Timeout = TimeSpan.FromMinutes(10) };
        h.DefaultRequestHeaders.UserAgent.Add(new ProductInfoHeaderValue("HortonCamDesktop", Current.ToString()));
        return h;
    }

    public static bool AutoCheckDue(Settings s) =>
        s.UpdateCheckAsked && s.UpdateCheck &&
        (s.LastUpdateCheck is not { } last || DateTime.Now - last >= TimeSpan.FromDays(1));

    /// <summary>A legújabb (béta is) kiadás, amelyhez van telepítő; null, ha nincs. Hálózati hibánál kivételt dob.</summary>
    public static async Task<Release?> GetLatestAsync()
    {
        using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(20));
        using var req = new HttpRequestMessage(HttpMethod.Get, ApiReleases);
        req.Headers.Accept.Add(new MediaTypeWithQualityHeaderValue("application/vnd.github+json"));
        using var resp = await Http.SendAsync(req, cts.Token);
        if (resp.StatusCode == System.Net.HttpStatusCode.NotFound)
            return null;
        resp.EnsureSuccessStatusCode();
        using var doc = JsonDocument.Parse(await resp.Content.ReadAsStringAsync(cts.Token));
        Release? best = null;
        foreach (var r in doc.RootElement.EnumerateArray())
        {
            if (r.TryGetProperty("draft", out var d) && d.GetBoolean())
                continue;
            var tag = r.GetProperty("tag_name").GetString() ?? "";
            if (AppVersion.Parse(tag) is not { } ver)
                continue;
            string? setupName = null, setupUrl = null, sums = null, sig = null;
            string expectName = AssetPrefix + ver + AssetSuffix;
            foreach (var a in r.GetProperty("assets").EnumerateArray())
            {
                var name = a.GetProperty("name").GetString() ?? "";
                var url = a.GetProperty("browser_download_url").GetString();
                if (url == null || !url.StartsWith("https://github.com/" + Repo + "/", StringComparison.OrdinalIgnoreCase))
                    continue;
                if (name.Equals(expectName, StringComparison.OrdinalIgnoreCase))
                {
                    setupName = name;
                    setupUrl = url;
                }
                else if (name.Equals("SHA256SUMS", StringComparison.OrdinalIgnoreCase))
                    sums = url;
                else if (name.Equals(expectName + ReleaseSignature.Extension, StringComparison.OrdinalIgnoreCase))
                    sig = url;
            }
            if (setupName == null || setupUrl == null)
                continue;
            var page = r.TryGetProperty("html_url", out var h) ? h.GetString() ?? ReleasesPage : ReleasesPage;
            if (best == null || ver.CompareTo(best.Version) > 0)
                best = new Release(ver, tag, page, setupName, setupUrl, sums, sig);
        }
        return best;
    }

    public static bool IsNewer(Release r) => r.Version.CompareTo(Current) > 0;

    /// <summary>
    /// Letölti és ellenőrzi a telepítőt, majd elindítja (rendszergazdai jóváhagyással, csendes módban).
    /// Igaz: a telepítő elindult, a programnak ki kell lépnie (a telepítő a végén újraindítja).
    /// </summary>
    public static async Task<bool> InstallAsync(Release r, IProgress<int> progress)
    {
        if (ReleaseKey.PublicKey.Length == 0)
            throw new NotSignedException(T.UpdNoKey);
        if (r.SigUrl == null || r.SumsUrl == null)
            throw new NotSignedException(T.UpdNotSigned);
        var sigText = await Http.GetStringAsync(r.SigUrl);
        var sums = await Http.GetStringAsync(r.SumsUrl);
        // „<hex>  <fájlnév>” sorok
        var expected = sums.Split('\n')
            .Select(l => l.Trim().Split(new[] { ' ', '\t', '*' }, StringSplitOptions.RemoveEmptyEntries))
            .FirstOrDefault(p => p.Length == 2 && p[1].Equals(r.SetupName, StringComparison.OrdinalIgnoreCase))?[0]
            .ToLowerInvariant();
        if (expected is not { Length: 64 })
            throw new InvalidDataException(T.UpdBadSums);

        var dir = Path.Combine(Store.Dir, "frissites");
        Directory.CreateDirectory(dir);
        foreach (var old in Directory.GetFiles(dir))
            try { File.Delete(old); } catch (Exception) { }
        var path = Path.Combine(dir, r.SetupName);
        using (var resp = await Http.GetAsync(r.SetupUrl, HttpCompletionOption.ResponseHeadersRead))
        {
            resp.EnsureSuccessStatusCode();
            var total = resp.Content.Headers.ContentLength ?? 0;
            await using var src = await resp.Content.ReadAsStreamAsync();
            await using var dst = File.Create(path);
            var buf = new byte[81920];
            long done = 0;
            int n, last = -1;
            while ((n = await src.ReadAsync(buf)) > 0)
            {
                await dst.WriteAsync(buf.AsMemory(0, n));
                done += n;
                if (total > 0 && (int)(done * 100 / total) is var pct && pct != last)
                    progress.Report(last = pct);
            }
        }

        // Ellenőrzés és indítás alatt a fájlt írásra/törlésre zárolva tartjuk: közben nem cserélhető ki.
        using var locked = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read);
        var actual = Convert.ToHexString(await SHA256.HashDataAsync(locked)).ToLowerInvariant();
        if (actual != expected)
            throw new InvalidDataException(T.UpdDamaged);
        if (!ReleaseSignature.Verify(ReleaseKey.PublicKey, sigText, r.SetupName, r.Version.ToString(), actual))
            throw new NotSignedException(T.UpdBadSignature);

        if (!OperatingSystem.IsWindows())
            return await InstallDebAsync(path);
        try
        {
            Process.Start(new ProcessStartInfo(path)
            {
                UseShellExecute = true,
                Verb = "runas",
                Arguments = "/SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS",
            });
        }
        catch (System.ComponentModel.Win32Exception)
        {
            return false; // a rendszergazdai jóváhagyást elutasították
        }
        await Task.Delay(3000); // a telepítő megnyitotta a fájlt, mielőtt elengedjük
        return true;
    }

    /// <summary>
    /// Linux: a már ellenőrzött .deb telepítése a rendszer jelszókérőjével (pkexec), apt-tal (a függőségeket is
    /// kezeli). Shell nincs a láncban: az elérési út egyetlen argumentum. Siker után a program újraindul.
    /// Hamis: a jóváhagyást elutasították vagy a telepítés nem sikerült (a naplóban a kilépési kód).
    /// </summary>
    private static async Task<bool> InstallDebAsync(string path)
    {
        const string pkexec = "/usr/bin/pkexec", apt = "/usr/bin/apt-get";
        if (!File.Exists(pkexec) || !File.Exists(apt))
            throw new NotSignedException(T.UpdNoPkexec);
        var psi = new ProcessStartInfo(pkexec) { UseShellExecute = false };
        foreach (var a in new[] { apt, "install", "-y", "--no-install-recommends", path })
            psi.ArgumentList.Add(a);
        using var p = Process.Start(psi);
        if (p == null)
            return false;
        await p.WaitForExitAsync();
        if (p.ExitCode != 0)
        {
            Log.Write($"Frissítés: az apt/pkexec kilépési kódja {p.ExitCode}");
            return false;
        }
        // Az új példány akkor indul, amikor ez már kilépett (különben csak ennek az ablakát hozná elő).
        try
        {
            var restart = new ProcessStartInfo("/bin/sh") { UseShellExecute = false };
            restart.ArgumentList.Add("-c");
            restart.ArgumentList.Add("sleep 3; exec /usr/bin/horton-cam-desktop");
            Process.Start(restart);
        }
        catch (Exception e)
        {
            Log.Write($"Frissítés: az újraindítás nem sikerült: {e.Message}");
        }
        return true;
    }

    /// <summary>A projekt egy oldalát nyitja meg; csak a saját github.com oldalainkat, különben a kiadások oldalát.</summary>
    public static void OpenPage(string url)
    {
        if (!url.StartsWith("https://github.com/" + Repo + "/", StringComparison.OrdinalIgnoreCase))
            url = ReleasesPage;
        try { Process.Start(new ProcessStartInfo(url) { UseShellExecute = true }); } catch (Exception) { }
    }
}

/// <summary>Verzió „1.2.3” vagy „1.2.3-beta” alakban; a végleges kiadás újabb, mint az azonos számú béta.</summary>
public sealed record AppVersion(int Major, int Minor, int Patch, string Pre) : IComparable<AppVersion>
{
    public static AppVersion? Parse(string s)
    {
        s = s.Trim().TrimStart('v', 'V');
        int plus = s.IndexOf('+');
        if (plus >= 0)
            s = s[..plus];
        string pre = "";
        int dash = s.IndexOf('-');
        if (dash >= 0)
        {
            pre = s[(dash + 1)..];
            s = s[..dash];
        }
        var p = s.Split('.');
        if (p.Length != 3 || !int.TryParse(p[0], out var a) || !int.TryParse(p[1], out var b) || !int.TryParse(p[2], out var c))
            return null;
        if (pre.Length > 20 || !pre.All(ch => char.IsAsciiLetterOrDigit(ch) || ch == '.'))
            return null;
        return new AppVersion(a, b, c, pre);
    }

    public int CompareTo(AppVersion? o)
    {
        if (o is null)
            return 1;
        int r = Major.CompareTo(o.Major);
        if (r == 0) r = Minor.CompareTo(o.Minor);
        if (r == 0) r = Patch.CompareTo(o.Patch);
        if (r != 0)
            return r;
        if (Pre.Length == 0 || o.Pre.Length == 0)
            return o.Pre.Length.CompareTo(Pre.Length) == 0 ? 0 : (Pre.Length == 0 ? 1 : -1);
        return string.CompareOrdinal(Pre, o.Pre);
    }

    public override string ToString() => Pre.Length > 0 ? $"{Major}.{Minor}.{Patch}-{Pre}" : $"{Major}.{Minor}.{Patch}";
}
