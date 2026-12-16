// Horton Cam Desktop – a főablak elrendezései (a Horton SSH elrendezései alapján):
// Fluent (Windows 11), Kártyás (levegős), Kompakt (sűrű), Klasszikus. Bármikor váltható, azonnal.
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.Themes.Fluent;

namespace HortonCam.Desktop.Views;

/// <summary>A főablak részei (egyszer létrehozva, a logikájuk a MainWindow-ban); az elrendezés csak elhelyezi őket.</summary>
public sealed record MainParts(
    Control Menu,      // Nézet menü (elrendezés, téma)
    Button AddButton,  // + Új telefon párosítása
    Control Phones,    // a telefonok listája
    Control Autostart, // indítás a Windowszal
    Control Preview,   // élő előnézet
    Control Status,    // állapotsor (szöveg)
    Control Settings,  // a kijelölt telefon beállításai (szakaszok)
    Control Empty);    // „még nincs telefon” üzenet a jobb oldalon

public abstract class MainLayout
{
    public const string Fluent = "fluent";
    public const string Cards = "cards";
    public const string Compact = "compact";
    public const string Classic = "classic";

    /// <summary>A menü sorrendje.</summary>
    public static readonly string[] Ids = { Fluent, Cards, Compact, Classic };

    public static MainLayout Create(string? id) => Current = id switch
    {
        Cards => new CardsLayout(),
        Compact => new CompactLayout(),
        Classic => new ClassicLayout(),
        _ => new FluentLayout(),
    };

    /// <summary>A főablak elrendezése (a párbeszédablakok is ehhez igazodnak).</summary>
    public static MainLayout? Current { get; private set; }

    public abstract string Id { get; }
    public abstract Control Build(MainParts p);

    /// <summary>A telefonok kártyákon (avatar, állapotcímke) jelennek meg sima sorok helyett.</summary>
    public virtual bool PhoneCards => false;
    /// <summary>A beállítási szakaszok kártyákon.</summary>
    public virtual bool SectionCards => false;
    /// <summary>Sarkok kerekítése.</summary>
    public virtual double Radius => 6;

    /// <summary>Egy beállítási szakasz (cím + tartalom) az elrendezés kinézetével.</summary>
    public virtual Control Section(string title, Control content)
    {
        var head = new TextBlock { Text = title, FontWeight = FontWeight.SemiBold, FontSize = 13, Margin = new Thickness(0, 0, 0, 8) };
        Res(head, TextBlock.ForegroundProperty, "Horton.Muted");
        var sp = new StackPanel { Children = { head, content } };
        if (!SectionCards)
            return new Border { Padding = new Thickness(0, 6, 0, 10), BorderThickness = new Thickness(0, 0, 0, 1), BorderBrush = new SolidColorBrush(Color.Parse("#30808080")), Child = sp };
        var b = new Border { CornerRadius = new CornerRadius(Radius), BorderThickness = new Thickness(1), Padding = new Thickness(16, 14), Child = sp };
        Res(b, Border.BackgroundProperty, "Horton.Card");
        Res(b, Border.BorderBrushProperty, "Horton.CardBorder");
        return b;
    }

    /// <summary>Egy párbeszédablak (nem a főablak) az elrendezés színeivel és kerekítésével. Klasszikus: semmi.</summary>
    public virtual void StyleDialog(Window w) { }

    protected static void DialogLook(Window w, double radius)
    {
        Res(w, TemplatedControl.BackgroundProperty, "Horton.Ground");
        foreach (var style in new Style[]
                 {
                     new(x => x.OfType<Button>()), new(x => x.OfType<ToggleButton>()), new(x => x.OfType<TextBox>()),
                     new(x => x.OfType<ComboBox>()),
                 })
        {
            style.Setters.Add(new Setter(TemplatedControl.CornerRadiusProperty, new CornerRadius(radius)));
            w.Styles.Add(style);
        }
    }

    /// <summary>Egy tulajdonság a téma erőforrásához kötve (követi a világos / sötét módot).</summary>
    public static void Res(Control c, AvaloniaProperty property, string key) =>
        c.Bind(property, c.GetResourceObservable(key));

    /// <summary>Az elrendezések saját színei, témaváltozatonként („Horton.” kezdetű kulcsok).</summary>
    protected static void AddColors(Dictionary<string, (string Light, string Dark)> colors)
    {
        var res = Application.Current!.Resources;
        foreach (var variant in new[] { ThemeVariant.Light, ThemeVariant.Dark })
        {
            if (!res.ThemeDictionaries.TryGetValue(variant, out var provider) || provider is not ResourceDictionary dict)
            {
                dict = new ResourceDictionary();
                res.ThemeDictionaries[variant] = dict;
            }
            foreach (var (key, v) in colors)
                dict[key] = new SolidColorBrush(Color.Parse(variant == ThemeVariant.Dark ? v.Dark : v.Light));
        }
    }

