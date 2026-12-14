#include "StreamEngine.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include "RadioBrowser.h"
#include "IcyStream.h"
#include <cmath>
#include <cstring>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_STDIO
#include "minimp3/minimp3.h"

#ifdef FMRADIO_USE_FFMPEG
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}
#endif

namespace fmradio
{
namespace
{
constexpr int kRingFloats  = 1 << 19; // ~5.5 s stereo at 48 kHz, safety margin
constexpr int kPrerollMs   = 1500;    // wait this long before the audio thread consumes
constexpr int kHighWaterMs = 3500;    // producer pauses here so latency stays bounded
constexpr int kQuiesceMs   = 80;      // let the audio thread observe !primed before clear
}

StreamEngine::StreamEngine() : juce::Thread ("FMRadio-Stream")
{
    ring.setSize (kRingFloats);
}

StreamEngine::~StreamEngine()
{
    stop();
    stopThread (6000);
}

void StreamEngine::play (const juce::String& url, const juce::String& codec, bool hls)
{
    {
        const juce::ScopedLock sl (lock);
        pendingUrl = url;
        pendingCodec = codec;
        pendingHls = hls;
        stopReq.store (true);
    }
    if (! isThreadRunning()) startThread();
    notify();
}

void StreamEngine::stop()
{
    primed.store (false, std::memory_order_release);
    stopReq.store (true);
    notify();
}

void StreamEngine::notifyUnderrun()
{
    if (primed.exchange (false, std::memory_order_acq_rel))
        underruns.fetch_add (1, std::memory_order_relaxed);
}

void StreamEngine::resetRingForNewStream()
{
    primed.store (false, std::memory_order_release);
    setNowPlaying ({});
    // The audio thread only pops while primed. Wait long enough for any
    // in-flight processBlock (typical host blocks are 2-40 ms) to finish
    // so clear() does not race the read pointer.
    wait (kQuiesceMs);
    ring.clear();
    epoch.fetch_add (1, std::memory_order_release);
}

int StreamEngine::popStereo (float* interleaved, int maxFrames)
{
    return (int) ring.pop (interleaved, (size_t) maxFrames * 2) / 2;
}

void StreamEngine::getScope (float* dest, int n)
{
    if (dest == nullptr || n <= 0) return;
    const int pub = scopePublished.load (std::memory_order_acquire);
    const float* src = scopeSnap[pub & 1];
    const int take = juce::jmin (n, 512);
    std::memcpy (dest, src, (size_t) take * sizeof (float));
    if (n > take)
        juce::FloatVectorOperations::clear (dest + take, n - take);
}

void StreamEngine::getMeters (float& l, float& r) const
{
    l = peakL.load (std::memory_order_relaxed);
    r = peakR.load (std::memory_order_relaxed);
}

MeterLevels StreamEngine::getMeterLevels() const
{
    MeterLevels m;
    m.peakL = peakL.load (std::memory_order_relaxed);
    m.peakR = peakR.load (std::memory_order_relaxed);
    m.rmsL = rmsL.load (std::memory_order_relaxed);
    m.rmsR = rmsR.load (std::memory_order_relaxed);
    m.needle = needleNorm.load (std::memory_order_relaxed);
    return m;
}

juce::String StreamEngine::getNowPlaying() const
{
    const juce::ScopedLock sl (metaLock);
    return nowPlaying;
}

void StreamEngine::setNowPlaying (const juce::String& title)
{
    const juce::ScopedLock sl (metaLock);
    if (title != nowPlaying)
        nowPlaying = title;
}

void StreamEngine::noteOutput (const float* left, const float* right, int frames, double sampleRate)
{
    if (frames <= 0 || sampleRate <= 0.0 || left == nullptr)
        return;

    float pL = 0, pR = 0, sumL = 0, sumR = 0;
    for (int i = 0; i < frames; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;
        pL = juce::jmax (pL, std::abs (l));
        pR = juce::jmax (pR, std::abs (r));
        sumL += l * l;
        sumR += r * r;
    }
    const float instRmsL = std::sqrt (sumL / (float) frames);
    const float instRmsR = std::sqrt (sumR / (float) frames);
    const float dt = (float) (frames / sampleRate);
    const float peakDecay = std::exp (-dt / 0.50f);
    const float rmsCoeff = std::exp (-dt / 0.300f);
    envPeakL = pL > envPeakL ? pL : envPeakL * peakDecay;
    envPeakR = pR > envPeakR ? pR : envPeakR * peakDecay;
    envRmsL = instRmsL + (envRmsL - instRmsL) * rmsCoeff;
    envRmsR = instRmsR + (envRmsR - instRmsR) * rmsCoeff;

    peakL.store (envPeakL, std::memory_order_relaxed);
    peakR.store (envPeakR, std::memory_order_relaxed);
    rmsL.store (envRmsL, std::memory_order_relaxed);
    rmsR.store (envRmsR, std::memory_order_relaxed);

    const float level = juce::jmax (envRmsL, envRmsR);
    const float db = juce::Decibels::gainToDecibels (level, -40.0f);
    const float target = juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 43.0f);
    const float nCoeff = std::exp (-dt / 0.08f);
    envNeedle = target + (envNeedle - target) * nCoeff;
    needleNorm.store (envNeedle, std::memory_order_relaxed);

