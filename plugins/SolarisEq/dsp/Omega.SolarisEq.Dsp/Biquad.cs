namespace Omega.Native.Plugins.SolarisEq;

internal sealed class Biquad
{
    private float _b0 = 1.0f;
    private float _b1;
    private float _b2;
    private float _a1;
    private float _a2;
    private float _z1Left;
    private float _z2Left;
    private float _z1Right;
    private float _z2Right;

    public void Reset()
    {
        _z1Left = 0.0f;
        _z2Left = 0.0f;
        _z1Right = 0.0f;
        _z2Right = 0.0f;
    }

    public void ConfigureHighPass(double sampleRate, double frequency)
    {
        var w0 = AngularFrequency(sampleRate, frequency);
        var cosine = Math.Cos(w0);
        var alpha = Math.Sin(w0) / Math.Sqrt(2.0);
        var a0 = 1.0 + alpha;
        Set(((1.0 + cosine) * 0.5) / a0, -(1.0 + cosine) / a0,
            ((1.0 + cosine) * 0.5) / a0, (-2.0 * cosine) / a0, (1.0 - alpha) / a0);
    }

    public void ConfigurePeak(double sampleRate, double frequency, double gainDb, double q)
    {
        var w0 = AngularFrequency(sampleRate, frequency);
        var cosine = Math.Cos(w0);
        var amplitude = Math.Pow(10.0, gainDb / 40.0);
        var alpha = Math.Sin(w0) / (2.0 * Math.Max(0.01, q));
        var a0 = 1.0 + alpha / amplitude;
        Set((1.0 + alpha * amplitude) / a0, (-2.0 * cosine) / a0,
            (1.0 - alpha * amplitude) / a0, (-2.0 * cosine) / a0,
            (1.0 - alpha / amplitude) / a0);
    }

    public void ConfigureLowShelf(double sampleRate, double frequency, double gainDb)
    {
        var w0 = AngularFrequency(sampleRate, frequency);
        var cosine = Math.Cos(w0);
        var amplitude = Math.Pow(10.0, gainDb / 40.0);
        var alpha = Math.Sin(w0) / Math.Sqrt(2.0);
        var beta = 2.0 * Math.Sqrt(amplitude) * alpha;
        var a0 = (amplitude + 1.0) + (amplitude - 1.0) * cosine + beta;
        Set(amplitude * ((amplitude + 1.0) - (amplitude - 1.0) * cosine + beta) / a0,
            2.0 * amplitude * ((amplitude - 1.0) - (amplitude + 1.0) * cosine) / a0,
            amplitude * ((amplitude + 1.0) - (amplitude - 1.0) * cosine - beta) / a0,
            -2.0 * ((amplitude - 1.0) + (amplitude + 1.0) * cosine) / a0,
            ((amplitude + 1.0) + (amplitude - 1.0) * cosine - beta) / a0);
    }

    public void ConfigureHighShelf(double sampleRate, double frequency, double gainDb)
    {
        var w0 = AngularFrequency(sampleRate, frequency);
        var cosine = Math.Cos(w0);
        var amplitude = Math.Pow(10.0, gainDb / 40.0);
        var alpha = Math.Sin(w0) / Math.Sqrt(2.0);
        var beta = 2.0 * Math.Sqrt(amplitude) * alpha;
        var a0 = (amplitude + 1.0) - (amplitude - 1.0) * cosine + beta;
        Set(amplitude * ((amplitude + 1.0) + (amplitude - 1.0) * cosine + beta) / a0,
            -2.0 * amplitude * ((amplitude - 1.0) + (amplitude + 1.0) * cosine) / a0,
            amplitude * ((amplitude + 1.0) + (amplitude - 1.0) * cosine - beta) / a0,
            2.0 * ((amplitude - 1.0) - (amplitude + 1.0) * cosine) / a0,
            ((amplitude + 1.0) - (amplitude - 1.0) * cosine - beta) / a0);
    }

    public float ProcessLeft(float input)
    {
        var output = _b0 * input + _z1Left;
        _z1Left = _b1 * input - _a1 * output + _z2Left;
        _z2Left = _b2 * input - _a2 * output;
        return AudioMath.Sanitize(output);
    }

    public float ProcessRight(float input)
    {
        var output = _b0 * input + _z1Right;
        _z1Right = _b1 * input - _a1 * output + _z2Right;
        _z2Right = _b2 * input - _a2 * output;
        return AudioMath.Sanitize(output);
    }

    private static double AngularFrequency(double sampleRate, double frequency)
        => 2.0 * Math.PI * Math.Clamp(frequency, 10.0, sampleRate * 0.45) / sampleRate;

    private void Set(double b0, double b1, double b2, double a1, double a2)
    {
        _b0 = (float)b0;
        _b1 = (float)b1;
        _b2 = (float)b2;
        _a1 = (float)a1;
        _a2 = (float)a2;
    }
}
