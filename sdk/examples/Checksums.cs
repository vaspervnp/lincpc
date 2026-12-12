// Checksums.cs - an example of a library with a part in C++.
//
// A program says "using Checksums;" and lcs finds this file beside it (or in a directory named with
// -L). The work is done by two functions in checksums.h, which lcs finds beside this file: an extern
// method names the header instead of "libc", and the C++ compiler takes it into the program.
using System;
using System.Runtime.InteropServices;

namespace Checksums
{
    public static class Crc16
    {
        [DllImport("checksums.h")] static extern ushort crc16(byte[] data, short count, ushort start);
        [DllImport("checksums.h", EntryPoint = "crc16")] static extern ushort crc16text(string text, short count, ushort start);

        public static ushort Of(byte[] data) => crc16(data, (short)data.Length, 0);
        public static ushort Of(string text) => crc16text(text, (short)text.Length, 0);

        // a sum that goes on: over a file read in pieces, say
        public static ushort More(ushort sum, byte[] data, int count) => crc16(data, (short)count, sum);
    }

    public static class Fletcher
    {
        [DllImport("checksums.h")] static extern ushort sum16(string text, short count);

        public static ushort Of(string text) => sum16(text, (short)text.Length);
    }

    // The same sum in C#, to compare: the numbers are 32 bits here, and it shows.
    public static class SlowCrc16
    {
        public static ushort Of(string text)
        {
            int crc = 0;
            foreach (char c in text)
            {
                crc ^= c << 8;
                for (int k = 0; k < 8; k++)
                    crc = (crc & 0x8000) != 0 ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
            }
            return (ushort)crc;
        }
    }
}
