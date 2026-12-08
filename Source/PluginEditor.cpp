#include "PluginEditor.h"

// ================= PLATTER =================
PlatterComponent::PlatterComponent(ScratchDeck& deckRef) : deck(deckRef) {}

float PlatterComponent::getAngleFromCenter(juce::Point<float> pos) const
{
    auto c = getLocalBounds().getCentre().toFloat();
    return std::atan2(pos.y - c.y, pos.x - c.x);
}

void PlatterComponent::mouseDown(const juce::MouseEvent& e)
{
    dragging = true;
    lastMouseAngle = getAngleFromCenter(e.position);
    deck.pushScratchDelta(0.0f, true);
}

void PlatterComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragging) return;
    float currentAngle = getAngleFromCenter(e.position);
    float delta = currentAngle - lastMouseAngle;

    if (delta > juce::MathConstants<float>::pi)  delta -= juce::MathConstants<float>::twoPi;
    if (delta < -juce::MathConstants<float>::pi) delta += juce::MathConstants<float>::twoPi;

    lastMouseAngle = currentAngle;
    deck.pushScratchDelta(delta, true);
}

void PlatterComponent::mouseUp(const juce::MouseEvent&)
{
    dragging = false;
    deck.pushScratchDelta(0.0f, false);
}

void PlatterComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced(6.0f);
    float diameter = std::min(bounds.getWidth(), bounds.getHeight());
    auto discArea = bounds.withSizeKeepingCentre(diameter, diameter);
    auto center = discArea.getCentre();

    // Siyah Vinil Plak
    g.setColour(juce::Colour(0xff141619));
    g.fillEllipse(discArea);
    g.setColour(juce::Colour(0xff3a3f47));
    g.drawEllipse(discArea, 2.0f);

    // Vinil oluk halkaları
    g.setColour(juce::Colour(0xff23272e));
    for (float r = 0.35f; r < 0.92f; r += 0.12f)
        g.drawEllipse(discArea.withSizeKeepingCentre(diameter * r, diameter * r), 1.0f);

    // Turuncu merkez etiketi (Fruity Scratcher stili)
    auto labelArea = discArea.withSizeKeepingCentre(diameter * 0.30f, diameter * 0.30f);
    g.setColour(juce::Colour(0xffe67e22));
    g.fillEllipse(labelArea);

    // Dönen işaret çizgisi (Playhead açısına bağlı)
    float angle = deck.getNormalizedPosition() * juce::MathConstants<float>::twoPi * 12.0f;
    float radius = diameter * 0.46f;
    juce::Point<float> marker(center.x + std::cos(angle) * radius,
                              center.y + std::sin(angle) * radius);

    g.setColour(juce::Colours::white);
    g.drawLine(center.x, center.y, marker.x, marker.y, 2.5f);

    // Merkez mil
    g.setColour(juce::Colours::black);
    g.fillEllipse(discArea.withSizeKeepingCentre(8.0f, 8.0f));
}

// ================= WAVEFORM =================
WaveformComponent::WaveformComponent(ScratchDeck& deckRef) : deck(deckRef) {}

void WaveformComponent::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff1e242b));
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(juce::Colour(0xff46525e));
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    const auto& peaks = deck.getPeaks();
    float barWidth = b.getWidth() / 256.0f;
    float midY = b.getCentreY();

    g.setColour(juce::Colour(0xff9ec5c5));
    for (int i = 0; i < 256; ++i)
    {
        float amp = (peaks[i] / 255.0f) * (b.getHeight() * 0.45f);
        float x = b.getX() + i * barWidth;
        g.drawLine(x, midY - amp, x, midY + amp, std::max(1.0f, barWidth * 0.8f));
    }

    // Playhead çizgisi
    float playX = b.getX() + deck.getNormalizedPosition() * b.getWidth();
    g.setColour(juce::Colour(0xfff39c12));
    g.drawLine(playX, b.getY(), playX, b.getBottom(), 2.0f);
}

// ================= DECK PANEL =================
DeckPanelComponent::DeckPanelComponent(DualScratchAudioProcessor& proc, int deckIdx)
    : processor(proc),
      deckIndex(deckIdx),
      prefix(deckIdx == 0 ? "deckA" : "deckB"),
      waveform(proc.getDeck(deckIdx)),
      platter(proc.getDeck(deckIdx))
{
    addAndMakeVisible(waveform);
    addAndMakeVisible(platter);

    auto setupKnob = [&](juce::Slider& s, juce::Label& l, const juce::String& text)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffe67e22));
        addAndMakeVisible(s);

        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(l);
    };

    setupKnob(smoothKnob, smoothLbl, "SMOOTH");
    setupKnob(panKnob,    panLbl,    "PAN");
    setupKnob(volKnob,    volLbl,    "VOL");
    setupKnob(speedKnob,  speedLbl,  "SPEED");
    setupKnob(accKnob,    accLbl,    "ACC");
    setupKnob(senKnob,    senLbl,    "SEN");

    smoothAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts, prefix + "_smooth", smoothKnob);
    panAtt    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts, prefix + "_pan",    panKnob);
    volAtt    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts, prefix + "_vol",    volKnob);
    speedAtt  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts, prefix + "_speed",  speedKnob);
    accAtt    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts, prefix + "_acc",    accKnob);
    senAtt    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.apvts, prefix + "_sen",    senKnob);

    holdBtn.setClickingTogglesState(true);
    muteBtn.setClickingTogglesState(true);
    holdBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffe67e22));
    muteBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colours::indianred);
    addAndMakeVisible(holdBtn);
    addAndMakeVisible(muteBtn);

    holdAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, prefix + "_hold", holdBtn);
    muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, prefix + "_mute", muteBtn);

    addAndMakeVisible(revBtn);
    addAndMakeVisible(pauseBtn);
    addAndMakeVisible(fwdBtn);

    revBtn.onClick   = [this] { processor.getDeck(deckIndex).setTransport(-1); };
    pauseBtn.onClick = [this] { processor.getDeck(deckIndex).setTransport(0); };
    fwdBtn.onClick   = [this] { processor.getDeck(deckIndex).setTransport(1); };

    addAndMakeVisible(loadBtn);
    fileLbl.setText("No sample loaded", juce::dontSendNotification);
    fileLbl.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(fileLbl);

    loadBtn.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser>("Select Audio Sample", juce::File{}, "*.wav;*.mp3;*.aiff;*.flac;*.ogg");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f.existsAsFile() && processor.loadSampleForDeck(deckIndex, f))
                    fileLbl.setText(f.getFileName(), juce::dontSendNotification);
            });
    };
}

