// Horton Cam – kiadás-aláírás (csak a karbantartónak). A Horton SSH eszköze alapján, KÜLÖN kulccsal.
//   dotnet run --project tools\ReleaseSign -- keygen             egyszer: új kulcspár (jelszót kér)
//   dotnet run --project tools\ReleaseSign -- sign 0.1.0-beta FÁJLOK   FÁJL.sig mindegyik mellé
//   dotnet run --project tools\ReleaseSign -- verify 0.1.0-beta FÁJLOK a beépített nyilvános kulccsal ellenőriz
// A titkos kulcs: %USERPROFILE%\.horton-release\hortoncam-release-key.pem (a jelszóval titkosítva).
// Őrizd meg a kulcsot és a jelszót (és egy mentést máshol): nélkülük nem adható ki frissítés.
// SPDX-License-Identifier: GPL-2.0-or-later
using System.Security.Cryptography;
using System.Text;
using HortonCam.Desktop.Core;

var keyDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".horton-release");
var keyFile = Path.Combine(keyDir, "hortoncam-release-key.pem");
var root = FindRoot();
var publicKeyFile = Path.Combine(root, "app", "Core", "ReleaseKey.cs");

if (args.Length == 0) { Usage(); return 1; }
switch (args[0])
{
    case "keygen": return KeyGen(args.Contains("--force"));
    case "sign" when args.Length >= 3: return Sign(args[1], args[2..]);
    case "verify" when args.Length >= 3: return Verify(args[1], args[2..]);
    case "pubkey": Console.WriteLine(ReadBuiltInKey()); return 0;
    default: Usage(); return 1;
}

int KeyGen(bool force)
{
    if (File.Exists(keyFile) && !force)
    {
        Console.WriteLine($"Már van kulcs: {keyFile}\nEgy új kulcs miatt minden telepített példány elutasítaná a frissítéseidet.\n--force csak akkor, ha tényleg ezt akarod.");
        return 1;
    }
    var pw = AskPassword("Az új kulcs jelszava (legalább 12 karakter): ");
    if (pw.Length < 12) { Console.WriteLine($"Túl rövid ({pw.Length} karakter, legalább 12 kell)."); return 1; }
    if (AskPassword("Még egyszer: ") != pw) { Console.WriteLine("A két jelszó eltér."); return 1; }

    using var key = ECDsa.Create(ECCurve.NamedCurves.nistP256);
    var pbe = new PbeParameters(PbeEncryptionAlgorithm.Aes256Cbc, HashAlgorithmName.SHA256, 600_000);
    Directory.CreateDirectory(keyDir);
    File.WriteAllText(keyFile, key.ExportEncryptedPkcs8PrivateKeyPem(pw, pbe));

    var pub = Convert.ToBase64String(key.ExportSubjectPublicKeyInfo());
    File.WriteAllText(publicKeyFile,
        "namespace HortonCam.Desktop.Core;\r\n\r\n" +
        "/// <summary>A kiadás-aláíró kulcs nyilvános fele (tools/ReleaseSign keygen írja). A frissítéseket a párjával kell aláírni.</summary>\r\n" +
        "public static class ReleaseKey\r\n{\r\n" +
        $"    public const string PublicKey = \"{pub}\";\r\n" +
        "}\r\n", new UTF8Encoding(false));

    Console.WriteLine($"Titkos kulcs: {keyFile}");
    Console.WriteLine($"A nyilvános kulcs ide került: {publicKeyFile}");
    Console.WriteLine($"Ujjlenyomat: {ReleaseSignature.Fingerprint(pub)}");
    Console.WriteLine("Készíts mentést a kulcsfájlról, és jegyezd meg a jelszót!");
    return 0;
}

int Sign(string version, string[] files)
{
    if (!File.Exists(keyFile)) { Console.WriteLine($"Nincs kulcs: {keyFile} (előbb: keygen)."); return 1; }
    using var key = ECDsa.Create();
    try { key.ImportFromEncryptedPem(File.ReadAllText(keyFile), AskPassword("A kulcs jelszava: ")); }
    catch (CryptographicException) { Console.WriteLine("Hibás jelszó."); return 1; }

    // Csak azzal a kulccsal írunk alá, amelynek a nyilvános fele be van építve a programba.
    var pub = Convert.ToBase64String(key.ExportSubjectPublicKeyInfo());
    if (pub != ReadBuiltInKey()) { Console.WriteLine("Ez nem a programba épített kulcs (app\\Core\\ReleaseKey.cs)."); return 1; }

    foreach (var f in Expand(files))
    {
        string sha;
        using (var s = File.OpenRead(f)) sha = ReleaseSignature.Sha256Hex(s);
        File.WriteAllText(f + ReleaseSignature.Extension, ReleaseSignature.Sign(key, Path.GetFileName(f), version, sha) + "\n");
        Console.WriteLine($"aláírva: {Path.GetFileName(f)}");
    }
    return 0;
}

int Verify(string version, string[] files)
{
    var pub = ReadBuiltInKey();
    int bad = 0;
    foreach (var f in Expand(files))
    {
        var sigFile = f + ReleaseSignature.Extension;
        string sha;
        using (var s = File.OpenRead(f)) sha = ReleaseSignature.Sha256Hex(s);
        bool ok = File.Exists(sigFile) && ReleaseSignature.Verify(pub, File.ReadAllText(sigFile), Path.GetFileName(f), version, sha);
        Console.WriteLine($"{(ok ? "OK  " : "ROSSZ")} {Path.GetFileName(f)}");
        if (!ok) bad++;
    }
    return bad == 0 ? 0 : 2;
}

string ReadBuiltInKey()
{
    var text = File.ReadAllText(publicKeyFile);
    var i = text.IndexOf("PublicKey = \"", StringComparison.Ordinal) + "PublicKey = \"".Length;
    return text[i..text.IndexOf('"', i)];
}

static IEnumerable<string> Expand(string[] patterns) => patterns
    .SelectMany(p => p.Contains('*') ? Directory.GetFiles(Path.GetDirectoryName(Path.GetFullPath(p))!, Path.GetFileName(p)) : new[] { p })
    .Where(f => !f.EndsWith(ReleaseSignature.Extension, StringComparison.OrdinalIgnoreCase) && !Path.GetFileName(f).Equals("SHA256SUMS", StringComparison.OrdinalIgnoreCase))
    .Distinct();

static string AskPassword(string prompt)
{
    Console.Write(prompt);
    var sb = new StringBuilder();
    while (true)
    {
        var k = Console.ReadKey(intercept: true);
        if (k.Key == ConsoleKey.Enter) break;
        if (k.Key == ConsoleKey.Backspace)
        {
            if (sb.Length > 0) { sb.Length--; Console.Write("\b \b"); }
            continue;
        }
        if (!char.IsControl(k.KeyChar)) { sb.Append(k.KeyChar); Console.Write('*'); }
    }
    Console.WriteLine();
    return sb.ToString();
}

static string FindRoot()
{
    var d = new DirectoryInfo(AppContext.BaseDirectory);
    while (d != null && !File.Exists(Path.Combine(d.FullName, "app", "HortonCamDesktop.csproj"))) d = d.Parent;
    return d?.FullName ?? Directory.GetCurrentDirectory();
}

static void Usage() => Console.WriteLine("használat: keygen [--force] | sign <verzió> <fájlok> | verify <verzió> <fájlok> | pubkey");
