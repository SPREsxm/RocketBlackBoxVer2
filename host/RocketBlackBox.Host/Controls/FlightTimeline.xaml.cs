using System.Windows;
using System.Windows.Controls;
using System.Windows.Threading;
using RocketBlackBox.Host.Models;

namespace RocketBlackBox.Host.Controls;

/// <summary>
/// Flight playback timeline with play/pause/reset controls.
/// Fires a PositionChanged event for syncing 3D view.
/// </summary>
public partial class FlightTimeline : UserControl
{
    private readonly DispatcherTimer _timer = new()
    {
        Interval = TimeSpan.FromMilliseconds(33)  // ~30 fps playback
    };

    private FlightSession? _session;
    private double _currentTime;
    private bool _isPlaying;

    public event EventHandler<double>? PositionChanged;

    public FlightTimeline()
    {
        InitializeComponent();
        _timer.Tick += OnTimerTick;
    }

    public void LoadSession(FlightSession session)
    {
        _session = session;
        TimelineSlider.Maximum = session.DurationSeconds;
        _currentTime = 0;
        UpdateDisplay();
    }

    private void OnTimerTick(object? sender, EventArgs e)
    {
        if (_session == null || !_isPlaying) return;

        _currentTime += 0.033;  // 30 fps step
        if (_currentTime >= _session.DurationSeconds)
        {
            _currentTime = _session.DurationSeconds;
            _isPlaying = false;
        }

        UpdateDisplay();
    }

    private void UpdateDisplay()
    {
        if (_session == null) return;

        TimelineSlider.Value = _currentTime;
        TimeLabel.Text = $"{_currentTime:F3}s / {_session.DurationSeconds:F3}s";
        PositionChanged?.Invoke(this, _currentTime);
    }

    private void PlayBtn_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTime >= (_session?.DurationSeconds ?? 0))
            _currentTime = 0;

        _isPlaying = true;
        _timer.Start();
    }

    private void PauseBtn_Click(object sender, RoutedEventArgs e)
    {
        _isPlaying = false;
        _timer.Stop();
    }

    private void ResetBtn_Click(object sender, RoutedEventArgs e)
    {
        _isPlaying = false;
        _timer.Stop();
        _currentTime = 0;
        UpdateDisplay();
    }

    private void TimelineSlider_ValueChanged(object sender,
        RoutedPropertyChangedEventArgs<double> e)
    {
        _currentTime = e.NewValue;
        TimeLabel.Text = $"{_currentTime:F3}s / {(_session?.DurationSeconds ?? 0):F3}s";
        PositionChanged?.Invoke(this, _currentTime);
    }

    /// <summary>
    /// Sync playback time from external source (e.g., animation frame).
    /// </summary>
    public void SetTime(double seconds)
    {
        _currentTime = seconds;
        TimelineSlider.Value = seconds;
    }
}
