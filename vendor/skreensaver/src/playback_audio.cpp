#include "playback_audio.h"

#include <QDebug>
#include <QStandardPaths>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <cstring>
#endif
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace {
constexpr int frameSamples = 2048;
constexpr int frameBytes = frameSamples * sizeof(qint16);
using Complex = std::complex<float>;

void fft(std::array<Complex, frameSamples> &bins) {
    for (int i = 1, reversed = 0; i < frameSamples; ++i) {
        int bit = frameSamples >> 1;
        while (reversed & bit) {
            reversed ^= bit;
            bit >>= 1;
        }
        reversed ^= bit;
        if (i < reversed)
            std::swap(bins[i], bins[reversed]);
    }
    for (int width = 2; width <= frameSamples; width *= 2) {
        const Complex step = std::polar(1.f, -2.f * std::numbers::pi_v<float> / width);
        const int half = width / 2;
        for (int start = 0; start < frameSamples; start += width) {
            Complex weight{1.f, 0.f};
            for (int i = start; i < start + half; ++i) {
                const Complex even = bins[i];
                const Complex odd = bins[i + half] * weight;
                bins[i] = even + odd;
                bins[i + half] = even - odd;
                weight *= step;
            }
        }
    }
}
}

#ifdef Q_OS_WIN
struct PlaybackAudio::WindowsCapture {
    bool com = false;
    IMMDeviceEnumerator *enumerator = nullptr;
    IMMDevice *device = nullptr;
    IAudioClient *client = nullptr;
    IAudioCaptureClient *capture = nullptr;
    bool started = false;
    ~WindowsCapture() {
        if (started) client->Stop();
        if (capture) capture->Release();
        if (client) client->Release();
        if (device) device->Release();
        if (enumerator) enumerator->Release();
        if (com) CoUninitialize();
    }
};
PlaybackAudio::PlaybackAudio(QObject *parent) : QObject(parent) {
    timer_.setInterval(15);
    connect(&timer_, &QTimer::timeout, this, &PlaybackAudio::pollWindows);
}
bool PlaybackAudio::available() { return true; }
void PlaybackAudio::start() {
    stop();
    auto w = std::make_unique<WindowsCapture>();
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    w->com = SUCCEEDED(hr);
    if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) {
        hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&w->enumerator));
        if (SUCCEEDED(hr)) hr = w->enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &w->device);
        if (SUCCEEDED(hr)) hr = w->device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&w->client));
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = sampleRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2;
        format.nAvgBytesPerSec = sampleRate * 2;
        if (SUCCEEDED(hr)) hr = w->client->Initialize(AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
            2000000, 0, &format, nullptr);
        if (SUCCEEDED(hr)) hr = w->client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void **>(&w->capture));
        if (SUCCEEDED(hr)) hr = w->client->Start();
    }
    if (FAILED(hr)) { qWarning() << "WASAPI loopback initialization failed:" << Qt::hex << quint32(hr); return; }
    w->started = true;
    windows_ = std::move(w);
    timer_.start();
    qInfo() << "WASAPI loopback started (44100 Hz mono PCM)";
}
void PlaybackAudio::pollWindows() {
    if (!windows_) return;
    auto *capture = windows_->capture;
    UINT32 count = 0;
    HRESULT hr = S_OK;
    while (SUCCEEDED(hr = capture->GetNextPacketSize(&count)) && count) {
        BYTE *data = nullptr;
        DWORD flags = 0;
        UINT32 frames = 0;
        hr = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
        if (FAILED(hr)) break;
        const qsizetype bytes = qsizetype(frames) * 2;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) pending_.append(QByteArray(bytes, '\0'));
        else if (data) pending_.append(reinterpret_cast<const char *>(data), bytes);
        hr = capture->ReleaseBuffer(frames);
        if (FAILED(hr)) break;
    }
    if (FAILED(hr)) { qWarning() << "WASAPI capture failed:" << Qt::hex << quint32(hr); stop(); return; }
    processPending();
}
void PlaybackAudio::stop() {
    timer_.stop();
    windows_.reset();
    pending_.clear();
    levels_ = {};
    lastFrame_.invalidate();
}
void PlaybackAudio::consumeAudio() {}
#else
PlaybackAudio::PlaybackAudio(QObject *parent) : QObject(parent) {
    connect(&capture_, &QProcess::readyReadStandardOutput, this, &PlaybackAudio::consumeAudio);
    connect(&capture_, &QProcess::readyReadStandardError, this, [this] {
        qWarning().noquote() << capture_.readAllStandardError().trimmed();
    });
    connect(&capture_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            qWarning().noquote() << "Could not start parec:" << capture_.errorString();
    });
}

