// Horton Cam Desktop – elrendezés választása (első indításkor egyszer; később: Nézet → Elrendezés)
// A Horton SSH elrendezés-választója alapján. SPDX-License-Identifier: GPL-2.0-or-later
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Immutable;

namespace HortonCam.Desktop.Views;

public static class LayoutPicker
{
    /// <summary>A választott elrendezés, vagy null, ha választás nélkül zárták be.</summary>
    public static async Task<string?> Ask(Window owner)
    {
        string? chosen = null;
        var win = new Window
        {
            Title = T.LpTitle,
            Icon = App.Icon,
            SizeToContent = SizeToContent.WidthAndHeight,
            CanResize = false,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            ShowInTaskbar = false,
        };
        var tiles = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 12, Margin = new Thickness(0, 16, 0, 0) };
        foreach (var id in MainLayout.Ids)
        {
            var lid = id;
            var text = new StackPanel { Spacing = 6 };
            text.Children.Add(Preview(lid));
            text.Children.Add(new TextBlock { Text = T.LayoutName(lid), FontWeight = FontWeight.SemiBold, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 4, 0, 0) });
            text.Children.Add(new TextBlock { Text = T.LayoutDesc(lid), FontSize = 12, Opacity = 0.8, TextWrapping = TextWrapping.Wrap });
            var tile = new Button
            {
                Width = 224, Padding = new Thickness(12), VerticalAlignment = VerticalAlignment.Stretch,
                VerticalContentAlignment = VerticalAlignment.Top, HorizontalContentAlignment = HorizontalAlignment.Stretch,
                Content = text,
            };
            tile.Click += (_, _) => { chosen = lid; win.Close(); };
            tiles.Children.Add(tile);
        }
        var root = new StackPanel { Margin = new Thickness(24) };
        root.Children.Add(new TextBlock { Text = T.LpTitle, FontSize = 20, FontWeight = FontWeight.SemiBold });
        root.Children.Add(new TextBlock { Text = T.LpText, TextWrapping = TextWrapping.Wrap, MaxWidth = 900, HorizontalAlignment = HorizontalAlignment.Left, Margin = new Thickness(0, 6, 0, 0) });
        root.Children.Add(tiles);
        win.Content = root;
        await win.ShowDialog(owner);
        return chosen;
    }

    // ---- kis vázlatok (rögzített színek: a kinézetet mutatják, nem az aktuális témát)

    private const double W = 200, H = 120;

    private static Control Preview(string id)
    {
        var c = new Canvas { Width = W, Height = H };
        switch (id)
        {
            case MainLayout.Fluent:
                R(c, 0, 0, W, H, "#16181C");
                R(c, 6, 4, 40, 6, "#5C636B", 2);
                R(c, 176, 4, 18, 6, "#2B3036", 2);
                R(c, 6, 16, 56, 98, "#23272D", 5);
                R(c, 10, 21, 48, 8, "#3F6680", 3);
                for (int i = 0; i < 3; i++) Phone(c, 10, 34 + i * 14, i == 0);
                R(c, 68, 16, 126, 62, "#0F1114", 5);
                Scene(c, 74, 22, 114, 50);
                R(c, 68, 82, 126, 32, "#23272D", 5);
                for (int i = 0; i < 3; i++) R(c, 74, 88 + i * 8, 60 + i * 12, 3, "#4A525B", 1);
                break;
            case MainLayout.Cards:
                R(c, 0, 0, W, H, "#EEF1F4");
                R(c, 0, 0, 18, H, "#17212B");
                R(c, 4, 5, 10, 10, "#3F6680", 3);
                R(c, 22, 6, 62, 108, "#F7F9FB", 7);
                R(c, 26, 10, 54, 9, "#3F6680", 3);
                for (int i = 0; i < 3; i++)
                {
                    R(c, 26, 24 + i * 22, 54, 18, "#FFFFFF", 5);
                    R(c, 29, 28 + i * 22, 10, 10, "#E3ECF3", 5);
                    R(c, 42, 29 + i * 22, 26, 3, "#5B6673", 1);
                    R(c, 42, 34 + i * 22, 14, 3, i == 0 ? "#2EA043" : "#D29922", 1);
                }
                R(c, 88, 6, 106, 64, "#10161D", 8);
                Scene(c, 94, 12, 94, 52);
                R(c, 88, 74, 106, 40, "#FFFFFF", 8);
                for (int i = 0; i < 3; i++) R(c, 94, 81 + i * 9, 50 + i * 10, 3, "#9AA4AE", 1);
                break;
            case MainLayout.Compact:
                R(c, 0, 0, W, H, "#181A1F");
                R(c, 0, 0, W, 9, "#121418");
                R(c, 150, 2, 30, 5, "#3F6680", 1);
                R(c, 0, 9, 52, 101, "#1B1E23");
                for (int i = 0; i < 5; i++) R(c, 4, 14 + i * 9, 40, 4, i == 0 ? "#6A93AB" : "#4A505A", 1);
                R(c, 58, 14, 136, 52, "#0E1013", 2);
                Scene(c, 62, 18, 128, 44);
                for (int i = 0; i < 5; i++) R(c, 58, 72 + i * 7, 70 + i % 2 * 30, 3, "#4A505A", 1);
                R(c, 0, 110, W, 10, "#3F6680");
                R(c, 4, 113, 60, 4, "#D8E4EC", 1);
                break;
            default:
                R(c, 0, 0, W, H, "#202020");
                R(c, 0, 0, W, 9, "#2B2B2B");
                R(c, 4, 2, 24, 5, "#6B6B6B", 1);
                R(c, 0, 9, 60, 111, "#262626");
                R(c, 4, 13, 52, 8, "#3A3A3A", 2);
                for (int i = 0; i < 3; i++) R(c, 4, 26 + i * 10, 46, 6, i == 0 ? "#3F6680" : "#333333", 1);
                R(c, 60, 9, 1, 111, "#3A3A3A");
                R(c, 66, 14, 120, 60, "#000000");
                Scene(c, 70, 18, 112, 52);
                for (int i = 0; i < 4; i++) R(c, 66, 80 + i * 9, 80, 4, "#555555", 1);
                break;
        }
        return new Border { CornerRadius = new CornerRadius(6), ClipToBounds = true, Child = c, BorderThickness = new Thickness(1), BorderBrush = new ImmutableSolidColorBrush(Color.Parse("#40808080")) };
    }

    /// <summary>Egy „kameraképet” jelző kis jelenet: égbolt, domb, nap.</summary>
    private static void Scene(Canvas c, double x, double y, double w, double h)
    {
        R(c, x, y, w, h, "#2C4A5E", 2);
        R(c, x, y + h * 0.62, w, h * 0.38, "#3B6B4C", 2);
        R(c, x + w * 0.72, y + h * 0.15, h * 0.22, h * 0.22, "#E3B341", h * 0.11);
        R(c, x + 3, y + 3, 16, 4, "#2EA043", 2);
    }

    private static void Phone(Canvas c, double x, double y, bool live)
    {
        R(c, x, y, 7, 10, "#4A525B", 2);
        R(c, x + 10, y + 2, 30, 3, "#8A939C", 1);
        R(c, x + 10, y + 7, 12, 2, live ? "#2EA043" : "#D29922", 1);
    }

    private static void R(Canvas c, double x, double y, double w, double h, string color, double radius = 0)
    {
        var b = new Border { Width = w, Height = h, CornerRadius = new CornerRadius(radius), Background = new ImmutableSolidColorBrush(Color.Parse(color)) };
        Canvas.SetLeft(b, x);
        Canvas.SetTop(b, y);
        c.Children.Add(b);
    }
}
