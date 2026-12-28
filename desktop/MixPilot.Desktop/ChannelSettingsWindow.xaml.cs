using System.Windows;

namespace MixPilot.Desktop;

public partial class ChannelSettingsWindow : Window
{
    public ChannelSettingsWindow()
    {
        InitializeComponent();
    }

    private void Close_Click(object sender, RoutedEventArgs e) => Close();
}
