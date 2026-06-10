namespace RocketBlackBox.Host.Models;

/// <summary>
/// Sensor configuration for data interpretation.
/// </summary>
public class SensorConfig
{
    public int AccelScaleLsbPerG { get; set; } = 512;   // KX134-1211 ±64g
    public double GyroScaleLsbPerDps { get; set; } = 16.4;
    public int MagScaleLsbPerGauss { get; set; } = 4096;
    public int PressureScaleLsbPerHpa { get; set; } = 100;

    public static SensorConfig Default => new();
}
