using System.Runtime.InteropServices;

namespace Omega.Native.Plugins.Fet76;

public static unsafe class Exports
{
    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_abi_version")]
    public static int AbiVersion() => 1;

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_create")]
    public static nint Create()
    {
        try
        {
            return GCHandle.ToIntPtr(GCHandle.Alloc(new Fet76Processor(), GCHandleType.Normal));
        }
        catch
        {
            return 0;
        }
    }

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_destroy")]
    public static void Destroy(nint handle)
    {
        if (handle == 0)
            return;

        try
        {
            var gcHandle = GCHandle.FromIntPtr(handle);
            if (gcHandle.IsAllocated)
                gcHandle.Free();
        }
        catch
        {
        }
    }

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_activate")]
    public static int Activate(nint handle, double sampleRate)
    {
        try
        {
            Get(handle).Activate(sampleRate);
            return 1;
        }
        catch
        {
            return 0;
        }
    }

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_reset")]
    public static void Reset(nint handle)
    {
        try
        {
            Get(handle).Reset();
        }
        catch
        {
        }
    }

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_set_parameter")]
    public static void SetParameter(nint handle, int index, double value)
    {
        try
        {
            Get(handle).SetParameter(index, value);
        }
        catch
        {
        }
    }

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_get_meter")]
    public static double GetMeter(nint handle, int index)
    {
        try
        {
            return Get(handle).GetMeter(index);
        }
        catch
        {
            return 0.0;
        }
    }

    [UnmanagedCallersOnly(EntryPoint = "omega_fet76_process")]
    public static int Process(
        nint handle,
        float* inputLeft,
        float* inputRight,
        float* outputLeft,
        float* outputRight,
        int frames)
    {
        if (handle == 0 || inputLeft == null || inputRight == null || outputLeft == null || outputRight == null || frames < 0)
            return 0;

        try
        {
            Get(handle).Process(inputLeft, inputRight, outputLeft, outputRight, frames);
            return 1;
        }
        catch
        {
            for (var i = 0; i < frames; i++)
            {
                outputLeft[i] = 0.0f;
                outputRight[i] = 0.0f;
            }
            return 0;
        }
    }

    private static Fet76Processor Get(nint handle)
    {
        if (handle == 0)
            throw new ArgumentNullException(nameof(handle));

        return GCHandle.FromIntPtr(handle).Target as Fet76Processor
            ?? throw new InvalidOperationException("Invalid Omega FET-76 DSP handle.");
    }
}