    /// <summary>Közös színek (minden elrendezés felülírhatja).</summary>
    protected static void BaseColors() => AddColors(new()
    {
        ["Horton.Ground"] = ("#F3F3F3", "#202020"),
        ["Horton.Card"] = ("#FBFBFB", "#2B2B2B"),
        ["Horton.CardBorder"] = ("#E0E0E0", "#3A3A3A"),
        ["Horton.Muted"] = ("#5B6673", "#A0A8B0"),
        ["Horton.Line"] = ("#D8D8D8", "#3A3A3A"),
        ["Horton.Sel"] = ("#DCE8F0", "#2F3E4A"),
        ["Horton.Avatar"] = ("#E3ECF3", "#2B3A47"),
        ["Horton.AvatarText"] = ("#2C4A5E", "#B9D3E3"),
    });

    protected static void Dock(Control c, Avalonia.Controls.Dock d) => DockPanel.SetDock(c, d);

    protected static void Cell(Control c, int col, int row = 0)
    {
        Grid.SetColumn(c, col);
        Grid.SetRow(c, row);
    }

    /// <summary>A jobb oldal: előnézet, állapot, beállítások (görgethető).</summary>
    protected static Control RightSide(MainParts p, double spacing)
    {
        var sp = new StackPanel { Spacing = spacing, Children = { p.Empty, p.Preview, p.Status, p.Settings } };
        return new ScrollViewer { Content = sp, HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled };
    }
}

/// <summary>A puritán első változat: bal oldalt lista, jobbra a részletek.</summary>
public sealed class ClassicLayout : MainLayout
{
    public override string Id => Classic;

    public override Control Build(MainParts p)
    {
        BaseColors();
        var left = new DockPanel { Margin = new Thickness(12) };
        var top = new StackPanel { Spacing = 8, Children = { p.AddButton } };
        Dock(top, Avalonia.Controls.Dock.Top);
        Dock(p.Autostart, Avalonia.Controls.Dock.Bottom);
        left.Children.Add(top);
        left.Children.Add(p.Autostart);
        p.Phones.Margin = new Thickness(0, 8);
        left.Children.Add(p.Phones);

        var grid = new Grid { ColumnDefinitions = new ColumnDefinitions("260,*") };
        var leftBox = new Border { Child = left, BorderThickness = new Thickness(0, 0, 1, 0) };
        Res(leftBox, Border.BorderBrushProperty, "Horton.Line");
        var right = RightSide(p, 10);
        right.Margin = new Thickness(20, 12);
        Cell(leftBox, 0);
        Cell(right, 1);
        grid.Children.Add(leftBox);
        grid.Children.Add(right);

        var root = new DockPanel();
        Dock(p.Menu, Avalonia.Controls.Dock.Top);
        root.Children.Add(p.Menu);
        root.Children.Add(grid);
        return root;
    }
}

/// <summary>Windows 11 stílus: felső sáv, lekerekített panelek sötétebb alapon, kiemelt „+ Új” gomb.</summary>
public sealed class FluentLayout : MainLayout
{
    public override string Id => Fluent;
    public override bool SectionCards => true;
    public override double Radius => 8;
    public override void StyleDialog(Window w) => DialogLook(w, 6);

    public override Control Build(MainParts p)
    {
        BaseColors();
        AddColors(new()
        {
            ["Horton.Ground"] = ("#E6E9ED", "#16181C"),
            ["Horton.Card"] = ("#F8F9FA", "#23272D"),
            ["Horton.CardBorder"] = ("#D5DAE0", "#2E333A"),
        });
        var root = new DockPanel();
        Res(root, Panel.BackgroundProperty, "Horton.Ground");

        var title = new TextBlock { Text = "Horton Cam", FontSize = 18, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center };
        var top = new Grid { ColumnDefinitions = new ColumnDefinitions("*,Auto"), Margin = new Thickness(16, 8, 10, 0) };
        Cell(title, 0);
        Cell(p.Menu, 1);
        top.Children.Add(title);
        top.Children.Add(p.Menu);
        Dock(top, Avalonia.Controls.Dock.Top);
        root.Children.Add(top);

        p.AddButton.Classes.Add("accent");
        p.AddButton.HorizontalAlignment = HorizontalAlignment.Stretch;
        p.AddButton.HorizontalContentAlignment = HorizontalAlignment.Center;
        var left = new DockPanel();
        Dock(p.AddButton, Avalonia.Controls.Dock.Top);
        Dock(p.Autostart, Avalonia.Controls.Dock.Bottom);
        left.Children.Add(p.AddButton);
        left.Children.Add(p.Autostart);
        p.Phones.Margin = new Thickness(0, 10);
        left.Children.Add(p.Phones);
        var leftCard = Card(left, new Thickness(12));

        var right = RightSide(p, 12);
        right.Margin = new Thickness(4, 0, 0, 0);

        var grid = new Grid { ColumnDefinitions = new ColumnDefinitions("270,12,*"), Margin = new Thickness(12) };
        Cell(leftCard, 0);
        Cell(right, 2);
        grid.Children.Add(leftCard);
        grid.Children.Add(right);
        root.Children.Add(grid);
        return root;
    }

