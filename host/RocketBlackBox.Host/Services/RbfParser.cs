using System.Buffers.Binary;
using System.IO;
using RocketBlackBox.Host.Models;

namespace RocketBlackBox.Host.Services;

/// <summary>
/// Parses .rbf (Rocket Binary Flight) files.
/// Format: 128-byte header + N × 28-byte frames.
/// </summary>
public static class RbfParser
{
    // Header constants
    private const int HeaderSize = 128;
    private const int FrameSize = 28;
    private const uint MagicValue = 0x32464252; // "RBF2"

    /// <summary>
    /// Parse a .rbf file from disk.
    /// </summary>
    public static async Task<FlightSession> ParseFileAsync(string filePath,
        CancellationToken ct = default)
    {
        await using var fs = new FileStream(filePath, FileMode.Open,
            FileAccess.Read, FileShare.Read, 4096, true);

        // Read header
        var headerBuf = new byte[HeaderSize];
        await fs.ReadExactlyAsync(headerBuf, ct);

        var header = ParseHeader(headerBuf);
        if (header.Magic != MagicValue)
            throw new InvalidDataException(
                $"Not a valid RBF file (magic=0x{header.Magic:X8})");

        // Crash recovery: if frame_count is 0 (header never updated),
        // or doesn't match file size, calculate from file size.
        long dataBytes = fs.Length - HeaderSize;
        int framesFromSize = (int)(dataBytes / FrameSize);
        int totalFrames = (int)header.FrameCount;

        if (totalFrames == 0 || totalFrames > framesFromSize)
            totalFrames = framesFromSize;
        // If header says more frames than fit, trust the data on disk.

        var frames = new FlightFrame[totalFrames];
        var frameBuf = new byte[FrameSize];

        for (int i = 0; i < totalFrames; i++)
        {
            await fs.ReadExactlyAsync(frameBuf, ct);
            frames[i] = ParseFrame(frameBuf);
        }

        return new FlightSession
        {
            FileName = Path.GetFileName(filePath),
            FilePath = filePath,
            Version = header.Version,
            SampleRate = header.SampleRate,
            StartUtc = header.StartUtc,
            FrameCount = totalFrames,
            Frames = frames,
            Avionics = header.Avionics,
        };
    }

    /// <summary>
    /// Parse a .rbf file from a byte array (e.g., downloaded over WiFi).
    /// </summary>
    public static FlightSession ParseFromMemory(byte[] data)
    {
        if (data.Length < HeaderSize)
            throw new InvalidDataException("Data too small for RBF header");

        var header = ParseHeader(data.AsSpan(0, HeaderSize));
        if (header.Magic != MagicValue)
            throw new InvalidDataException("Not a valid RBF file");

        // Crash recovery: calculate frames from data size if header is stale
        int dataBytes = data.Length - HeaderSize;
        int framesFromSize = dataBytes / FrameSize;
        int totalFrames = (int)header.FrameCount;
        if (totalFrames == 0 || totalFrames > framesFromSize)
            totalFrames = framesFromSize;

        var frames = new FlightFrame[totalFrames];

        for (int i = 0; i < totalFrames; i++)
        {
            int offset = HeaderSize + i * FrameSize;
            frames[i] = ParseFrame(data.AsSpan(offset, FrameSize));
        }

        return new FlightSession
        {
            FileName = "downloaded.rbf",
            FilePath = string.Empty,
            Version = header.Version,
            SampleRate = header.SampleRate,
            StartUtc = header.StartUtc,
            FrameCount = totalFrames,
            Frames = frames,
            Avionics = header.Avionics,
        };
    }

