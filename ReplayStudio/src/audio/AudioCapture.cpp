#include "audio/AudioCapture.h"
#include <algorithm>
#ifdef _WIN32
#include <initguid.h>
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#endif

void AudioCapture::start(bool system, bool mic) {
    stop();
    sys_.enabled = system; sys_.loopback = true;
    mic_.enabled = mic;
    begin_ = std::chrono::steady_clock::now();
    sent_ = 0;
#ifdef _WIN32
    com_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
#endif
}

void AudioCapture::stop() {
    for (Source* s : {&sys_, &mic_}) { close(*s); s->fifo.clear(); s->retry = {}; }
#ifdef _WIN32
    if (com_) CoUninitialize();
#endif
    com_ = false;
}

void AudioCapture::open(Source& s) {
#ifdef _WIN32
    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* cap = nullptr;
    WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 48000 * 8, 8, 32, 0};
    DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (s.loopback) flags |= AUDCLNT_STREAMFLAGS_LOOPBACK;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&en)))
        && SUCCEEDED(en->GetDefaultAudioEndpoint(s.loopback ? eRender : eCapture, eConsole, &dev))
        && SUCCEEDED(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client)))
        && SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 10000000, 0, &f, nullptr))
        && SUCCEEDED(client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&cap)))
        && SUCCEEDED(client->Start())) {
        s.client = client;
        s.capture = cap;
    } else {
        if (cap) cap->Release();
        if (client) client->Release();
    }
    if (dev) dev->Release();
    if (en) en->Release();
#else
    (void)s;
#endif
}

void AudioCapture::close(Source& s) {
#ifdef _WIN32
    if (s.capture) static_cast<IAudioCaptureClient*>(s.capture)->Release();
    if (s.client) static_cast<IAudioClient*>(s.client)->Release();
#endif
    s.capture = s.client = nullptr;
}

void AudioCapture::read(Source& s) {
    if (!s.enabled) return;
    const auto now = std::chrono::steady_clock::now();
    if (!s.capture) {
        if (now < s.retry) return;
        s.retry = now + std::chrono::seconds(2);
        open(s);
        if (!s.capture) return;
    }
#ifdef _WIN32
    auto* cap = static_cast<IAudioCaptureClient*>(s.capture);
    UINT32 n = 0;
    HRESULT hr;
    while (SUCCEEDED(hr = cap->GetNextPacketSize(&n)) && n > 0) {
        BYTE* data = nullptr;
        DWORD flags = 0;
        if (FAILED(hr = cap->GetBuffer(&data, &n, &flags, nullptr, nullptr))) break;
        const float* p = reinterpret_cast<const float*>(data);
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) s.fifo.insert(s.fifo.end(), n * 2, 0.f);
        else s.fifo.insert(s.fifo.end(), p, p + n * 2);
        cap->ReleaseBuffer(n);
    }
    if (FAILED(hr)) close(s); // устройство отключено: переоткроем
#endif
}

std::vector<float> AudioCapture::pull() {
    const std::chrono::duration<double> t = std::chrono::steady_clock::now() - begin_;
    const long long frames = static_cast<long long>(t.count() * 48000) - sent_;
    if (frames <= 0) return {};
    sent_ += frames;
    std::vector<float> out(static_cast<size_t>(frames) * 2, 0.f);
    for (Source* s : {&sys_, &mic_}) {
        read(*s);
        const size_t n = std::min(out.size(), s->fifo.size());
        for (size_t i = 0; i < n; ++i) out[i] = std::clamp(out[i] + s->fifo[i], -1.f, 1.f);
        s->fifo.erase(s->fifo.begin(), s->fifo.begin() + n);
        if (s->fifo.size() > 48000) s->fifo.erase(s->fifo.begin(), s->fifo.end() - 9600); // не копим задержку
    }
    return out;
}
