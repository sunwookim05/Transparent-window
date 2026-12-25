/* PCM conversion is independent of devices and transport. No audio is generated here. */
#include <math.h>
#include <mmreg.h>
#define AUDIO_RATE 48000u
#define AUDIO_PACKET_FRAMES 480u
#define AUDIO_CHANNELS 2u
#define AUDIO_PACKET_SAMPLES (AUDIO_PACKET_FRAMES * AUDIO_CHANNELS)
#define AUDIO_PACKET_BYTES (AUDIO_PACKET_SAMPLES * sizeof(short))
#define AUDIO_RING_FRAMES (AUDIO_PACKET_FRAMES * 12u)
#define AUDIO_PREFILL_FRAMES (AUDIO_PACKET_FRAMES * 3u)
#define AUDIO_SEND_PACKETS 6u
typedef struct {
    DWORD rate, channels, bits, block, mask;
    BOOL floating;
} AudioFormat;
static const GUID audioFloatFormat = { 3, 0, 0x10, { 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 } };
static const GUID audioPcmFormat = { 1, 0, 0x10, { 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 } };
static float audioClamp(float value)
{
    return !isfinite(value) ? 0.0f : value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
}
static BOOL audioFormatRead(const WAVEFORMATEX* wave, AudioFormat* format)
{
    if (!wave || !format || wave->nSamplesPerSec < 8000 || wave->nSamplesPerSec > 384000 || !wave->nChannels
        || wave->nChannels > 32)
        return FALSE;
    AudioFormat result = { .rate = wave->nSamplesPerSec,
        .channels = wave->nChannels,
        .bits = wave->wBitsPerSample,
        .block = wave->nBlockAlign };
    WORD tag = wave->wFormatTag;
    if (tag == WAVE_FORMAT_EXTENSIBLE) {
        if (wave->cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX))
            return FALSE;
        const WAVEFORMATEXTENSIBLE* ext = (const WAVEFORMATEXTENSIBLE*)wave;
        if (!memcmp(&ext->SubFormat, &audioFloatFormat, sizeof(GUID)))
            tag = WAVE_FORMAT_IEEE_FLOAT;
        else if (!memcmp(&ext->SubFormat, &audioPcmFormat, sizeof(GUID)))
            tag = WAVE_FORMAT_PCM;
        else
            return FALSE;
        if (ext->Samples.wValidBitsPerSample > result.bits)
            return FALSE;
        result.mask = ext->dwChannelMask;
    }
    result.floating = tag == WAVE_FORMAT_IEEE_FLOAT;
    if ((result.floating && result.bits != 32 && result.bits != 64)
        || (!result.floating
            && (tag != WAVE_FORMAT_PCM
                || (result.bits != 8 && result.bits != 16 && result.bits != 24 && result.bits != 32)))
        || result.block != result.channels * (result.bits / 8))
        return FALSE;
    *format = result;
    return TRUE;
}
static float audioSampleRead(const BYTE* data, const AudioFormat* format)
{
    if (format->floating) {
        if (format->bits == 32) {
            float value;
            memcpy(&value, data, 4);
            return audioClamp(value);
        }
        double value;
        memcpy(&value, data, 8);
        return isfinite(value) ? audioClamp((float)value) : 0;
    }
    if (format->bits == 8)
        return ((float)*data - 128.0f) / 128.0f;
    if (format->bits == 16) {
        short value;
        memcpy(&value, data, 2);
        return (float)value / 32768.0f;
    }
    if (format->bits == 24) {
        LONG value = (LONG)data[0] | ((LONG)data[1] << 8) | ((LONG)data[2] << 16);
        if (value & 0x800000)
            value |= (LONG)0xff000000u;
        return (float)value / 8388608.0f;
    }
    LONG value;
    memcpy(&value, data, 4);
    return (float)((double)value / 2147483648.0);
}
static void audioFrameRead(const BYTE* data, const AudioFormat* format, float* left, float* right)
{
    if (!data) {
        *left = *right = 0;
        return;
    }
    if (format->channels == 1) {
        *left = *right = audioSampleRead(data, format);
        return;
    }
    if (format->channels == 2) {
        *left = audioSampleRead(data, format);
        *right = audioSampleRead(data + format->bits / 8, format);
        return;
    }
    float l = 0, r = 0, lWeight = 0, rWeight = 0;
    DWORD bit = 1;
    for (DWORD i = 0; i < format->channels; i++) {
        DWORD speaker = 0;
        if (format->mask) {
            while (bit && !(format->mask & bit))
                bit <<= 1;
            speaker = bit;
            bit <<= 1;
        }
        float wl = 0.35f, wr = 0.35f;
        if (speaker == 1 || speaker == 0x40 || (!format->mask && !i)) {
            wl = 1;
            wr = 0;
        } else if (speaker == 2 || speaker == 0x80 || (!format->mask && i == 1)) {
            wl = 0;
            wr = 1;
        } else if (speaker == 4)
            wl = wr = 0.70710678f;
        else if (speaker == 8)
            wl = wr = 0.25f;
        else if (speaker == 0x10 || speaker == 0x200) {
            wl = 0.5f;
            wr = 0;
        } else if (speaker == 0x20 || speaker == 0x400) {
            wl = 0;
            wr = 0.5f;
        }
        float value = audioSampleRead(data + i * (format->bits / 8), format);
        l += value * wl;
        r += value * wr;
        lWeight += wl;
        rWeight += wr;
    }
    *left = audioClamp(l / max(1.0f, lWeight));
    *right = audioClamp(r / max(1.0f, rWeight));
}
static short audioTo16(float value)
{
    value = audioClamp(value);
    if (value >= 1)
        return 32767;
    if (value <= -1)
        return -32768;
    float scaled = value * 32768.0f;
    int sample = (int)(scaled + (scaled >= 0 ? 0.5f : -0.5f));
    return (short)max(-32768, min(32767, sample));
}
static void audioSampleWrite(BYTE* data, const AudioFormat* format, float value)
{
    value = audioClamp(value);
    if (format->floating) {
        if (format->bits == 32)
            memcpy(data, &value, 4);
        else {
            double wide = value;
            memcpy(data, &wide, 8);
        }
        return;
    }
    if (format->bits == 8) {
        int sample = (int)(value * 128.0f + 128.5f);
        *data = (BYTE)max(0, min(255, sample));
        return;
    }
    if (format->bits == 16) {
        short sample = audioTo16(value);
        memcpy(data, &sample, 2);
        return;
    }
    if (format->bits == 24) {
        LONG sample = value >= 1 ? 8388607 : value <= -1 ? -8388608 : (LONG)(value * 8388608.0f);
        data[0] = (BYTE)sample;
        data[1] = (BYTE)(sample >> 8);
        data[2] = (BYTE)(sample >> 16);
        return;
    }
    LONG sample = value >= 1 ? 2147483647 : value <= -1 ? (LONG)0x80000000u : (LONG)((double)value * 2147483648.0);
    memcpy(data, &sample, 4);
}
static void audioFrameWrite(BYTE* data, const AudioFormat* format, float left, float right)
{
    for (DWORD i = 0; i < format->channels; i++) {
        float value = format->channels == 1 ? (left + right) * 0.5f : i == 0 ? left : i == 1 ? right : 0;
        audioSampleWrite(data + i * (format->bits / 8), format, value);
    }
}