void DeckPanelComponent::paint(juce::Graphics& g)
{
    g.setColour(juce::Colour(0xff343a40));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(juce::Colour(0xff495057));
    g.drawRoundedRectangle(getLocalBounds().toFloat(), 6.0f, 1.5f);
}

void DeckPanelComponent::resized()
{
    auto area = getLocalBounds().reduced(8);

    // 1. ÜST KISIM: Ses Dalgası (Waveform)
    waveform.setBounds(area.removeFromTop(70));
    area.removeFromTop(6);

    // Dosya Yükleme Barı
    auto fileBar = area.removeFromTop(24);
    loadBtn.setBounds(fileBar.removeFromLeft(50));
    fileBar.removeFromLeft(6);
    fileLbl.setBounds(fileBar);
    area.removeFromTop(6);

    // 2. ALT KISIM: Transport Butonları (<, ||, >)
    auto transportBar = area.removeFromBottom(32);
    int btnW = transportBar.getWidth() / 3;
    revBtn.setBounds(transportBar.removeFromLeft(btnW).reduced(2));
    pauseBtn.setBounds(transportBar.removeFromLeft(btnW).reduced(2));
    fwdBtn.setBounds(transportBar.reduced(2));
    area.removeFromBottom(6);

    // 3. ORTA KISIM: Sol Knoblar + Platter + Sağ Knoblar
    auto leftCol  = area.removeFromLeft(64);
    auto rightCol = area.removeFromRight(64);
    platter.setBounds(area);

    auto placeKnob = [](juce::Rectangle<int>& col, juce::Slider& s, juce::Label& l)
    {
        auto cell = col.removeFromTop(58);
        l.setBounds(cell.removeFromBottom(14));
        s.setBounds(cell);
    };

    placeKnob(leftCol, smoothKnob, smoothLbl);
    placeKnob(leftCol, panKnob,    panLbl);
    placeKnob(leftCol, volKnob,    volLbl);
    holdBtn.setBounds(leftCol.removeFromTop(24).reduced(2));
    muteBtn.setBounds(leftCol.removeFromTop(24).reduced(2));

    placeKnob(rightCol, speedKnob, speedLbl);
    placeKnob(rightCol, accKnob,   accLbl);
    placeKnob(rightCol, senKnob,   senLbl);
}

// ================= MAIN EDITOR =================
DualScratchAudioProcessorEditor::DualScratchAudioProcessorEditor(DualScratchAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      deckAPanel(p, 0),
      deckBPanel(p, 1)
{
    addAndMakeVisible(deckAPanel);
    addAndMakeVisible(deckBPanel);

    crossfaderSlider.setSliderStyle(juce::Slider::LinearVertical);
    crossfaderSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 20);
    crossfaderSlider.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    crossfaderSlider.setColour(juce::Slider::trackColourId, juce::Colour(0xffe67e22));
    addAndMakeVisible(crossfaderSlider);

    xfadeLabel.setText("XFADE", juce::dontSendNotification);
    xfadeLabel.setJustificationType(juce::Justification::centred);
    xfadeLabel.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    addAndMakeVisible(xfadeLabel);

    xfadeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, "crossfader", crossfaderSlider);

    setSize(860, 420);
    startTimerHz(60);
}

DualScratchAudioProcessorEditor::~DualScratchAudioProcessorEditor()
{
    stopTimer();
}

void DualScratchAudioProcessorEditor::timerCallback()
{
    repaint();
}

void DualScratchAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1b1e23));

    // Sağ üst köşede Android bağlantı durumu göstergesi
    bool connected = audioProcessor.isClientConnected();
    g.setColour(connected ? juce::Colours::limegreen : juce::Colours::grey);
    g.fillEllipse(getWidth() - 18.0f, 8.0f, 10.0f, 10.0f);
}

void DualScratchAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(10);
    int centerWidth = 74;
    int deckWidth = (area.getWidth() - centerWidth) / 2;

    deckAPanel.setBounds(area.removeFromLeft(deckWidth));

    auto centerArea = area.removeFromLeft(centerWidth).reduced(6, 20);
    xfadeLabel.setBounds(centerArea.removeFromTop(20));
    crossfaderSlider.setBounds(centerArea);

    deckBPanel.setBounds(area);
}
