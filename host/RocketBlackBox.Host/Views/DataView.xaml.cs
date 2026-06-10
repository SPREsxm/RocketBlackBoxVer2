using System.Windows.Controls;
using RocketBlackBox.Host.Models;
using RocketBlackBox.Host.ViewModels;

namespace RocketBlackBox.Host.Views;

public partial class DataView : UserControl
{
    public DataView()
    {
        InitializeComponent();
    }

    public void LoadSession(FlightSession session)
    {
        if (DataContext is DataViewModel vm)
            vm.LoadSession(session);
    }
}
