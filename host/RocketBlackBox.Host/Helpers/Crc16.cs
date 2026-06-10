namespace RocketBlackBox.Host.Helpers;

/// <summary>
/// CRC-16/CCITT implementation matching firmware crc16.c.
/// Polynomial: x^16 + x^12 + x^5 + 1 (0x1021)
/// </summary>
public static class Crc16
{
    private static readonly ushort[] Table = GenerateTable();

    private static ushort[] GenerateTable()
    {
        var table = new ushort[256];
        for (int i = 0; i < 256; i++)
        {
            ushort crc = (ushort)(i << 8);
            for (int j = 0; j < 8; j++)
            {
                if ((crc & 0x8000) != 0)
                    crc = (ushort)((crc << 1) ^ 0x1021);
                else
                    crc <<= 1;
            }
            table[i] = crc;
        }
        return table;
    }

    /// <summary>Compute CRC-16/CCITT over a byte span.</summary>
    public static ushort Compute(ReadOnlySpan<byte> data)
    {
        ushort crc = 0xFFFF;
        for (int i = 0; i < data.Length; i++)
        {
            byte idx = (byte)((crc >> 8) ^ data[i]);
            crc = (ushort)((crc << 8) ^ Table[idx]);
        }
        return crc;
    }

    /// <summary>Verify that CRC-16 over data (including appended CRC) equals 0.</summary>
    public static bool Verify(ReadOnlySpan<byte> dataWithCrc)
    {
        return Compute(dataWithCrc) == 0;
    }
}
