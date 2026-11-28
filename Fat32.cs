using System.Buffers.Binary;
using System.Security.Cryptography;

internal static class Fat32
{
    private const uint Reserved = 32;
    private const uint FatCount = 2;

    internal static void Write(long length, int sector, long offset, int clusterKiB,
        Action<long, byte[], int> write, Action flush)
    {
        if (sector is not (512 or 4096) || length % sector != 0 || offset < 0 || offset % sector != 0)
            throw new IOException("Geometria de partição incompatível.");
        if (clusterKiB is not (32 or 64))
            throw new ArgumentOutOfRangeException(nameof(clusterKiB));

        uint total = checked((uint)(length / sector));
        uint hidden = checked((uint)(offset / sector));
        uint cluster = (uint)(clusterKiB * 1024 / sector);
        if (total <= Reserved + FatCount)
            throw new IOException("Partição pequena demais.");

        // Find the smallest FAT that can address every cluster in the data area.
        uint low = 1;
        uint high = (total - Reserved) / FatCount;
        while (low < high)
        {
            uint mid = low + (high - low) / 2;
            uint dataClusters = (total - Reserved - FatCount * mid) / cluster;
            if ((ulong)mid * (uint)sector / 4 >= dataClusters + 2UL)
                high = mid;
            else
                low = mid + 1;
        }
        uint fat = low;
        uint firstDataSector = Reserved + FatCount * fat;
        uint clusters = (total - firstDataSector) / cluster;
        if (clusters < 65525 || clusters > 0x0FFFFFEE)
            throw new IOException("Capacidade incompatível com FAT32 e o tamanho de cluster escolhido.");

        byte[] boot = new byte[sector];
        byte[] info = new byte[sector];
        byte[] firstFat = new byte[sector];
        new byte[] { 0xEB, 0x58, 0x90 }.CopyTo(boot, 0);
        "MSWIN4.1"u8.CopyTo(boot.AsSpan(3));
        U16(boot, 11, (ushort)sector);
        boot[13] = (byte)cluster;
        U16(boot, 14, (ushort)Reserved);
        boot[16] = (byte)FatCount;
        boot[21] = 0xF8;
        U16(boot, 24, 63);
        U16(boot, 26, 255);
        U32(boot, 28, hidden);
        U32(boot, 32, total);
        U32(boot, 36, fat);
        U32(boot, 44, 2);
        U16(boot, 48, 1);
        U16(boot, 50, 6);
        boot[64] = 0x80;
        boot[66] = 0x29;
        RandomNumberGenerator.Fill(boot.AsSpan(67, 4));
        "SWITCH     "u8.CopyTo(boot.AsSpan(71));
        "FAT32   "u8.CopyTo(boot.AsSpan(82));
        U16(boot, 510, 0xAA55);

        U32(info, 0, 0x41615252);
        U32(info, 484, 0x61417272);
        U32(info, 488, clusters - 1);
        U32(info, 492, 3);
        U32(info, 508, 0xAA550000);

        U32(firstFat, 0, 0x0FFFFFF8);
        U32(firstFat, 4, 0xFFFFFFFF);
        U32(firstFat, 8, 0x0FFFFFFF);

        byte[] root = new byte[cluster * sector];
        "SWITCH     "u8.CopyTo(root);
        root[11] = 8;

        // Invalidate the previous file system before writing the new metadata.
        long position = 0;
        byte[] zeros = new byte[1024 * 1024];
        long remaining = (long)firstDataSector * sector;
        while (remaining > 0)
        {
            int count = (int)Math.Min(remaining, zeros.Length);
            write(position, zeros, count);
            position += count;
            remaining -= count;
        }
        write(position, root, root.Length);
        Put(Reserved, firstFat);
        Put(Reserved + fat, firstFat);
        Put(1, info);
        Put(7, info);
        Put(6, boot);
        flush();
        Put(0, boot);
        flush();

        void Put(uint index, byte[] bytes)
        {
            write((long)index * sector, bytes, bytes.Length);
        }
    }

    private static void U16(byte[] buffer, int offset, ushort value) =>
        BinaryPrimitives.WriteUInt16LittleEndian(buffer.AsSpan(offset), value);

    private static void U32(byte[] buffer, int offset, uint value) =>
        BinaryPrimitives.WriteUInt32LittleEndian(buffer.AsSpan(offset), value);
}
