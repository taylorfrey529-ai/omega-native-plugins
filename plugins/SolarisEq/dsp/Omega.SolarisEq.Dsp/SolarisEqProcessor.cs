using System.Threading;

namespace Omega.Native.Plugins.SolarisEq;

internal sealed unsafe class SolarisEqProcessor
{
    private readonly Biquad _highPass = new();
    private readonly Biquad _lowShelf = new();
    private readonly Biquad _lowMid = new();
    private readonly Biquad _highMid = new();
    private readonly Biquad _highShelf = new();

    private double _sampleRate = 48_000.0;
    private double _inputDb;
    private double _highPassHz = 30.0;
    private double _lowFrequencyHz = 100.0;
    private double _lowGainDb;
    private double _lowMidFrequencyHz = 400.0;
    private double _lowMidGainDb;
    private double _lowMidQ = 0.8;
    private double _highMidFrequencyHz = 2_500.0;
    private double _highMidGainDb;
    private double _highMidQ = 1.0;
    private double _highFrequencyHz = 8_000.0;
    private double _highGainDb;
    private double _outputDb;
    private double _mixPercent = 100.0;
    private double _bypass;

    public void Activate(double sampleRate)
    {
        if (!double.IsFinite(sampleRate) || sampleRate < 8_000.0 || sampleRate > 768_000.0)
            throw new ArgumentOutOfRangeException(nameof(sampleRate));
        _sampleRate = sampleRate;
        Reset();
    }

    public void Reset()
    {
        _highPass.Reset();
        _lowShelf.Reset();
        _lowMid.Reset();
        _highMid.Reset();
        _highShelf.Reset();
    }

    public void SetParameter(int index, double value)
    {
        if (!double.IsFinite(value))
            return;
        switch (index)
        {
            case 0: Volatile.Write(ref _inputDb, Math.Clamp(value, -18.0, 18.0)); break;
            case 1: Volatile.Write(ref _highPassHz, Math.Clamp(value, 20.0, 500.0)); break;
            case 2: Volatile.Write(ref _lowFrequencyHz, Math.Clamp(value, 40.0, 400.0)); break;
            case 3: Volatile.Write(ref _lowGainDb, Math.Clamp(value, -18.0, 18.0)); break;
            case 4: Volatile.Write(ref _lowMidFrequencyHz, Math.Clamp(value, 100.0, 4_000.0)); break;
            case 5: Volatile.Write(ref _lowMidGainDb, Math.Clamp(value, -18.0, 18.0)); break;
            case 6: Volatile.Write(ref _lowMidQ, Math.Clamp(value, 0.2, 4.0)); break;
            case 7: Volatile.Write(ref _highMidFrequencyHz, Math.Clamp(value, 500.0, 12_000.0)); break;
            case 8: Volatile.Write(ref _highMidGainDb, Math.Clamp(value, -18.0, 18.0)); break;
            case 9: Volatile.Write(ref _highMidQ, Math.Clamp(value, 0.2, 4.0)); break;
            case 10: Volatile.Write(ref _highFrequencyHz, Math.Clamp(value, 2_000.0, 18_000.0)); break;
            case 11: Volatile.Write(ref _highGainDb, Math.Clamp(value, -18.0, 18.0)); break;
            case 12: Volatile.Write(ref _outputDb, Math.Clamp(value, -18.0, 18.0)); break;
            case 13: Volatile.Write(ref _mixPercent, Math.Clamp(value, 0.0, 100.0)); break;
            case 14: Volatile.Write(ref _bypass, value >= 0.5 ? 1.0 : 0.0); break;
        }
    }

    public void Process(float* inputLeft, float* inputRight, float* outputLeft, float* outputRight, int frames)
    {
        if (frames <= 0)
            return;

        var bypass = Volatile.Read(ref _bypass) >= 0.5;
        if (bypass)
        {
            for (var i = 0; i < frames; i++)
            {
                outputLeft[i] = AudioMath.Sanitize(inputLeft[i]);
                outputRight[i] = AudioMath.Sanitize(inputRight[i]);
            }
            return;
        }

        var inputGain = AudioMath.DbToGain((float)Volatile.Read(ref _inputDb));
        var outputGain = AudioMath.DbToGain((float)Volatile.Read(ref _outputDb));
        var mix = (float)(Volatile.Read(ref _mixPercent) * 0.01);
        _highPass.ConfigureHighPass(_sampleRate, Volatile.Read(ref _highPassHz));
        _lowShelf.ConfigureLowShelf(_sampleRate, Volatile.Read(ref _lowFrequencyHz), Volatile.Read(ref _lowGainDb));
        _lowMid.ConfigurePeak(_sampleRate, Volatile.Read(ref _lowMidFrequencyHz), Volatile.Read(ref _lowMidGainDb), Volatile.Read(ref _lowMidQ));
        _highMid.ConfigurePeak(_sampleRate, Volatile.Read(ref _highMidFrequencyHz), Volatile.Read(ref _highMidGainDb), Volatile.Read(ref _highMidQ));
        _highShelf.ConfigureHighShelf(_sampleRate, Volatile.Read(ref _highFrequencyHz), Volatile.Read(ref _highGainDb));

        for (var i = 0; i < frames; i++)
        {
            var dryLeft = AudioMath.Sanitize(inputLeft[i]);
            var dryRight = AudioMath.Sanitize(inputRight[i]);
            var wetLeft = _highPass.ProcessLeft(dryLeft * inputGain);
            var wetRight = _highPass.ProcessRight(dryRight * inputGain);
            wetLeft = _lowShelf.ProcessLeft(wetLeft);
            wetRight = _lowShelf.ProcessRight(wetRight);
            wetLeft = _lowMid.ProcessLeft(wetLeft);
            wetRight = _lowMid.ProcessRight(wetRight);
            wetLeft = _highMid.ProcessLeft(wetLeft);
            wetRight = _highMid.ProcessRight(wetRight);
            wetLeft = _highShelf.ProcessLeft(wetLeft) * outputGain;
            wetRight = _highShelf.ProcessRight(wetRight) * outputGain;
            outputLeft[i] = AudioMath.Sanitize(dryLeft + (wetLeft - dryLeft) * mix);
            outputRight[i] = AudioMath.Sanitize(dryRight + (wetRight - dryRight) * mix);
        }
    }
}
