#include "PluginProcessor.h"
#include "PluginEditor.h"

DualScratchAudioProcessor::DualScratchAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      Thread("AndroidScratchNetThread"),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.registerBasicFormats();
    if (udpSocket.bindToPort(9876))
        startThread();
}

DualScratchAudioProcessor::~DualScratchAudioProcessor()
{
    signalThreadShouldExit();
    udpSocket.shutdown();
    stopThread(1000);
}

juce::AudioProcessorValueTreeState::ParameterLayout DualScratchAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto addDeckParams = [&](const juce::String& prefix)
    {
        params.push_back(std::make_unique<juce::AudioParameterFloat>(prefix + "_speed",  "Speed",  -2.0f, 2.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(prefix + "_acc",    "Acc",     0.01f, 1.0f, 0.5f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(prefix + "_sen",    "Sen",     0.1f,  3.0f, 1.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(prefix + "_smooth", "Smooth",  0.0f,  1.0f, 0.25f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(prefix + "_pan",    "Pan",    -1.0f,  1.0f, 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(prefix + "_vol",    "Vol",     0.0f,  1.0f, 0.85f));
        params.push_back(std::make_unique<juce::AudioParameterBool> (prefix + "_hold",   "Hold",    false));
        params.push_back(std::make_unique<juce::AudioParameterBool> (prefix + "_mute",   "Mute",    false));
    };

    addDeckParams("deckA");
    addDeckParams("deckB");

    params.push_back(std::make_unique<juce::AudioParameterFloat>("crossfader", "Crossfader", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("xfade_sharp", "Cut Sharpness", 0.0f, 1.0f, 0.85f));

    return { params.begin(), params.end() };
}

void DualScratchAudioProcessor::prepareToPlay(double sampleRate, int)
{
    deckA.prepare(sampleRate);
    deckB.prepare(sampleRate);
}

void DualScratchAudioProcessor::releaseResources() {}

bool DualScratchAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

bool DualScratchAudioProcessor::loadSampleForDeck(int deckIndex, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader) return false;

    auto newBuffer = std::make_shared<juce::AudioBuffer<float>>(
        static_cast<int>(reader->numChannels),
        static_cast<int>(reader->lengthInSamples));

    reader->read(newBuffer.get(), 0, static_cast<int>(reader->lengthInSamples), 0, true, true);

    if (deckIndex == 0)
        deckA.loadAudioBuffer(newBuffer, reader->sampleRate, file.getFileName());
    else
        deckB.loadAudioBuffer(newBuffer, reader->sampleRate, file.getFileName());

    sendWaveformToClient(deckIndex);
    return true;
}

void DualScratchAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // USB MIDI veya DAW MIDI mesajlarını işle
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        int ch = msg.getChannel() - 1; // JUCE 1-based kanal -> 0-based

        if (msg.isPitchWheel())
        {
            int bend14 = msg.getPitchWheelValue(); // 0..16383, merkez 8192
            float norm = (static_cast<float>(bend14) - 8192.0f) / 8191.0f;
            float deltaRad = norm * 0.35f;

            if (ch == 0) deckA.pushScratchDelta(deltaRad, true);
            else if (ch == 1) deckB.pushScratchDelta(deltaRad, true);
        }
        else if (msg.isController())
        {
            int cc = msg.getControllerNumber();
            int val = msg.getControllerValue();

            if (cc == 1) // Touch / Release
            {
                bool touched = val >= 64;
                if (ch == 0) deckA.pushScratchDelta(0.0f, touched);
                else if (ch == 1) deckB.pushScratchDelta(0.0f, touched);
            }
            else if (cc == 2 && ch == 0) // Crossfader
            {
                if (auto* xfadeParam = apvts.getParameter("crossfader"))
                    xfadeParam->setValueNotifyingHost(static_cast<float>(val) / 127.0f);
            }
            else if (cc == 10) // Transport (<, ||, >)
            {
                ScratchDeck& targetDeck = (ch == 1) ? deckB : deckA;
                if (val == 1) targetDeck.setTransport(-1);
                else if (val == 2) targetDeck.setTransport(0);
                else if (val == 3) targetDeck.setTransport(1);
            }
        }
    }

    auto readDeckParams = [&](const juce::String& prefix) -> ScratchDeck::Parameters
    {
        ScratchDeck::Parameters p;
        p.speed       = apvts.getRawParameterValue(prefix + "_speed")->load();
        p.acc         = apvts.getRawParameterValue(prefix + "_acc")->load();
        p.sensitivity = apvts.getRawParameterValue(prefix + "_sen")->load();
        p.smooth      = apvts.getRawParameterValue(prefix + "_smooth")->load();
        p.pan         = apvts.getRawParameterValue(prefix + "_pan")->load();
        p.volume      = apvts.getRawParameterValue(prefix + "_vol")->load();
        p.hold        = apvts.getRawParameterValue(prefix + "_hold")->load() > 0.5f;
        p.mute        = apvts.getRawParameterValue(prefix + "_mute")->load() > 0.5f;
        return p;
    };

    float xfade = apvts.getRawParameterValue("crossfader")->load();
    float sharp = apvts.getRawParameterValue("xfade_sharp")->load();

    float power = 1.0f - (sharp * 0.88f);
    float gainA = std::pow(1.0f - xfade, power);
    float gainB = std::pow(xfade, power);

    deckA.processBlock(buffer, 0, buffer.getNumSamples(), readDeckParams("deckA"), gainA);
    deckB.processBlock(buffer, 0, buffer.getNumSamples(), readDeckParams("deckB"), gainB);
}

void DualScratchAudioProcessor::run()
{
    AndroidControlPacket pkt;
    uint32_t lastSyncTime = 0;

    while (!threadShouldExit())
    {
        if (udpSocket.waitUntilReady(true, 15) == 1)
        {
            juce::String senderIp;
            int senderPort = 0;
            int bytesRead = udpSocket.read(&pkt, sizeof(pkt), false, senderIp, senderPort);

            if (bytesRead == sizeof(AndroidControlPacket) && pkt.magic == 0x53435232)
            {
                bool firstConnect = !clientConnected.load();
                lastClientIp = senderIp;
                lastClientPort = senderPort;
                clientConnected.store(true);

                deckA.pushScratchDelta(pkt.deckADeltaAngle, pkt.deckATouch != 0);
                deckB.pushScratchDelta(pkt.deckBDeltaAngle, pkt.deckBTouch != 0);

                if (pkt.transportDeckA == static_cast<uint8_t>(TransportAction::Reverse)) deckA.setTransport(-1);
                if (pkt.transportDeckA == static_cast<uint8_t>(TransportAction::Pause))   deckA.setTransport(0);
                if (pkt.transportDeckA == static_cast<uint8_t>(TransportAction::Forward)) deckA.setTransport(1);

                if (pkt.transportDeckB == static_cast<uint8_t>(TransportAction::Reverse)) deckB.setTransport(-1);
                if (pkt.transportDeckB == static_cast<uint8_t>(TransportAction::Pause))   deckB.setTransport(0);
                if (pkt.transportDeckB == static_cast<uint8_t>(TransportAction::Forward)) deckB.setTransport(1);

                if (auto* xfadeParam = apvts.getParameter("crossfader"))
                    xfadeParam->setValueNotifyingHost(std::clamp(pkt.crossfader, 0.0f, 1.0f));

                if (firstConnect)
                {
                    sendWaveformToClient(0);
                    sendWaveformToClient(1);
                }
            }
        }

        uint32_t now = juce::Time::getMillisecondCounter();
        if (clientConnected.load() && (now - lastSyncTime) >= 16)
        {
            lastSyncTime = now;
            PcPlayheadPacket syncPkt;
            syncPkt.deckAPlaying = deckA.getTransport() != 0 ? 1 : 0;
            syncPkt.deckBPlaying = deckB.getTransport() != 0 ? 1 : 0;
            syncPkt.deckANormPos = deckA.getNormalizedPosition();
            syncPkt.deckBNormPos = deckB.getNormalizedPosition();

            udpSocket.write(lastClientIp, lastClientPort, &syncPkt, sizeof(syncPkt));
        }
    }
}

void DualScratchAudioProcessor::sendWaveformToClient(int deckIndex)
{
    if (!clientConnected.load() || lastClientIp.isEmpty()) return;

    PcWaveformPacket wf;
    wf.deckIndex = static_cast<uint8_t>(deckIndex);
    const auto& peaks = getDeck(deckIndex).getPeaks();
    std::copy(peaks.begin(), peaks.end(), wf.peaks);

    udpSocket.write(lastClientIp, lastClientPort, &wf, sizeof(wf));
}

void DualScratchAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void DualScratchAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessorEditor* DualScratchAudioProcessor::createEditor()
{
    return new DualScratchAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DualScratchAudioProcessor();
}
