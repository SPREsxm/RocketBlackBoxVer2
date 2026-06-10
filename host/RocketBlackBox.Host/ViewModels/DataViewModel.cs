using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using RocketBlackBox.Host.Models;
using System.Collections.ObjectModel;

namespace RocketBlackBox.Host.ViewModels;

/// <summary>
/// ViewModel for raw sensor data inspection tab.
/// Shows sensor values as a scrollable table with filtering.
/// </summary>
public partial class DataViewModel : ObservableObject
{
    [ObservableProperty] private FlightSession? _session;

    // Current visible page of frames
    public ObservableCollection<FlightFrame> VisibleFrames { get; } = new();

    // Sensor selection
    [ObservableProperty] private bool _showAccel = true;
    [ObservableProperty] private bool _showGyro = true;
    [ObservableProperty] private bool _showMag = true;
    [ObservableProperty] private bool _showPressure = true;
    [ObservableProperty] private bool _showTemp = true;

    // Time range filter
    [ObservableProperty] private double _timeStart;
    [ObservableProperty] private double _timeEnd;
    [ObservableProperty] private double _timeSliderMax = 1;

    // Page navigation
    [ObservableProperty] private int _pageSize = 50;
    [ObservableProperty] private int _currentPage;
    [ObservableProperty] private int _totalPages;

    // Stats
    [ObservableProperty] private string _accelStats = "";
    [ObservableProperty] private string _gyroStats = "";
    [ObservableProperty] private string _magStats = "";
    [ObservableProperty] private string _altitudeStats = "";

    public void LoadSession(FlightSession session)
    {
        Session = session;
        TimeSliderMax = session.DurationSeconds;
        TimeStart = 0;
        TimeEnd = session.DurationSeconds;
        CalculateStats();
        RefreshPage();
    }

    [RelayCommand]
    private void RefreshPage()
    {
        if (Session == null) return;

        var filtered = Session.Frames
            .SkipWhile(f => f.TimeSeconds < TimeStart)
            .TakeWhile(f => f.TimeSeconds <= TimeEnd)
            .ToList();

        TotalPages = (filtered.Count + PageSize - 1) / PageSize;
        if (CurrentPage >= TotalPages) CurrentPage = Math.Max(0, TotalPages - 1);

        VisibleFrames.Clear();
        var page = filtered
            .Skip(CurrentPage * PageSize)
            .Take(PageSize);

        foreach (var frame in page)
            VisibleFrames.Add(frame);
    }

    [RelayCommand]
    private void NextPage()
    {
        if (CurrentPage < TotalPages - 1)
        {
            CurrentPage++;
            RefreshPage();
        }
    }

    [RelayCommand]
    private void PrevPage()
    {
        if (CurrentPage > 0)
        {
            CurrentPage--;
            RefreshPage();
        }
    }

    [RelayCommand]
    private void TimeRangeChanged()
    {
        CurrentPage = 0;
        RefreshPage();
    }

    private void CalculateStats()
    {
        if (Session == null || Session.Frames.Count == 0) return;

        var frames = Session.Frames;
        double accelMax = 0, gyroMax = 0, magMax = 0;
        double altMin = double.MaxValue, altMax = double.MinValue;

        foreach (var f in frames)
        {
            double accelMag = Math.Sqrt(
                f.AccelX_G * f.AccelX_G +
                f.AccelY_G * f.AccelY_G +
                f.AccelZ_G * f.AccelZ_G);
            accelMax = Math.Max(accelMax, accelMag);

            double gyroMag = Math.Sqrt(
                f.GyroX_Dps * f.GyroX_Dps +
                f.GyroY_Dps * f.GyroY_Dps +
                f.GyroZ_Dps * f.GyroZ_Dps);
            gyroMax = Math.Max(gyroMax, gyroMag);

            double magTotal = Math.Sqrt(
                f.MagX_Gauss * f.MagX_Gauss +
                f.MagY_Gauss * f.MagY_Gauss +
                f.MagZ_Gauss * f.MagZ_Gauss);
            magMax = Math.Max(magMax, magTotal);

            altMin = Math.Min(altMin, f.Pressure_Hpa);
            altMax = Math.Max(altMax, f.Pressure_Hpa);
        }

        AccelStats = $"Max G: {accelMax:F2}g";
        GyroStats = $"Max Rate: {gyroMax:F1} dps";
        MagStats = $"Max Field: {magMax:F2} G";
        AltitudeStats = $"Pressure: {altMin:F1} - {altMax:F1} hPa";
    }

    partial void OnTimeStartChanged(double value)
    {
        if (value > TimeEnd) TimeStart = TimeEnd;
        TimeRangeChangedCommand.Execute(null);
    }

    partial void OnTimeEndChanged(double value)
    {
        if (value < TimeStart) TimeEnd = TimeStart;
        TimeRangeChangedCommand.Execute(null);
    }
}
