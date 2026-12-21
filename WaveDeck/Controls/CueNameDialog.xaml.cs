using System.Windows;

namespace WaveDeck.Controls;

public partial class CueNameDialog : Window
{
    public string CueName => CueNameBox.Text.Trim();

    public CueNameDialog(string currentName, string timeDisplay, string title = "Cue benennen")
    {
        InitializeComponent();
        Title = title;
        PromptText.Text = $"Bezeichnung für Cue bei {timeDisplay}:";
        CueNameBox.Text = currentName;
        Loaded += (_, _) =>
        {
            CueNameBox.Focus();
            CueNameBox.SelectAll();
        };
    }

    private void Ok_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrWhiteSpace(CueNameBox.Text))
            CueNameBox.Text = "Cue";
        DialogResult = true;
    }
}