bool PlaybackAudio::available() { return !QStandardPaths::findExecutable("parec").isEmpty(); }

void PlaybackAudio::start() {
    stop();
    capture_.start("parec", {"--raw", "--device=@DEFAULT_MONITOR@", "--format=s16le",
                            "--channels=1", "--rate=44100", "--latency-msec=45",
                            "--client-name=Skreensaver"});
}

void PlaybackAudio::stop() {
    if (capture_.state() != QProcess::NotRunning) {
        capture_.kill();
        capture_.waitForFinished(250);
    }
    pending_.clear();
    levels_ = {};
    lastFrame_.invalidate();
}

#endif
PlaybackAudio::~PlaybackAudio() { stop(); }

PlaybackLevels PlaybackAudio::levels() const {
    if (!lastFrame_.isValid() || lastFrame_.elapsed() > 350)
        return {};
    return levels_;
}

#ifndef Q_OS_WIN
void PlaybackAudio::consumeAudio() {
    pending_ += capture_.readAllStandardOutput();
    processPending();
}
#endif
void PlaybackAudio::processPending() {
    const qsizetype complete = pending_.size() / frameBytes * frameBytes;
    if (!complete)
        return;
    analyzeFrame(pending_.constData() + complete - frameBytes);
    pending_.remove(0, complete);
}

void PlaybackAudio::analyzeFrame(const char *samples) {
    static const auto window = [] {
        std::array<float, frameSamples> result{};
        for (int i = 0; i < frameSamples; ++i)
            result[i] = .5f - .5f * std::cos(2.f * std::numbers::pi_v<float> * i / (frameSamples - 1));
        return result;
    }();

    std::array<Complex, frameSamples> bins{};
    float power = 0;
    for (int i = 0; i < frameSamples; ++i) {
        const float sample = qFromLittleEndian<qint16>(samples + i * sizeof(qint16)) / 32768.f;
        power += sample * sample;
        bins[i] = sample * window[i];
    }
    const float rms = std::sqrt(power / frameSamples);
    levels_ = {};
    lastFrame_.start();
    if (rms < .001f)
        return;

    levels_.waveform.resize(512);
    for (int i = 0; i < 512; ++i)
        levels_.waveform[i] = qFromLittleEndian<qint16>(samples + i * (frameSamples / 512) * sizeof(qint16)) / 32768.f;
    fft(bins);
    levels_.energy = std::clamp(std::log1p(18.f * rms) / std::log1p(7.2f), 0.f, 1.f);
    levels_.spectrum.resize(frameSamples / 2);
    for (int i = 1; i < frameSamples / 2; ++i) {
        const float frequency = float(i) * sampleRate / frameSamples;
        const float amplitude = std::abs(bins[i]) * 4.f / frameSamples;
        const float db = 20.f * std::log10(std::max(amplitude, 1e-6f));
        levels_.spectrum[i] = std::clamp((db + 72.f) / 72.f, 0.f, 1.f);
        float &band = frequency < 180.f ? levels_.bass
                     : frequency < 2000.f ? levels_.mid : levels_.treble;
        band = std::max(band, std::clamp(3.f * std::sqrt(amplitude), 0.f, 1.f));
    }
}
