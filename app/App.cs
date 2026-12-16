// Horton Cam Desktop – alkalmazás: tálcaikon, főablak, egy példány
// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Threading;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Platform;
using Avalonia.Styling;
using Avalonia.Threading;

namespace HortonCam.Desktop;

public sealed class App : Application
{
    private Controller? _ctl;
    private MainWindow? _main;
    private EventWaitHandle? _showEvent;
    private Thread? _showThread;
    private volatile bool _exiting;
    private static App? _instance;
    private IClassicDesktopStyleApplicationLifetime? _desktop;

    /// <summary>Kilépés a programból (pl. frissítés telepítése előtt).</summary>
    public static void ExitApp()
    {
        if (_instance?._desktop is { } d)
            _instance.Exit(d);
    }

    public static WindowIcon Icon { get; } =
        new(AssetLoader.Open(new Uri("avares://HortonCamDesktop/Assets/horton-cam.ico")));

    public override void Initialize()
    {
        Styles.Add(UI.AppTheme.Create());
        UI.AppTheme.Watch(this);
        RequestedThemeVariant = ThemeVariant.Default; // a beállítás betöltéséig a Windows szerint
        // A párbeszédablakok az elrendezés kinézetét követik (mint a főablak).
        Window.WindowOpenedEvent.AddClassHandler<Window>((w, _) =>
        {
            if (w is MainWindow)
                return;
            Views.MainLayout.Current?.StyleDialog(w);
        });
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is not IClassicDesktopStyleApplicationLifetime desktop)
            return;
        _instance = this;
        _desktop = desktop;
        _ctl = new Controller();
        int rc = _ctl.Start();
        if (rc != 0)
        {
            var w = Dialogs.Message(null, T.ErrInit(rc));
            w.Closed += (_, _) => desktop.Shutdown(1);
            w.Show();
            return;
        }
        UI.AppTheme.Apply(_ctl.Settings.Theme);
        _main = new MainWindow(_ctl);

        var tray = new TrayIcon { Icon = Icon, ToolTipText = T.AppName, Menu = new NativeMenu() };
        var open = new NativeMenuItem(T.TrayOpen);
        open.Click += (_, _) => ShowMain();
        var exit = new NativeMenuItem(T.TrayExit);
        exit.Click += (_, _) => Exit(desktop);
        tray.Menu.Items.Add(open);
        tray.Menu.Items.Add(new NativeMenuItemSeparator());
        tray.Menu.Items.Add(exit);
        tray.Clicked += (_, _) => ShowMain();
        TrayIcon.SetIcons(this, new TrayIcons { tray });

        // A második indítás jelez: az ablak előjön.
        _showEvent = new EventWaitHandle(false, EventResetMode.AutoReset, Program.ShowEventName);
        _showThread = new Thread(() =>
        {
            while (!_exiting)
            {
                if (_showEvent.WaitOne(500) && !_exiting)
                    Dispatcher.UIThread.Post(ShowMain);
            }
        }) { IsBackground = true, Name = "HortonCam-show" };
        _showThread.Start();

        if (!Program.StartInTray)
            ShowMain();
        base.OnFrameworkInitializationCompleted();
    }

    private void ShowMain()
    {
        if (_main == null)
            return;
        _main.ShowAndActivate();
    }

    private void Exit(IClassicDesktopStyleApplicationLifetime desktop)
    {
        _exiting = true;
        _main?.PrepareExit();
        _ctl?.CancelPairing();
        _ctl?.Shutdown(); // a kamerák megmaradnak: „Indítsd el a Horton Cam Desktop alkalmazást” képpel
        _showThread?.Join(1000);
        _showEvent?.Dispose();
        desktop.Shutdown(0);
    }
}
