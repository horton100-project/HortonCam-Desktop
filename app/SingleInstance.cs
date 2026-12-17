// Horton Cam Desktop – egy példány: a második indítás egy helyi csatornán (named pipe) jelez az elsőnek,
// hogy hozza elő az ablakát. Windowson és Linuxon is működik (Linuxon Unix-socket a /tmp alatt).
// A csatornára csak ugyanaz a felhasználó kapcsolódhat (CurrentUserOnly); egyetlen bájtot fogadunk.
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO.Pipes;
using System.Threading;
using System.Threading.Tasks;

namespace HortonCam.Desktop;

internal static class SingleInstance
{
    private const byte ShowCmd = (byte)'S';
    private static readonly string PipeName = "HortonCamDesktop.Show." + SafeUser();
    private static CancellationTokenSource? _cts;
    private static Task? _loop;

    private static string SafeUser()
    {
        var u = Environment.UserName;
        var sb = new System.Text.StringBuilder();
        foreach (var c in u)
            sb.Append(char.IsAsciiLetterOrDigit(c) || c is '-' or '_' or '.' ? c : '_');
        return sb.Length > 0 ? sb.ToString() : "user";
    }

    /// <summary>A második példány: jelez az elsőnek. Igaz, ha sikerült.</summary>
    public static bool SignalFirst()
    {
        try
        {
            using var c = new NamedPipeClientStream(".", PipeName, PipeDirection.Out, PipeOptions.CurrentUserOnly);
            c.Connect(2000);
            c.WriteByte(ShowCmd);
            c.Flush();
            return true;
        }
        catch (Exception)
        {
            return false;
        }
    }

    /// <summary>Az első példány: figyeli a jelzést; a visszahívás a háttérszálon fut.</summary>
    public static void Listen(Action onShow)
    {
        _cts = new CancellationTokenSource();
        var ct = _cts.Token;
        _loop = Task.Run(async () =>
        {
            while (!ct.IsCancellationRequested)
            {
                try
                {
                    await using var s = new NamedPipeServerStream(PipeName, PipeDirection.In, 1,
                        PipeTransmissionMode.Byte, PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly);
                    await s.WaitForConnectionAsync(ct);
                    var buf = new byte[1];
                    using var rt = CancellationTokenSource.CreateLinkedTokenSource(ct);
                    rt.CancelAfter(2000);
                    if (await s.ReadAsync(buf, rt.Token) == 1 && buf[0] == ShowCmd)
                        onShow();
                }
                catch (OperationCanceledException) when (ct.IsCancellationRequested)
                {
                    break;
                }
                catch (Exception e)
                {
                    Log.Write($"Egypéldányos jelzés: {e.Message}");
                    try { await Task.Delay(1000, ct); } catch (OperationCanceledException) { break; }
                }
            }
        }, ct);
    }

    public static void Stop()
    {
        _cts?.Cancel();
        try { _loop?.Wait(1000); } catch (Exception) { }
        _cts?.Dispose();
        _cts = null;
    }
}