    /// <summary>
    /// Generate a synthetic .rbf file for testing.
    /// </summary>
    public static byte[] GenerateTestFile(int frameCount,
        Func<int, FlightFrame>? frameGen = null)
    {
        var ms = new MemoryStream();
        var bw = new BinaryWriter(ms);

        // Header (must be exactly 128 bytes, matching firmware rbf_header_t)
        bw.Write(MagicValue);           //  0: magic
        bw.Write(0x00010001u);          //  4: version (bumped for avionics)
        bw.Write((uint)frameCount);     //  8: frame_count
        bw.Write(1000u);                // 12: sample_rate
        bw.Write((ulong)DateTimeOffset.UtcNow.ToUnixTimeSeconds()); // 16: start_utc
        bw.Write((uint)FrameSize);      // 24: frame_size
        bw.Write((short)512);           // 28: accel_scale
        bw.Write((short)164);           // 30: gyro_scale
        bw.Write((short)4096);          // 32: mag_scale
        bw.Write((ushort)100);          // 34: pressure_scale
        bw.Write((short)100);           // 36: temp_scale
        // Avionics block (26 bytes, bytes 38-63)
        bw.Write((byte)0x0F);           // 38: selftest_mask (all sensors OK)
        bw.Write((byte)4);              // 39: sensor_count
        bw.Write((ushort)3950);         // 40: battery_start_mv (3.95V)
        bw.Write((short)2500);          // 42: board_temp_start (25.00°C)
        bw.Write((byte)2);              // 44: fw major
        bw.Write((byte)0);              // 45: fw minor
        bw.Write((byte)0);              // 46: fw patch
        bw.Write((byte)1);              // 47: device_serial
        bw.Write((uint)42);             // 48: flight_number
        bw.Write((ushort)0);            // 52: max_drop_consecutive
        bw.Write((byte)0);              // 54: error_flags
        bw.Write((byte)0);              // 55: padding
        bw.Write(0xD0A1F00Du);          // 56: avionics_crc (precomputed for test data above)
        bw.Write((ushort)26);           // 60: avionics_size
        bw.Write((ushort)0);            // 62: reserved_av
        bw.Write(new byte[64]);         // 64-127: reserved

        // Frames
        for (int i = 0; i < frameCount; i++)
        {
            var frame = frameGen?.Invoke(i) ?? GenerateTestFrame(i);
            WriteFrame(bw, frame);
        }

        return ms.ToArray();
    }

    // ─── Private helpers ────────────────────────────────────────

    private static (uint Magic, uint Version, uint FrameCount, uint SampleRate,
        ulong RawUtc, DateTime StartUtc, AvionicsStatus? Avionics)
        ParseHeader(ReadOnlySpan<byte> buf)
    {
        uint magic       = BinaryPrimitives.ReadUInt32LittleEndian(buf[0..4]);
        uint version     = BinaryPrimitives.ReadUInt32LittleEndian(buf[4..8]);
        uint frameCount  = BinaryPrimitives.ReadUInt32LittleEndian(buf[8..12]);
        uint sampleRate  = BinaryPrimitives.ReadUInt32LittleEndian(buf[12..16]);
        ulong rawUtc     = BinaryPrimitives.ReadUInt64LittleEndian(buf[16..24]);

        var startUtc = DateTimeOffset.FromUnixTimeSeconds((long)rawUtc)
                                     .UtcDateTime;

        // Parse avionics block (bytes 38-63) if version >= 0x00010001
        AvionicsStatus? avionics = null;
        if (version >= 0x00010001)
        {
            avionics = ParseAvionics(buf[38..64]);
        }

        return (magic, version, frameCount, sampleRate, rawUtc, startUtc, avionics);
    }

