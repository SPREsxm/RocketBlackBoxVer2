using System.IO;
using System.Net.Sockets;
using System.Text;

namespace RocketBlackBox.Host.Services;

/// <summary>
/// TCP client for communicating with the Rocket Black Box device over WiFi.
///
/// Protocol (text-based, newline-terminated):
///   LIST\n        → list flight files
///   GET N\n       → download file N
///   DEL N\n       → delete file N
///   INFO\n        → device status
/// </summary>
public class TcpClientService : IDisposable
{
    private TcpClient? _client;
    private NetworkStream? _stream;
    private StreamReader? _reader;

    public bool IsConnected => _client?.Connected ?? false;

    /// <summary>
    /// Connect to device.
    /// </summary>
    public async Task<bool> ConnectAsync(string host, int port = 8080,
        CancellationToken ct = default)
    {
        try
        {
            _client?.Dispose();
            _client = new TcpClient { ReceiveTimeout = 5000, SendTimeout = 5000 };
            await _client.ConnectAsync(host, port, ct);
            _stream = _client.GetStream();
            _reader = new StreamReader(_stream, Encoding.ASCII);
            return true;
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"TCP connect failed: {ex.Message}");
            return false;
        }
    }

    /// <summary>
    /// Disconnect from device.
    /// </summary>
    public void Disconnect()
    {
        _reader?.Dispose();
        _stream?.Dispose();
        _client?.Close();
        _client = null;
        _stream = null;
        _reader = null;
    }

    /// <summary>
    /// Send a command and get the response lines.
    /// </summary>
    private async Task<List<string>> SendCommandAsync(string command,
        CancellationToken ct = default)
    {
        var lines = new List<string>();
        if (_stream == null || _reader == null) return lines;

        // Send command
        var data = Encoding.ASCII.GetBytes(command + "\n");
        await _stream.WriteAsync(data, ct);
        await _stream.FlushAsync(ct);

        // Read response until +DONE, +OK, -ERR, or '.'
        while (true)
        {
            var line = await _reader!.ReadLineAsync(ct);
            if (line == null) break;
            line = line.TrimEnd('\r');
            lines.Add(line);
            if (line is "+DONE" or "+OK" or "-ERR" or ".") break;
        }

        return lines;
    }

    /// <summary>
    /// List available flight files on the device.
    /// Returns list of (index, filename, sizeBytes).
    /// </summary>
    public async Task<List<(int Index, string FileName, long SizeBytes)>>
        ListFilesAsync(CancellationToken ct = default)
    {
        var result = new List<(int, string, long)>();
        var lines = await SendCommandAsync("LIST", ct);

        foreach (var line in lines)
        {
            if (line == "." || line.StartsWith("+") || line.StartsWith("-"))
                break;
            // Format: "001 20260606_143022.rbf 1680000"
            var parts = line.Split(' ', 3,
                StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length == 3 &&
                int.TryParse(parts[0], out int idx) &&
                long.TryParse(parts[2], out long size))
            {
                result.Add((idx, parts[1], size));
            }
        }
        return result;
    }

    /// <summary>
    /// Download a flight file from the device.
    /// </summary>
    public async Task<byte[]?> DownloadFileAsync(int index,
        IProgress<int>? progress = null,
        CancellationToken ct = default)
    {
        if (_stream == null || _reader == null) return null;

        await _stream.WriteAsync(
            Encoding.ASCII.GetBytes($"GET {index}\n"), ct);

        // Read response header
        var headerLine = await _reader.ReadLineAsync(ct);
        if (headerLine == null || !headerLine.StartsWith("+OK"))
            return null;

        // Parse file size
        var parts = headerLine.Split(' ');
        if (parts.Length < 2 || !long.TryParse(parts[1], out long totalSize))
            return null;

        // Read binary data
        var buffer = new byte[totalSize];
        int offset = 0;
        var tempBuf = new byte[4096];

        while (offset < totalSize)
        {
            int toRead = (int)Math.Min(tempBuf.Length, totalSize - offset);
            int read = await _stream.ReadAsync(tempBuf.AsMemory(0, toRead), ct);
            if (read == 0) break;
            Array.Copy(tempBuf, 0, buffer, offset, read);
            offset += read;
            progress?.Report((int)(offset * 100 / totalSize));
        }

        // Read trailer
        var trailer = await _reader.ReadLineAsync(ct);
        if (trailer != "+DONE")
            System.Diagnostics.Debug.WriteLine(
                $"Download trailer unexpected: {trailer}");

        return buffer;
    }

    /// <summary>
    /// Delete a file from the device.
    /// </summary>
    public async Task<bool> DeleteFileAsync(int index,
        CancellationToken ct = default)
    {
        var lines = await SendCommandAsync($"DEL {index}", ct);
        return lines.Count > 0 && lines[^1] == "+OK";
    }

    /// <summary>
    /// Get device status info (DEVICE, VERSION, STATUS, RATE, BATTERY, FREE_SPACE).
    /// </summary>
    public async Task<Dictionary<string, string>> GetInfoAsync(
        CancellationToken ct = default)
    {
        var info = new Dictionary<string, string>();
        var lines = await SendCommandAsync("INFO", ct);

        foreach (var line in lines)
        {
            if (line is "+OK" or "-ERR") continue;
            var colon = line.IndexOf(':');
            if (colon > 0)
                info[line[..colon]] = line[(colon + 1)..];
        }
        return info;
    }

    /// <summary>
    /// Set device sample rate (500, 1000, 2000 Hz).
    /// </summary>
    public async Task<bool> SetRateAsync(int rateHz,
        CancellationToken ct = default)
    {
        var lines = await SendCommandAsync($"CONFIG RATE {rateHz}", ct);
        return lines.Count > 0 && lines[^1] == "+OK";
    }

    /// <summary>
    /// Set trigger mode (AUTO or MANUAL).
    /// </summary>
    public async Task<bool> SetTriggerAsync(bool auto,
        CancellationToken ct = default)
    {
        var lines = await SendCommandAsync(
            $"CONFIG TRIGGER {(auto ? "AUTO" : "MANUAL")}", ct);
        return lines.Count > 0 && lines[^1] == "+OK";
    }

    /// <summary>Set altitude reference pressure (hPa).</summary>
    public async Task<bool> SetAltitudeRefAsync(float hpa,
        CancellationToken ct = default)
    {
        var lines = await SendCommandAsync($"CONFIG ALT {hpa:F1}", ct);
        return lines.Count > 0 && lines[^1] == "+OK";
    }

    /// <summary>Arm the device remotely.</summary>
    public async Task<bool> ArmAsync(CancellationToken ct = default)
    {
        var lines = await SendCommandAsync("ARM", ct);
        return lines.Count > 0 && lines[^1] == "+OK";
    }

    public void Dispose()
    {
        Disconnect();
    }
}
