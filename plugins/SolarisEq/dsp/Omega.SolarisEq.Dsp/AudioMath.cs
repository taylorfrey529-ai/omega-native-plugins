namespace Omega.Native.Plugins.SolarisEq;

internal static class AudioMath
{
    public static float DbToGain(float db) => MathF.Pow(10.0f, db / 20.0f);

    public static float Sanitize(float value)
    {
        if (!float.IsFinite(value))
            return 0.0f;
        return MathF.Abs(value) < 1.0e-30f ? 0.0f : value;
    }
}
