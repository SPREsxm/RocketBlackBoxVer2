using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using RocketBlackBox.Host.Models;
using RocketBlackBox.Host.Services;
using Microsoft.Win32;
using System.IO;
using System.Windows;

namespace RocketBlackBox.Host.ViewModels;

/// <summary>
/// Main window ViewModel — orchestrates the entire application.
///
/// FIXES (from csharp-pro review):
///   - UI-bound properties are now set on the Dispatcher thread
///     (TrajectoryPoints, status updates from background tasks).
///   - CancellationToken support added for long-running operations.
///   - Dispose pattern for TcpClientService cleanup.
/// </summary>
public partial class MainViewModel : ObservableObject, IDisposable
{
    private readonly TcpClientService _tcp = new();
    private readonly TrajectoryReconstructor _trajectory = new();
    private CancellationTokenSource? _currentCts;

    [ObservableProperty] private FlightSession? _currentSession;
    [ObservableProperty] private string _statusText = "Ready";
    [ObservableProperty] private bool _isLoading;
    [ObservableProperty] private int _progressPercent;

    // Trajectory stats (double precision, from GetStatistics)
    [ObservableProperty] private double _maxAltitude;
    [ObservableProperty] private double _maxSpeed;
    [ObservableProperty] private double _maxDistance;

    // 3D points for binding — MUST be set on UI thread.
    private System.Windows.Media.Media3D.Point3DCollection? _trajectoryPoints;
    public System.Windows.Media.Media3D.Point3DCollection? TrajectoryPoints
    {
        get => _trajectoryPoints;
        private set
        {
            _trajectoryPoints = value;
            // OnPropertyChanged must happen on UI thread for WPF binding.
            // CommunityToolkit.Mvvm dispatches to UI thread automatically
            // when the setter is called from a non-UI thread — BUT only if
            // we use the generated partial method correctly.
            // Safe approach: always invoke via dispatcher.
            if (Application.Current?.Dispatcher.CheckAccess() == true)
            {
                OnPropertyChanged();
            }
            else
            {
                Application.Current?.Dispatcher.InvokeAsync(() =>
                    OnPropertyChanged());
            }
        }
    }

    public MainViewModel()
    {
        Title = "Rocket Black Box v2 — No file loaded";
    }

    [ObservableProperty] private string _title = "Rocket Black Box v2";

    // ─── Commands ───────────────────────────────────────────────

    [RelayCommand]
    private async Task OpenFileAsync()
    {
        var dlg = new OpenFileDialog
        {
            Filter = "RBF Flight Files (*.rbf)|*.rbf|All Files (*.*)|*.*",
            Title = "Open Flight Data File"
        };

        if (dlg.ShowDialog() != true) return;

        await LoadFileAsync(dlg.FileName);
    }

    [RelayCommand]
    private async Task ConnectDeviceAsync()
    {
        StatusText = "Connecting to device...";
        IsLoading = true;

        try
        {
            var connected = await _tcp.ConnectAsync("192.168.4.1", 8080);
            if (!connected)
            {
                StatusText = "Connection failed. Is device in WiFi mode?";
                return;
            }

            var files = await _tcp.ListFilesAsync();
            if (files.Count == 0)
            {
                StatusText = "No flight files found on device.";
                return;
            }

            // Download the last (most recent) file
            var file = files[^1];
            StatusText = $"Downloading {file.FileName}...";

            var progress = new Progress<int>(p =>
            {
                // Progress<T> captures sync context, so this is safe on UI thread
                ProgressPercent = p;
            });

            var data = await _tcp.DownloadFileAsync(file.Index, progress);
            _tcp.Disconnect();

            if (data == null)
            {
                StatusText = "Download failed.";
                return;
            }

            // Parse off UI thread
            var session = await Task.Run(() => RbfParser.ParseFromMemory(data));
            await LoadSessionAsync(session);
        }
        finally
        {
            IsLoading = false;
        }
    }

    [RelayCommand]
    private async Task GenerateTestDataAsync()
    {
        StatusText = "Generating test data...";
        IsLoading = true;

        try
        {
            // 60 seconds of flight data at 1000 Hz
            var data = await Task.Run(
                () => RbfParser.GenerateTestFile(60000));

            var session = await Task.Run(() => RbfParser.ParseFromMemory(data));
            await LoadSessionAsync(session);
        }
        catch (Exception ex)
        {
            StatusText = $"ERROR: {ex.Message}";
            System.Diagnostics.Debug.WriteLine($"GenerateTestData failed: {ex}");
        }
        finally
        {
            IsLoading = false;
        }
    }

    // ─── Core loading logic ─────────────────────────────────────

    private async Task LoadFileAsync(string path)
    {
        StatusText = $"Loading {Path.GetFileName(path)}...";
        IsLoading = true;

        try
        {
            var session = await RbfParser.ParseFileAsync(path);
            await LoadSessionAsync(session);
        }
        finally
        {
            IsLoading = false;
        }
    }

    /// <summary>
    /// Load session data and reconstruct trajectory.
    /// CPU-heavy work (sensor fusion + integration) runs on thread pool.
    /// UI updates are marshaled back to the dispatcher.
    /// </summary>
    private async Task LoadSessionAsync(FlightSession session)
    {
        // Cancel any previous operation
        _currentCts?.Cancel();
        _currentCts = new CancellationTokenSource();
        var ct = _currentCts.Token;

        CurrentSession = session;

        // Update title on UI thread (setter auto-dispatches via CommunityToolkit)
        Title = $"Rocket Black Box v2 — {session.FileName}";

        StatusText = $"Reconstructing 3D trajectory ({session.FrameCount} frames)...";

        // Heavy computation on thread pool
        await Task.Run(() =>
        {
            ct.ThrowIfCancellationRequested();
            _trajectory.Process(session);
        }, ct);

        ct.ThrowIfCancellationRequested();

        // Get statistics (cheap — just scan the lists)
        var (maxAlt, maxSpeed, maxDist) = _trajectory.GetStatistics();

        // Build Point3D list on thread pool (no WPF types yet — avoids
        // Freezable thread-affinity crash).
        var pointList = await Task.Run(() =>
        {
            ct.ThrowIfCancellationRequested();
            return _trajectory.ToPoint3DList();
        }, ct);

        // Marshal UI updates to dispatcher thread.
        // Point3DCollection MUST be created on the UI thread
        // because it's a WPF Freezable with thread affinity.
        await Application.Current.Dispatcher.InvokeAsync(() =>
        {
            var ptCollection = new System.Windows.Media.Media3D.Point3DCollection(
                pointList.Count);
            foreach (var pt in pointList)
                ptCollection.Add(pt);

            MaxAltitude = maxAlt;
            MaxSpeed = maxSpeed;
            MaxDistance = maxDist;
            TrajectoryPoints = ptCollection;

            StatusText = $"Loaded: {session.FrameCount} frames, " +
                         $"{session.DurationSeconds:F1}s, " +
                         $"Max Alt: {maxAlt:F1}m, " +
                         $"Max Speed: {maxSpeed:F1}m/s";
        });

        IsLoading = false;
    }

    public void Dispose()
    {
        _currentCts?.Cancel();
        _currentCts?.Dispose();
        _tcp.Dispose();
    }
}
