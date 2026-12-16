// Horton Cam Desktop – egyszerű párbeszédablakok
// SPDX-License-Identifier: GPL-2.0-or-later
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;

namespace HortonCam.Desktop;

public static class Dialogs
{
    private static Window Make(string text, out StackPanel buttons)
    {
        buttons = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, HorizontalAlignment = HorizontalAlignment.Right };
        return new Window
        {
            Title = T.AppName,
            Icon = App.Icon,
            Width = 460,
            SizeToContent = SizeToContent.Height,
            CanResize = false,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            Content = new StackPanel
            {
                Margin = new Thickness(20),
                Spacing = 16,
                Children = { new TextBlock { Text = text, TextWrapping = Avalonia.Media.TextWrapping.Wrap }, buttons },
            },
        };
    }

    public static Window Message(Window? owner, string text)
    {
        var w = Make(text, out var buttons);
        var ok = new Button { Content = "OK", IsDefault = true };
        ok.Click += (_, _) => w.Close();
        buttons.Children.Add(ok);
        if (owner == null)
            w.WindowStartupLocation = WindowStartupLocation.CenterScreen;
        return w;
    }

    public static async Task ShowMessage(Window owner, string text)
    {
        if (owner.IsVisible)
            await Message(owner, text).ShowDialog(owner);
        else
            Message(null, text).Show();
    }

    public static async Task<bool> Confirm(Window owner, string text, string? yesText = null, string? noText = null)
    {
        var w = Make(text, out var buttons);
        bool result = false;
        var yes = new Button { Content = yesText ?? T.Yes };
        var no = new Button { Content = noText ?? T.No, IsCancel = true, IsDefault = true };
        yes.Click += (_, _) => { result = true; w.Close(); };
        no.Click += (_, _) => w.Close();
        buttons.Children.Add(yes);
        buttons.Children.Add(no);
        await w.ShowDialog(owner);
        return result;
    }
}
