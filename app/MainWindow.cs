// Horton Cam Desktop – főablak: telefonok, előnézet, beállítások; a kinézetet az elrendezés adja (Views/Layouts.cs)
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Shapes;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Avalonia.Threading;
using HortonCam.Desktop.Core;
using HortonCam.Desktop.UI;
using HortonCam.Desktop.Views;

namespace HortonCam.Desktop;

public sealed class MainWindow : Window
{
    private readonly Controller _ctl;
    private MainLayout _layout = MainLayout.Create(MainLayout.Fluent);

    // Az elrendezések között újrahasznosított vezérlők (a logikájuk itt van)
    private readonly Button _add = new() { Content = T.AddPhone };
    private readonly CheckBox _autostart = new() { Content = T.Autostart };
    private readonly TextBlock _empty = new() { Text = T.NoPhones, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 24), FontSize = 15 };
    private readonly TextBlock _status = new() { TextWrapping = TextWrapping.Wrap, FontWeight = FontWeight.SemiBold };
    private readonly Image _preview = new() { Stretch = Stretch.Uniform, MaxWidth = 800 };
    private readonly WriteableBitmap _bmp = new(new PixelSize(Native.PreviewW, Native.PreviewH), new Vector(96, 96),
        PixelFormat.Bgra8888, AlphaFormat.Opaque);
    private readonly TextBox _camName = new() { MaxLength = 60, MinWidth = 280 };
    private readonly Button _rename = new() { Content = T.Rename };
    private readonly ComboBox _rotation = new() { MinWidth = 280 };
    private readonly CheckBox _flipH = new() { Content = T.FlipH };
    private readonly CheckBox _flipV = new() { Content = T.FlipV };
    private readonly ComboBox _lens = new() { MinWidth = 280 };
    private readonly CheckBox _light = new() { Content = T.Light };
    private readonly CheckBox _fill = new() { Content = T.Fill };
    // Képbeállítások (telefon-app 0.6+): a telefon a gazda, itt csak változtatást kérünk
    private readonly StackPanel _imagePanel = new() { Spacing = 8 };
    private readonly StackPanel _evRow = new() { Spacing = 4 };
    private readonly TextBlock _evText = new() { FontSize = 12, Opacity = 0.8 };
    private readonly Slider _ev = new() { MinWidth = 260, IsSnapToTickEnabled = true, VerticalAlignment = VerticalAlignment.Center };
    private readonly Button _evReset = new() { Content = T.EvReset, VerticalAlignment = VerticalAlignment.Center };
    private readonly CheckBox _aeLock = new() { Content = T.AeLock };
    private readonly CheckBox _awbLock = new() { Content = T.AwbLock };
    private readonly CheckBox _focusLock = new() { Content = T.FocusLock };
    private readonly CheckBox _stab = new() { Content = T.Stabilization };
    private readonly TextBlock _imageOld = new() { Text = T.ImageOldApp, TextWrapping = TextWrapping.Wrap, FontSize = 12, Opacity = 0.7 };
    private long _imageHoldUntil; // a felhasználó épp állít: a telefon (késve érkező) jelentése ne írja felül
    private readonly Button _unpair = new() { Content = T.Unpair, Foreground = Brushes.IndianRed };
    private readonly TextBlock _previewNote = new() { Text = T.PreviewNote, FontSize = 12, Opacity = 0.7 };

    // Frissítés: sáv az ablak tetején, ha új verzió érhető el
    private readonly Border _banner = new() { IsVisible = false, Padding = new Thickness(14, 8) };
    private readonly TextBlock _bannerText = new() { VerticalAlignment = VerticalAlignment.Center, FontWeight = FontWeight.SemiBold };
    private readonly Button _bannerInstall = new() { Content = T.UpdInstall };
    private readonly Button _bannerDetails = new() { Content = T.UpdDetails };
    private readonly Button _bannerLater = new() { Content = T.UpdLater };
    private Updater.Release? _update;
    private bool _updating;

    // Elrendezésenként újraépülő részek
    private StackPanel _phoneList = new();
    private Border _chip = new();
    private Control _previewBox = new Border();
    private Control _settings = new StackPanel();

    private int _selSlot = -1;
    private long _previewSeq;
    private int _previewSlot = -1;
    private List<string> _lensIds = new();
    private bool _loading;
    private bool _exiting;
    private readonly Dictionary<int, Native.StatusInfo> _st = new();

    private static readonly int[] RotModes = { -1, 0, 90, 180, 270 };

    public MainWindow(Controller ctl)
    {
        _ctl = ctl;
        Title = T.AppName;
        Icon = App.Icon;
        Width = 1100;
        Height = 780;
        MinWidth = 860;
        MinHeight = 580;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        _preview.Source = _bmp;
        _rotation.ItemsSource = new[] { T.RotAuto, "0°", "90°", "180°", "270°" };

        _add.Click += async (_, _) => await PairNew();
        _autostart.IsChecked = Autostart.IsEnabled();
        _autostart.IsCheckedChanged += (_, _) => Autostart.Set(_autostart.IsChecked == true);
        _rename.Click += (_, _) =>
        {
            if (Selected is { } p && !_ctl.Rename(p, _camName.Text ?? ""))
                _camName.Text = p.CameraName;
        };
        _rotation.SelectionChanged += (_, _) => SaveView();
        _flipH.IsCheckedChanged += (_, _) => SaveView();
        _flipV.IsCheckedChanged += (_, _) => SaveView();
        _lens.SelectionChanged += (_, _) => SaveView();
        _light.IsCheckedChanged += (_, _) => SaveView();
        _evRow.Children.Add(_evText);
        _evRow.Children.Add(new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, Children = { _ev, _evReset } });
        _imagePanel.Children.Add(new TextBlock { Text = T.ImageTitle, FontSize = 12, Opacity = 0.8 });
        _imagePanel.Children.Add(_evRow);
        foreach (var cb in new[] { _aeLock, _awbLock, _focusLock, _stab })
            cb.Margin = new Thickness(0, 0, 16, 0);
        _imagePanel.Children.Add(new WrapPanel { Orientation = Orientation.Horizontal, Children = { _aeLock, _awbLock, _focusLock, _stab } });
        _imagePanel.Children.Add(new TextBlock { Text = T.ImageNote, TextWrapping = TextWrapping.Wrap, FontSize = 12, Opacity = 0.7 });
        _imagePanel.IsVisible = false;
        _imageOld.IsVisible = false;
        _ev.ValueChanged += (_, _) => SaveImage();
        _evReset.Click += (_, _) => _ev.Value = 0;
        foreach (var cb in new[] { _aeLock, _awbLock, _focusLock, _stab })
            cb.IsCheckedChanged += (_, _) => SaveImage();
        _fill.IsCheckedChanged += (_, _) =>
        {
            if (!_loading && Selected is { } p)
                _ctl.SetFill(p, _fill.IsChecked == true);
        };
        _unpair.Click += async (_, _) =>
        {
            if (Selected is { } p && await Dialogs.Confirm(this, T.UnpairConfirm(p.CameraName)))
                _ctl.Unpair(p);
        };

        _ctl.PhonesChanged += () => { RebuildPhones(); LoadSelected(); };
        _ctl.PhoneViewChanged += p =>
        {
            if (p.Slot == _selSlot)
                LoadSelected();
        };
        _ctl.Error += async msg => await Dialogs.ShowMessage(this, msg);
        AppTheme.Changed += () => RebuildPhones();

        Closing += (_, e) =>
        {
            if (_exiting)
                return;
            e.Cancel = true; // bezárás = a tálcára
            Hide();
            UpdatePreview();
        };
        PropertyChanged += (_, e) =>
        {
            // Kis méretre tett ablak: el is tűnik a tálcáról, csak az óra melletti ikon marad.
            if (e.Property == WindowStateProperty && WindowState == WindowState.Minimized && !_exiting)
            {
                Hide();
                WindowState = WindowState.Normal; // a következő megnyitáskor normál méretben jöjjön elő
            }
            if (e.Property == WindowStateProperty || e.Property == IsVisibleProperty)
                UpdatePreview();
        };

        var bannerRow = new DockPanel();
        var bannerButtons = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, Children = { _bannerInstall, _bannerDetails, _bannerLater } };
        DockPanel.SetDock(bannerButtons, Dock.Right);
        bannerRow.Children.Add(bannerButtons);
        bannerRow.Children.Add(_bannerText);
        _banner.Child = bannerRow;
        _banner.Background = new SolidColorBrush(Color.Parse("#3F6680"));
        _bannerText.Foreground = Brushes.White;
        _bannerInstall.Classes.Add("accent");
        _bannerInstall.Click += async (_, _) => await InstallUpdate();
        _bannerDetails.Click += (_, _) => { if (_update != null) Updater.OpenPage(_update.PageUrl); };
        _bannerLater.Click += (_, _) => _banner.IsVisible = false;

        ApplyLayout(_ctl.Settings.Layout ?? MainLayout.Fluent);
        _selSlot = _ctl.Settings.Phones.FirstOrDefault()?.Slot ?? -1;
        RebuildPhones();
        LoadSelected();
        new DispatcherTimer(TimeSpan.FromSeconds(1), DispatcherPriority.Background, (_, _) => RefreshStatus()).Start();
        new DispatcherTimer(TimeSpan.FromMilliseconds(66), DispatcherPriority.Render, (_, _) => PullPreview()).Start();
        // Frissítéskeresés: indulás után kicsivel, majd félóránként megnézzük, esedékes-e (naponta egyszer).
        DispatcherTimer.RunOnce(() => _ = CheckUpdates(false), TimeSpan.FromSeconds(10));
        new DispatcherTimer(TimeSpan.FromMinutes(30), DispatcherPriority.Background, (_, _) => _ = CheckUpdates(false)).Start();
    }

    public void ShowAndActivate()
    {
        Show();
        if (WindowState == WindowState.Minimized)
            WindowState = WindowState.Normal;
        Activate();
        _autostart.IsChecked = Autostart.IsEnabled();
        UpdatePreview();
        AskLayoutOnce();
    }

    public void PrepareExit()
    {
        _exiting = true;
        SetPreviewSlot(-1);
        Close();
    }

    private Phone? Selected => _ctl.Settings.Phones.FirstOrDefault(p => p.Slot == _selSlot);

    // ================================================================ elrendezés

    private bool _layoutAsked;

    /// <summary>Első megnyitáskor (egyszer) megkérdezzük, melyik elrendezés tetszik.</summary>
    private async void AskLayoutOnce()
    {
        if (_layoutAsked)
            return;
        _layoutAsked = true;
        if (_ctl.Settings.Layout == null)
        {
            var id = await LayoutPicker.Ask(this) ?? MainLayout.Fluent;
            _ctl.SetLayout(id);
            ApplyLayout(id);
        }
        if (!_ctl.Settings.UpdateCheckAsked)
        {
            bool yes = await Dialogs.Confirm(this, T.UpdAsk);
            _ctl.SetUpdateCheck(yes);
            ApplyLayout(_layout.Id); // a menü pipája
            if (yes)
                await CheckUpdates(false);
        }
    }

    // ================================================================ frissítés

    /// <summary>Új verzió keresése. manual: a menüből (akkor is szól, ha nincs újabb, és hibát is mutat).</summary>
    private async System.Threading.Tasks.Task CheckUpdates(bool manual)
    {
        if (_updating || (!manual && !Updater.AutoCheckDue(_ctl.Settings)))
            return;
        try
        {
            var r = await Updater.GetLatestAsync();
            _ctl.SetLastUpdateCheck(DateTime.Now);
            if (r != null && Updater.IsNewer(r))
            {
                _update = r;
                _bannerText.Text = T.UpdAvailable(r.Version.ToString());
                _bannerInstall.IsEnabled = true;
                _banner.IsVisible = true;
                Log.Write($"Új verzió érhető el: {r.Version}");
            }
            else if (manual)
            {
                await Dialogs.ShowMessage(this, T.UpdNone);
            }
        }
        catch (Exception e)
        {
            Log.Write($"Frissítéskeresés sikertelen: {e.Message}");
            if (manual)
                await Dialogs.ShowMessage(this, T.UpdFailed(e.Message));
        }
    }

    private async System.Threading.Tasks.Task InstallUpdate()
    {
        if (_update == null || _updating)
            return;
        _updating = true;
        _bannerInstall.IsEnabled = false;
        try
        {
            var progress = new Progress<int>(pct => _bannerText.Text = T.UpdDownloading(pct));
            if (await Updater.InstallAsync(_update, progress))
            {
                Log.Write($"Frissítés indul: {_update.Version}");
                App.ExitApp(); // a telepítő bezárja és a végén újraindítja a programot
                return;
            }
            await Dialogs.ShowMessage(this, T.UpdUacDeclined);
        }
        catch (Updater.NotSignedException e)
        {
            Log.Write($"Frissítés elutasítva: {e.Message}");
            await Dialogs.ShowMessage(this, e.Message);
            Updater.OpenPage(_update.PageUrl);
        }
        catch (Exception e)
        {
            Log.Write($"Frissítés sikertelen: {e.Message}");
            await Dialogs.ShowMessage(this, T.UpdFailed(e.Message));
        }
        finally
        {
            _updating = false;
            if (_update != null)
                _bannerText.Text = T.UpdAvailable(_update.Version.ToString());
            _bannerInstall.IsEnabled = true;
        }
    }

    private void ApplyLayout(string id)
    {
        foreach (var c in new Control[] { _banner, _add, _autostart, _empty, _status, _preview, _camName, _rename, _rotation, _flipH, _flipV, _lens, _light, _imagePanel, _imageOld, _fill, _unpair, _previewNote })
            Detach(c);
        _layout = MainLayout.Create(id);

        // a vezérlők elrendezés-függő beállításai alapra
        _add.Classes.Remove("accent");
        _add.ClearValue(Button.CornerRadiusProperty);
        _add.ClearValue(Button.PaddingProperty);
        _add.ClearValue(HorizontalAlignmentProperty);
        _add.ClearValue(HorizontalContentAlignmentProperty);
        _status.ClearValue(TextBlock.ForegroundProperty);
        _status.ClearValue(TextBlock.FontSizeProperty);

        _phoneList = new StackPanel { Spacing = _layout.PhoneCards ? 10 : 2 };
        var phones = new ScrollViewer { Content = _phoneList, HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled };
        _chip = new Border { HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top, Margin = new Thickness(10) };
        var previewGrid = new Grid { Children = { _preview, _chip } };
        _previewBox = new StackPanel
        {
            Spacing = 4,
            Children =
            {
                new Border
                {
                    Background = Brushes.Black, CornerRadius = new CornerRadius(_layout.Radius), ClipToBounds = true,
                    HorizontalAlignment = HorizontalAlignment.Left, Child = previewGrid,
                },
                _previewNote,
            },
        };
        _settings = BuildSettings();
        var menu = BuildMenu();
        var body = _layout.Build(new MainParts(menu, _add, phones, _autostart, _previewBox, _status, _settings, _empty));
        var root = new DockPanel();
        DockPanel.SetDock(_banner, Dock.Top);
        root.Children.Add(_banner);
        root.Children.Add(body);
        Content = root;
        RebuildPhones();
        LoadSelected();
    }

    /// <summary>Kiveszi a vezérlőt a régi szülőjéből (az új elrendezés újra elhelyezi).</summary>
    private static void Detach(Control c)
    {
        switch (c.Parent)
        {
            case Panel p:
                p.Children.Remove(c);
                break;
            case Decorator d:
                d.Child = null;
                break;
            case ContentControl cc:
                cc.Content = null;
                break;
        }
    }

    private Control BuildMenu()
    {
        var view = new MenuItem();
        if (_layout is CardsLayout)
            view.Header = new PathIcon { Data = Icons.Palette, Width = 20, Height = 20, Foreground = new SolidColorBrush(Color.Parse("#9FB0C0")) };
        else
            view.Header = T.MenuView;
        var layouts = new MenuItem { Header = T.MenuLayout };
        foreach (var id in MainLayout.Ids)
        {
            var lid = id;
            var mi = new MenuItem { Header = T.LayoutName(lid), ToggleType = MenuItemToggleType.Radio, GroupName = "layout", IsChecked = lid == _layout.Id };
            mi.Click += (_, _) =>
            {
                _ctl.SetLayout(lid);
                Dispatcher.UIThread.Post(() => ApplyLayout(lid)); // a menü bezárása után
            };
            layouts.Items.Add(mi);
        }
        var themes = new MenuItem { Header = T.MenuTheme };
        foreach (var m in AppTheme.Modes)
        {
            var mode = m;
            var mi = new MenuItem { Header = T.ThemeName(mode), ToggleType = MenuItemToggleType.Radio, GroupName = "theme", IsChecked = mode == AppTheme.Current };
            mi.Click += (_, _) =>
            {
                _ctl.SetTheme(mode);
                AppTheme.Apply(mode);
            };
            themes.Items.Add(mi);
        }
        view.Items.Add(layouts);
        view.Items.Add(themes);
        view.Items.Add(new Separator());
        var check = new MenuItem { Header = T.MenuCheckUpdate };
        check.Click += (_, _) => Dispatcher.UIThread.Post(() => _ = CheckUpdates(true));
        var auto = new MenuItem { Header = T.MenuAutoUpdate, ToggleType = MenuItemToggleType.CheckBox, IsChecked = _ctl.Settings.UpdateCheck };
        auto.Click += (_, _) =>
        {
            bool on = !_ctl.Settings.UpdateCheck;
            _ctl.SetUpdateCheck(on);
            auto.IsChecked = on;
        };
        view.Items.Add(check);
        view.Items.Add(auto);
        view.Items.Add(new Separator());
        var about = new MenuItem { Header = T.MenuAbout };
        about.Click += (_, _) => Dispatcher.UIThread.Post(async () =>
        {
            if (await Dialogs.Confirm(this, T.About(Updater.Current.ToString()), T.OpenGitHub, T.Close))
                Updater.OpenPage(Updater.ReleasesPage + "/");
        });
        view.Items.Add(about);
        return new Menu { Items = { view }, VerticalAlignment = VerticalAlignment.Center, Background = Brushes.Transparent };
    }

    private Control BuildSettings()
    {
        static Control Labeled(string label, Control c) =>
            new StackPanel { Spacing = 4, Children = { new TextBlock { Text = label, FontSize = 12, Opacity = 0.8 }, c } };

        var picture = new StackPanel
        {
            Spacing = 10,
            Children =
            {
                Labeled(T.Rotation, _rotation),
                new StackPanel { Orientation = Orientation.Horizontal, Spacing = 16, Children = { _flipH, _flipV } },
                _fill,
            },
        };
        var phone = new StackPanel { Spacing = 10, Children = { Labeled(T.Lens, _lens), _light, _imagePanel, _imageOld } };
        var camera = new StackPanel
        {
            Spacing = 10,
            Children =
            {
                Labeled(T.CameraName, new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, Children = { _camName, _rename } }),
                _unpair,
            },
        };
        var spacing = _layout.SectionCards ? 12 : 4;
        if (_layout.PhoneCards)
        {
            // Kártyás: a „Kép” és a „Telefon” kártya egymás mellett, ha elfér
            var wrap = new WrapPanel { Orientation = Orientation.Horizontal };
            var a = _layout.Section(T.SecPicture, picture);
            var b = _layout.Section(T.SecPhone, phone);
            a.Margin = new Thickness(0, 0, 12, 12);
            b.Margin = new Thickness(0, 0, 12, 12);
            a.Width = b.Width = 380;
            wrap.Children.Add(a);
            wrap.Children.Add(b);
            var c = _layout.Section(T.SecCamera, camera);
            c.Margin = new Thickness(0, 0, 12, 0);
            c.HorizontalAlignment = HorizontalAlignment.Left;
            c.Width = 772;
            return new StackPanel { Children = { wrap, c } };
        }
        return new StackPanel
        {
            Spacing = spacing,
            MaxWidth = 820,
            HorizontalAlignment = HorizontalAlignment.Left,
            Children = { _layout.Section(T.SecPicture, picture), _layout.Section(T.SecPhone, phone), _layout.Section(T.SecCamera, camera) },
        };
    }

    // ================================================================ telefonok listája

    private void RebuildPhones()
    {
        var phones = _ctl.Settings.Phones;
        if (phones.All(p => p.Slot != _selSlot))
            _selSlot = phones.FirstOrDefault()?.Slot ?? -1;
        _phoneList.Children.Clear();
        foreach (var p in phones)
            _phoneList.Children.Add(_layout.PhoneCards ? PhoneCard(p) : PhoneRow(p));
        bool any = phones.Count > 0;
        _empty.IsVisible = !any;
        _previewBox.IsVisible = any;
        _status.IsVisible = any || _layout is CompactLayout;
        _settings.IsVisible = any;
    }

    private Control PhoneRow(Phone p)
    {
        var st = Status(p.Slot);
        var dot = new Ellipse { Width = 9, Height = 9, Fill = new SolidColorBrush(StateColor(st)), VerticalAlignment = VerticalAlignment.Center };
        var names = new StackPanel
        {
            Children =
            {
                new TextBlock { Text = p.CameraName, FontWeight = FontWeight.SemiBold, TextTrimming = TextTrimming.CharacterEllipsis },
                new TextBlock { Text = $"{p.Name} · {StateText(st)}", FontSize = 12, Opacity = 0.7, TextTrimming = TextTrimming.CharacterEllipsis },
            },
        };
        var row = new DockPanel { LastChildFill = true };
        DockPanel.SetDock(dot, Dock.Left);
        dot.Margin = new Thickness(2, 0, 10, 0);
        row.Children.Add(dot);
        row.Children.Add(names);
        return SelectButton(p, row, new Thickness(8, 6), _layout.Radius);
    }

    private Control PhoneCard(Phone p)
    {
        var st = Status(p.Slot);
        var initial = (p.Name.Trim().FirstOrDefault(char.IsLetterOrDigit) is var ch && ch != default ? char.ToUpperInvariant(ch) : '?').ToString();
        var avatarText = new TextBlock { Text = initial, FontWeight = FontWeight.Bold, FontSize = 16, HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center };
        MainLayout.Res(avatarText, TextBlock.ForegroundProperty, "Horton.AvatarText");
        var avatar = new Border { Width = 40, Height = 40, CornerRadius = new CornerRadius(12), Child = avatarText, VerticalAlignment = VerticalAlignment.Top };
        MainLayout.Res(avatar, Border.BackgroundProperty, "Horton.Avatar");
        var names = new StackPanel
        {
            Spacing = 2,
            Children =
            {
                new TextBlock { Text = p.CameraName, FontWeight = FontWeight.SemiBold, TextTrimming = TextTrimming.CharacterEllipsis },
                new TextBlock { Text = p.Name, FontSize = 12, Opacity = 0.7, TextTrimming = TextTrimming.CharacterEllipsis },
                Chip(st, small: true),
            },
        };
        var row = new DockPanel();
        DockPanel.SetDock(avatar, Dock.Left);
        avatar.Margin = new Thickness(0, 0, 12, 0);
        row.Children.Add(avatar);
        row.Children.Add(names);
        var card = new Border { CornerRadius = new CornerRadius(12), BorderThickness = new Thickness(1), Padding = new Thickness(12), Child = row };
        MainLayout.Res(card, Border.BackgroundProperty, "Horton.Card");
        if (p.Slot == _selSlot)
        {
            card.BorderThickness = new Thickness(2);
            card.BorderBrush = new SolidColorBrush(Color.Parse("#5B8DB0"));
        }
        else
        {
            MainLayout.Res(card, Border.BorderBrushProperty, "Horton.CardBorder");
        }
        return SelectButton(p, card, new Thickness(0), 12, transparentSelected: true);
    }

    private Button SelectButton(Phone p, Control content, Thickness padding, double radius, bool transparentSelected = false)
    {
        var b = new Button
        {
            Content = content, Padding = padding, CornerRadius = new CornerRadius(radius),
            HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Stretch,
            Background = Brushes.Transparent, BorderThickness = new Thickness(0),
        };
        if (p.Slot == _selSlot && !transparentSelected)
            MainLayout.Res(b, Button.BackgroundProperty, "Horton.Sel");
        b.Click += (_, _) =>
        {
            if (_selSlot == p.Slot)
                return;
            _selSlot = p.Slot;
            RebuildPhones();
            LoadSelected();
        };
        return b;
    }

    // ================================================================ állapot

    private Native.StatusInfo Status(int slot) => _st.TryGetValue(slot, out var s) ? s : (_st[slot] = Native.GetStatus(slot));

    private enum State { Live, Starting, Standby, Offline, Busy }

    private static State StateOf(Native.StatusInfo st) =>
        st.InUseElsewhere ? State.Busy
        : !st.Connected ? State.Offline
        : st.Streaming ? (st.Fps > 0.1f ? State.Live : State.Starting)
        : st.Idle ? State.Standby
        : State.Starting;

    private static Color StateColor(Native.StatusInfo st) => StateOf(st) switch
    {
        State.Live => AppTheme.Live,
        State.Starting or State.Standby => AppTheme.Standby,
        State.Busy => AppTheme.Problem,
        _ => AppTheme.Offline,
    };

    private static string StateText(Native.StatusInfo st) => StateOf(st) switch
    {
        State.Live => $"{T.ChipLive} · {st.Fps:0} FPS",
        State.Starting => T.ChipStarting,
        State.Standby => T.ChipStandby,
        State.Busy => T.ChipBusy,
        _ => T.ChipOffline,
    };

    /// <summary>Állapotcímke: színes pont + szöveg lekerekített alapon.</summary>
    private static Border Chip(Native.StatusInfo st, bool small = false)
    {
        var c = StateColor(st);
        return new Border
        {
            CornerRadius = new CornerRadius(10),
            Padding = small ? new Thickness(7, 2) : new Thickness(10, 4),
            HorizontalAlignment = HorizontalAlignment.Left,
            Margin = small ? new Thickness(0, 4, 0, 0) : new Thickness(0),
            Background = new SolidColorBrush(Color.FromArgb(small ? (byte)0x33 : (byte)0xCC, c.R, c.G, c.B)),
            Child = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = 6,
                Children =
                {
                    new Ellipse { Width = 8, Height = 8, Fill = new SolidColorBrush(small ? c : Colors.White), VerticalAlignment = VerticalAlignment.Center },
                    new TextBlock { Text = StateText(st), FontSize = small ? 11 : 12, FontWeight = FontWeight.SemiBold, Foreground = small ? null : Brushes.White },
                },
            },
        };
    }

    private void RefreshStatus()
    {
        if (!IsVisible)
            return;
        bool changed = false;
        foreach (var p in _ctl.Settings.Phones)
        {
            var st = Native.GetStatus(p.Slot);
            if (!_st.TryGetValue(p.Slot, out var old) || StateText(old) != StateText(st))
                changed = true;
            _st[p.Slot] = st;
        }
        if (changed)
            RebuildPhones();
        if (Selected is { } sel)
        {
            var st = _st[sel.Slot];
            _status.Text = DetailText(st);
            var chip = Chip(st);
            var inner = chip.Child;
            chip.Child = null; // egy vezérlőnek csak egy szülője lehet
            _chip.Child = inner;
            _chip.Background = chip.Background;
            _chip.Padding = chip.Padding;
            _chip.CornerRadius = chip.CornerRadius;
            UpdateLensList(sel, st);
            UpdateImage(sel, st);
        }
        else
        {
            _status.Text = "";
        }
    }

    private static string DetailText(Native.StatusInfo st)
    {
        string s;
        if (st.InUseElsewhere)
            s = T.StElsewhere;
        else if (!st.Connected)
            s = T.StNotConnected;
        else if (st.Streaming)
            s = st.Fps > 0.1f ? T.StLive(st.Fps) : T.StStarting;
        else if (st.Idle)
            s = T.StIdle;
        else
            s = T.StStarting;
        if (st.Consumer)
            s += T.StInUse;
        if (st.Thermal.Length > 0)
            s += $" · {st.Thermal}";
        return s;
    }

    // ================================================================ a kijelölt telefon beállításai

    private void LoadSelected()
    {
        UpdatePreview();
        var p = Selected;
        if (p == null)
            return;
        _loading = true;
        try
        {
            _camName.Text = p.CameraName;
            _rotation.SelectedIndex = Math.Max(0, Array.IndexOf(RotModes, p.View.Mode));
            _flipH.IsChecked = p.View.FlipH;
            _flipV.IsChecked = p.View.FlipV;
            _light.IsChecked = p.View.Light;
            _fill.IsChecked = p.Fill;
            _lensIds = new();
            UpdateLensList(p, Status(p.Slot));
            _imageHoldUntil = 0;
            UpdateImage(p, Status(p.Slot));
        }
        finally
        {
            _loading = false;
        }
        RefreshStatus();
    }

    private void UpdateLensList(Phone p, Native.StatusInfo st)
    {
        var ids = new List<string> { "" };
        var labels = new List<string> { T.LensAuto };
        foreach (var (id, label) in st.Cams)
        {
            ids.Add(id);
            labels.Add(label);
        }
        if (p.View.Camera.Length > 0 && !ids.Contains(p.View.Camera))
        {
            ids.Add(p.View.Camera);
            labels.Add(p.View.Camera);
        }
        bool was = _loading;
        _loading = true;
        if (!ids.SequenceEqual(_lensIds))
        {
            _lensIds = ids;
            _lens.ItemsSource = labels;
        }
        _lens.SelectedIndex = Math.Max(0, _lensIds.IndexOf(p.View.Camera));
        _light.IsEnabled = st.LightKind != "none";
        _loading = was;
    }

    private void SaveView()
    {
        if (_loading || Selected is not { } p)
            return;
        var v = p.View.Clone();
        v.Mode = RotModes[Math.Clamp(_rotation.SelectedIndex, 0, RotModes.Length - 1)];
        v.FlipH = _flipH.IsChecked == true;
        v.FlipV = _flipV.IsChecked == true;
        int li = _lens.SelectedIndex;
        v.Camera = li > 0 && li < _lensIds.Count ? _lensIds[li] : "";
        v.Light = _light.IsChecked == true;
        _ctl.SetView(p, v);
    }

    // ================================================================ képbeállítások

    /// <summary>A telefon által jelentett képbeállítás megjelenítése (ha a felhasználó épp nem állítja).</summary>
    private void UpdateImage(Phone p, Native.StatusInfo st)
    {
        var (img, caps) = Native.GetImage(p.Slot);
        bool connected = st.Connected && !st.InUseElsewhere;
        _imagePanel.IsVisible = connected && caps.Known;
        _imageOld.IsVisible = connected && !caps.Known && st.Streaming; // régi telefon-app: nem jelent képbeállítást
        if (!_imagePanel.IsVisible || Environment.TickCount64 < _imageHoldUntil)
            return;
        bool was = _loading;
        _loading = true;
        try
        {
            _evRow.IsVisible = caps.HasEv;
            if (caps.HasEv)
            {
                _ev.Minimum = caps.EvMin10;
                _ev.Maximum = caps.EvMax10;
                _ev.TickFrequency = caps.EvStep100 / 10.0;
                _ev.Value = Math.Clamp(img.Ev10, caps.EvMin10, caps.EvMax10);
            }
            _evText.Text = T.Exposure(img.Ev10 / 10.0);
            _aeLock.IsVisible = caps.AeLock;
            _awbLock.IsVisible = caps.AwbLock;
            _focusLock.IsVisible = caps.FocusLock;
            _stab.IsVisible = caps.Stabilization;
            _aeLock.IsChecked = img.AeLock;
            _awbLock.IsChecked = img.AwbLock;
            _focusLock.IsChecked = img.FocusLock;
            _stab.IsChecked = img.Stabilization;
        }
        finally
        {
            _loading = was;
        }
    }

    private void SaveImage()
    {
        if (_loading || Selected is not { } p)
            return;
        var v = new Native.ImageInfo
        {
            Ev10 = (int)Math.Round(_ev.Value),
            AeLock = _aeLock.IsChecked == true,
            AwbLock = _awbLock.IsChecked == true,
            FocusLock = _focusLock.IsChecked == true,
            Stabilization = _stab.IsChecked == true,
        };
        _evText.Text = T.Exposure(v.Ev10 / 10.0);
        _imageHoldUntil = Environment.TickCount64 + 2500;
        Native.SetImage(p.Slot, v);
    }

    // ================================================================ előnézet (csak amíg az ablak látszik)

    private void UpdatePreview()
    {
        bool show = !_exiting && IsVisible && WindowState != WindowState.Minimized && Selected != null;
        SetPreviewSlot(show ? _selSlot : -1);
    }

    private void SetPreviewSlot(int slot)
    {
        if (slot == _previewSlot)
            return;
        if (_previewSlot >= 0)
            Native.hcd_cam_set_preview(_previewSlot, 0);
        _previewSlot = slot;
        _previewSeq = 0;
        ClearPreview();
        if (slot >= 0)
            Native.hcd_cam_set_preview(slot, 1);
    }

    private void ClearPreview()
    {
        using var fb = _bmp.Lock();
        unsafe
        {
            var p = (byte*)fb.Address;
            for (int y = 0; y < fb.Size.Height; y++)
            {
                var row = new Span<byte>(p + (long)y * fb.RowBytes, fb.Size.Width * 4);
                row.Clear();
                for (int x = 3; x < row.Length; x += 4)
                    row[x] = 255;
            }
        }
        _preview.InvalidateVisual();
    }

    private void PullPreview()
    {
        if (_previewSlot < 0)
            return;
        long seq;
        using (var fb = _bmp.Lock())
            seq = Native.hcd_cam_preview(_previewSlot, fb.Address, fb.RowBytes, _previewSeq);
        if (seq != 0 && seq != _previewSeq)
        {
            _previewSeq = seq;
            _preview.InvalidateVisual();
        }
    }

    // ================================================================ párosítás

    private async System.Threading.Tasks.Task PairNew()
    {
        if (!_ctl.BeginPairing())
            return;
        var w = new PairWindow(_ctl);
        await w.ShowDialog(this);
        if (w.Result is { } p)
        {
            _selSlot = p.Slot;
            RebuildPhones();
            LoadSelected();
        }
    }
}
