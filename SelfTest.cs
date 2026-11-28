using System.Buffers.Binary;

internal static class SelfTest
{
    internal static void Run()
    {
        Check(8_000_000_000, 512, 32);
        Check(64_000_000_000, 512, 32);
        Check(256_000_000_000, 512, 64);
        Check(2_000_000_000_000, 512, 64);
        Check(1_000_000_000_000, 4096, 64);

        bool rejected = false;
        try
        {
            Fat32.Write(1_000_000_000, 512, 0, 64,
                (_, _, _) => throw new InvalidOperationException("A mídia inválida foi alterada."), () => { });
        }
        catch (IOException) { rejected = true; }
        Require(rejected, "quantidade mínima de clusters");
    }

    private static void Check(long bytes, int sector, int clusterKiB)
    {
        bytes -= bytes % sector;
        const long offset = 1024 * 1024;
        var writes = new Dictionary<long, byte[]>();
        var order = new List<long>();
        Fat32.Write(bytes, sector, offset, clusterKiB, (position, data, count) =>
        {
            Require(position % sector == 0 && count % sector == 0 &&
                position >= 0 && position + count <= bytes, "limites e alinhamento");
            if (count < 1024 * 1024)
                writes[position] = data.AsSpan(0, count).ToArray();
            order.Add(position);
        }, () => order.Add(-1));

        var boot = writes[0];
        int sectorsPerCluster = boot[13];
        uint fatSectors = U32(boot, 36);
        long firstFat = 32L * sector;
        long secondFat = firstFat + (long)fatSectors * sector;
        long root = secondFat + (long)fatSectors * sector;
        long clusters = (bytes - root) / (sectorsPerCluster * sector);
        var info = writes[sector];

        Require(boot[510] == 0x55 && boot[511] == 0xAA &&
            boot.AsSpan(82, 8).SequenceEqual("FAT32   "u8), "setor de inicialização");
        Require(U32(boot, 28) == offset / sector && U32(boot, 32) == bytes / sector &&
            sectorsPerCluster * sector == clusterKiB * 1024, "geometria FAT32");
        Require(boot.SequenceEqual(writes[6L * sector]) && info.SequenceEqual(writes[7L * sector]),
            "cópias de segurança");
        Require(U32(info, 0) == 0x41615252 && U32(info, 484) == 0x61417272 &&
            U32(info, 488) == clusters - 1 && U32(info, 508) == 0xAA550000, "FSInfo");
        Require(clusters >= 65525 && (long)fatSectors * sector / 4 >= clusters + 2 &&
            U32(writes[firstFat], 8) == 0x0FFFFFFF &&
            writes[firstFat].SequenceEqual(writes[secondFat]), "tabelas FAT");
        Require(writes[root].AsSpan(0, 11).SequenceEqual("SWITCH     "u8) &&
            writes[root][11] == 8, "diretório raiz");
        Require(order[^3] == -1 && order[^2] == 0 && order[^1] == -1,
            "gravação do setor primário após a confirmação de escrita das tabelas");
    }

    private static uint U32(byte[] bytes, int offset) =>
        BinaryPrimitives.ReadUInt32LittleEndian(bytes.AsSpan(offset));

    private static void Require(bool condition, string expected)
    {
        if (!condition)
            throw new InvalidOperationException($"Falha no teste FAT32: {expected}.");
    }
}
