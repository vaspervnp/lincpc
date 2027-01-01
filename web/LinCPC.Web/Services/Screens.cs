using System.Buffers.Binary;
using System.IO.Compression;
using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Web.Services;

/// <summary>
/// CPC screens (.scr: the 16K of the screen's memory, behind an AMSDOS header or not) as PNG pictures of
/// 640 x 400. The mode and the pens' colours are where LinCPC's Paint leaves them (sdk/desk/scr.h).
/// </summary>
public static class Screens
{
    const int Spare = 2000;
    static readonly byte[] Firmware = [1, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 1, 16];

    static ReadOnlySpan<byte> Body(ReadOnlySpan<byte> file)
    {
        if (file.Length >= 128 + 16000)
        {
            int sum = 0;
            foreach (byte b in file[..67])
                sum += b;
            if (sum != 0 && BinaryPrimitives.ReadUInt16LittleEndian(file[67..]) == (ushort)sum)
                return file[128..];
        }
        return file;
    }

    public static bool Is(ReadOnlySpan<byte> file)
    {
        int n = Body(file).Length;
        return n is >= 16336 and <= 16512;              // (16336: the last line's bytes, without what is behind)
    }

    public static byte[] Png(ReadOnlySpan<byte> file)
    {
        var scr = new byte[16384];
        var body = Body(file);
        body[..Math.Min(body.Length, scr.Length)].CopyTo(scr);
        int mode = 1;
        var ink = Firmware;
        if (scr.AsSpan(Spare + 17, 3).SequenceEqual("LCP"u8) && scr[Spare] < 3)
        {
            mode = scr[Spare];
            ink = scr.AsSpan(Spare + 1, 16).ToArray();
        }
        int wide = mode == 0 ? 4 : mode == 1 ? 2 : 1;   // the PNG's pixels to one of the CPC's
        var rows = new byte[400 * 641];                 // (a row begins with its filter: 0)
        for (int y = 0; y < 200; y++)
        {
            int at = (y & 7) * 2048 + (y >> 3) * 80, to = y * 2 * 641 + 1;
            for (int x = 0; x < 80; x++)
                for (int k = 0; k < 8 / wide; k++)
                    rows.AsSpan(to + x * 8 + k * wide, wide).Fill((byte)Pen(scr[at + x], mode, k));
            rows.AsSpan(to, 640).CopyTo(rows.AsSpan(to + 641));
        }
        var palette = new byte[48];
        for (int k = 0; k < 16; k++)
        {
            int c = ink[k] % 27;                        // the firmware's 27: green 9, red 3, blue 1
            palette[k * 3] = Level(c / 3 % 3);
            palette[k * 3 + 1] = Level(c / 9);
            palette[k * 3 + 2] = Level(c % 3);
        }
        using var png = new MemoryStream();
        png.Write([0x89, (byte)'P', (byte)'N', (byte)'G', 13, 10, 26, 10]);
        var head = new byte[13];
        BinaryPrimitives.WriteInt32BigEndian(head, 640);
        BinaryPrimitives.WriteInt32BigEndian(head.AsSpan(4), 400);
        head[8] = 8;                                    // bits, then: with a palette
        head[9] = 3;
        Chunk(png, "IHDR", head);
        Chunk(png, "PLTE", palette);
        using var packed = new MemoryStream();
        using (var z = new ZLibStream(packed, CompressionLevel.SmallestSize, leaveOpen: true))
            z.Write(rows);
        Chunk(png, "IDAT", packed.ToArray());
        Chunk(png, "IEND", []);
        return png.ToArray();
    }

    static byte Level(int n) => (byte)(n == 0 ? 0 : n == 1 ? 128 : 255);

    static int Pen(int b, int mode, int k) => mode switch
    {
        2 => b >> (7 - k) & 1,
        1 => (b >> (7 - k) & 1) | (b >> (3 - k) & 1) << 1,
        _ => (b >> (7 - k) & 1) | (b >> (3 - k) & 1) << 1 | (b >> (5 - k) & 1) << 2 | (b >> (1 - k) & 1) << 3,
    };

    static void Chunk(Stream to, string name, byte[] data)
    {
        Span<byte> n = stackalloc byte[4];
        byte[] type = Encoding.ASCII.GetBytes(name);
        BinaryPrimitives.WriteInt32BigEndian(n, data.Length);
        to.Write(n);
        to.Write(type);
        to.Write(data);
        BinaryPrimitives.WriteUInt32BigEndian(n, Crc32.Of(type, data));
        to.Write(n);
    }
}
