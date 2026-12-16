// Horton Cam Desktop – új telefon párosítása (QR-kód)
// SPDX-License-Identifier: GPL-2.0-or-later
using System.IO;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using QRCoder;

namespace HortonCam.Desktop;

public sealed class PairWindow : Window
{
    private readonly Controller _ctl;
    private readonly Image _qr = new() { Width = 320, Height = 320, Stretch = Stretch.Uniform };
    private readonly TextBlock _state = new() { Text = T.PairWaiting, TextWrapping = TextWrapping.Wrap };
    private readonly Button _newCode = new() { Content = T.PairNewCode, IsVisible = false };
    public Phone? Result { get; private set; }

    public PairWindow(Controller ctl)
    {
        _ctl = ctl;
        Title = T.PairTitle;
        Icon = App.Icon;
        Width = 420;
        SizeToContent = SizeToContent.Height;
        CanResize = false;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;

        var cancel = new Button { Content = T.No, IsCancel = true };
        cancel.Click += (_, _) => Close();
        _newCode.Click += (_, _) =>
        {
            _newCode.IsVisible = false;
            _state.Text = T.PairWaiting;
            _ctl.NewPairingCode();
        };
        Content = new StackPanel
        {
            Margin = new Thickness(20),
            Spacing = 14,
            Children =
            {
                new TextBlock { Text = T.PairHelp, TextWrapping = TextWrapping.Wrap },
                // A telefon a párosítás előtt megmutatja a gép azonosítóját: ezzel kell egyeznie.
                new TextBlock { Text = T.PairMachineId(ShortId()), FontWeight = FontWeight.SemiBold },
                // fehér alap: sötét témában is beolvasható legyen
                new Border { Background = Brushes.White, Padding = new Thickness(12), HorizontalAlignment = HorizontalAlignment.Center, Child = _qr },
                _state,
                new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, HorizontalAlignment = HorizontalAlignment.Right, Children = { _newCode, cancel } },
            },
        };

        _ctl.QrShow += OnQrShow;
        _ctl.QrHide += OnQrHide;
        _ctl.Paired += OnPaired;
        Closed += (_, _) =>
        {
            _ctl.QrShow -= OnQrShow;
            _ctl.QrHide -= OnQrHide;
            _ctl.Paired -= OnPaired;
            if (Result == null)
                _ctl.CancelPairing();
            _qr.Source = null; // a titkot tartalmazó kép ne maradjon meg
        };
    }

    private static string ShortId()
    {
        var fp = Native.MachineFingerprint();
        return fp.Length >= 8 ? $"{fp[..4]} {fp[4..8]}" : "?";
    }

    private void OnQrShow(string url)
    {
        using var gen = new QRCodeGenerator();
        using var data = gen.CreateQrCode(url, QRCodeGenerator.ECCLevel.M);
        var png = new PngByteQRCode(data).GetGraphic(10); // fekete-fehér, csendes zónával
        using var ms = new MemoryStream(png);
        _qr.Source = new Bitmap(ms);
        _newCode.IsVisible = false;
        _state.Text = T.PairWaiting;
    }

    private void OnQrHide()
    {
        if (Result != null)
            return;
        _qr.Source = null;
        _state.Text = T.PairExpired;
        _newCode.IsVisible = true;
    }

    private void OnPaired(Phone p)
    {
        Result = p;
        Close();
    }
}
