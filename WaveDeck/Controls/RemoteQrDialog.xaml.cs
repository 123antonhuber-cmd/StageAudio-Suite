using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media.Imaging;
using QRCoder;

namespace WaveDeck.Controls;

public partial class RemoteQrDialog : Window
{
    public RemoteQrDialog(IReadOnlyList<string> urls, bool isLanBound)
    {
        InitializeComponent();

        LanWarningBanner.Visibility = isLanBound ? Visibility.Collapsed : Visibility.Visible;
        UrlPickerLabel.Text = urls.Count > 1
            ? "Netzwerk-Adresse wählen (falls mehrere Adapter vorhanden sind):"
            : "Tablet-Adresse (im selben WLAN öffnen):";

        UrlCombo.ItemsSource = urls;
        if (urls.Count > 0)
            UrlCombo.SelectedIndex = 0;
    }

    private void UrlCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (UrlCombo.SelectedItem is string url && !string.IsNullOrWhiteSpace(url))
        {
            RenderQrCode(url);
            CopyFeedbackText.Text = string.Empty;
        }
    }

    private void RenderQrCode(string url)
    {
        using var generator = new QRCodeGenerator();
        using var data = generator.CreateQrCode(url, QRCodeGenerator.ECCLevel.M);
        var pngQr = new PngByteQRCode(data);
        byte[] pngBytes = pngQr.GetGraphic(10, drawQuietZones: true);

        using var ms = new MemoryStream(pngBytes);
        var bmp = new BitmapImage();
        bmp.BeginInit();
        bmp.CacheOption = BitmapCacheOption.OnLoad;
        bmp.StreamSource = ms;
        bmp.EndInit();
        bmp.Freeze();

        QrImage.Source = bmp;
    }

    private void CopyUrl_Click(object sender, RoutedEventArgs e)
    {
        if (UrlCombo.SelectedItem is not string url) return;
        try
        {
            Clipboard.SetText(url);
            CopyFeedbackText.Text = "✓ Adresse in die Zwischenablage kopiert";
        }
        catch
        {
            CopyFeedbackText.Text = url;
        }
    }

    private void OpenBrowser_Click(object sender, RoutedEventArgs e)
    {
        if (UrlCombo.SelectedItem is not string url) return;
        try
        {
            Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
        }
        catch { }
    }
}
