using System.Buffers.Binary;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text.Json;
using Microsoft.Win32.SafeHandles;

internal static class WindowsDisks
{
    internal static readonly string PowerShell = Path.Combine(
        Environment.SystemDirectory, "WindowsPowerShell", "v1.0", "powershell.exe");

    internal const string Discovery = """
        function Get-NXCard {
            foreach ($disk in Get-Disk) {
                if ($disk.IsBoot -or $disk.IsSystem -or $disk.IsOffline -or $disk.IsReadOnly -or
                    $disk.BusType -notin @('SD', 'MMC', 'USB') -or !$disk.UniqueId) { continue }
                $parts = @(Get-Partition -DiskNumber $disk.Number -ErrorAction SilentlyContinue |
                    Where-Object { $_.GptType -ne '{c12a7328-f81f-11d2-ba4b-00a0c93ec93b}' })
                if ($parts.Count -ne 1) { continue }
                $part = $parts[0]
                if ($part.DriveLetter -notmatch '^[A-Z]$' -or $part.IsReadOnly -or $part.IsOffline) { continue }
                $vol = Get-Volume -DriveLetter $part.DriveLetter -ErrorAction SilentlyContinue
                if (!$vol -or $vol.FileSystem -notin @('FAT', 'FAT32', 'exFAT')) { continue }
                if ($disk.BusType -eq 'USB' -and $vol.DriveType -ne 'Removable') { continue }
                $name = if ($vol.FileSystemLabel) { $vol.FileSystemLabel } else { $disk.FriendlyName }
                [pscustomobject]@{
                    Id = [string]$part.DriveLetter
                    Whole = [string]$disk.Number
                    Name = [string]$name
                    Identity = "$($disk.UniqueId)|$($disk.SerialNumber)|$($disk.Signature)|$($disk.Guid)|$($vol.UniqueId)"
                    Bytes = [long]$part.Size
                    Offset = [long]$part.Offset
                    Sector = [int]$disk.LogicalSectorSize
                }
            }
        }
        """;

    internal static string RunScript(string script) => SystemCommand.Run(
        PowerShell, "-NoProfile", "-NonInteractive", "-EncodedCommand", Encode(script));

    internal static string Encode(string script) => Convert.ToBase64String(System.Text.Encoding.Unicode.GetBytes(script));

    internal static void Format(Device selected, int cluster)
    {
        if (selected.Id.Length != 1 || selected.Id[0] is < 'A' or > 'Z' ||
            !uint.TryParse(selected.Whole, out uint disk))
            throw new IOException("Identificador de unidade inválido.");

        EnsureSame();
        using SafeFileHandle handle = CreateFile(@"\\.\" + selected.Id + ":", 0xC0000000,
            3, IntPtr.Zero, 3, 0x80000000, IntPtr.Zero);
        if (handle.IsInvalid)
            throw new Win32Exception(Marshal.GetLastWin32Error());

        // The extents identify the physical partition behind this exact open handle.
        Check(Control(handle, 0x00560000, new byte[32]), disk, selected);
        EnsureSame();
        Control(handle, 0x00090018, []);
        Control(handle, 0x00090020, []);
        Control(handle, 0x00090083, []);
        Check(Control(handle, 0x00560000, new byte[32]), disk, selected);

        // Raw volume I/O may be unbuffered. VirtualAlloc supplies a page-aligned buffer.
        IntPtr buffer = VirtualAlloc(IntPtr.Zero, (nuint)(1024 * 1024), 0x3000, 4);
        if (buffer == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error());
        try
        {
            Fat32.Write(selected.Bytes, selected.Sector, selected.Offset, cluster, (position, bytes, count) =>
            {
                Marshal.Copy(bytes, 0, buffer, count);
                if (!SetFilePointerEx(handle, position, out _, 0) ||
                    !WriteFile(handle, buffer, (uint)count, out uint written, IntPtr.Zero))
                    throw new Win32Exception(Marshal.GetLastWin32Error());
                if (written != count)
                    throw new IOException("Gravação incompleta no cartão.");
            }, () =>
            {
                if (!FlushFileBuffers(handle))
                    throw new Win32Exception(Marshal.GetLastWin32Error());
            });
        }
        finally
        {
            VirtualFree(buffer, 0, 0x8000);
        }

        void EnsureSame()
        {
            string json = RunScript("$ErrorActionPreference = 'Stop'\n" +
                "[Console]::OutputEncoding = [Text.Encoding]::UTF8\n" + Discovery +
                "\nConvertTo-Json -InputObject @(Get-NXCard) -Compress");
            if (!(JsonSerializer.Deserialize<Device[]>(json) ?? []).Contains(selected))
                throw new IOException("O cartão mudou ou foi removido.");
        }
    }

    private static void Check(byte[] extents, uint disk, Device selected)
    {
        if (BinaryPrimitives.ReadUInt32LittleEndian(extents) != 1 ||
            BinaryPrimitives.ReadUInt32LittleEndian(extents.AsSpan(8)) != disk ||
            BinaryPrimitives.ReadInt64LittleEndian(extents.AsSpan(16)) != selected.Offset ||
            BinaryPrimitives.ReadInt64LittleEndian(extents.AsSpan(24)) != selected.Bytes)
            throw new IOException("A unidade aberta não corresponde à partição selecionada.");
    }

    private static byte[] Control(SafeFileHandle handle, uint code, byte[] result)
    {
        if (!DeviceIoControl(handle, code, IntPtr.Zero, 0, result, (uint)result.Length, out _, IntPtr.Zero))
            throw new Win32Exception(Marshal.GetLastWin32Error());
        return result;
    }

    [DllImport("kernel32.dll", EntryPoint = "CreateFileW", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr security,
        uint disposition, uint attributes, IntPtr template);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DeviceIoControl(SafeFileHandle handle, uint control, IntPtr input,
        uint inputSize, [Out] byte[] output, uint outputSize, out uint returned, IntPtr overlapped);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr VirtualAlloc(IntPtr address, nuint bytes, uint allocationType, uint protection);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool VirtualFree(IntPtr address, nuint bytes, uint freeType);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool SetFilePointerEx(SafeFileHandle handle, long distance, out long position, uint method);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool WriteFile(SafeFileHandle handle, IntPtr buffer, uint count, out uint written,
        IntPtr overlapped);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool FlushFileBuffers(SafeFileHandle handle);
}
