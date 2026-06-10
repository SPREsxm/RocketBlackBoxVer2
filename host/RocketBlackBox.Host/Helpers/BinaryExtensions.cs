using System.Buffers.Binary;

namespace RocketBlackBox.Host.Helpers;

/// <summary>
/// Extension methods for reading little-endian binary data.
/// </summary>
public static class BinaryExtensions
{
    /// <summary>Read uint16 LE from buffer at offset.</summary>
    public static ushort ReadUInt16LE(this byte[] buf, int offset) =>
        BinaryPrimitives.ReadUInt16LittleEndian(buf.AsSpan(offset));

    /// <summary>Read int16 LE from buffer at offset.</summary>
    public static short ReadInt16LE(this byte[] buf, int offset) =>
        BinaryPrimitives.ReadInt16LittleEndian(buf.AsSpan(offset));

    /// <summary>Read uint32 LE from buffer at offset.</summary>
    public static uint ReadUInt32LE(this byte[] buf, int offset) =>
        BinaryPrimitives.ReadUInt32LittleEndian(buf.AsSpan(offset));

    /// <summary>Read uint64 LE from buffer at offset.</summary>
    public static ulong ReadUInt64LE(this byte[] buf, int offset) =>
        BinaryPrimitives.ReadUInt64LittleEndian(buf.AsSpan(offset));
}