    private static Border Card(Control content, Thickness padding)
    {
        var b = new Border { CornerRadius = new CornerRadius(10), BorderThickness = new Thickness(1), Padding = padding, Child = content };
        Res(b, Border.BackgroundProperty, "Horton.Card");
        Res(b, Border.BorderBrushProperty, "Horton.CardBorder");
        return b;
    }
}

/// <summary>Levegős, kártyás: sötét ikonsáv bal oldalt, a telefonok kártyákon, nagy lekerekített panelek.</summary>
public sealed class CardsLayout : MainLayout
{
    public override string Id => Cards;
    public override bool PhoneCards => true;
    public override bool SectionCards => true;
    public override double Radius => 14;
    public override void StyleDialog(Window w) => DialogLook(w, 10);

    public override Control Build(MainParts p)
    {
        BaseColors();
        AddColors(new()
        {
            ["Horton.Ground"] = ("#EEF1F4", "#14181D"),
            ["Horton.Side"] = ("#F7F9FB", "#1A1F25"),
            ["Horton.Card"] = ("#FFFFFF", "#222830"),
            ["Horton.CardBorder"] = ("#DCE2E8", "#2E3640"),
            ["Horton.Line"] = ("#DCE2E8", "#262C34"),
            ["Horton.Rail"] = ("#17212B", "#0F151B"),
            ["Horton.Muted"] = ("#5B6673", "#93A0AD"),
        });
        var root = new DockPanel();
        Res(root, Panel.BackgroundProperty, "Horton.Ground");

        // Bal: sötét ikonsáv a logóval és a Nézet menüvel.
        var logo = new Border
        {
            Width = 38, Height = 38, CornerRadius = new CornerRadius(11), Margin = new Thickness(0, 6, 0, 0),
            Background = new SolidColorBrush(Color.Parse("#3F6680")),
            Child = new PathIcon { Data = Icons.Camera, Width = 20, Height = 20, Foreground = Brushes.White },
        };
        var rail = new DockPanel { Width = 64, Margin = new Thickness(0, 12) };
        p.Menu.HorizontalAlignment = HorizontalAlignment.Center;
        Dock(p.Menu, Avalonia.Controls.Dock.Bottom);
        rail.Children.Add(p.Menu);
        rail.Children.Add(new StackPanel { HorizontalAlignment = HorizontalAlignment.Center, Children = { logo } });
        var railBox = new Border { Child = rail };
        Res(railBox, Border.BackgroundProperty, "Horton.Rail");
        Dock(railBox, Avalonia.Controls.Dock.Left);
        root.Children.Add(railBox);

        // Telefonok oszlop
        p.AddButton.Classes.Add("accent");
        p.AddButton.HorizontalAlignment = HorizontalAlignment.Stretch;
        p.AddButton.HorizontalContentAlignment = HorizontalAlignment.Center;
        p.AddButton.CornerRadius = new CornerRadius(10);
        p.AddButton.Padding = new Thickness(12, 9);
        var head = new TextBlock { Text = T.Phones, FontSize = 20, FontWeight = FontWeight.SemiBold, Margin = new Thickness(0, 0, 0, 12) };
        var col = new DockPanel { Margin = new Thickness(16) };
        var top = new StackPanel { Children = { head, p.AddButton } };
        Dock(top, Avalonia.Controls.Dock.Top);
        Dock(p.Autostart, Avalonia.Controls.Dock.Bottom);
        col.Children.Add(top);
        col.Children.Add(p.Autostart);
        p.Phones.Margin = new Thickness(0, 14);
        col.Children.Add(p.Phones);
        var colBox = new Border { BorderThickness = new Thickness(1), CornerRadius = new CornerRadius(16), Margin = new Thickness(12, 12, 0, 12), Child = col };
        Res(colBox, Border.BackgroundProperty, "Horton.Side");
        Res(colBox, Border.BorderBrushProperty, "Horton.Line");

        var right = RightSide(p, 14);
        right.Margin = new Thickness(0, 12, 12, 12);
        var grid = new Grid { ColumnDefinitions = new ColumnDefinitions("320,14,*") };
        Cell(colBox, 0);
        Cell(right, 2);
        grid.Children.Add(colBox);
        grid.Children.Add(right);
        root.Children.Add(grid);
        return root;
    }
}

