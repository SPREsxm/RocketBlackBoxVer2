using System.Windows.Controls;
using OxyPlot;
using OxyPlot.Axes;
using OxyPlot.Series;
using RocketBlackBox.Host.Models;

namespace RocketBlackBox.Host.Controls;

/// <summary>
/// Interactive sensor data chart using OxyPlot.
/// Supports multi-axis overlay: accel (g), gyro (dps), altitude (m).
/// </summary>
public partial class SensorChart : UserControl
{
    private readonly PlotModel _plotModel;

    public SensorChart()
    {
        InitializeComponent();

        _plotModel = new PlotModel
        {
            Title = "Sensor Data",
            Background = OxyColor.FromRgb(30, 30, 46),
            TextColor = OxyColor.FromRgb(200, 200, 200),
            PlotAreaBorderColor = OxyColor.FromRgb(60, 60, 80),
        };

        _plotModel.Axes.Add(new LinearAxis
        {
            Position = AxisPosition.Bottom,
            Title = "Time (s)",
            TitleColor = OxyColor.FromRgb(180, 180, 180),
            AxislineColor = OxyColor.FromRgb(60, 60, 80),
            TicklineColor = OxyColor.FromRgb(60, 60, 80),
        });

        _plotModel.Axes.Add(new LinearAxis
        {
            Position = AxisPosition.Left,
            Title = "Accel (g) / Gyro (dps)",
            Key = "AccelGyro",
            TitleColor = OxyColor.FromRgb(180, 180, 180),
            AxislineColor = OxyColor.FromRgb(60, 60, 80),
        });

        Plot.Model = _plotModel;
    }

    /// <summary>
    /// Plot accel + gyro data from a flight session.
    /// </summary>
    public void PlotSensorData(FlightSession session,
        double timeStart = 0, double timeEnd = double.MaxValue)
    {
        _plotModel.Series.Clear();

        var frames = session.Frames
            .SkipWhile(f => f.TimeSeconds < timeStart)
            .TakeWhile(f => f.TimeSeconds <= timeEnd)
            .ToList();

        if (frames.Count == 0) return;

        // Accel magnitude
        var accelSeries = new LineSeries
        {
            Title = "Accel (g)",
            Color = OxyColor.FromRgb(33, 150, 243),
            StrokeThickness = 1,
            YAxisKey = "AccelGyro",
        };

        // Gyro X
        var gyroSeries = new LineSeries
        {
            Title = "Gyro X (dps)",
            Color = OxyColor.FromRgb(255, 152, 0),
            StrokeThickness = 1,
            YAxisKey = "AccelGyro",
        };

        foreach (var f in frames)
        {
            double t = f.TimeSeconds;
            double accelMag = Math.Sqrt(
                f.AccelX_G * f.AccelX_G +
                f.AccelY_G * f.AccelY_G +
                f.AccelZ_G * f.AccelZ_G);

            accelSeries.Points.Add(new DataPoint(t, accelMag));
            gyroSeries.Points.Add(new DataPoint(t, f.GyroX_Dps));
        }

        _plotModel.Series.Add(accelSeries);
        _plotModel.Series.Add(gyroSeries);
        _plotModel.InvalidatePlot(true);
    }
}
