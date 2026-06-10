using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using RocketBlackBox.Host.Services;
using System.Collections.ObjectModel;
using System.IO;

namespace RocketBlackBox.Host.ViewModels;

/// <summary>
/// ViewModel for WiFi download panel.
/// </summary>
public partial class DownloadViewModel : ObservableObject
{
    private readonly TcpClientService _tcp = new();

    [ObservableProperty] private string _host = "192.168.4.1";
    [ObservableProperty] private int _port = 8080;
    [ObservableProperty] private bool _isConnected;
    [ObservableProperty] private string _statusText = "Not connected";
    [ObservableProperty] private bool _isDownloading;
    [ObservableProperty] private int _progressPercent;

    public ObservableCollection<FileEntryViewModel> Files { get; } = new();

    [RelayCommand]
    private async Task ConnectAsync()
    {
        StatusText = "Connecting...";
        var ok = await _tcp.ConnectAsync(Host, Port);
        IsConnected = ok;
        StatusText = ok ? "Connected" : "Connection failed";

        if (ok)
        {
            var files = await _tcp.ListFilesAsync();
            Files.Clear();
            foreach (var (idx, name, size) in files)
                Files.Add(new FileEntryViewModel
                {
                    Index = idx,
                    FileName = name,
                    SizeBytes = size
                });
        }
    }

    [RelayCommand]
    private async Task DownloadAsync(FileEntryViewModel? entry)
    {
        if (entry == null || !IsConnected) return;

        IsDownloading = true;
        StatusText = $"Downloading {entry.FileName}...";

        var progress = new Progress<int>(p => ProgressPercent = p);
        var data = await _tcp.DownloadFileAsync(entry.Index, progress);

        IsDownloading = false;

        if (data != null)
        {
            // Save to disk
            var path = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
                "RocketBlackBox", entry.FileName);
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            await File.WriteAllBytesAsync(path, data);
            StatusText = $"Saved: {path}";
        }
        else
        {
            StatusText = "Download failed";
        }
    }

    [RelayCommand]
    private async Task DeleteAsync(FileEntryViewModel? entry)
    {
        if (entry == null || !IsConnected) return;
        var ok = await _tcp.DeleteFileAsync(entry.Index);
        if (ok) Files.Remove(entry);
        StatusText = ok ? "Deleted" : "Delete failed";
    }

    [RelayCommand]
    private void Disconnect()
    {
        _tcp.Disconnect();
        IsConnected = false;
        Files.Clear();
        StatusText = "Disconnected";
    }
}

public partial class FileEntryViewModel : ObservableObject
{
    [ObservableProperty] private int _index;
    [ObservableProperty] private string _fileName = string.Empty;
    [ObservableProperty] private long _sizeBytes;

    public string SizeDisplay => SizeBytes switch
    {
        < 1024 => $"{SizeBytes} B",
        < 1024 * 1024 => $"{SizeBytes / 1024.0:F1} KB",
        _ => $"{SizeBytes / (1024.0 * 1024):F2} MB"
    };
}