    // Downsample to ~4 kHz, keeping the sample of max abs in each hop.
    const int hop = juce::jmax (1, (int) std::lround (sampleRate / 4000.0));
    for (int i = 0; i < frames; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;
        const float mix = 0.5f * (l + r);
        const float a = std::abs (mix);
        if (scopeHopAcc == 0 || a >= std::abs (scopeHopPeak))
            scopeHopPeak = mix;
        ++scopeHopAcc;
        if (scopeHopAcc >= hop)
        {
            scopeScratch[scopeFill] = scopeHopPeak;
            scopeFill = (scopeFill + 1) % 512;
            scopeHopAcc = 0;
            scopeHopPeak = 0;
        }
    }

    const int pub = scopePublished.load (std::memory_order_relaxed);
    const int dst = 1 - (pub & 1);
    for (int i = 0; i < 512; ++i)
        scopeSnap[dst][i] = scopeScratch[(scopeFill + (size_t) i) % 512];
    scopePublished.store (dst, std::memory_order_release);
}

void StreamEngine::pushStereo (const float* interleaved, int frames, int channels, int rate)
{
    if (rate > 0) srcRate.store (rate);
    if (frames <= 0) return;

    std::vector<float> tmp;
    const float* src = interleaved;
    int outFrames = frames;

    if (channels == 1)
    {
        tmp.resize ((size_t) frames * 2);
        for (int i = 0; i < frames; ++i)
        {
            tmp[(size_t) i * 2] = interleaved[i];
            tmp[(size_t) i * 2 + 1] = interleaved[i];
        }
        src = tmp.data();
        channels = 2;
    }

    // Back-pressure: never drop decoded audio. Pause the decoder when the
    // jitter buffer is at the high-water mark so latency stays around 1-1.8 s.
    const size_t need = (size_t) outFrames * 2;
    const int rateNow = juce::jmax (8000, srcRate.load());
    const int highFrames = juce::jmax (rateNow * kHighWaterMs / 1000, rateNow / 2);

    while (! threadShouldExit() && ! stopReq.load())
    {
        const int have = (int) (ring.readable() / 2);
        if (have < highFrames && ring.writable() >= need)
            break;
        wait (5);
    }
    if (threadShouldExit() || stopReq.load())
        return;
    if (ring.writable() < need)
        return;

    ring.push (src, need);

    if (! primed.load (std::memory_order_relaxed))
    {
        const int needPrime = juce::jmax (1, rateNow * kPrerollMs / 1000);
        if ((int) (ring.readable() / 2) >= needPrime)
            primed.store (true, std::memory_order_release);
    }
}

void StreamEngine::run()
{
    while (! threadShouldExit())
    {
        juce::String url;
        {
            const juce::ScopedLock sl (lock);
            url = pendingUrl;
            pendingUrl.clear();
        }

        if (url.isEmpty())
        {
            playing.store (false);
            wait (100);
            continue;
        }

        juce::String codec;
        bool hls = false;
        {
            const juce::ScopedLock sl (lock);
            codec = pendingCodec;
            hls = pendingHls;
        }

        stopReq.store (false);
        resetRingForNewStream();
        activeUrl = url;
        playing.store (true);

        bool ok = false;
        auto chain = decoderChain (url, codec, hls);
        for (auto kind : chain)
        {
            if (threadShouldExit() || stopReq.load())
                break;
            switch (kind)
            {
                case DecoderKind::FFmpeg:
                    ok = runFFmpeg (url);
                    break;
                case DecoderKind::MiniMp3:
                    ok = runMiniMp3 (url);
                    break;
                case DecoderKind::MediaFoundation:
                    ok = runMediaFoundation (url, ! looksLikeHls (url, hls));
                    break;
            }
            if (ok)
                break;
        }
        juce::ignoreUnused (ok);
        playing.store (false);
        if (! stopReq.load() && pendingUrl.isEmpty())
            wait (50);
    }
}

