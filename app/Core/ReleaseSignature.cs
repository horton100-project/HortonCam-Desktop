// Horton Cam Desktop – kiadás-aláírás (ECDSA P-256, SHA-256). A Horton SSH megoldása alapján, saját kulccsal.
// Az aláírt szöveg a fájl neve, a kiadás verziója és a fájl SHA-256-ja: egy régebbi (érvényesen aláírt) fájl
// nem adható ki újabbnak. A titkos kulcs csak a karbantartó gépén van (tools/ReleaseSign), a nyilvános be van építve.
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Security.Cryptography;
using System.Text;

namespace HortonCam.Desktop.Core;

public static class ReleaseSignature
{
    public const string Extension = ".sig";

    public static byte[] Message(string fileName, string version, string sha256Hex) =>
        Encoding.UTF8.GetBytes($"horton-cam-release-v1\n{fileName}\n{version}\n{sha256Hex.ToLowerInvariant()}\n");

    public static string Sha256Hex(Stream s) => Convert.ToHexString(SHA256.HashData(s)).ToLowerInvariant();

    /// <summary>A .sig fájl tartalma: az aláírás Base64-ben (IEEE P1363, 64 bájt).</summary>
    public static string Sign(ECDsa key, string fileName, string version, string sha256Hex) =>
        Convert.ToBase64String(key.SignData(Message(fileName, version, sha256Hex), HashAlgorithmName.SHA256));

    /// <summary>Csak a megadott nyilvános kulccsal (Base64 SubjectPublicKeyInfo) érvényes aláírásra igaz.</summary>
    public static bool Verify(string publicKeyBase64, string sigText, string fileName, string version, string sha256Hex)
    {
        try
        {
            using var key = ECDsa.Create();
            key.ImportSubjectPublicKeyInfo(Convert.FromBase64String(publicKeyBase64), out _);
            var sig = Convert.FromBase64String(sigText.Trim());
            return key.VerifyData(Message(fileName, version, sha256Hex), sig, HashAlgorithmName.SHA256);
        }
        catch (Exception)
        {
            return false;
        }
    }

    /// <summary>A nyilvános kulcs rövid ujjlenyomata (szemmel összevetéshez).</summary>
    public static string Fingerprint(string publicKeyBase64) =>
        Convert.ToHexString(SHA256.HashData(Convert.FromBase64String(publicKeyBase64)))[..16].ToLowerInvariant();
}
