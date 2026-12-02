// macOS platform decoder (AAC, ALAC, M4A, CAF, and anything else Core Audio reads) via ExtAudioFile.
#if defined(__APPLE__)
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Util.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

namespace sv::audio {
namespace {

std::string fourcc (UInt32 c)
{
    std::string s;
    for (int i = 3; i >= 0; --i) { const char ch = (char) ((c >> (8 * i)) & 0xff); s += (ch >= 32 && ch < 127) ? ch : '?'; }
    return s;
}

class AppleReader final : public AudioReader
{
public:
    static std::unique_ptr<AudioReader> open (const std::filesystem::path& file, std::string* error)
    {
        const std::string p = pathToUtf8 (file);
        CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) p.data(), (CFIndex) p.size(), false);
        if (! url) { if (error) *error = "bad path"; return nullptr; }
        std::unique_ptr<AppleReader> r (new AppleReader());
        const OSStatus st = ExtAudioFileOpenURL (url, &r->file);       // read-only open
        CFRelease (url);
        if (st != noErr || ! r->file) { if (error) *error = "Core Audio cannot open this file (" + std::to_string ((int) st) + ")"; return nullptr; }

        AudioStreamBasicDescription src {};
        UInt32 size = sizeof src;
        ExtAudioFileGetProperty (r->file, kExtAudioFileProperty_FileDataFormat, &size, &src);
        SInt64 frames = 0; size = sizeof frames;
        ExtAudioFileGetProperty (r->file, kExtAudioFileProperty_FileLengthFrames, &size, &frames);

        auto& i = r->info_;
        i.sampleRate = (int) src.mSampleRate;
        i.channels = (int) src.mChannelsPerFrame;
        i.frames = frames > 0 ? (std::int64_t) frames : -1;
        const std::string ext = toLower (pathToUtf8 (file.extension()));
        i.container = ext.size() > 1 ? ext.substr (1) : "coreaudio";
        switch (src.mFormatID)
        {
            case kAudioFormatMPEG4AAC: i.codec = "aac"; break;
            case kAudioFormatAppleLossless: i.codec = "alac"; i.bitDepth = src.mFormatFlags == 1 ? 16 : src.mFormatFlags == 2 ? 20 : src.mFormatFlags == 3 ? 24 : 32; break;
            case kAudioFormatLinearPCM:
                i.isFloat = (src.mFormatFlags & kAudioFormatFlagIsFloat) != 0;
                i.bitDepth = (int) src.mBitsPerChannel;
                i.codec = std::string (i.isFloat ? "pcm_f" : "pcm_s") + std::to_string (src.mBitsPerChannel); break;
            case kAudioFormatMPEGLayer3: i.codec = "mp3"; break;
            default: i.codec = fourcc (src.mFormatID); break;
        }
        i.decoder = "coreaudio-extaudiofile";

        AudioStreamBasicDescription client {};
        client.mSampleRate = src.mSampleRate;
        client.mFormatID = kAudioFormatLinearPCM;
        client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        client.mChannelsPerFrame = src.mChannelsPerFrame;
        client.mBitsPerChannel = 32;
        client.mFramesPerPacket = 1;
        client.mBytesPerFrame = 4 * src.mChannelsPerFrame;
        client.mBytesPerPacket = client.mBytesPerFrame;
        if (ExtAudioFileSetProperty (r->file, kExtAudioFileProperty_ClientDataFormat, sizeof client, &client) != noErr)
        { if (error) *error = "Core Audio cannot convert this file to float"; return nullptr; }
        return r;
    }
    ~AppleReader() override { if (file) ExtAudioFileDispose (file); }
    std::int64_t read (float* out, std::int64_t frames) override
    {
        AudioBufferList list;
        list.mNumberBuffers = 1;
        list.mBuffers[0].mNumberChannels = (UInt32) info_.channels;
        list.mBuffers[0].mDataByteSize = (UInt32) (frames * info_.channels * 4);
        list.mBuffers[0].mData = out;
        UInt32 n = (UInt32) frames;
        if (ExtAudioFileRead (file, &n, &list) != noErr) return 0;
        return (std::int64_t) n;
    }
private:
    ExtAudioFileRef file = nullptr;
};
} // namespace

std::unique_ptr<AudioReader> openAppleFile (const std::filesystem::path& file, std::string* error)
{
    return AppleReader::open (file, error);
}
} // namespace sv::audio
#endif
