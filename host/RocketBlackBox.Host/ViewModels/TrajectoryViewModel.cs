using CommunityToolkit.Mvvm.ComponentModel;
using System.Windows.Media.Media3D;

namespace RocketBlackBox.Host.ViewModels;

/// <summary>
/// ViewModel for the 3D trajectory visualization panel.
/// </summary>
public partial class TrajectoryViewModel : ObservableObject
{
    [ObservableProperty] private Point3DCollection? _trajectoryPoints;

    [ObservableProperty] private double _cameraDistance = 50;
    [ObservableProperty] private double _cameraTheta = 45;     // degrees
    [ObservableProperty] private double _cameraPhi = 30;       // degrees

    [ObservableProperty] private bool _showGrid = true;
    [ObservableProperty] private bool _showAxes = true;
    [ObservableProperty] private bool _showGroundPlane = true;
    [ObservableProperty] private bool _colorBySpeed = true;

    // Camera look-at target
    public Point3D CameraTarget =>
        TrajectoryPoints?.Count > 0
            ? TrajectoryPoints[TrajectoryPoints.Count / 2]
            : new Point3D(0, 0, 0);

    public Point3D CameraPosition
    {
        get
        {
            double thetaRad = CameraTheta * Math.PI / 180;
            double phiRad = CameraPhi * Math.PI / 180;
            double x = CameraDistance * Math.Cos(phiRad) * Math.Sin(thetaRad);
            double y = CameraDistance * Math.Cos(phiRad) * Math.Cos(thetaRad);
            double z = CameraDistance * Math.Sin(phiRad);
            return new Point3D(x, y, z);
        }
    }

    public Vector3D CameraUpDirection => new Vector3D(0, 0, 1);

    /// <summary>
    /// Update camera based on trajectory bounds.
    /// </summary>
    public void FitToBounds(Point3DCollection points)
    {
        if (points.Count == 0) return;

        double minX = double.MaxValue, maxX = double.MinValue;
        double minY = double.MaxValue, maxY = double.MinValue;
        double minZ = double.MaxValue, maxZ = double.MinValue;

        foreach (Point3D p in points)
        {
            minX = Math.Min(minX, p.X); maxX = Math.Max(maxX, p.X);
            minY = Math.Min(minY, p.Y); maxY = Math.Max(maxY, p.Y);
            minZ = Math.Min(minZ, p.Z); maxZ = Math.Max(maxZ, p.Z);
        }

        double span = Math.Max(Math.Max(maxX - minX, maxY - minY),
                               maxZ - minZ);
        CameraDistance = span * 1.5;
        OnPropertyChanged(nameof(CameraPosition));
    }
}