#ifdef FMRADIO_USE_FFMPEG
bool StreamEngine::runFFmpeg (const juce::String& url)
{
    av_log_set_level (AV_LOG_ERROR);
    AVDictionary* opts = nullptr;
    av_dict_set (&opts, "user_agent", kUserAgent, 0);
    av_dict_set (&opts, "rw_timeout", "20000000", 0);
    av_dict_set (&opts, "reconnect", "1", 0);
    av_dict_set (&opts, "reconnect_streamed", "1", 0);
    av_dict_set (&opts, "reconnect_on_network_error", "1", 0);
    av_dict_set (&opts, "reconnect_delay_max", "4", 0);
    av_dict_set (&opts, "icy", "1", 0);

    AVFormatContext* fmt = avformat_alloc_context();
    if (fmt == nullptr) { av_dict_free (&opts); return false; }

    // Interrupt callback so stop() can cancel blocking IO
    struct Intr { StreamEngine* self; } intr { this };
    auto cb = [] (void* p) -> int {
        auto* i = static_cast<Intr*> (p);
        return (i->self->threadShouldExit() || i->self->stopReq.load()) ? 1 : 0;
    };
    fmt->interrupt_callback.callback = cb;
    fmt->interrupt_callback.opaque = &intr;

    int err = avformat_open_input (&fmt, url.toRawUTF8(), nullptr, &opts);
    av_dict_free (&opts);
    if (err < 0) { avformat_free_context (fmt); return false; }

    if (avformat_find_stream_info (fmt, nullptr) < 0)
    { avformat_close_input (&fmt); return false; }

    int idx = av_find_best_stream (fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (idx < 0) { avformat_close_input (&fmt); return false; }

    AVStream* st = fmt->streams[idx];
    const AVCodec* dec = avcodec_find_decoder (st->codecpar->codec_id);
    if (dec == nullptr) { avformat_close_input (&fmt); return false; }

    AVCodecContext* ctx = avcodec_alloc_context3 (dec);
    avcodec_parameters_to_context (ctx, st->codecpar);
    if (avcodec_open2 (ctx, dec, nullptr) < 0)
    { avcodec_free_context (&ctx); avformat_close_input (&fmt); return false; }

    int srcRateHz = ctx->sample_rate > 0 ? ctx->sample_rate : 44100;
    srcRate.store (srcRateHz);

    SwrContext* swr = nullptr;
    AVChannelLayout inCh = ctx->ch_layout;
    if (inCh.nb_channels <= 0)
        av_channel_layout_default (&inCh, 2);
    AVChannelLayout outCh;
    av_channel_layout_default (&outCh, 2);
    if (swr_alloc_set_opts2 (&swr, &outCh, AV_SAMPLE_FMT_FLT, srcRateHz,
                             &inCh, ctx->sample_fmt, srcRateHz, 0, nullptr) < 0
        || swr_init (swr) < 0)
    {
        swr_free (&swr); avcodec_free_context (&ctx); avformat_close_input (&fmt); return false;
    }

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    std::vector<float> outBuf;

    auto pollMeta = [this, fmt, st]()
    {
        auto take = [] (AVDictionary* d, const char* key) -> juce::String
        {
            if (d == nullptr) return {};
            if (auto* e = av_dict_get (d, key, nullptr, 0))
                return juce::String::fromUTF8 (e->value).trim();
            return {};
        };
        juce::String title = take (fmt->metadata, "StreamTitle");
        if (title.isEmpty()) title = take (fmt->metadata, "icy-title");
        if (title.isEmpty()) title = take (fmt->metadata, "title");
        if (title.isEmpty() && st != nullptr)
            title = take (st->metadata, "title");
        if (title.isNotEmpty())
            setNowPlaying (title);
    };
    pollMeta();

    while (! threadShouldExit() && ! stopReq.load())
    {
        if (fmt->event_flags & AVFMT_EVENT_FLAG_METADATA_UPDATED)
        {
            fmt->event_flags &= ~AVFMT_EVENT_FLAG_METADATA_UPDATED;
            pollMeta();
        }
        err = av_read_frame (fmt, pkt);
        if (err < 0) break;
        if (pkt->stream_index != idx) { av_packet_unref (pkt); continue; }
        if (avcodec_send_packet (ctx, pkt) < 0) { av_packet_unref (pkt); continue; }
        av_packet_unref (pkt);

        while (avcodec_receive_frame (ctx, frame) == 0)
        {
            int outSamples = swr_get_out_samples (swr, frame->nb_samples) + 256;
            outBuf.resize ((size_t) outSamples * 2);
            uint8_t* dest[1] = { (uint8_t*) outBuf.data() };
            int produced = swr_convert (swr, dest, outSamples,
                                        (const uint8_t**) frame->extended_data, frame->nb_samples);
            if (produced > 0)
                pushStereo (outBuf.data(), produced, 2, srcRateHz);
            av_frame_unref (frame);
        }
    }

    av_frame_free (&frame);
    av_packet_free (&pkt);
    swr_free (&swr);
    avcodec_free_context (&ctx);
    avformat_close_input (&fmt);
    return true;
}
#else
bool StreamEngine::runFFmpeg (const juce::String&) { return false; }
#endif

bool StreamEngine::runMiniMp3 (const juce::String& url)
{
    auto in = openIcyStream (url, kUserAgent, [this] (const juce::String& title)
    {
        setNowPlaying (title);
    });
    if (in == nullptr) return false;

    mp3dec_t dec;
    mp3dec_init (&dec);

    constexpr int kChunk = 16 * 1024;
    std::vector<uint8_t> buf (kChunk * 4);
    int filled = 0;
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    std::vector<float> fpcm (MINIMP3_MAX_SAMPLES_PER_FRAME * 2);
    bool decodedAny = false;
    int totalRead = 0;
    const auto started = juce::Time::getMillisecondCounter();

    while (! threadShouldExit() && ! stopReq.load())
    {
        if (! decodedAny)
        {
            const auto elapsed = juce::Time::getMillisecondCounter() - started;
            if (totalRead > 96 * 1024 || elapsed > 3000u)
                return false;
        }
        if (filled < (int) buf.size() - kChunk)
        {
            auto n = in->read (buf.data() + filled, kChunk);
            if (n < 0) break;
            if (n == 0)
            {
                if (in->isExhausted()) break;
                wait (10);
                continue;
            }
            filled += (int) n;
            totalRead += (int) n;
        }

        mp3dec_frame_info_t info {};
        int samples = mp3dec_decode_frame (&dec, buf.data(), filled, pcm, &info);
        if (info.frame_bytes > 0)
        {
            std::memmove (buf.data(), buf.data() + info.frame_bytes,
                          (size_t) (filled - info.frame_bytes));
            filled -= info.frame_bytes;
        }
        else
        {
            // need more data or unsynced
            if (filled > kChunk * 3)
            {
                // drop a little to resync
                std::memmove (buf.data(), buf.data() + 512, (size_t) (filled - 512));
                filled -= 512;
            }
            else
            {
                auto n = in->read (buf.data() + filled, kChunk);
                if (n <= 0) { wait (10); if (in->isExhausted()) break; }
                else { filled += (int) n; totalRead += (int) n; }
            }
            continue;
        }

        if (samples > 0 && info.channels > 0)
        {
            decodedAny = true;
            int ch = info.channels;
            int frames = samples; // minimp3: samples is samples-per-channel
            if (ch == 1)
            {
                for (int i = 0; i < frames; ++i)
                {
                    float s = (float) pcm[i] / 32768.0f;
                    fpcm[(size_t) i * 2] = s;
                    fpcm[(size_t) i * 2 + 1] = s;
                }
            }
            else
            {
                for (int i = 0; i < frames; ++i)
                {
                    fpcm[(size_t) i * 2] = (float) pcm[i * ch] / 32768.0f;
                    fpcm[(size_t) i * 2 + 1] = (float) pcm[i * ch + 1] / 32768.0f;
                }
            }
            pushStereo (fpcm.data(), frames, 2, info.hz > 0 ? info.hz : 44100);
        }
    }
    return decodedAny;
}
} // namespace fmradio
