#pragma once
#include <cstdint>

#pragma pack(push, 1)

enum class PacketType : uint8_t
{
    ControlState   = 0x01, // Android -> PC
    PlayheadSync   = 0x02, // PC -> Android
    WaveformChunk  = 0x03  // PC -> Android
};

enum class TransportAction : uint8_t
{
    None    = 0,
    Reverse = 1, // '<'
    Pause   = 2, // '||'
    Forward = 3  // '>'
};

struct AndroidControlPacket
{
    uint32_t magic = 0x53435232; // "SCR2"
    uint8_t  type  = static_cast<uint8_t>(PacketType::ControlState);
    uint8_t  deckATouch = 0;
    uint8_t  deckBTouch = 0;
    uint8_t  transportDeckA = 0;
    uint8_t  transportDeckB = 0;
    uint8_t  reserved[3] = {0};

    float    deckADeltaAngle = 0.0f;
    float    deckBDeltaAngle = 0.0f;
    float    crossfader      = 0.5f; // 0.0f (Deck A) -> 1.0f (Deck B)
};

struct PcPlayheadPacket
{
    uint32_t magic = 0x53435232;
    uint8_t  type  = static_cast<uint8_t>(PacketType::PlayheadSync);
    uint8_t  deckAPlaying = 0;
    uint8_t  deckBPlaying = 0;
    uint8_t  reserved = 0;

    float    deckANormPos = 0.0f;
    float    deckBNormPos = 0.0f;
};

struct PcWaveformPacket
{
    uint32_t magic = 0x53435232;
    uint8_t  type  = static_cast<uint8_t>(PacketType::WaveformChunk);
    uint8_t  deckIndex = 0;
    uint16_t samplePoints = 256;
    uint8_t  peaks[256] = {0};
};

#pragma pack(pop)
