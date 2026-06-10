namespace RocketBlackBox.Host.Models;

/// <summary>
/// A complete flight session: header metadata + all frames + avionics status.
/// </summary>
public class FlightSession
{
    public string FileName { get; init; } = string.Empty;
    public string FilePath { get; init; } = string.Empty;

    // From RBF header
    public uint Version { get; init; }
    public uint SampleRate { get; init; }
    public DateTime StartUtc { get; init; }
    public int FrameCount { get; init; }

    // Derived
    public double DurationSeconds => FrameCount / (double)SampleRate;

    // Avionics hardware status (new in v0x00010001)
    public AvionicsStatus? Avionics { get; init; }

    // Data
    public IReadOnlyList<FlightFrame> Frames { get; init; } =
        Array.Empty<FlightFrame>();

    public FlightFrame? GetFrame(int index) =>
        index >= 0 && index < Frames.Count ? Frames[index] : null;

    public IEnumerable<FlightFrame> GetFramesByTime(double startSec,
                                                     double endSec) =>
        Frames.SkipWhile(f => f.TimeSeconds < startSec)
              .TakeWhile(f => f.TimeSeconds <= endSec);
}

/// <summary>
/// Hardware status recorded at the start of each flight.
/// Parsed from the RBF header avionics block.
/// </summary>
public class AvionicsStatus
{
    /// <summary>Bitmask of sensors that passed self-test.</summary>
    public byte SelftestMask { get; init; }
    /// <summary>Number of sensors detected (0-4).</summary>
    public int SensorCount { get; init; }
    /// <summary>Battery voltage at recording start (mV).</summary>
    public int BatteryStartMv { get; init; }
    /// <summary>Board temperature at start (°C).</summary>
    public double BoardTempStart { get; init; }
    /// <summary>Firmware version string.</summary>
    public string FirmwareVersion { get; init; } = "";
    /// <summary>Device serial number.</summary>
    public int DeviceSerial { get; init; }
    /// <summary>Monotonic flight counter.</summary>
    public uint FlightNumber { get; init; }
    /// <summary>Max consecutive dropped frames during flight.</summary>
    public int MaxDropConsecutive { get; init; }
    /// <summary>Error flags during flight (bitmask).</summary>
    public byte ErrorFlags { get; init; }
    /// <summary>True if avionics CRC-32 checks out.</summary>
    public bool CrcValid { get; init; }

    public bool Kx134OK     => (SelftestMask & 1) != 0;
    public bool IcmOK       => (SelftestMask & 2) != 0;
    public bool MmcOK       => (SelftestMask & 4) != 0;
    public bool Ms5611OK    => (SelftestMask & 8) != 0;
    public bool AllSensorsOK => SelftestMask == 0x0F;

    public bool HadSensorTimeout => (ErrorFlags & 0x01) != 0;
    public bool HadTfWriteFail  => (ErrorFlags & 0x02) != 0;
    public bool HadBatteryLow   => (ErrorFlags & 0x04) != 0;
    public bool HadOverTemp     => (ErrorFlags & 0x08) != 0;
    public bool HadSpiCrcError  => (ErrorFlags & 0x10) != 0;
}
