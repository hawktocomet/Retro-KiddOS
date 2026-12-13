using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using Microsoft.Win32.SafeHandles;

public static class KiddosRawCard
{
    [DllImport("kernel32", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern SafeFileHandle CreateFile(string path, uint access, uint share, IntPtr attrs,
        uint disposition, uint flags, IntPtr template);
    [DllImport("kernel32", SetLastError = true)]
    static extern bool DeviceIoControl(SafeFileHandle handle, uint code, IntPtr input,
        uint inSize, byte[] value, uint outSize, out uint returned, IntPtr overlapped);
    [DllImport("kernel32", SetLastError = true)]
    static extern bool WriteFile(SafeFileHandle handle, IntPtr data, uint size, out uint written, IntPtr overlapped);
    [DllImport("kernel32", SetLastError = true)]
    static extern bool ReadFile(SafeFileHandle handle, IntPtr data, uint size, out uint read, IntPtr overlapped);
    [DllImport("kernel32", SetLastError = true)]
    static extern bool SetFilePointerEx(SafeFileHandle handle, long offset, out long actual, uint move);
    [DllImport("kernel32", SetLastError = true)]
    static extern bool FlushFileBuffers(SafeFileHandle handle);
    [DllImport("kernel32", SetLastError = true)]
    static extern IntPtr VirtualAlloc(IntPtr address, UIntPtr size, uint type, uint protection);
    [DllImport("kernel32", SetLastError = true)]
    static extern bool VirtualFree(IntPtr address, UIntPtr size, uint type);

    static void Check(bool success, string message)
    {
        if (!success) throw new Win32Exception(Marshal.GetLastWin32Error(), message);
    }

    static SafeFileHandle Open(string path, uint flags, uint access = 0xC0000000)
    {
        SafeFileHandle handle = CreateFile(path, access, 3, IntPtr.Zero, 3, flags, IntPtr.Zero);
        Check(!handle.IsInvalid, "Cannot open " + path);
        return handle;
    }

    static byte[] Control(SafeFileHandle handle, uint code, int length, string message)
    {
        byte[] output = length == 0 ? null : new byte[length];
        uint actual;
        Check(DeviceIoControl(handle, code, IntPtr.Zero, 0, output, (uint)length, out actual, IntPtr.Zero), message);
        if (actual != length) throw new IOException("Unexpected result length: " + message);
        return output;
    }

    static int DiskNumber(SafeFileHandle handle)
    {
        return BitConverter.ToInt32(Control(handle, 0x2d1080, 12, "Get storage device number"), 4);
    }

    static void SeekStart(SafeFileHandle disk)
    {
        long position;
        Check(SetFilePointerEx(disk, 0, out position, 0), "Seek to the start of the card");
    }

    public static string CaptureReadOnlyRange(FileStream destination, int number, long capacity,
        long start, long length, Action checkBinding)
    {
        if (start < 0 || length <= 0 || start % 512 != 0 || length % 512 != 0 || start > capacity - length)
            throw new ArgumentOutOfRangeException("start", "Capture range exceeds the authorized device or sector alignment.");
        const uint blockSize = 4 * 1024 * 1024;
        byte[] bytes = new byte[blockSize];
        IntPtr aligned = VirtualAlloc(IntPtr.Zero, (UIntPtr)blockSize, 0x3000, 4);
        Check(aligned != IntPtr.Zero, "Allocate aligned capture buffer");
        try {
            using (SafeFileHandle disk = Open(@"\\.\PhysicalDrive" + number, 0x20000000, 0x80000000))
            using (SHA256 digest = SHA256.Create()) {
                if (DiskNumber(disk) != number ||
                    BitConverter.ToInt64(Control(disk, 0x7405c, 8, "Get capture device capacity"), 0) != capacity)
                    throw new IOException("Raw capture handle does not identify the disposable card.");
                checkBinding();
                long actual;
                Check(SetFilePointerEx(disk, start, out actual, 0), "Seek to capture offset " + start);
                if (actual != start) throw new IOException("Unexpected raw capture position.");
                for (long offset = 0; offset < length;) {
                    uint count = (uint)Math.Min(blockSize, length - offset);
                    uint read;
                    Check(ReadFile(disk, aligned, count, out read, IntPtr.Zero), "Read card at " + (start + offset));
                    if (read != count) throw new EndOfStreamException("Short raw capture at " + (start + offset));
                    Marshal.Copy(aligned, bytes, 0, (int)count);
                    digest.TransformBlock(bytes, 0, (int)count, bytes, 0);
                    destination.Write(bytes, 0, (int)count);
                    offset += count;
                    if (offset % (512L * 1024 * 1024) == 0)
                        Console.WriteLine("Captured {0:N0} of {1:N0} bytes", offset, length);
                }
                destination.Flush(true);
                digest.TransformFinalBlock(bytes, 0, 0);
                return BitConverter.ToString(digest.Hash).Replace("-", "");
            }
        } finally {
            VirtualFree(aligned, UIntPtr.Zero, 0x8000);
        }
    }

    public static string WriteVerified(FileStream source, string expected, int number, string[] letters,
        long capacity, Action checkBinding)
    {
        const int blockSize = 4 * 1024 * 1024;
        byte[] bytes = new byte[blockSize];
        IntPtr aligned = VirtualAlloc(IntPtr.Zero, (UIntPtr)blockSize, 0x3000, 4);
        Check(aligned != IntPtr.Zero, "Allocate aligned raw I/O buffer");
        var volumes = new List<SafeFileHandle>();
        try {
            foreach (string letter in letters) volumes.Add(Open(@"\\.\" + letter + ":", 0));
            using (SafeFileHandle disk = Open(@"\\.\PhysicalDrive" + number, 0xA0000000)) {
                if (DiskNumber(disk) != number ||
                    BitConverter.ToInt64(Control(disk, 0x7405c, 8, "Get raw disk capacity"), 0) != capacity)
                    throw new IOException("Raw handles do not identify the authorized card.");
                foreach (SafeFileHandle volume in volumes)
                    if (DiskNumber(volume) != number)
                        throw new IOException("A volume does not belong to the authorized card.");

                checkBinding();
                foreach (SafeFileHandle volume in volumes)
                    Control(volume, 0x90018, 0, "Lock the volume. Close Explorer and any other program using it.");
                foreach (SafeFileHandle volume in volumes)
                    Control(volume, 0x90020, 0, "Dismount the locked volume");
                SeekStart(disk);
                source.Position = 0;
                long length = source.Length;
                for (long offset = 0; offset < length;) {
                    int count = (int)Math.Min(blockSize, length - offset);
                    int filled = 0;
                    while (filled < count) {
                        int read = source.Read(bytes, filled, count - filled);
                        if (read == 0) throw new EndOfStreamException("Image changed during transfer.");
                        filled += read;
                    }
                    Marshal.Copy(bytes, 0, aligned, count);
                    uint written;
                    Check(WriteFile(disk, aligned, (uint)count, out written, IntPtr.Zero), "Write raw card at " + offset);
                    if (written != count) throw new IOException("Short raw write at " + offset);
                    offset += count;
                    if (offset % (256L * 1024 * 1024) == 0)
                        Console.WriteLine("Written {0:N0} of {1:N0} bytes", offset, length);
                }
                Check(FlushFileBuffers(disk), "Flush the raw device");
                SeekStart(disk);
                Console.WriteLine("Checking complete unbuffered read-back");
                using (SHA256 digest = SHA256.Create()) {
                    for (long offset = 0; offset < length;) {
                        int count = (int)Math.Min(blockSize, length - offset);
                        uint read;
                        Check(ReadFile(disk, aligned, (uint)count, out read, IntPtr.Zero), "Read back raw card at " + offset);
                        if (read != count) throw new IOException("Short raw read at " + offset);
                        Marshal.Copy(aligned, bytes, 0, count);
                        digest.TransformBlock(bytes, 0, count, bytes, 0);
                        offset += count;
                    }
                    digest.TransformFinalBlock(bytes, 0, 0);
                    string result = BitConverter.ToString(digest.Hash).Replace("-", "");
                    if (!String.Equals(result, expected, StringComparison.OrdinalIgnoreCase))
                        throw new IOException("Raw read-back SHA-256 mismatch. Keep the card out of the handheld.");
                    return result;
                }
            }
        } finally {
            foreach (SafeFileHandle volume in volumes) volume.Dispose();
            VirtualFree(aligned, UIntPtr.Zero, 0x8000);
        }
    }
}
