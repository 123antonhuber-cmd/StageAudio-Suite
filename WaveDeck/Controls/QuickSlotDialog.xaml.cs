using System.IO;
using System.Windows;
using Microsoft.Win32;

namespace WaveDeck.Controls;

public partial class QuickSlotDialog : Window
{
    public string SlotLabel => LabelTextBox.Text.Trim();
    public string SlotPath => PathTextBox.Text.Trim();

    public QuickSlotDialog(string currentLabel, string currentPath)
    {
        InitializeComponent();
        LabelTextBox.Text = currentLabel;
        PathTextBox.Text = currentPath;
        LabelTextBox.Focus();
        LabelTextBox.SelectAll();
    }

    private void Browse_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFolderDialog
        {
            Title = "Ordner für Schnellauswahl wählen"
        };

        if (Directory.Exists(PathTextBox.Text.Trim()))
            dlg.InitialDirectory = PathTextBox.Text.Trim();

        if (dlg.ShowDialog(this) == true)
        {
            PathTextBox.Text = dlg.FolderName;
            if (string.IsNullOrWhiteSpace(LabelTextBox.Text))
            {
                var name = new DirectoryInfo(dlg.FolderName).Name;
                LabelTextBox.Text = string.IsNullOrWhiteSpace(name) ? dlg.FolderName : name;
            }
        }
    }

    private void Ok_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrWhiteSpace(PathTextBox.Text) || !Directory.Exists(PathTextBox.Text.Trim()))
        {
            MessageBox.Show(this, "Bitte wähle einen gültigen, existierenden Ordner aus.", "Ungültiger Ordner",
                MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }

        if (string.IsNullOrWhiteSpace(LabelTextBox.Text))
        {
            var info = new DirectoryInfo(PathTextBox.Text.Trim());
            LabelTextBox.Text = string.IsNullOrWhiteSpace(info.Name) ? PathTextBox.Text.Trim() : info.Name;
        }

        DialogResult = true;
    }
}
