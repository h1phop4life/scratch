#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <vector>

class ScratchDeck
{
public:
    struct Parameters
    {
        float speed       = 1.0f;
        float acc         = 0.5f;
        float sensitivity = 1.0f;
        float smooth      = 0.25f;
        float pan         = 0.0f;
        float volume      = 0.85f;
        bool  hold        = false;
        bool  mute        = false;
    };

    void prepare(double sampleRate)
    {
        currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
        resetState();
    }

    void resetState()
    {
        playheadPos = 0.0;
        currentVelocity = 0.0;
        smoothedHandVelocity = 0.0;
        pendingDeltaAngle.store(0.0f, std::memory_order_relaxed);
    }

    void loadAudioBuffer(std::shared_ptr<juce::AudioBuffer<float>> newBuffer, double fileSampleRate, const juce::String& name)
    {
        sourceSampleRate = fileSampleRate > 0.0 ? fileSampleRate : 44100.0;
        loadedFileName = name;
        buildWaveformPeaks(newBuffer);
        std::atomic_store(&audioBuffer, newBuffer);
        resetState();
    }

    juce::String getFileName() const { return loadedFileName; }

    void pushScratchDelta(float deltaRadians, bool touched)
    {
        isTouched.store(touched, std::memory_order_relaxed);
        float current = pendingDeltaAngle.load(std::memory_order_relaxed);
        while (!pendingDeltaAngle.compare_exchange_weak(current, current + deltaRadians,
                                                       std::memory_order_relaxed));
    }

    void setTransport(int direction) // -1: Geri, 0: Duraklat, 1: İleri
    {
        playDirection.store(direction, std::memory_order_relaxed);
    }

    int getTransport() const
    {
        return playDirection.load(std::memory_order_relaxed);
    }

    float getNormalizedPosition() const
    {
        auto buf = std::atomic_load(&audioBuffer);
        if (!buf || buf->getNumSamples() <= 1) return 0.0f;
        return static_cast<float>(playheadPos / static_cast<double>(buf->getNumSamples() - 1));
    }

    const std::array<uint8_t, 256>& getPeaks() const { return waveformPeaks; }

    void processBlock(juce::AudioBuffer<float>& outputBuffer,
                      int startSample,
                      int numSamples,
                      const Parameters& params,
                      float crossfaderGain)
    {
        auto buf = std::atomic_load(&audioBuffer);
        if (!buf || buf->getNumSamples() < 4 || params.mute || crossfaderGain <= 0.0001f)
            return;

        const int totalSamples = buf->getNumSamples();
        const int numSrcChannels = buf->getNumChannels();
        const double srRatio = sourceSampleRate / currentSampleRate;

        const double samplesPerRadian = (1.8 * sourceSampleRate / (2.0 * juce::MathConstants<double>::pi)) * params.sensitivity;

        float deltaAngle = pendingDeltaAngle.exchange(0.0f, std::memory_order_relaxed);
        bool touched = isTouched.load(std::memory_order_relaxed);
        int dir = playDirection.load(std::memory_order_relaxed);

        double rawHandVelocity = (static_cast<double>(deltaAngle) * samplesPerRadian) / static_cast<double>(numSamples);

        double smoothCoeff = std::clamp(static_cast<double>(params.smooth) * 0.95, 0.0, 0.985);
        double accCoeff = 0.0005 + (std::pow(static_cast<double>(params.acc), 2.0) * 0.08);

        float panAngle = (params.pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        float leftGain  = std::cos(panAngle) * params.volume * crossfaderGain;
        float rightGain = std::sin(panAngle) * params.volume * crossfaderGain;

        const float* srcL = buf->getReadPointer(0);
        const float* srcR = numSrcChannels > 1 ? buf->getReadPointer(1) : srcL;

        float* outL = outputBuffer.getWritePointer(0);
        float* outR = outputBuffer.getNumChannels() > 1 ? outputBuffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            if (touched)
            {
                smoothedHandVelocity += (1.0 - smoothCoeff) * (rawHandVelocity - smoothedHandVelocity);
                currentVelocity = smoothedHandVelocity;
            }
            else
            {
                smoothedHandVelocity = 0.0;
                double targetVelocity = params.hold ? 0.0 : (static_cast<double>(dir) * params.speed * srRatio);
                currentVelocity += accCoeff * (targetVelocity - currentVelocity);
            }

            playheadPos += currentVelocity;

            while (playheadPos >= totalSamples) playheadPos -= totalSamples;
            while (playheadPos < 0.0)           playheadPos += totalSamples;

            float sampleL = hermiteInterpolate(srcL, totalSamples, playheadPos);
            float sampleR = hermiteInterpolate(srcR, totalSamples, playheadPos);

            outL[startSample + i] += sampleL * leftGain;
            if (outR != nullptr)
                outR[startSample + i] += sampleR * rightGain;
        }
    }

private:
    void buildWaveformPeaks(const std::shared_ptr<juce::AudioBuffer<float>>& buf)
    {
        waveformPeaks.fill(0);
        if (!buf || buf->getNumSamples() == 0) return;

        int total = buf->getNumSamples();
        int step = std::max(1, total / 256);
        const float* data = buf->getReadPointer(0);

        for (int i = 0; i < 256; ++i)
        {
            int start = i * step;
            int end = std::min(total, start + step);
            float maxVal = 0.0f;
            for (int s = start; s < end; ++s)
                maxVal = std::max(maxVal, std::abs(data[s]));

            waveformPeaks[i] = static_cast<uint8_t>(std::clamp(maxVal * 255.0f, 0.0f, 255.0f));
        }
    }

    static inline float hermiteInterpolate(const float* data, int size, double pos)
    {
        int idx1 = static_cast<int>(pos);
        float frac = static_cast<float>(pos - idx1);

        int idx0 = (idx1 - 1 + size) % size;
        int idx2 = (idx1 + 1) % size;
        int idx3 = (idx1 + 2) % size;

        float y0 = data[idx0];
        float y1 = data[idx1];
        float y2 = data[idx2];
        float y3 = data[idx3];

        float c0 = y1;
        float c1 = 0.5f * (y2 - y0);
        float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    std::shared_ptr<juce::AudioBuffer<float>> audioBuffer;
    std::array<uint8_t, 256> waveformPeaks {};
    juce::String loadedFileName { "No sample loaded" };

    double currentSampleRate = 44100.0;
    double sourceSampleRate  = 44100.0;

    double playheadPos = 0.0;
    double currentVelocity = 0.0;
    double smoothedHandVelocity = 0.0;

    std::atomic<float> pendingDeltaAngle { 0.0f };
    std::atomic<bool>  isTouched { false };
    std::atomic<int>   playDirection { 0 };
};
