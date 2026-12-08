#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class PlatterComponent : public juce::Component
{
public:
    PlatterComponent(ScratchDeck& deckRef);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    float getAngleFromCenter(juce::Point<float> pos) const;
    ScratchDeck& deck;
    float lastMouseAngle = 0.0f;
    bool dragging = false;
};

class WaveformComponent : public juce::Component
{
public:
    WaveformComponent(ScratchDeck& deckRef);
    void paint(juce::Graphics& g) override;

private:
    ScratchDeck& deck;
};

class DeckPanelComponent : public juce::Component
{
public:
    DeckPanelComponent(DualScratchAudioProcessor& proc, int deckIdx);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    DualScratchAudioProcessor& processor;
    int deckIndex;
    juce::String prefix;

    WaveformComponent waveform;
    PlatterComponent platter;

    juce::Slider smoothKnob, panKnob, volKnob, speedKnob, accKnob, senKnob;
    juce::Label smoothLbl, panLbl, volLbl, speedLbl, accLbl, senLbl, fileLbl;
    juce::TextButton holdBtn { "HOLD" }, muteBtn { "MUTE" };
    juce::TextButton revBtn { "<" }, pauseBtn { "||" }, fwdBtn { ">" };
    juce::TextButton loadBtn { "LOAD" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> smoothAtt, panAtt, volAtt, speedAtt, accAtt, senAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> holdAtt, muteAtt;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

class DualScratchAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        private juce::Timer
{
public:
    DualScratchAudioProcessorEditor(DualScratchAudioProcessor&);
    ~DualScratchAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    DualScratchAudioProcessor& audioProcessor;
    DeckPanelComponent deckAPanel;
    DeckPanelComponent deckBPanel;

    juce::Slider crossfaderSlider;
    juce::Label xfadeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> xfadeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualScratchAudioProcessorEditor)
};
