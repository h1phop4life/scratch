#pragma once
#include <JuceHeader.h>
#include "ScratchDeck.h"
#include "Protocol.h"

class DualScratchAudioProcessor : public juce::AudioProcessor,
                                  private juce::Thread
{
public:
    DualScratchAudioProcessor();
    ~DualScratchAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool loadSampleForDeck(int deckIndex, const juce::File& file);
    ScratchDeck& getDeck(int index) { return index == 0 ? deckA : deckB; }
    bool isClientConnected() const { return clientConnected.load(std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;

private:
    void run() override; // Arka plan UDP ağ dinleyicisi
    void sendWaveformToClient(int deckIndex);
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    ScratchDeck deckA;
    ScratchDeck deckB;

    juce::AudioFormatManager formatManager;
    juce::DatagramSocket udpSocket { false };

    juce::String lastClientIp;
    int lastClientPort = 0;
    std::atomic<bool> clientConnected { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualScratchAudioProcessor)
};
