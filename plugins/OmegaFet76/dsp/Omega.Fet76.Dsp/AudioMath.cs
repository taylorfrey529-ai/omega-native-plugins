namespace Omega.Native.Plugins.Fet76;

internal static class AudioMath
{
    public static float DbToGain(float db) => MathF.Pow(10.0f, db / 20.0f);

    public static float GainToDb(float gain)
        => 20.0f * MathF.Log10(MathF.Max(gain, 1.0e-12f));

    public static float TimeCoefficient(float milliseconds, float sampleRate)
    {
        var seconds = MathF.Max(milliseconds, 0.001f) * 0.001f;
        return MathF.Exp(-1.0f / (seconds * MathF.Max(sampleRate, 1.0f)));
    }

    public static float Sanitize(float value)
    {
        if (!float.IsFinite(value))
            return 0.0f;
        return MathF.Abs(value) < 1.0e-30f ? 0.0f : value;
    }
}
