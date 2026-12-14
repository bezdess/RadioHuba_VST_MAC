#include "StreamEngine.h"
#include "RadioBrowser.h"

#if ! (JUCE_WINDOWS || defined(_WIN32))

namespace fmradio
{
bool StreamEngine::runMediaFoundation (const juce::String&, bool) { return false; }
}

#else

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <atomic>
#include <vector>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace fmradio
{
namespace
{
template <typename T>
class ComPtr
{
public:
    ComPtr() = default;
    explicit ComPtr (T* q) : p (q) {}
    ~ComPtr() { reset(); }
    ComPtr (const ComPtr&) = delete;
    ComPtr& operator= (const ComPtr&) = delete;
    ComPtr (ComPtr&& o) noexcept : p (o.p) { o.p = nullptr; }
    ComPtr& operator= (ComPtr&& o) noexcept
    {
        if (this != &o) { reset(); p = o.p; o.p = nullptr; }
        return *this;
    }
    void reset() { if (p) { p->Release(); p = nullptr; } }
    T** resetAndGetAddressOf() { reset(); return &p; }
    T* get() const { return p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }

private:
    T* p = nullptr;
};

class MfRuntime
{
public:
    static bool acquire()
    {
        if (users.fetch_add (1) == 0)
        {
            HRESULT hr = MFStartup (MF_VERSION, MFSTARTUP_FULL);
            if (FAILED (hr))
            {
                users.fetch_sub (1);
                return false;
            }
        }
        return true;
    }
    static void release()
    {
        if (users.fetch_sub (1) == 1)
            MFShutdown();
    }
private:
    static std::atomic<int> users;
};
std::atomic<int> MfRuntime::users { 0 };

struct MfRuntimeGuard
{
    bool ok = false;
    MfRuntimeGuard() { ok = MfRuntime::acquire(); }
    ~MfRuntimeGuard() { if (ok) MfRuntime::release(); }
};

class ReadState : public IUnknown
{
public:
    explicit ReadState (ULONG n) : bytes (n) {}
    ULONG bytes = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID riid, void** pp) override
    {
        if (pp == nullptr) return E_POINTER;
        if (riid == __uuidof (IUnknown)) { *pp = static_cast<IUnknown*> (this); AddRef(); return S_OK; }
        *pp = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG n = (ULONG) InterlockedDecrement (&refs);
        if (n == 0) delete this;
        return n;
    }
private:
    LONG refs = 1;
};

// Non-seekable HTTP body for Icecast/ADTS AAC. HLS playlists should use FromURL instead.
class HttpByteStream : public IMFByteStream
{
public:
    explicit HttpByteStream (std::unique_ptr<juce::InputStream> in) : stream (std::move (in)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID riid, void** pp) override
    {
        if (pp == nullptr) return E_POINTER;
        if (riid == __uuidof (IUnknown) || riid == __uuidof (IMFByteStream))
        {
            *pp = static_cast<IMFByteStream*> (this);
            AddRef();
            return S_OK;
        }
        *pp = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) InterlockedIncrement (&refs); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG n = (ULONG) InterlockedDecrement (&refs);
        if (n == 0) delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE GetCapabilities (DWORD* cap) override
    {
        if (cap == nullptr) return E_POINTER;
        *cap = MFBYTESTREAM_IS_READABLE | MFBYTESTREAM_IS_REMOTE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLength (QWORD* len) override
    {
        if (len == nullptr) return E_POINTER;
        *len = 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetLength (QWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCurrentPosition (QWORD* pos) override
    {
        if (pos == nullptr) return E_POINTER;
        *pos = offset;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetCurrentPosition (QWORD pos) override
    {
        if (pos == offset) return S_OK;
        return MF_E_INVALIDREQUEST;
    }
    HRESULT STDMETHODCALLTYPE IsEndOfStream (BOOL* end) override
    {
        if (end == nullptr) return E_POINTER;
        *end = (stream == nullptr || stream->isExhausted()) ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Read (BYTE* data, ULONG cb, ULONG* read) override
    {
        if (read) *read = 0;
        if (data == nullptr) return E_POINTER;
        if (stream == nullptr) return MF_E_INVALIDREQUEST;
        int got = stream->read (data, (int) cb);
        if (got < 0) return E_FAIL;
        if (got == 0 && ! stream->isExhausted())
        {
            Sleep (10);
            got = stream->read (data, (int) cb);
            if (got < 0) return E_FAIL;
        }
        if (got < 0) got = 0;
        offset += (QWORD) got;
        if (read) *read = (ULONG) got;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE BeginRead (BYTE* data, ULONG cb, IMFAsyncCallback* callback, IUnknown* state) override
    {
        if (callback == nullptr) return E_POINTER;
        ULONG n = 0;
        HRESULT hrRead = Read (data, cb, &n);
        IMFAsyncResult* result = nullptr;
        IUnknown* obj = new ReadState (n);
        HRESULT hr = MFCreateAsyncResult (obj, callback, state, &result);
        obj->Release();
        if (FAILED (hr)) return hr;
        result->SetStatus (hrRead);
        hr = MFInvokeCallback (result);
        result->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE EndRead (IMFAsyncResult* result, ULONG* read) override
    {
        if (result == nullptr) return E_POINTER;
        if (read) *read = 0;
        IUnknown* obj = nullptr;
        if (SUCCEEDED (result->GetObject (&obj)) && obj != nullptr)
        {
            if (auto* st = static_cast<ReadState*> (obj))
                if (read) *read = st->bytes;
            obj->Release();
        }
        return result->GetStatus();
    }
    HRESULT STDMETHODCALLTYPE Write (const BYTE*, ULONG, ULONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE BeginWrite (const BYTE*, ULONG, IMFAsyncCallback*, IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EndWrite (IMFAsyncResult*, ULONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Seek (MFBYTESTREAM_SEEK_ORIGIN, LONGLONG, DWORD, QWORD*) override { return MF_E_INVALIDREQUEST; }
    HRESULT STDMETHODCALLTYPE Flush() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Close() override { stream.reset(); return S_OK; }

private:
    std::unique_ptr<juce::InputStream> stream;
    QWORD offset = 0;
    LONG refs = 1;
};

void applyReaderAttrs (IMFAttributes* attrs, bool network)
{
    if (attrs == nullptr) return;
    attrs->SetUINT32 (MF_LOW_LATENCY, TRUE);
    attrs->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, FALSE);
    if (network)
    {
        const wchar_t* ua = L"glinki-audio-FM-Radio/1.0";
        attrs->SetString (MFNETSOURCE_PLAYERUSERAGENT, ua);
        attrs->SetString (MFNETSOURCE_BROWSERUSERAGENT, ua);
    }
}

bool configurePcmOutput (IMFSourceReader* reader, int& rate, int& channels, bool& asFloat)
{
    reader->SetStreamSelection (MF_SOURCE_READER_ALL_STREAMS, FALSE);
    reader->SetStreamSelection (MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);

    ComPtr<IMFMediaType> typ;
    if (FAILED (MFCreateMediaType (typ.resetAndGetAddressOf()))) return false;
    typ->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    typ->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);
    typ->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    typ->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
    HRESULT hr = reader->SetCurrentMediaType (MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, typ.get());
    asFloat = SUCCEEDED (hr);
    if (FAILED (hr))
    {
        typ.reset();
        if (FAILED (MFCreateMediaType (typ.resetAndGetAddressOf()))) return false;
        typ->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        typ->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
        typ->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
        typ->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        if (FAILED (reader->SetCurrentMediaType (MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, typ.get())))
            return false;
        asFloat = false;
    }

    ComPtr<IMFMediaType> cur;
    if (FAILED (reader->GetCurrentMediaType (MF_SOURCE_READER_FIRST_AUDIO_STREAM, cur.resetAndGetAddressOf())) || ! cur)
        return false;
    UINT32 sr = 0, ch = 0;
    cur->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &sr);
    cur->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &ch);
    rate = sr > 0 ? (int) sr : 44100;
    channels = ch > 0 ? (int) ch : 2;
    GUID sub {};
    if (SUCCEEDED (cur->GetGUID (MF_MT_SUBTYPE, &sub)))
        asFloat = (sub == MFAudioFormat_Float);
    return true;
}
} // namespace

bool StreamEngine::runMediaFoundation (const juce::String& url, bool preferByteStream)
{
    if (url.isEmpty()) return false;

    HRESULT co = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    const bool needUninit = (co == S_OK || co == S_FALSE);
    struct CoGuard { bool u; ~CoGuard() { if (u) CoUninitialize(); } } cog { needUninit };

    MfRuntimeGuard mf;
    if (! mf.ok) return false;

    ComPtr<IMFSourceReader> reader;
    HRESULT hr = E_FAIL;

    auto openUrl = [&]() -> HRESULT
    {
        ComPtr<IMFAttributes> attrs;
        HRESULT h = MFCreateAttributes (attrs.resetAndGetAddressOf(), 6);
        if (FAILED (h)) return h;
        applyReaderAttrs (attrs.get(), true);
        return MFCreateSourceReaderFromURL (url.toWideCharPointer(), attrs.get(), reader.resetAndGetAddressOf());
    };
    auto openHttp = [&]() -> HRESULT
    {
        juce::URL u (url);
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (15000)
                        .withNumRedirectsToFollow (8)
                        .withExtraHeaders (juce::String ("User-Agent: ") + kUserAgent + "\r\n"
                                           "Icy-MetaData: 0\r\n"
                                           "Accept: */*\r\n");
        std::unique_ptr<juce::InputStream> in (u.createInputStream (opts));
        if (in == nullptr) return E_FAIL;
        ComPtr<IMFByteStream> bs (new HttpByteStream (std::move (in)));
        ComPtr<IMFAttributes> attrs;
        HRESULT h = MFCreateAttributes (attrs.resetAndGetAddressOf(), 4);
        if (FAILED (h)) return h;
        applyReaderAttrs (attrs.get(), false);
        return MFCreateSourceReaderFromByteStream (bs.get(), attrs.get(), reader.resetAndGetAddressOf());
    };

    if (preferByteStream)
    {
        hr = openHttp();
        if (FAILED (hr) || ! reader)
            hr = openUrl();
    }
    else
    {
        hr = openUrl();
        if (FAILED (hr) || ! reader)
            hr = openHttp();
    }
    if (FAILED (hr) || ! reader)
        return false;

    int rate = 44100, channels = 2;
    bool asFloat = true;
    if (! configurePcmOutput (reader.get(), rate, channels, asFloat))
        return false;
    srcRate.store (rate);

    std::vector<float> fpcm;
    bool decodedAny = false;
    const auto started = juce::Time::getMillisecondCounter();

    while (! threadShouldExit() && ! stopReq.load())
    {
        if (! decodedAny && juce::Time::getMillisecondCounter() - started > 8000u)
            break;

        DWORD streamIndex = 0, flags = 0;
        LONGLONG ts = 0;
        ComPtr<IMFSample> sample;
        hr = reader->ReadSample (MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0,
                                 &streamIndex, &flags, &ts, sample.resetAndGetAddressOf());
        if (FAILED (hr))
            break;
        if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))
            break;
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)
        {
            UINT32 sr = 0, ch = 0;
            ComPtr<IMFMediaType> cur;
            if (SUCCEEDED (reader->GetCurrentMediaType (MF_SOURCE_READER_FIRST_AUDIO_STREAM, cur.resetAndGetAddressOf())) && cur)
            {
                cur->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &sr);
                cur->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &ch);
                if (sr > 0) { rate = (int) sr; srcRate.store (rate); }
                if (ch > 0) channels = (int) ch;
                GUID sub {};
                if (SUCCEEDED (cur->GetGUID (MF_MT_SUBTYPE, &sub)))
                    asFloat = (sub == MFAudioFormat_Float);
            }
            continue;
        }
        if (! sample)
            continue;

        ComPtr<IMFMediaBuffer> buf;
        if (FAILED (sample->ConvertToContiguousBuffer (buf.resetAndGetAddressOf())) || ! buf)
            continue;

        BYTE* data = nullptr;
        DWORD maxLen = 0, curLen = 0;
        if (FAILED (buf->Lock (&data, &maxLen, &curLen)) || data == nullptr || curLen == 0)
        {
            if (data != nullptr) buf->Unlock();
            continue;
        }

        const int ch = juce::jmax (1, channels);
        if (asFloat)
        {
            const int frames = (int) (curLen / (sizeof (float) * (size_t) ch));
            if (frames > 0)
            {
                const float* src = reinterpret_cast<const float*> (data);
                if (ch == 2)
                    pushStereo (src, frames, 2, rate);
                else
                {
                    fpcm.resize ((size_t) frames * 2);
                    for (int i = 0; i < frames; ++i)
                    {
                        float s = src[i];
                        fpcm[(size_t) i * 2] = s;
                        fpcm[(size_t) i * 2 + 1] = s;
                    }
                    pushStereo (fpcm.data(), frames, 2, rate);
                }
                decodedAny = true;
            }
        }
        else
        {
            const int bytesPer = 2 * ch;
            const int frames = bytesPer > 0 ? (int) (curLen / (DWORD) bytesPer) : 0;
            if (frames > 0)
            {
                const auto* src = reinterpret_cast<const int16_t*> (data);
                fpcm.resize ((size_t) frames * 2);
                for (int i = 0; i < frames; ++i)
                {
                    float l = (float) src[i * ch] / 32768.0f;
                    float r = ch > 1 ? (float) src[i * ch + 1] / 32768.0f : l;
                    fpcm[(size_t) i * 2] = l;
                    fpcm[(size_t) i * 2 + 1] = r;
                }
                pushStereo (fpcm.data(), frames, 2, rate);
                decodedAny = true;
            }
        }
        buf->Unlock();
    }

    return decodedAny;
}
} // namespace fmradio

#endif
