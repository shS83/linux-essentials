#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QProcess>
#include <QVector>
#ifdef Q_OS_WIN
#include <QTimer>
#include <memory>
#endif

struct PlaybackLevels {
    float energy = 0;
    float bass = 0;
    float mid = 0;
    float treble = 0;
    QVector<float> spectrum;
    QVector<float> waveform;
};

class PlaybackAudio : public QObject {
public:
    static constexpr int sampleRate = 44100;
    explicit PlaybackAudio(QObject *parent);
    ~PlaybackAudio() override;
    static bool available();
    void start();
    void stop();
    PlaybackLevels levels() const;

private:
    void consumeAudio();
    void analyzeFrame(const char *samples);

    void processPending();
#ifdef Q_OS_WIN
    struct WindowsCapture;
    std::unique_ptr<WindowsCapture> windows_;
    QTimer timer_;
    void pollWindows();
#else
    QProcess capture_;
#endif
    QByteArray pending_;
    QElapsedTimer lastFrame_;
    PlaybackLevels levels_;
};
