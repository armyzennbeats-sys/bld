// Loading what you drop on BLD: audio files, or a video (its sound becomes the sample, and its
// picture is measured frame by frame: brightness, colour and motion, for the picture cables).
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>
#include "Engine.h"
#include "Media.h"

namespace bld
{
// what the screen shows of a video: a strip of frames
struct Picture
{
    std::vector<Image> strip;      // 14 frames across the clip, 160x90
    File file;
    double duration = 0;
    bool valid() const { return ! strip.empty(); }
};

inline bool isAudioFile (const File& f) { return f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;aac;wma;caf"); }
inline bool isVideoFile (const File& f) { return f.hasFileExtension ("mp4;mov;m4v;avi;wmv;webm;mkv"); }

// measure one frame: mean brightness, saturation-weighted hue, and motion against the previous frame
struct FrameStats { float luma = 0, hue = 0, motion = 0; };
inline FrameStats measure (const Image& img, std::vector<float>& prevSmall)
{
    // work on a 32x18 copy
    const int W = 32, H = 18;
    Image small = img.rescaled (W, H, Graphics::mediumResamplingQuality);
    Image::BitmapData bd (small, Image::BitmapData::readOnly);
    double lum = 0, hx = 0, hy = 0, wsum = 0, mot = 0;
    std::vector<float> cur ((size_t) W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
        {
            const Colour c = bd.getPixelColour (x, y);
            const float l = 0.2126f * c.getFloatRed() + 0.7152f * c.getFloatGreen() + 0.0722f * c.getFloatBlue();
            lum += l;
            const float sat = c.getSaturation(), h = c.getHue();
            hx += std::cos (h * MathConstants<float>::twoPi) * sat; hy += std::sin (h * MathConstants<float>::twoPi) * sat; wsum += sat;
            cur[(size_t) (y * W + x)] = l;
            if (! prevSmall.empty()) mot += std::abs (l - prevSmall[(size_t) (y * W + x)]);
        }
    FrameStats s;
    s.luma = (float) (lum / (W * H));
    double h = std::atan2 (hy, hx) / MathConstants<double>::twoPi; if (h < 0) h += 1;
    s.hue = wsum > 1.0 ? (float) h : 0.0f;
    // motion: mean change per pixel, scaled so a busy shot reads near 1
    s.motion = prevSmall.empty() ? 0.0f : (float) jmin (1.0, mot / (W * H) * 8.0);
    prevSmall = std::move (cur);
    return s;
}

// load audio (any format JUCE reads); 10-minute cap so a dropped album doesn't eat all memory
inline bool loadAudio (const File& f, Source& s, String& err)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { err = "Can't read " + f.getFileName(); return false; }
    const int64 maxLen = (int64) (r->sampleRate * 600);
    const int len = (int) jmin (r->lengthInSamples, maxLen);
    if (len < 64) { err = f.getFileName() + " is empty"; return false; }
    s.audio.setSize (2, len);
    r->read (&s.audio, 0, len, 0, true, r->numChannels > 1);
    if (r->numChannels == 1) s.audio.copyFrom (1, 0, s.audio, 0, 0, len);
    s.sampleRate = r->sampleRate; s.name = f.getFileNameWithoutExtension(); s.file = f;
    s.luma.clear(); s.hue.clear(); s.motion.clear(); s.videoFps = 0;
    s.makePeaks();
    return true;
}

// load a video: sound + picture. `progress` gets 0..1 while frames are measured.
inline bool loadVideo (const File& f, Source& s, Picture& pic, String& err, std::function<void (float)> progress = {})
{
    auto dec = VideoDecoder::create();
    VideoInfo vi;
    if (! dec->open (f, vi, err)) { if (err.isEmpty()) err = "Can't open " + f.getFileName(); return false; }
    const double dur = jmin (vi.duration, 600.0);
    if (dur <= 0.1) { err = f.getFileName() + " has no length"; return false; }
    // sound
    AudioBuffer<float> a;
    if (vi.hasAudio && dec->readAudio (48000, a) && a.getNumSamples() > 480)
    {
        s.audio.setSize (2, a.getNumSamples());
        s.audio.copyFrom (0, 0, a, 0, 0, a.getNumSamples());
        s.audio.copyFrom (1, 0, a, jmin (1, a.getNumChannels() - 1), 0, a.getNumSamples());
        s.sampleRate = 48000;
    }
    else
    {
        // a silent video still drives the picture cables: give it a quiet bed so grains have something to play
        err = "This video has no sound: BLD keeps the picture for the cables. Drop a sound too.";
        s.audio.setSize (2, (int) (dur * 48000)); s.audio.clear(); s.sampleRate = 48000;
    }
    s.name = f.getFileNameWithoutExtension(); s.file = f;
    // picture: about 12 measurements a second (enough to follow a shot), 14 frames for the strip
    const double fps = 12.0;
    const int frames = jmax (2, (int) (dur * fps));
    s.luma.assign ((size_t) frames, 0.0f); s.hue.assign ((size_t) frames, 0.0f); s.motion.assign ((size_t) frames, 0.0f);
    std::vector<float> prev;
    Image img;
    pic.strip.clear(); pic.file = f; pic.duration = dur;
    int nextThumb = 0;
    for (int i = 0; i < frames; ++i)
    {
        const double t = i / fps;
        if (! dec->frameAt (t, img) || ! img.isValid()) continue;
        const auto st = measure (img, prev);
        s.luma[(size_t) i] = st.luma; s.hue[(size_t) i] = st.hue; s.motion[(size_t) i] = st.motion;
        if (nextThumb < 14 && t >= dur * nextThumb / 14.0)
        {
            pic.strip.push_back (img.rescaled (160, 90, Graphics::mediumResamplingQuality));
            ++nextThumb;
        }
        if (progress && i % 6 == 0) progress ((float) i / frames);
    }
    // motion reads a little jumpy at 12 fps: smooth it over a third of a second
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 1; i + 1 < s.motion.size(); ++i) s.motion[i] = (s.motion[i - 1] + 2 * s.motion[i] + s.motion[i + 1]) * 0.25f;
    s.videoFps = fps;
    s.makePeaks();
    return true;
}
} // namespace bld
