#pragma once

#include <QElapsedTimer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QString>
#include <QVector>
#include <array>
#include <memory>

// Native port of musik/golden_torus.py and golden_torus_spectrum.py.
class GoldenTorusScene : protected QOpenGLFunctions_3_3_Core {
public:
    void setSpectrum(const QVector<float> &fft, int sampleRate);
    bool paint(float dt, int width, int height, GLuint target, float beat);
    void reset();
    void release(); // Requires the visualizer's current GL context.
    QString error() const { return error_; }

private:
    struct Mesh { GLuint vao=0, vbo=0, ibo=0; GLsizei indices=0; };
    bool initialize();
    bool makeMesh(Mesh &mesh, float major, float tube, int rings, int sides);
    bool makeFloor();
    void draw(const Mesh &mesh, int object, int mirror);
    void updateProfile(float dt);

    static constexpr int bands=48, teeth=144, samples=4608;
    std::array<float,bands> target_{}, motion_{};
    std::array<float,samples> profile_{};
    QElapsedTimer spectrumAge_;
    std::unique_ptr<QOpenGLShaderProgram> program_;
    Mesh inner_, outer_, floor_;
    GLuint spectrumTexture_=0;
    float elapsed_=0, pulse_=0;
    bool ready_=false, failed_=false;
    QString error_;
};
