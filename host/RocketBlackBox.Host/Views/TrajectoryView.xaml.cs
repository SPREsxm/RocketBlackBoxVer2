using System.Windows;
using System.Windows.Controls;
using System.Windows.Media.Media3D;
using RocketBlackBox.Host.ViewModels;

namespace RocketBlackBox.Host.Views;

public partial class TrajectoryView : UserControl
{
    public static readonly DependencyProperty PointsProperty =
        DependencyProperty.Register(
            nameof(Points), typeof(Point3DCollection),
            typeof(TrajectoryView),
            new PropertyMetadata(null, OnPointsChanged));

    public Point3DCollection? Points
    {
        get => (Point3DCollection?)GetValue(PointsProperty);
        set => SetValue(PointsProperty, value);
    }

    public TrajectoryView()
    {
        InitializeComponent();
        Loaded += (_, _) => Viewport.ZoomExtents(0);
    }

    private static void OnPointsChanged(DependencyObject d,
        DependencyPropertyChangedEventArgs e)
    {
        if (d is not TrajectoryView view) return;
        if (e.NewValue is not Point3DCollection pts || pts.Count == 0) return;

        view.FrameCounter.Text = pts.Count.ToString("N0");

        if (view.DataContext is TrajectoryViewModel vm)
        {
            vm.TrajectoryPoints = pts;
            vm.FitToBounds(pts);
        }

        view.StartMarker.Center = pts[0];
        view.EndMarker.Center = pts[^1];
        view.Viewport.ZoomExtents(500);
    }

    private void OnGridToggled(object sender, RoutedEventArgs e)
    {
        if (!IsLoaded || GridLines == null) return;
        if (DataContext is TrajectoryViewModel vm)
        {
            GridLines.Fill = new System.Windows.Media.SolidColorBrush(
                vm.ShowGrid
                    ? System.Windows.Media.Color.FromArgb(0x20, 0xFF, 0xFF, 0xFF)
                    : System.Windows.Media.Color.FromArgb(0x00, 0xFF, 0xFF, 0xFF));
        }
    }
}
