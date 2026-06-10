using System.Windows;
using RocketBlackBox.Host.ViewModels;

namespace RocketBlackBox.Host.Views;

public partial class MainWindow : Window
{
    public MainWindow()
    {
        InitializeComponent();
    }

    public MainWindow(MainViewModel viewModel) : this()
    {
        DataContext = viewModel;
    }
}
