namespace RocketBlackBox.Host.Models;

/// <summary>
/// Single flight data frame (28 bytes on device, deserialized here).
/// Matches firmware data_packet.h flight_frame_t.
/// </summary>
public readonly record struct FlightFrame
{
    public uint TimestampMs { get; init; }
    public short AccelX { get; init; }
    public short AccelY { get; init; }
    public short AccelZ { get; init; }
    public short GyroX { get; init; }
    public short GyroY { get; init; }
    public short GyroZ { get; init; }
    public short MagX { get; init; }
    public short MagY { get; init; }
    public short MagZ { get; init; }
    public ushort Pressure { get; init; }
    public short Temperature { get; init; }
    public ushort Crc16 { get; init; }

    // --- Derived (floating-point) values ---

    // KX134-1211: ±64g → 512 LSB/g
    public double AccelX_G => AccelX / 512.0;
    public double AccelY_G => AccelY / 512.0;
    public double AccelZ_G => AccelZ / 512.0;

    public double GyroX_Dps => GyroX / 16.4;       // ±2000dps → 16.4 LSB/dps
    public double GyroY_Dps => GyroY / 16.4;
    public double GyroZ_Dps => GyroZ / 16.4;

    public double MagX_Gauss => MagX / 4096.0;     // ±8G → 4096 LSB/G
    public double MagY_Gauss => MagY / 4096.0;
    public double MagZ_Gauss => MagZ / 4096.0;

    public double Pressure_Hpa => Pressure / 100.0;
    public double Temperature_C => Temperature / 100.0;

    public double TimeSeconds => TimestampMs / 1000.0;
}
