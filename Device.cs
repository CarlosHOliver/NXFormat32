using System.Diagnostics;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml.Linq;

internal sealed record Device(
    string Id, string Whole, string Name, string Identity, long Bytes, long Offset, int Sector)
{
    public string Display => $"{Name} · {Bytes / 1_000_000_000.0:0.0} GB · {Id}";
}

internal static class SystemCommand
{
    internal static string Run(string program, params string[] arguments)
    {
        using var process = new Process
        {
            StartInfo = new ProcessStartInfo(program)
            {
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8,
                StandardErrorEncoding = Encoding.UTF8
            }
        };
        foreach (string argument in arguments)
            process.StartInfo.ArgumentList.Add(argument);
        process.Start();
        Task<string> output = process.StandardOutput.ReadToEndAsync();
        Task<string> error = process.StandardError.ReadToEndAsync();
        process.WaitForExit();
        if (process.ExitCode != 0)
            throw new IOException(error.GetAwaiter().GetResult().Trim());
        return output.GetAwaiter().GetResult();
    }
}

internal static class MacDisks
{
    private const string DiskUtil = "/usr/sbin/diskutil";
    private const string DevicePattern = @"^disk[0-9]+s[0-9]+$";

    internal static IEnumerable<Device> Scan()
    {
        XElement list = Plist("list", "-plist");
        var disks = Get(list, "AllDisksAndPartitions")?.Elements() ?? [];
        foreach (XElement disk in disks)
        {
            string whole = Value(disk, "DeviceIdentifier");
            var partitions = (Get(disk, "Partitions")?.Elements() ?? [])
                .Where(part => Value(part, "Content") != "EFI").ToArray();
            if (!Regex.IsMatch(whole, @"^disk[0-9]+$") || partitions.Length != 1)
                continue;

            string id = Value(partitions[0], "DeviceIdentifier");
            if (!Regex.IsMatch(id, DevicePattern))
                continue;

            Device? candidate;
            try { candidate = Inspect(whole, id); }
            catch (IOException) { continue; }
            if (candidate is not null)
                yield return candidate;
        }
    }

    internal static void Format(Device selected, int cluster)
    {
        if (getuid() != 0 || !Regex.IsMatch(selected.Id, DevicePattern))
            throw new IOException("A formatação exige autorização do administrador.");
        EnsureSame();
        // Non-forced unmount fails if another process still uses the partition.
        SystemCommand.Run(DiskUtil, "unmount", selected.Id);
        try
        {
            using var volume = File.OpenHandle("/dev/r" + selected.Id, FileMode.Open,
                FileAccess.ReadWrite, FileShare.None);
            EnsureSame();
            if (True(Plist("info", "-plist", selected.Id), "Mounted"))
                throw new IOException("A partição está montada.");
            Fat32.Write(selected.Bytes, selected.Sector, selected.Offset, cluster, (position, bytes, count) =>
            {
                nint written = pwrite(volume, bytes, (nuint)count, position);
                if (written != count)
                    throw new IOException($"Gravação incompleta no cartão (errno {Marshal.GetLastPInvokeError()}).");
            }, () =>
            {
                if (fsync(volume) != 0)
                    throw new IOException($"Não foi possível sincronizar o cartão (errno {Marshal.GetLastPInvokeError()}).");
            });
        }
        catch
        {
            try
            {
                if (Scan().Contains(selected))
                    SystemCommand.Run(DiskUtil, "mount", selected.Id);
            }
            catch (IOException) { }
            throw;
        }
        SystemCommand.Run(DiskUtil, "mount", selected.Id);

        void EnsureSame()
        {
            if (!Scan().Contains(selected))
                throw new IOException("O cartão mudou ou foi removido.");
        }
    }

    private static Device? Inspect(string whole, string id)
    {
        XElement disk = Plist("info", "-plist", whole);
        string bus = Value(disk, "BusProtocol");
        bool cardBus = bus is "Secure Digital" or "SD" or "SD Card" or "SD/MMC";
        bool usbReader = bus == "USB" && (True(disk, "RemovableMedia") || True(disk, "Removable"));
        if ((!cardBus && !usbReader) || !True(disk, "WholeDisk") || !True(disk, "Writable") ||
            Value(disk, "VirtualOrPhysical") != "Physical")
            return null;

        XElement partition = Plist("info", "-plist", id);
        if (Value(partition, "ParentWholeDisk") != whole ||
            Value(partition, "FilesystemType") is not ("exfat" or "msdos") ||
            !True(partition, "Writable") ||
            !long.TryParse(Value(partition, "TotalSize"), out long bytes) ||
            !long.TryParse(Value(partition, "PartitionMapPartitionOffset"), out long offset) ||
            !int.TryParse(Value(partition, "DeviceBlockSize"), out int sector))
            return null;

        string name = Value(partition, "VolumeName");
        if (name.Length == 0)
            name = Value(disk, "MediaName");
        string identity = string.Join('|', Value(disk, "IORegistryEntryName"),
            Value(disk, "TotalSize"), Value(partition, "VolumeUUID"), Value(partition, "DiskUUID"));
        return new Device(id, whole, name, identity, bytes, offset, sector);
    }

    private static XElement Plist(params string[] arguments) =>
        XDocument.Parse(SystemCommand.Run(DiskUtil, arguments)).Root!.Element("dict")!;

    private static XElement? Get(XElement dictionary, string key) =>
        dictionary.Elements("key").FirstOrDefault(item => item.Value == key)?.ElementsAfterSelf().FirstOrDefault();

    private static string Value(XElement dictionary, string key) => Get(dictionary, key)?.Value ?? "";
    private static bool True(XElement dictionary, string key) => Get(dictionary, key)?.Name == "true";

    [DllImport("libSystem.B.dylib", SetLastError = true)]
    private static extern nint pwrite(SafeFileHandle fd, byte[] buffer, nuint count, long offset);

    [DllImport("libSystem.B.dylib", SetLastError = true)]
    private static extern int fsync(SafeFileHandle fd);

    [DllImport("libSystem.B.dylib")]
    private static extern uint getuid();
}