/// <summary>Sűrű (IDE-szerű): vékony felső sáv, keskeny oldalpanel, állapotsor a kiemelőszínben.</summary>
public sealed class CompactLayout : MainLayout
{
    public override string Id => Compact;
    public override double Radius => 3;
    public override void StyleDialog(Window w) => DialogLook(w, 3);

    public override Control Build(MainParts p)
    {
        BaseColors();
        AddColors(new()
        {
            ["Horton.Ground"] = ("#F3F4F6", "#181A1F"),
            ["Horton.Bar"] = ("#E4E7EB", "#121418"),
            ["Horton.Side"] = ("#ECEEF1", "#1B1E23"),
            ["Horton.Line"] = ("#D3D8DE", "#262A31"),
            ["Horton.StatusBar"] = ("#3F6680", "#3F6680"),
        });
        var root = new DockPanel();
        Res(root, Panel.BackgroundProperty, "Horton.Ground");

        var title = new TextBlock { Text = "Horton Cam Desktop", FontSize = 12, Opacity = 0.8, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 0) };
        var topGrid = new Grid { ColumnDefinitions = new ColumnDefinitions("Auto,*,Auto") };
        Cell(title, 0);
        Cell(p.AddButton, 2);
        topGrid.Children.Add(title);
        var right = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 4, Children = { p.AddButton, p.Menu } };
        Cell(right, 2);
        topGrid.Children.Add(right);
        var topBar = new Border { Padding = new Thickness(4, 2, 6, 2), BorderThickness = new Thickness(0, 0, 0, 1), Child = topGrid };
        Res(topBar, Border.BackgroundProperty, "Horton.Bar");
        Res(topBar, Border.BorderBrushProperty, "Horton.Line");
        Dock(topBar, Avalonia.Controls.Dock.Top);
        root.Children.Add(topBar);

        // Alul: állapotsor a kiemelőszínben (a kijelölt telefon állapota).
        var statusBar = new Border { Padding = new Thickness(10, 3), Child = p.Status };
        Res(statusBar, Border.BackgroundProperty, "Horton.StatusBar");
        if (p.Status is TextBlock tb)
        {
            tb.Foreground = Brushes.White;
            tb.FontSize = 12;
        }
        Dock(statusBar, Avalonia.Controls.Dock.Bottom);
        root.Children.Add(statusBar);

        var side = new DockPanel { Margin = new Thickness(6) };
        Dock(p.Autostart, Avalonia.Controls.Dock.Bottom);
        side.Children.Add(p.Autostart);
        side.Children.Add(p.Phones);
        var sideBox = new Border { BorderThickness = new Thickness(0, 0, 1, 0), Child = side };
        Res(sideBox, Border.BackgroundProperty, "Horton.Side");
        Res(sideBox, Border.BorderBrushProperty, "Horton.Line");

        var sp = new StackPanel { Spacing = 6, Children = { p.Empty, p.Preview, p.Settings } };
        var scroll = new ScrollViewer { Content = sp, Margin = new Thickness(12, 8), HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled };
        var grid = new Grid { ColumnDefinitions = new ColumnDefinitions("230,*") };
        Cell(sideBox, 0);
        Cell(scroll, 1);
        grid.Children.Add(sideBox);
        grid.Children.Add(scroll);
        root.Children.Add(grid);
        return root;
    }
}

/// <summary>Ikonok (24x24-es útvonalak).</summary>
public static class Icons
{
    public static readonly Geometry Camera = Geometry.Parse("M4,7 H14 A2,2 0 0 1 16,9 V10.5 L20,8 V16 L16,13.5 V15 A2,2 0 0 1 14,17 H4 A2,2 0 0 1 2,15 V9 A2,2 0 0 1 4,7 Z");
    public static readonly Geometry Palette = Geometry.Parse("M12,3 A9,9 0 1 0 12,21 C13,21 13.5,20 13,19 C12.5,18 13,17 14,17 H16 A5,5 0 0 0 21,12 C21,7 17,3 12,3 Z");
    public static readonly Geometry Phone = Geometry.Parse("M8,2 H16 A2,2 0 0 1 18,4 V20 A2,2 0 0 1 16,22 H8 A2,2 0 0 1 6,20 V4 A2,2 0 0 1 8,2 Z M8,4 V18 H16 V4 Z");
}
