using System.IO;
using System.Linq;
using System.Threading;
using System.Windows;

namespace WaveDeck;

public partial class App : Application
{
    private Mutex? _instanceMutex;

    /// <summary>
    /// Automatically assigned instance slot (1, 2, 3...) when multiple WaveDeck windows run simultaneously.
    /// Each instance keeps its own theme, audio device/channels, window position, and browser folders.
    /// </summary>
    public static int InstanceNumber { get; private set; } = 1;

    /// <summary>
    /// File paths passed via command-line arguments (e.g. Explorer double-click / "Open with").
    /// </summary>
    public static string[] StartupFiles { get; private set; } = [];

    protected override void OnStartup(StartupEventArgs e)
    {
        StartupFiles = e.Args
            .Where(arg => !string.IsNullOrWhiteSpace(arg) && File.Exists(arg))
            .ToArray();

        AcquireInstanceSlot();

        base.OnStartup(e);
        DispatcherUnhandledException += (_, args) =>
        {
            MessageBox.Show(
                $"Ein unerwarteter Fehler ist aufgetreten:\n{args.Exception.Message}",
                $"WaveDeck [{InstanceNumber}] Fehler",
                MessageBoxButton.OK,
                MessageBoxImage.Warning);
            args.Handled = true;
        };
    }

    private void AcquireInstanceSlot()
    {
        for (int slot = 1; slot <= 16; slot++)
        {
            try
            {
                var mutex = new Mutex(initiallyOwned: true, $"Local\\WaveDeck_Instance_Slot_{slot}", out bool createdNew);
                if (createdNew)
                {
                    _instanceMutex = mutex;
                    InstanceNumber = slot;
                    return;
                }
                mutex.Dispose();
            }
            catch
            {
                // Try next slot
            }
        }

        InstanceNumber = 1;
    }

    protected override void OnExit(ExitEventArgs e)
    {
        try
        {
            _instanceMutex?.ReleaseMutex();
            _instanceMutex?.Dispose();
            _instanceMutex = null;
        }
        catch { }

        base.OnExit(e);
    }
}
