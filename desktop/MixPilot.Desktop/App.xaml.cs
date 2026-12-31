using System.Windows;
using MixPilot.Desktop.Services;

namespace MixPilot.Desktop;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        DispatcherUnhandledException += (_, args) =>
            AppLog.Error("WPF dispatcher", args.Exception);

        AppDomain.CurrentDomain.UnhandledException += (_, args) =>
            AppLog.Error("AppDomain", args.ExceptionObject is Exception exception
                ? exception
                : new InvalidOperationException(args.ExceptionObject?.ToString() ?? "Unknown unhandled exception."));

        TaskScheduler.UnobservedTaskException += (_, args) =>
        {
            AppLog.Error("Unobserved task", args.Exception);
            args.SetObserved();
        };

        base.OnStartup(e);
        AppLog.Info("Application", $"Started. Version {GetType().Assembly.GetName().Version}; OS {Environment.OSVersion}; 64-bit process {Environment.Is64BitProcess}.");
    }

    protected override void OnExit(ExitEventArgs e)
    {
        AppLog.Info("Application", $"Exiting with code {e.ApplicationExitCode}.");
        base.OnExit(e);
    }
}
