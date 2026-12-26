namespace LinCPC.Web.Services;

/// <summary>The CRC-32 of PNG, zip and cpk.</summary>
public static class Crc32
{
    static readonly uint[] Table = Make();

    static uint[] Make()
    {
        var t = new uint[256];
        for (uint n = 0; n < 256; n++)
        {
            uint c = n;
            for (int k = 0; k < 8; k++)
                c = (c & 1) != 0 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }

    public static uint Of(ReadOnlySpan<byte> a, ReadOnlySpan<byte> b = default)
    {
        uint c = 0xFFFFFFFF;
        foreach (byte x in a)
            c = Table[(c ^ x) & 255] ^ (c >> 8);
        foreach (byte x in b)
            c = Table[(c ^ x) & 255] ^ (c >> 8);
        return ~c;
    }
}