    private static AvionicsStatus ParseAvionics(ReadOnlySpan<byte> buf)
    {
        uint storedCrc = BinaryPrimitives.ReadUInt32LittleEndian(buf[18..22]);
        uint calcCrc   = ComputeCrc32(buf[0..18]);

        return new AvionicsStatus
        {
            SelftestMask      = buf[0],
            SensorCount       = buf[1],
            BatteryStartMv    = BinaryPrimitives.ReadUInt16LittleEndian(buf[2..4]),
            BoardTempStart    = BinaryPrimitives.ReadInt16LittleEndian(buf[4..6]) / 100.0,
            FirmwareVersion   = $"{buf[6]}.{buf[7]}.{buf[8]}",
            DeviceSerial      = buf[9],
            FlightNumber      = BinaryPrimitives.ReadUInt32LittleEndian(buf[10..14]),
            MaxDropConsecutive = BinaryPrimitives.ReadUInt16LittleEndian(buf[14..16]),
            ErrorFlags        = buf[16],
            CrcValid          = storedCrc == calcCrc,
        };
    }

    private static uint ComputeCrc32(ReadOnlySpan<byte> data)
    {
        uint crc = 0xFFFFFFFF;
        for (int i = 0; i < data.Length; i++)
        {
            crc ^= data[i];
            for (int j = 0; j < 8; j++)
                crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320 : (crc >> 1);
        }
        return ~crc;
    }

    private static FlightFrame ParseFrame(ReadOnlySpan<byte> buf)
    {
        return new FlightFrame
        {
            TimestampMs = BinaryPrimitives.ReadUInt32LittleEndian(buf[0..4]),
            AccelX      = BinaryPrimitives.ReadInt16LittleEndian(buf[4..6]),
            AccelY      = BinaryPrimitives.ReadInt16LittleEndian(buf[6..8]),
            AccelZ      = BinaryPrimitives.ReadInt16LittleEndian(buf[8..10]),
            GyroX       = BinaryPrimitives.ReadInt16LittleEndian(buf[10..12]),
            GyroY       = BinaryPrimitives.ReadInt16LittleEndian(buf[12..14]),
            GyroZ       = BinaryPrimitives.ReadInt16LittleEndian(buf[14..16]),
            MagX        = BinaryPrimitives.ReadInt16LittleEndian(buf[16..18]),
            MagY        = BinaryPrimitives.ReadInt16LittleEndian(buf[18..20]),
            MagZ        = BinaryPrimitives.ReadInt16LittleEndian(buf[20..22]),
            Pressure    = BinaryPrimitives.ReadUInt16LittleEndian(buf[22..24]),
            Temperature = BinaryPrimitives.ReadInt16LittleEndian(buf[24..26]),
            Crc16       = BinaryPrimitives.ReadUInt16LittleEndian(buf[26..28]),
        };
    }

    private static void WriteFrame(BinaryWriter bw, FlightFrame f)
    {
        bw.Write(f.TimestampMs);
        bw.Write(f.AccelX); bw.Write(f.AccelY); bw.Write(f.AccelZ);
        bw.Write(f.GyroX);  bw.Write(f.GyroY);  bw.Write(f.GyroZ);
        bw.Write(f.MagX);   bw.Write(f.MagY);   bw.Write(f.MagZ);
        bw.Write(f.Pressure);
        bw.Write(f.Temperature);
        bw.Write(f.Crc16);
    }

    private static FlightFrame GenerateTestFrame(int index)
    {
        // Simulate a rocket flight acceleration profile
        // KX134-1211 ±64g scale: 512 LSB/g
        double t = index / 1000.0;
        return new FlightFrame
        {
            TimestampMs = (uint)index,
            AccelX = (short)(Math.Sin(t * Math.PI) * 100),   // ±0.2g lateral
            AccelY = 0,
            AccelZ = (short)(512 + Math.Sin(t * 2) * 256),    // 0.5~1.5g (1g steady + oscillation, scaled for ±64g)
            GyroX  = (short)(Math.Cos(t * 2) * 50),
            GyroY  = 0,
            GyroZ  = (short)(Math.Sin(t * 3) * 30),
            MagX   = 100, MagY = 200, MagZ = 300,
            Pressure    = (ushort)(101325 + index / 100),
            Temperature = 2500, // 25.00°C
            Crc16   = 0,
        };
    }
}
