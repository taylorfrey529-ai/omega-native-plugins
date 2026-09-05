using System.Threading;

namespace Omega.Native.Plugins.Fet76;

internal sealed unsafe class Fet76Processor
{
    private double _sampleRate = 48_000.0;

    private double _inputDb = 6.0;
    private double _outputDb = 0.0;
    private double _attackMs = 0.20;
    private double _releaseMs = 350.0;
    private double _ratioIndex = 0.0;
    private double _mixPercent = 100.0;
    private double _bypass;

    private float _gainReductionDb;
    private long _meterBits;

    public void Activate(double sampleRate)
    {
        if (!double.IsFinite(sampleRate) || sampleRate < 8_000.0 || sampleRate > 768_000.0)
            throw new ArgumentOutOfRangeException(nameof(sampleRate));

        _sampleRate = sampleRate;
        Reset();
    }

    public void Reset()
    {
        _gainReductionDb = 0.0f;
        Interlocked.Exchange(ref _meterBits, BitConverter.DoubleToInt64Bits(0.0));
    }

    public void SetParameter(int index, double value)
    {
        if (!double.IsFinite(value))
            return;

        switch (index)
        {
            case 0: Volatile.Write(ref _inputDb, Math.Clamp(value, -18.0, 30.0)); break;
            case 1: Volatile.Write(ref _outputDb, Math.Clamp(value, -24.0, 24.0)); break;
            case 2: Volatile.Write(ref _attackMs, Math.Clamp(value, 0.02, 0.80)); break;
            case 3: Volatile.Write(ref _releaseMs, Math.Clamp(value, 50.0, 1100.0)); break;
            case 4: Volatile.Write(ref _ratioIndex, Math.Clamp(Math.Round(value), 0.0, 4.0)); break;
            case 5: Volatile.Write(ref _mixPercent, Math.Clamp(value, 0.0, 100.0)); break;
            case 6: Volatile.Write(ref _bypass, value >= 0.5 ? 1.0 : 0.0); break;
        }
    }

    public double GetMeter(int index)
        => index == 0 ? BitConverter.Int64BitsToDouble(Volatile.Read(ref _meterBits)) : 0.0;

    public void Process(float* inputLeft, float* inputRight, float* outputLeft, float* outputRight, int frames)
    {
        if (frames <= 0)
            return;

        var inputDb = (float)Volatile.Read(ref _inputDb);
        var outputDb = (float)Volatile.Read(ref _outputDb);
        var attackMs = (float)Volatile.Read(ref _attackMs);
        var releaseMs = (float)Volatile.Read(ref _releaseMs);
        var ratioIndex = (int)Math.Clamp(Math.Round(Volatile.Read(ref _ratioIndex)), 0.0, 4.0);
        var mix = (float)(Volatile.Read(ref _mixPercent) * 0.01);
        var bypass = Volatile.Read(ref _bypass) >= 0.5;

        if (bypass)
        {
            for (var i = 0; i < frames; i++)
            {
                outputLeft[i] = AudioMath.Sanitize(inputLeft[i]);
                outputRight[i] = AudioMath.Sanitize(inputRight[i]);
            }

            _gainReductionDb = 0.0f;
            Interlocked.Exchange(ref _meterBits, BitConverter.DoubleToInt64Bits(0.0));
            return;
        }

        var ratio = ratioIndex switch
        {
            0 => 4.0f,
            1 => 8.0f,
            2 => 12.0f,
            3 => 20.0f,
            _ => 30.0f
        };

        const float thresholdDb = -18.0f;
        var sampleRate = (float)_sampleRate;
        var attack = AudioMath.TimeCoefficient(attackMs, sampleRate);
        var release = AudioMath.TimeCoefficient(releaseMs, sampleRate);
        var inputGain = AudioMath.DbToGain(inputDb);
        var outputGain = AudioMath.DbToGain(outputDb);
        var detectorBias = ratioIndex == 4 ? 2.5f : 0.0f;
        var saturation = ratioIndex == 4 ? 1.55f : 1.18f;
        var saturationNorm = MathF.Tanh(saturation);
        var gr = _gainReductionDb;

        for (var i = 0; i < frames; i++)
        {
            var dryL = AudioMath.Sanitize(inputLeft[i]);
            var dryR = AudioMath.Sanitize(inputRight[i]);
            var drivenL = dryL * inputGain;
            var drivenR = dryR * inputGain;

            var detector = MathF.Max(MathF.Abs(drivenL), MathF.Abs(drivenR));
            var levelDb = AudioMath.GainToDb(detector) + detectorBias;
            var overDb = MathF.Max(0.0f, levelDb - thresholdDb);
            var targetGr = overDb * (1.0f - (1.0f / ratio));

            var coefficient = targetGr > gr ? attack : release;
            gr = coefficient * gr + (1.0f - coefficient) * targetGr;

            var compressionGain = AudioMath.DbToGain(-gr);
            var coloredL = MathF.Tanh(drivenL * saturation) / saturationNorm;
            var coloredR = MathF.Tanh(drivenR * saturation) / saturationNorm;
            var wetL = coloredL * compressionGain * outputGain;
            var wetR = coloredR * compressionGain * outputGain;

            outputLeft[i] = AudioMath.Sanitize(dryL + (wetL - dryL) * mix);
            outputRight[i] = AudioMath.Sanitize(dryR + (wetR - dryR) * mix);
        }

        _gainReductionDb = Math.Clamp(gr, 0.0f, 30.0f);
        Interlocked.Exchange(ref _meterBits, BitConverter.DoubleToInt64Bits(_gainReductionDb));
    }
}
