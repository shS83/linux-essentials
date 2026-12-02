#pragma once
#include <QTabWidget>
#include "circler_scene.h"
#include "fog_scene.h"
#include "crawler_scene.h"
#include "attractor_pack_scene.h"
#include "golden_torus_scene.h"
#include <QToolTip>
#include <QApplication>
#include <QMainWindow>
#include <QOpenGLWidget>
#include <QOpenGLContext>
#include <QPaintEvent>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QBoxLayout>
#include <QPushButton>
#include <QListWidget>
#include <QComboBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QTimer>
#include <QElapsedTimer>
#include <QPainter>
#include <QRandomGenerator>
#include <QSlider>
#include <QLabel>
#include <QSettings>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QMessageBox>
#include <QToolBar>
#include <QSurfaceFormat>
#include <QLibraryInfo>
#include <QDateTime>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>
#include <memory>
#include <QUrl>
#include <QMouseEvent>
#include <QMenu>
#include <QDirIterator>
#include <QSet>
#include <QProgressBar>
#include <QFrame>
#include <QGroupBox>
#include <QStatusBar>
#include <QFontMetrics>
#include <QToolTip>
#include <QPainterPath>
#include <QShortcut>
#include <QKeySequence>
#include <QDialog>
#include <QFont>
#include <QPointer>
#include <QGraphicsDropShadowEffect>
#include <complex>
#include <array>
#include <QSpinBox>
#include <QFormLayout>
#include <QLinearGradient>
#include <QLineEdit>
#include <cstddef>
#include <QCheckBox>
#include <QColorDialog>
#include <QStyle>
#include <QGraphicsOpacityEffect>
#include <QFontDatabase>
#include <QScreen>
#include <cstdio>
#include <QElapsedTimer>
#include <QDebug>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

struct SoundState { float energy=0,mid=0,treble=0,pulse=0; };
static constexpr float pi=3.14159265358979323846f;
// C++ port of musik/lasers.py LaserScene (five distinct variants).
class LaserScene {
public:
    explicit LaserScene(int variant=0):variant(variant),random(8100+variant) { resetParameters(); }
    void resetParameters(){
        static int counts[]={5,15,14,15,36}, per[]={32,48,48,180,150},sizes[]={12,12,27,18,36};
        static const char *chars[]={"•","•","?","O","´ "};
        static double sp[]={1,1,2.3,4.3,2.3};
        rays=counts[variant];perRay=per[variant];fontSize=sizes[variant];glyph=QString::fromUtf8(chars[variant]);spin=spinTarget=sp[variant];
    }
    void reset(){particles.clear();trails=QImage();emission=0;}
    void setPartyMode(bool on){partyMode=on;}
    void setPaletteBeats(int count){paletteBeats=std::max(1,count);}
    void onBeat(){if(++beatsSinceChange>=paletteBeats){beatsSinceChange=0;advancePalette();}}
    void advancePalette(){from=currentColor();++paletteIndex;to=paletteColor(paletteIndex);mix=0;elapsedSincePalette=0;}
    void phrase(){
        if(variant==4)return; // Preserve v4.3 glyph and geometry EXACTLY.
        if(!partyMode)return;
        QVector<int> options=variant<2?QVector<int>{5,8,12,16}:QVector<int>{8,12,16,20,28};
        rays=options[int(random()%options.size())];
        QVector<int> lengths={24,36,48,64,80};perRay=lengths[int(random()%lengths.size())];
        spinTarget=(random()%2?1:-1)*(.7+double(random()%4100)/1000.0);
        // Preserve each variant’s original glyph and font size even in Party Mode.
        from=currentColor();to=paletteColor(int(random()%16));mix=0;
    }
    void paint(QWidget *widget,float dt,const SoundState &sound){
        const double scale=std::min({1.,1280./std::max(1,widget->width()),800./std::max(1,widget->height())});
        const int w=std::max(80,int(std::round(widget->width()*scale))),h=std::max(60,int(std::round(widget->height()*scale)));
        if(trails.size()!=QSize(w,h))reset();
        elapsed+=dt;elapsedSincePalette+=dt;
        if(elapsedSincePalette >= 8.0)advancePalette();
        spin+=(spinTarget-spin)*(1-std::exp(-dt/.4));
        double drive=variant==4?1.0:(.08+1.1*sound.energy+.45*sound.mid+.30*sound.treble);
        phase+=dt*spin*drive;orbit+=dt*(variant==4?.65:spin*(.025+.55*sound.energy+.25*sound.mid));
        distance+=dt*(variant==4?180.0:(8+180*sound.energy+60*sound.pulse));mix=std::min(1.,mix+dt*.5);
        const double radius=variant==4?50.0*std::min(w/800.,h/600.):std::min(w,h)*(variant==2?.23:.085);
        QPointF target(w/2.+radius*std::cos(orbit),h/2.+radius*std::sin(orbit));
        const double perimeter=2.*(w-20+h-20);
        QImage layer(w,h,QImage::Format_ARGB32_Premultiplied);layer.fill(Qt::transparent);
        QPainter painter(&layer);painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);painter.setBrush(Qt::white);
        if(variant<2){
            // Closed, overlapping antialiased ribbons. Unlike sparse glyphs, filled
            // shapes have no perforated interior and remain smooth at all rotations.
            // Neighboring ribbons overlap with a soft gradient to suppress black noise.
            painter.setRenderHint(QPainter::Antialiasing,true);
            const int strands=variant==0?36:48;
            for(int ray=0;ray<strands;++ray){
                double a=2*pi*ray/strands + phase*(variant==0?.055:.09);
                QPointF edge(target.x()+std::cos(a)*std::hypot(w,h),target.y()+std::sin(a)*std::hypot(w,h));
                QPointF tangent(-std::sin(a),std::cos(a));
                QPainterPath ribbon;
                const int steps=44;
                auto at=[&](double t,double side){
                    double taper=std::pow(t,.62);
                    double wiggle=std::sin(t*8.+phase*.48+ray*.28)*(variant==0?9.:16.)*taper*(.35+sound.mid);
                    double halfWidth=(2.4+(variant==0?24.:19.)*taper)*(1.+sound.pulse*.14);
                    return QPointF(target.x()+(edge.x()-target.x())*t+tangent.x()*(wiggle+side*halfWidth),
                                   target.y()+(edge.y()-target.y())*t+tangent.y()*(wiggle+side*halfWidth));
                };
                ribbon.moveTo(at(0,1));
                for(int k=1;k<=steps;k++)ribbon.lineTo(at(double(k)/steps,1));
                for(int k=steps;k>=0;k--)ribbon.lineTo(at(double(k)/steps,-1));
                ribbon.closeSubpath();
                QLinearGradient grad(target,edge);grad.setColorAt(0,QColor(255,255,255,245));
                grad.setColorAt(.55,QColor(255,255,255,175));grad.setColorAt(1,QColor(255,255,255,105));
                painter.fillPath(ribbon,grad);
            }
        }else{
            if(cache.isEmpty())buildCache();
            for(int ray=0;ray<rays;ray++){
                QPointF start=edgePosition(ray*perimeter/rays+distance,w,h);
                double base=std::atan2(target.y()-start.y(),target.x()-start.x());
                for(int j=0;j<perRay;j++){
                    double t=(j+.25)/(perRay+.7);
                    QPointF at=start+(target-start)*t;
                    double wave=phase-j*.32+ray*.24;
                    double angle=base+(variant==2? -elapsed*2.3+ray*.13 : wave);
                    if(variant==3)at+=QPointF(std::sin(elapsed*2.1+j*.10+ray)*sound.mid*11.0, std::cos(elapsed*1.7+j*.13+ray)*sound.treble*9.0);
                    int k=(int(std::round(angle/(2*pi)*72))%72+72)%72;
                    const QImage &g=cache[k];painter.drawImage(QPointF(std::round(at.x()-g.width()/2.),std::round(at.y()-g.height()/2.)),g);
                }
            }
        }
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);painter.fillRect(layer.rect(),currentColor());painter.end();
        QImage *out=&layer;
        if(variant==4){
            if(trails.isNull()){trails=QImage(w,h,QImage::Format_ARGB32_Premultiplied);trails.fill(Qt::transparent);}
            QPainter feedback(&trails);feedback.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            feedback.fillRect(trails.rect(),QColor(255,255,255,int(std::round(255*std::pow(.5,dt/.15)))));
            if(variant==4){feedback.setCompositionMode(QPainter::CompositionMode_SourceIn);feedback.fillRect(trails.rect(),currentColor());}
            feedback.setCompositionMode(QPainter::CompositionMode_SourceOver);feedback.drawImage(0,0,layer);feedback.end();out=&trails;
        }
        QPainter display(widget);display.fillRect(widget->rect(),Qt::black);display.setRenderHint(QPainter::SmoothPixmapTransform);
        display.drawImage(widget->rect(),*out);
        // Avoid full-screen white flashes: they hide the laser surface details.
    }
private:
    struct Particle{QPointF start,captured;double progress;};
    static QPointF edgePosition(double distance,int w,int h){
        double a=std::max(1,w-20),b=std::max(1,h-20),d=std::fmod(distance,2*(a+b));
        if(d<a)return {10+d,10};if(d<a+b)return {double(w-10),10+d-a};
        if(d<2*a+b)return {w-10-(d-a-b),double(h-10)};return {10.,h-10-(d-2*a-b)};
    }
    static QColor paletteColor(int n){static const std::array<QColor,16> colors={QColor(255,0,0),QColor(128,0,128),QColor(255,255,0),QColor(0,255,0),QColor(0,0,255),QColor(0,255,255),QColor(255,0,255),QColor(128,128,0),QColor(0,128,128),QColor(255,128,128),QColor(128,0,0),QColor(128,128,128),QColor(255,255,255),QColor(128,255,128),QColor(255,128,255),QColor(128,255,255)};return colors[size_t((n%16+16)%16)];}
    QColor currentColor()const{double t=mix*mix*(3-2*mix);return QColor(int(std::round(from.red()+(to.red()-from.red())*t)),int(std::round(from.green()+(to.green()-from.green())*t)),int(std::round(from.blue()+(to.blue()-from.blue())*t)));}
    void buildCache(){
        cache.clear();QFont font("DejaVu Sans Mono");font.setPixelSize(fontSize);
        QPainterPath path;path.addText(0,0,font,glyph);auto bounds=path.boundingRect();
        QTransform transform;transform.translate(-bounds.center().x(),-bounds.center().y());path=transform.map(path);
        int side=int(std::ceil(std::hypot(bounds.width(),bounds.height())))+6;
        for(int k=0;k<72;k++){
            QImage img(side,side,QImage::Format_ARGB32_Premultiplied);img.fill(Qt::transparent);
            QPainter paint(&img);paint.setRenderHint(QPainter::Antialiasing);paint.translate(side/2.,side/2.);paint.rotate(k*5.);paint.fillPath(path,Qt::white);cache.push_back(img);
        }
    }
    int variant,rays=5,perRay=32,fontSize=12;QString glyph;double spin=1,spinTarget=1,phase=0,orbit=0,distance=0,elapsed=0,emission=0,mix=0,elapsedSincePalette=0;int paletteIndex=0,paletteBeats=16,beatsSinceChange=0;bool partyMode=false;
    QColor from=QColor(255,0,0),to=QColor(128,0,128);QImage trails;QVector<QImage> cache;
    std::vector<Particle> particles;std::mt19937 random;
};

class Visual : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    struct FireRocket{QVector2D pos,vel,start;QColor color;float fuse=0,gravity=190.f,hover=0.f;bool hoverAtApex=false,waiting=false,active=false,finale=false;int style=0;};
    struct FireSpark{QVector2D pos,vel;QColor color;float life=0,maxLife=1,size=2,drag=.98f,angle=0,rotation=0,gravity=70;int shape=0;bool active=false;};
    struct CrackleBurst{QVector2D pos,vel;QColor color;float delay=0;};
    struct Comet { QVector2D origin, velocity; QColor color; float start, scale; };
public:
    explicit Visual(QWidget *p=nullptr):QOpenGLWidget(p),rng(1731) {
        setWindowFlag(Qt::Window,true); resize(1280,720);setMouseTracking(true);
        // Never drive QOpenGLWidget before Qt has created a usable context.
        // Repeated update() calls after EGL_BAD_MATCH can cause an error storm.
        timer.setTimerType(Qt::PreciseTimer);
        timer.setInterval(16);
        QObject::connect(&timer, &QTimer::timeout, this, [this] {
            if (glFailureLatched || !glInitialized || !isValid() ||
                !context() || !context()->isValid()) {
                timer.stop();
                return;
            }
            update();
        });
        clock.start();
        last = clock.elapsed();
    }

    ~Visual() override {
        timer.stop();
        if (context())
            QObject::disconnect(context(), nullptr, this, nullptr);
        releaseGlResources(true);
    }
    static int laserVariant(int value){return value==4?1:(value==5?3:4);}
    void setEffect(int value) { cleanup(); if(effect!=value && value==9)circler.reset(); if(effect!=value && value==10)fog.reset(); if(effect!=value && value==11)crawler.reset(); if(effect!=value && value==12)attractorPack=AttractorPackScene(); if(effect!=value && value==13)goldenTorus.reset(); effect=value; if(effect>=4 && effect<=6){laser=std::make_unique<LaserScene>(laserVariant(effect));laser->setPartyMode(partyMode);laser->setPaletteBeats(paletteBeats);} setWindowTitle(QString("Skreensaver - %1").arg(names().value(effect))); if (!glFailureLatched) update(); }
    static QStringList names(){return {"Chrome sphere","PsyTunnel","Hiss","Matrixia","Orbit Streams","Glyph Spin","Glyph Trails","Biolume","Fireworks","Circler Tetra","fog_shS","Crawler","AttractorPack","Golden Torus"};}
    void setSound(SoundState s){ sound=s; soundAt=clock.elapsed(); }
    void setWaveform(const QVector<float> &samples){fog.setWaveform(samples);}
    void setSpectrum(const QVector<float> &bins,int sampleRate){goldenTorus.setSpectrum(bins,sampleRate);}
    void changeLaserPhrase(){if(laser)laser->phrase();}
    void beat(){if(laser)laser->onBeat();if(effect==9)circler.beat();if(effect==10)fog.beat();if(effect==11)crawler.beat();if(effect==12)attractorPack.beat();}
    void setPartyMode(bool enabled){partyMode=enabled;if(laser)laser->setPartyMode(enabled);}
    void setPaletteBeats(int beats){paletteBeats=beats;if(laser)laser->setPaletteBeats(beats);}
protected:
#ifdef Q_OS_WIN
    void printDisplayMode(const char *reason){
        HWND hwnd = reinterpret_cast<HWND>(winId());
        HMONITOR monitor = MonitorFromWindow(hwnd ? hwnd : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST);
        MONITORINFOEXW info{}; info.cbSize = sizeof(info);
        DEVMODEW dm{}; dm.dmSize = sizeof(dm);
        if(GetMonitorInfoW(monitor, &info) && EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &dm)){
            std::fprintf(stderr, "[MusiK] %s -> %lu x %lu, %u bpp, %lu Hz\n",
                         reason,
                         static_cast<unsigned long>(dm.dmPelsWidth),
                         static_cast<unsigned long>(dm.dmPelsHeight),
                         static_cast<unsigned>(dm.dmBitsPerPel),
                         static_cast<unsigned long>(dm.dmDisplayFrequency));
            std::fflush(stderr);
        }
    }
#else
    void printDisplayMode(const char *reason){
        if(QScreen *s = screen()){
            std::fprintf(stderr, "[MusiK] %s -> %d x %d, %d bpp, %.2f Hz\n",
                         reason, s->geometry().width(), s->geometry().height(), 32, s->refreshRate());
            std::fflush(stderr);
        }
    }
#endif
    void showEvent(QShowEvent *e) override {
        last = clock.elapsed();
        QOpenGLWidget::showEvent(e);
        // isValid() is normally false BEFORE the first successful paint.
        // paintGL() will start the timer after Qt has initialized the context.
        if (!glFailureLatched && glInitialized && isValid())
            timer.start();
    }

    void hideEvent(QHideEvent *e) override {
        timer.stop();
        QOpenGLWidget::hideEvent(e);
    }

    void paintEvent(QPaintEvent *e) override {
        // Once context creation fails, do not re-enter Qt's GL initialization
        // on every repaint. Restarting with another backend is required.
        if (glFailureLatched) {
            e->accept();
            return;
        }
        QOpenGLWidget::paintEvent(e);
        if (isVisible() && !isValid()) {
            reportGlFailure(
                "Qt could not create a valid OpenGL 3.3 Core context.\n"
                "EGL_BAD_MATCH (0x3009) usually means incompatible context/"
                "surface settings or driver integration.\n\n"
                "Try Settings -> OpenGL backend -> X11 / GLX, then restart MusiK.\n"
                "For a one-time test, set MUSIK_GL_BACKEND=x11_glx."
            );
        }
    }
    void toggleBorderless(){
#ifdef Q_OS_WIN
        HWND hwnd = reinterpret_cast<HWND>(winId());
        if (!hwnd) return;
        printDisplayMode(borderless ? "before restore" : "before borderless");
        if (!borderless) {
            nativeStyle = GetWindowLongPtrW(hwnd, GWL_STYLE);
            nativeExStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            nativePlacement.length = sizeof(WINDOWPLACEMENT);
            if (!GetWindowPlacement(hwnd, &nativePlacement)) return;
            HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info{};
            info.cbSize = sizeof(info);
            if (!GetMonitorInfoW(monitor, &info)) return;
            const RECT &r = info.rcMonitor;
            LONG_PTR style = nativeStyle;
            style &= ~(static_cast<LONG_PTR>(WS_MAXIMIZE) | static_cast<LONG_PTR>(WS_CAPTION) | static_cast<LONG_PTR>(WS_THICKFRAME));
            style &= ~(static_cast<LONG_PTR>(WS_MINIMIZEBOX) | static_cast<LONG_PTR>(WS_MAXIMIZEBOX) | static_cast<LONG_PTR>(WS_SYSMENU));
            LONG_PTR exStyle = nativeExStyle;
            exStyle &= ~(static_cast<LONG_PTR>(WS_EX_DLGMODALFRAME) | static_cast<LONG_PTR>(WS_EX_CLIENTEDGE) | static_cast<LONG_PTR>(WS_EX_STATICEDGE) | static_cast<LONG_PTR>(WS_EX_WINDOWEDGE));
            // A fully opaque, monitor-sized OpenGL window can be promoted by
            // the driver to fullscreen scanout even without a mode-set API.
            // Require desktop blending before resizing (254/255 opacity).
            // Keep the existing HWND/context; do not use Qt::WindowFullScreen.
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);
            if (!SetLayeredWindowAttributes(hwnd, 0, 254, LWA_ALPHA)) {
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, nativeExStyle);
                qWarning("Could not enable desktop-composited borderless window");
                return;
            }
            SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_VISIBLE);
            if (!SetWindowPos(hwnd, HWND_TOP, r.left, r.top, r.right-r.left, r.bottom-r.top,
                              SWP_FRAMECHANGED | SWP_SHOWWINDOW)) {
                SetWindowLongPtrW(hwnd, GWL_STYLE, nativeStyle);
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, nativeExStyle);
                return;
            }
            borderless = true;
        } else {
            SetWindowLongPtrW(hwnd, GWL_STYLE, nativeStyle);
            SetWindowPlacement(hwnd, &nativePlacement);
            // Remove the blending guard only after restoring the window size.
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, nativeExStyle);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            borderless = false;
        }
#else
        if (!borderless) {
            savedGeometry = geometry();
            savedFlags = windowFlags();
            QScreen *display = screen();
            if (!display) return;
            setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
            showNormal();
            setGeometry(display->geometry());
            show();
            borderless = true;
        } else {
            setWindowFlags(savedFlags);
            showNormal();
            setGeometry(savedGeometry);
            show();
            borderless = false;
        }
#endif
        raise();
        activateWindow();
        QTimer::singleShot(250, this, [this](){ printDisplayMode(borderless ? "after borderless" : "after restore"); });
    }
    void keyPressEvent(QKeyEvent *e) override {
        if(effect==12 && attractorPack.key(e->key())){update();e->accept();return;}
        if(effect==12 && e->key()==Qt::Key_F){toggleBorderless();e->accept();return;}
        if(effect==11 && crawler.key(e->key())){update();e->accept();return;}
        if(effect==8 && (e->key()==Qt::Key_section || e->text()==QStringLiteral("§"))){
            fireworksDebug=!fireworksDebug;
            QToolTip::showText(mapToGlobal(QPoint(width()/2,28)),fireworksDebug?"DEBUG MODE ON":"DEBUG MODE OFF",this);
            e->accept();return;
        }
        if(effect==8 && fireworksDebug && e->key()>=Qt::Key_1 && e->key()<=Qt::Key_9){
            if(!fireworksReady)resetFireworks();
            FireRocket rocket;
            rocket.pos={bioRand(.28f,.72f)*width(),bioRand(.20f,.45f)*height()};
            rocket.color=fireworksColor();rocket.finale=e->key()==Qt::Key_6;
            explodeRocket(rocket,e->key()-Qt::Key_0);update();e->accept();return;
        }
        if(e->key()==Qt::Key_F11){toggleBorderless();e->accept();return;}
        if(e->key()==Qt::Key_Escape){if(borderless)toggleBorderless();else close();e->accept();return;}
        QOpenGLWidget::keyPressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(effect==12)attractorPack.setPointer({e->position().x()/std::max(1,width())-.5,e->position().y()/std::max(1,height())-.5});
        QOpenGLWidget::mouseMoveEvent(e);
    }
    void leaveEvent(QEvent *e) override {attractorPack.setPointer({});QOpenGLWidget::leaveEvent(e);}
    void mousePressEvent(QMouseEvent *e) override {if(effect==12 && e->button()==Qt::LeftButton)attractorPack.burst();if(effect==3){color=(color+1)%7;glyphCache.clear();update();}QOpenGLWidget::mousePressEvent(e);}
    void initializeGL() override {
        QOpenGLContext *gl = context();
        if (!gl || !gl->isValid()) {
            reportGlFailure("Qt returned an invalid OpenGL context.");
            return;
        }

        QObject::connect(gl, &QOpenGLContext::aboutToBeDestroyed, this, [this] {
            timer.stop();
            releaseGlResources(true);
            // Qt may invalidate a context before the cleanup callback runs.
            // Ensure the next context will initialize fresh GL resources.
            glInitialized = false;
            vao = 0;
        });

        if (!initializeOpenGLFunctions()) {
            reportGlFailure("OpenGL 3.3 Core functions are unavailable.");
            return;
        }

        glGenVertexArrays(1, &vao);
        if (!vao) {
            reportGlFailure("Failed to allocate the OpenGL vertex array.");
            return;
        }
        glBindVertexArray(vao);
        glDisable(GL_DEPTH_TEST);
        glInitialized = true;

        const QSurfaceFormat actual = gl->format();
        qInfo().noquote() << QString("[MusiK] OpenGL context ready: %1.%2, profile=%3, platform=%4")
            .arg(actual.majorVersion()).arg(actual.minorVersion())
            .arg(int(actual.profile())).arg(QGuiApplication::platformName());
    }

    void reportGlFailure(const QString &reason) {
        if (glFailureLatched)
            return;
        glFailureLatched = true;
        timer.stop();
        qCritical().noquote() << "[MusiK] OpenGL initialization failed:" << reason;
        renderFailure();
    }
    virtual void renderFailure() {}

    void releaseGlResources(bool contextGoingAway) {
        QOpenGLContext *gl = context();
        if (!gl || !gl->isValid() || !glInitialized)
            return;
        makeCurrent();
        if (QOpenGLContext::currentContext() != gl) {
            qWarning("[MusiK] Could not make GL context current for resource cleanup");
            return;
        }

        attractorPack.release();
        goldenTorus.release();
        circler.release();
        fog.release();
        crawler.release();
        program.reset();
        cube.reset();
        fireProgram.reset();
        if (fireVbo) { glDeleteBuffers(1, &fireVbo); fireVbo = 0; }
        if (fireVao) { glDeleteVertexArrays(1, &fireVao); fireVao = 0; }
        if (texture) { glDeleteTextures(1, &texture); texture = 0; }
        if (fbo) { glDeleteFramebuffers(1, &fbo); fbo = 0; }
        fw = fh = 0;
        if (contextGoingAway) {
            if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
            glInitialized = false;
        }
        doneCurrent();
    }

    void cleanup() {
        releaseGlResources(false);
    }
    static QByteArray read(const QString &name){QFile f(QStringLiteral(":/shaders/")+name);if(!f.open(QIODevice::ReadOnly))return {};return f.readAll();}
    std::unique_ptr<QOpenGLShaderProgram> shader(const QString &frag){
        auto p=std::make_unique<QOpenGLShaderProgram>();auto vert=read("scene.vert"),fs=read(frag);
        if(vert.isEmpty()||fs.isEmpty()||!p->addShaderFromSourceCode(QOpenGLShader::Vertex,vert)||!p->addShaderFromSourceCode(QOpenGLShader::Fragment,fs)||!p->link()){
            error="Shader error ("+frag+"): "+p->log();return {};
        }return p;
    }
    void render(QOpenGLShaderProgram &p){p.bind();glDrawArrays(GL_TRIANGLES,0,3);p.release();}
    void setup(){
        error.clear();
        if(effect==0)program=shader("scene.frag");
        else if(effect==1)program=shader("tunnel.frag");
        else if(effect==2){cube=shader("hiss_scene.frag");program=shader("hiss.frag");}
        else if(effect==7)program=shader("biolume.frag");
    }
    void ensureFbo(int w,int h){
        if(fbo && fw==w && fh==h)return;
        if(texture)glDeleteTextures(1,&texture);
        if(fbo)glDeleteFramebuffers(1,&fbo);
        glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());fw=w;fh=h;
    }
    void glyphs(){
        glyphCache.clear();const QString chars=QString::fromUtf8("アイウエオカキクケコサシスセソタチツテトナニヌネノ0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        QStringList palette={"#38ff75","#4414ff","#ffb448","#ff55bb","#b394ff","#fafafa","#ff5757"};
        QFont font("Yu Gothic");font.setPixelSize(20);
        for(auto tint:{palette[color],QString("#edfff4")}){
            std::vector<QPixmap> pix;
            for(auto ch:chars){QPixmap p(qRound(24*devicePixelRatioF()),qRound(27*devicePixelRatioF()));p.setDevicePixelRatio(devicePixelRatioF());p.fill(Qt::transparent);QPainter a(&p);a.setFont(font);a.setPen(QColor(tint));a.drawText(0,21,QString(ch));pix.push_back(p);}glyphCache.push_back(pix);
        }
        pixelRatio=devicePixelRatioF();
    }
    struct Glyph{int row,index;};
    struct Stream{double y,speed;std::vector<Glyph> chars;};
    void matrix(float dt){
        if(glyphCache.empty()||pixelRatio!=devicePixelRatioF())glyphs();
        int cols=std::max(1,width()/24+1);std::uniform_real_distribution<double> speed(.6,1.5),start(-height(),0);
        while(int(streams.size())<cols)streams.push_back({start(rng),speed(rng),{}});
        streams.resize(cols);
        float rate=8+190*energy+100*sound.mid+100*sound.treble+260*sound.pulse;
        QPainter painter(this);painter.fillRect(rect(),QColor("#020604"));
        for(int x=0;x<cols;x++){
            auto &s=streams[x];double next=s.y+dt*rate*s.speed;
            int from=int(std::floor(s.y/27.0)),to=int(std::floor(next/27.0));
            for(int r=from+1;r<=to;r++)s.chars.insert(s.chars.begin(),{r,int(rng()%glyphCache[0].size())});
            if(s.chars.size()>22)s.chars.resize(22);
            s.y=next;
            for(size_t i=0;i<s.chars.size();i++){
                auto g=s.chars[i];int y=g.row*27;if(y< -27||y>height())continue;
                painter.setOpacity(std::pow(1.0-double(i)/22.0,1.6));
                painter.drawPixmap(x*24,y,glyphCache[i==0?1:0][g.index]);
            }
            if(s.y>height()+27*22){std::uniform_real_distribution<double> restart(27,std::max(28.,height()*.4));s.y=-restart(rng);s.chars.clear();}
        }
        painter.end();
    }
    // Predator/prey simulation. Coordinates are normalized by viewport height.
    // No flies spawn in view: respawns enter from just beyond the four edges.
    float bioRand(float lo,float hi){return lo+(hi-lo)*float(rng()%100000)/99999.f;}
    QVector2D bioEdgePoint(bool cell=false){
        const float aspect=float(std::max(1,width()))/float(std::max(1,height()));
        const float margin=cell?.14f:.07f;
        switch(rng()%4){
            case 0:return QVector2D(-.5f*aspect-margin,bioRand(-.55f,.55f));
            case 1:return QVector2D( .5f*aspect+margin,bioRand(-.55f,.55f));
            case 2:return QVector2D(bioRand(-.55f*aspect,.55f*aspect),-.5f-margin);
            default:return QVector2D(bioRand(-.55f*aspect,.55f*aspect),.5f+margin);
        }
    }
    bool burstBiolume(int cell){
        int group=-1;
        for(int g=0;g<2;g++){
            bool active=false;
            for(int i=g*36;i<(g+1)*36;i++)if(bioFragments[i].w()>0.f){active=true;break;}
            if(!active){group=g;break;}
        }
        if(group<0)return false;
        const float aspect=float(std::max(1,width()))/float(std::max(1,height()));
        QVector2D center(bioCells[cell].x(),bioCells[cell].y());
        QVector3D pigment=bioCellColor[cell];
        bioBurstColor[group]=pigment;
        for(int i=0;i<36;i++){
            int slot=group*36+i;
            float angle=2.f*pi*(i+bioRand(-.2f,.2f))/36.f;
            QVector2D direction(std::cos(angle),std::sin(angle));
            float radius=bioRand(.008f,.016f);
            QVector2D position=center+direction*bioRand(0.f,.045f);
            bioFragments[slot]=QVector4D(position.x(),position.y(),radius,1.f);
            bioFragmentVelocity[slot]=direction*bioRand(.14f,.31f);
            bioFragmentRadius[slot]=radius;
            bioFragmentDuration[slot]=bioRand(2.4f,3.8f);
        }
        int freeSparks=0;
        for(const auto &spark:bioSparks)if(spark.w()<=0.f)freeSparks++;
        int sparkCount=std::min(24,freeSparks),emitted=0;
        for(int slot=0;slot<64 && emitted<sparkCount;slot++){
            if(bioSparks[slot].w()>0.f)continue;
            float angle=2.f*pi*(emitted+bioRand(-.3f,.3f))/float(sparkCount);
            QVector2D direction(std::cos(angle),std::sin(angle));
            QVector2D position=center+direction*bioRand(0.f,.025f);
            bioSparks[slot]=QVector4D(position.x(),position.y(),bioRand(.0012f,.0028f),1.f);
            bioSparkVelocity[slot]=direction*bioRand(.20f,.55f);
            bioSparkDuration[slot]=bioRand(.65f,1.45f);
            emitted++;
        }
        for(auto &g:bioGlows)if(g.w()<=0){g=QVector4D(center.x(),center.y(),4.f,1.f);break;}
        for(int i=0;i<48;i++)if(bioFlyOwner[i]==cell){
            bioFlyOwner[i]=-1;bioFlyAge[i]=0;bioFlies[i].setW(1.f);
        }
        QVector2D edge=bioEdgePoint(true);
        bioCells[cell]=QVector4D(edge.x(),edge.y(),bioRand(.045f,.06f),.13f);
        bioCellVelocity[cell]=QVector2D(bioRand(-.07f,.07f),bioRand(-.07f,.07f));
        static const QVector3D palette[]={QVector3D(.12f,.47f,1.f),QVector3D(.55f,.15f,1.f),QVector3D(.08f,.72f,.94f),QVector3D(.75f,.18f,.85f)};
        bioCellColor[cell]=palette[cell%4];
        bioPigmentWeight[cell]=7.f;
        bioPigmentSum[cell]=palette[cell%4]*7.f;
        bioCellCooldown[cell]=2.f;
        return true;
    }
    void updateBiolume(float dt){
        dt=std::clamp(dt,0.f,.035f);
        static const QVector3D palette[]={QVector3D(.12f,.47f,1.f),QVector3D(.55f,.15f,1.f),QVector3D(.08f,.72f,.94f),QVector3D(.75f,.18f,.85f)};
        static const QVector3D flyPalette[]={QVector3D(.08f,.84f,1.f),QVector3D(.18f,.96f,.32f),
                                              QVector3D(1.f,.82f,.12f),QVector3D(1.f,.18f,.12f)};
        const float aspect=float(std::max(1,width()))/float(std::max(1,height()));
        const float bass=std::clamp(sound.energy,0.f,1.f);
        const float treble=std::clamp(sound.treble,0.f,1.f);
        if(!bioReady){
            for(int i=0;i<8;i++){
                float a=2*pi*(i+.3f)/8.f;
                bioCells[i]=QVector4D(.34f*aspect*std::cos(a),.36f*std::sin(a),bioRand(.048f,.078f),.13f);
                bioCellVelocity[i]=QVector2D(bioRand(-.08f,.08f),bioRand(-.08f,.08f));
                bioCellColor[i]=palette[i%4];
                bioPigmentWeight[i]=7.f;
                bioPigmentSum[i]=palette[i%4]*7.f;
                bioCellCooldown[i]=0.f;
                bioMergeTarget[i]=-1;
            }
            for(int i=0;i<48;i++){
                QVector2D edge=bioEdgePoint();
                bioFlies[i]=QVector4D(edge.x(),edge.y(),bioRand(0,2*pi),1.f);
                bioFlyVelocity[i]=QVector2D(bioRand(-.04f,.04f),bioRand(-.04f,.04f));
                bioFlyOwner[i]=-1;
                bioFlyAge[i]=bioRand(0,2.f);
            }
            for(auto &g:bioGlows)g=QVector4D(0,0,0,0);
            bioReady=true;
        }
        bioSeconds+=dt;
        bioPulse=std::max(std::clamp(sound.pulse,0.f,1.f),bioPulse*std::exp(-dt*6.f));
        for(auto &g:bioGlows)g.setW(std::max(0.f,g.w()-dt*.75f));
        for(int i=0;i<72;i++){
            auto &fragment=bioFragments[i];
            if(fragment.w()<=0.f)continue;
            fragment.setX(fragment.x()+bioFragmentVelocity[i].x()*dt);
            fragment.setY(fragment.y()+bioFragmentVelocity[i].y()*dt);
            bioFragmentVelocity[i]*=std::exp(-dt*.45f);
            fragment.setW(std::max(0.f,fragment.w()-dt/bioFragmentDuration[i]));
            fragment.setZ(bioFragmentRadius[i]*fragment.w());
        }
        for(int i=0;i<64;i++){
            auto &spark=bioSparks[i];
            if(spark.w()<=0.f)continue;
            spark.setX(spark.x()+bioSparkVelocity[i].x()*dt);
            spark.setY(spark.y()+bioSparkVelocity[i].y()*dt);
            bioSparkVelocity[i]*=std::exp(-dt*1.1f);
            spark.setW(std::max(0.f,spark.w()-dt/bioSparkDuration[i]));
            spark.setZ(spark.z()*std::exp(-dt*.6f));
        }
        // Move each distinct predator toward its nearest free firefly.
        for(int c=0;c<8;c++){
            auto &cell=bioCells[c];
            QVector2D pos(cell.x(),cell.y()),desired(0,0);
            bool wasInside=std::abs(pos.x())<=.5f*aspect-.035f && std::abs(pos.y())<=.46f;
            float nearest=1e6f;
            for(int i=0;i<48;i++){
                if(bioFlyOwner[i]>=0)continue;
                QVector2D delta(bioFlies[i].x()-pos.x(),bioFlies[i].y()-pos.y());
                float d=delta.lengthSquared();
                if(d<nearest){nearest=d;desired=delta;}
            }
            QVector2D v=bioCellVelocity[c];
            if(desired.lengthSquared()>.000001f)desired.normalize();
            float phase=bioSeconds*.38f+c*2.39996f;
            QVector2D towardMiddle(.16f*aspect*std::sin(phase)-pos.x(),.15f*std::cos(phase*1.13f)-pos.y());
            if(towardMiddle.lengthSquared()>.000001f)towardMiddle.normalize();
            desired=nearest<.28f*.28f ? desired*.78f+towardMiddle*.22f : towardMiddle;
            if(!wasInside)desired=towardMiddle;
            if(desired.lengthSquared()>.000001f)desired.normalize();
            desired*=.14f+.07f*bass+.045f*sound.pulse;
            // Steering is smooth, with an independently moving organic wobble.
            QVector2D wiggle(std::sin(bioSeconds*.91f+c*2.8f),std::cos(bioSeconds*.77f+c*1.9f));
            v+=(desired+wiggle*.028f-v)*std::min(1.f,dt*1.7f);
            pos+=v*dt;
            if(wasInside){
                if(pos.x() < -.5f*aspect+.035f || pos.x() > .5f*aspect-.035f)v.setX(-v.x());
                if(pos.y() < -.46f || pos.y() > .46f)v.setY(-v.y());
                pos.setX(std::clamp(pos.x(),-.5f*aspect+.035f,.5f*aspect-.035f));
                pos.setY(std::clamp(pos.y(),-.46f,.46f));
            }
            bioCellVelocity[c]=v;
            cell.setX(pos.x());cell.setY(pos.y());
            cell.setZ(std::min(.18f,cell.z()+dt*(.0011f+.0014f*bass)));
            cell.setW(std::max(.06f,cell.w()-dt*.025f));
            bioCellCooldown[c]=std::max(0.f,bioCellCooldown[c]-dt);
        }
        // Pull the smaller membrane into the larger one while its area transfers.
        for(int small=0;small<8;small++){
            int big=bioMergeTarget[small];
            if(big<0)continue;
            auto &prey=bioCells[small],&host=bioCells[big];
            bioMergeProgress[small]=std::min(1.f,bioMergeProgress[small]+dt/.65f);
            float x=bioMergeProgress[small],ease=x*x*(3.f-2.f*x);
            float hostArea=bioMergeHostRadius[small]*bioMergeHostRadius[small];
            float preyArea=bioMergeRadius[small]*bioMergeRadius[small];
            float pull=std::min(1.f,dt*(3.f+6.f*x));
            QVector2D offset(prey.x()-host.x(),prey.y()-host.y());
            QVector2D hostPos(host.x(),host.y()),preyPos(prey.x(),prey.y());
            hostPos+=offset*(pull*preyArea/(hostArea+preyArea));
            preyPos-=offset*(pull*hostArea/(hostArea+preyArea));
            host.setX(hostPos.x());host.setY(hostPos.y());
            prey.setX(preyPos.x());prey.setY(preyPos.y());
            prey.setZ(std::max(.002f,bioMergeRadius[small]*(1.f-ease)));
            host.setZ(std::min(.17f,std::sqrt(bioMergeHostRadius[small]*bioMergeHostRadius[small]
                +.65f*bioMergeRadius[small]*bioMergeRadius[small]*ease)));
            bioCellColor[big]=(bioPigmentSum[big]+bioPigmentSum[small]*ease)/
                (bioPigmentWeight[big]+bioPigmentWeight[small]*ease);
            if(x<1.f)continue;
            bioPigmentSum[big]+=bioPigmentSum[small];
            bioPigmentWeight[big]+=bioPigmentWeight[small];
            host.setW(std::min(1.5f,host.w()+prey.w()*.7f));
            for(auto &g:bioGlows)if(g.w()<=0){g=QVector4D(host.x(),host.y(),4.f,1.f);break;}
            QVector2D edge=bioEdgePoint(true);prey=QVector4D(edge.x(),edge.y(),bioRand(.045f,.065f),.14f);
            bioPigmentWeight[small]=7.f;
            bioPigmentSum[small]=palette[small%4]*7.f;
            bioCellColor[small]=palette[small%4];
            bioCellVelocity[small]=QVector2D(bioRand(-.07f,.07f),bioRand(-.07f,.07f));
            bioCellCooldown[big]=2.5f;bioCellCooldown[small]=3.f;
            for(int f=0;f<48;f++)if(bioFlyOwner[f]==small)bioFlyOwner[f]=big;
            bioMergeTarget[small]=-1;
        }
        // Flee instead of approaching the organisms. Predators have higher top speed.
        for(int i=0;i<48;i++){
            auto &f=bioFlies[i];
            if(bioFlyOwner[i]>=0){
                int c=bioFlyOwner[i];
                bioFlyAge[i]+=dt;
                float angle=f.z()+dt*(4.f+treble*4.f);
                float radius=std::max(.004f,bioCells[c].z()*(.65f-bioFlyAge[i]*.55f));
                f=QVector4D(bioCells[c].x()+std::cos(angle)*radius,bioCells[c].y()+std::sin(angle)*radius,angle,-1.f);
                if(bioFlyAge[i]>1.25f){
                    bioFlyOwner[i]=-1;bioFlyAge[i]=0;
                    QVector2D edge=bioEdgePoint();f=QVector4D(edge.x(),edge.y(),bioRand(0,2*pi),1.f);
                    bioFlyVelocity[i]=QVector2D(bioRand(-.07f,.07f),bioRand(-.07f,.07f));
                }
                continue;
            }
            QVector2D pos(f.x(),f.y());
            QVector2D avoid(0,0);float dist=1e6f;int nearest=0;
            for(int c=0;c<8;c++){
                QVector2D d(pos.x()-bioCells[c].x(),pos.y()-bioCells[c].y());
                float r=d.length();
                if(r<dist){dist=r;nearest=c;}
                if(r<.30f && r>.0001f)avoid+=d/(r*r+.009f);
            }
            QVector2D motion(std::cos(f.z()),std::sin(f.z()));
            QVector2D desired=motion*.04f+avoid*.005f;
            if(desired.lengthSquared()>.00001f)desired.normalize();
            desired*=.075f+.035f*treble;
            bioFlyVelocity[i]+=(desired-bioFlyVelocity[i])*std::min(1.f,dt*3.f);
            pos+=bioFlyVelocity[i]*dt;
            float angle=f.z()+dt*(.7f*std::sin(bioSeconds*2.f+i*1.71f));
            f=QVector4D(pos.x(),pos.y(),angle,1.f);
            if(dist<bioCells[nearest].z()*.75f){
                bioFlyOwner[i]=nearest;bioFlyAge[i]=0;
                bioCells[nearest].setZ(std::min(.18f,bioCells[nearest].z()+.0025f));
                bioCells[nearest].setW(std::min(1.5f,bioCells[nearest].w()+.16f));
                bioPigmentSum[nearest]+=flyPalette[i%4];
                bioPigmentWeight[nearest]+=1.f;
                bioCellColor[nearest]=bioPigmentSum[nearest]/bioPigmentWeight[nearest];
                for(auto &g:bioGlows)if(g.w()<=0){g=QVector4D(pos.x(),pos.y(),float(i%4),1.f);break;}
            }else if(std::abs(pos.x())>.5f*aspect+.17f || std::abs(pos.y())>.67f){
                QVector2D edge=bioEdgePoint(); f.setX(edge.x());f.setY(edge.y());
            }
        }
        // Larger predators assimilate smaller ones and inherit their pigment/energy.
        for(int a=0;a<8;a++)for(int b=a+1;b<8;b++){
            auto &A=bioCells[a],&B=bioCells[b];
            float dx=A.x()-B.x(),dy=A.y()-B.y();
            float distance=std::sqrt(dx*dx+dy*dy);
            if(distance>(A.z()+B.z())*.82f || bioCellCooldown[a]>0 || bioCellCooldown[b]>0 ||
                bioMergeTarget[a]>=0 || bioMergeTarget[b]>=0)continue;
            bool occupied=false;
            for(int target:bioMergeTarget)if(target==a || target==b){occupied=true;break;}
            if(occupied)continue;
            int big=A.z()>=B.z()?a:b,small=big==a?b:a;
            bioMergeTarget[small]=big;
            bioMergeProgress[small]=0.f;
            bioMergeRadius[small]=bioCells[small].z();
            bioMergeHostRadius[small]=bioCells[big].z();
        }
        for(int c=0;c<8;c++){
            if(bioCells[c].z()<.13f || bioMergeTarget[c]>=0 ||
                std::abs(bioCells[c].x())>=.5f*aspect-.18f || std::abs(bioCells[c].y())>=.32f)continue;
            bool merging=false;
            for(int target:bioMergeTarget)if(target==c){merging=true;break;}
            if(!merging)burstBiolume(c);
        }
    }
    QColor fireworksColor(){
        static const std::array<QColor,10> palette = {QColor("#ff5c8a"),QColor("#ffb347"),QColor("#8efc54"),QColor("#58d3ff"),QColor("#c48bff"),QColor("#fff275"),QColor("#ff7a40"),QColor("#ffffff"),QColor("#7df9ff"),QColor("#ffd1f9")};
        return palette[size_t(rng()%palette.size())];
    }
    void resetFireworks(){
        for(auto &r:fwRockets)r.active=false;
        for(auto &s:fwSparks)s.active=false;
        fireworksReady=true;fireSpawnTimer=1.0f;fireSeconds=0;
        fireParticleCursor=0;fireLaunchCount=0;fireCrackles.clear();comets.clear();
    }
    FireSpark *freeSpark(){
        // Circular allocator avoids O(pool size) searches for each of ~1500 particles.
        constexpr size_t count=18000;
        for(size_t attempt=0;attempt<count;attempt++){
            size_t index=(fireParticleCursor+attempt)%count;
            if(!fwSparks[index].active){fireParticleCursor=(index+1)%count;return &fwSparks[index];}
        }
        return nullptr;
    }
    void emitTrail(const QVector2D &pos,const QColor &color){
        auto *s=freeSpark();if(!s)return;
        s->active=true;s->pos=pos;
        s->vel=QVector2D(bioRand(-13.f,13.f),bioRand(8.f,38.f));s->color=color;
        s->life=s->maxLife=bioRand(.48f,1.35f);s->size=bioRand(.7f,2.3f);
        s->drag=.96f;s->gravity=35.f;s->shape=0;s->angle=0;s->rotation=0;
    }
    void emitCrackle(const QVector2D &point,const QColor &color,int count){
        for(int j=0;j<count;j++){
            auto *s=freeSpark();if(!s)break;
            float angle=bioRand(0.f,2.f*float(pi));float velocity=bioRand(35.f,160.f);
            s->active=true;s->pos=point;
            s->vel=QVector2D(std::cos(angle)*velocity,std::sin(angle)*velocity);
            s->color=color;
            s->life=s->maxLife=(j%3==0 ? bioRand(2.1f,3.5f) : bioRand(.85f,1.6f));
            s->size=(j%4==0)?1.f:bioRand(.8f,1.7f);
            s->drag=.95f;s->gravity=35.f;s->shape=j%3==0?3:2;
            s->angle=bioRand(0.f,6.28f);s->rotation=bioRand(-5.5f,5.5f);
        }
    }
    void explodeRocket(const FireRocket &rocket, int preset=0){
        // ~10x v0.2: dense, mostly 1px pinpoints and only occasional larger glows.
        const bool crackles=preset ? preset==7 || preset==9 : bioRand(0,1)<.25f;
        const int pattern=preset ? (preset==8?5:(preset>=2 && preset<=5?preset:0))
                                 : (bioRand(0,1)<.26f?2+int(rng()%4):0);
        const float density=preset==8?0.f:pattern?.55f:preset==7?.38f:1.f;
        const int baseCount=(rocket.finale?2300:1300)+int(rng()%(rocket.finale?500:400));
        const float scale=std::clamp(std::min(width()/1280.f,height()/720.f),.80f,2.3f);
        const float velocity=340.f*scale*(1.f+.28f*sound.energy);
        for(int i=0;i<int(baseCount*density);i++){
            auto *s=freeSpark();if(!s)break;
            // Volumetric burst: random angles and a strongly center-weighted
            // radial velocity distribution. No hard minimum-power shell.
            float theta=bioRand(0.f,2.f*float(pi));
            float u=bioRand(0.f,1.f);
            float radius=0.f;
            // 16% near-stationary core, 38% inner cloud, 31% middle,
            // and 15% far-reaching outer sparks. Within every layer the
            // radius remains random, not an evenly spaced circular perimeter.
            float selector=bioRand(0.f,1.f);
            if(selector<.035f) radius=.001f+std::pow(u,1.3f)*.11f;
            else if(selector<.31f) radius=.08f+std::sqrt(u)*.48f;
            else if(selector<.83f) radius=.36f+std::sqrt(u)*.56f;
            else radius=.80f+u*.48f;
            // Different silhouettes without losing the dense inner volume.
            if(rocket.style==1)radius*=bioRand(.8f,1.08f); // willow
            if(rocket.style==2)radius*=.90f+.10f*std::abs(std::sin(theta*5.f)); // starburst
            if(rocket.style==3)theta+=.13f*std::sin(i*.12f); // twisting flower
            s->active=true;s->pos=rocket.pos;
            s->vel=QVector2D(std::cos(theta)*velocity*radius,std::sin(theta)*velocity*radius);
            s->color=rocket.color;
            s->life=s->maxLife=bioRand(rocket.finale?2.1f:1.45f,rocket.finale?3.8f:3.0f);
            s->drag=(rocket.style==1)? .991f : .988f;
            s->gravity=(rocket.style==1)?65.f:42.f;
            // Some shells carry persistent irregular white twinkles; no triangles.
            const bool twinkle=!rocket.finale && rocket.style==3 && (i%27==0);
            s->shape=twinkle?3:((i%4==0)?2:0);
            if(twinkle){s->color=QColor("#ffffff");s->life=s->maxLife=bioRand(3.5f,5.3f);}
            s->size=(s->shape==2)?1.f:(rocket.finale?bioRand(2.0f,5.8f):((i%7==0)?bioRand(2.3f,4.5f):bioRand(.65f,1.4f)));
            s->angle=bioRand(0.f,2.f*float(pi));
            s->rotation=(rng()%2?-1.f:1.f)*bioRand(1.5f,5.5f);
        }
        if(pattern) emitPattern(rocket,scale,velocity*(310.f/340.f),pattern);
        if(!crackles)return;
        // Visible secondary crackling AFTER the main explosion has expanded.
        for(int j=0;j<8;j++){
            float angle=bioRand(0.f,2.f*float(pi));
            float offset=bioRand(25.f,90.f)*scale;
            CrackleBurst c;
            c.pos=rocket.pos+QVector2D(std::cos(angle)*offset,std::sin(angle)*offset);
            c.vel=QVector2D(std::cos(angle)*bioRand(75,150),std::sin(angle)*bioRand(75,150));
            static const QColor colors[]={Qt::white,QColor("#ff382e"),QColor("#ffd114"),QColor("#2e7aff"),QColor("#33ff52")};
            c.color=colors[rng()%5];c.delay=bioRand(.30f,1.15f);
            fireCrackles.push_back(c);
        }
    }
    void emitPattern(const FireRocket &rocket,float scale,float speed,int pattern){
        const int count=pattern==5?6+int(rng()%7):66+int(rng()%33);
        const float phase=bioRand(0,2*pi), tilt=bioRand(.12f,.42f)*(rng()%2?1:-1);
        const float flatten=pattern==4?bioRand(.72f,.94f):bioRand(.25f,.47f);
        const float inner=bioRand(.52f,.69f);
        const int petals=4+int(rng()%4);
        for(int i=0;i<count;++i){
            const float a=phase+2*pi*i/count;
            QVector2D direction(std::cos(a),std::sin(a));
            if(pattern==5){
                comets.push_back({rocket.pos,direction*speed*bioRand(.84f,1.15f),rocket.color,fireSeconds,scale});
                continue;
            }
            auto *spark=freeSpark();
            if(!spark)break;
            float x=direction.x(),y=direction.y()*flatten;
            float radius=pattern==4?.72f+.28f*std::cos(petals*a):(pattern==3 && i%2==0?inner:1.f);
            spark->pos=rocket.pos;
            spark->vel=QVector2D(x*std::cos(tilt)-y*std::sin(tilt),x*std::sin(tilt)+y*std::cos(tilt))
                       *speed*radius*bioRand(.985f,1.015f);
            spark->active=true;spark->color=rocket.color;spark->shape=1;
            spark->size=scale*bioRand(5,8);spark->life=spark->maxLife=bioRand(1.9f,2.6f);
            spark->angle=0;spark->rotation=0;spark->drag=.994f;spark->gravity=28*scale;
        }
    }
    void spawnRocket(){
        if(width()<2 || height()<2)return;
        for(auto &r:fwRockets)if(!r.active){
            r.active=true;
            r.pos=QVector2D(bioRand(width()*.14f,width()*.86f),height()+bioRand(8.f,35.f));
            r.start=r.pos;
            // Each launch has its own apex. Choose a target HEIGHT above the
            // bottom of the viewport and derive its initial velocity from v^2=2*g*h.
            // The rocket visibly slows to zero close to the target altitude.
            r.finale=(++fireLaunchCount%9==0); // occasional grand finale
            const bool high=(rng()%100)<42;
            // Finale shells rise almost to the top before decelerating at the apex.
            const float targetY=height()*(r.finale?bioRand(.06f,.19f):bioRand(high?.11f:.35f,high?.33f:.57f));
            const float rise=std::max(120.f,r.pos.y()-targetY);
            r.gravity=bioRand(155.f,250.f);
            const float vy=-std::sqrt(2.f*r.gravity*rise);
            r.vel=QVector2D(bioRand(-38.f,38.f),vy);
            // A few shells hang motionless briefly before the burst.
            r.hoverAtApex=(rng()%100)<28;
            r.hover=r.hoverAtApex?bioRand(.12f,.48f):0.f;
            r.waiting=false;
            r.fuse=std::abs(vy)/r.gravity+1.5f; // failsafe only
            r.color=fireworksColor();r.style=int(rng()%4);
            if(r.finale){r.hoverAtApex=true;r.hover=bioRand(.30f,.60f);}
            return;
        }
    }
    void updateFireworks(float dt){
        if(!fireworksReady)resetFireworks();
        fireSeconds+=dt;fireSpawnTimer-=dt;
        if(fireSpawnTimer<=0.f){spawnRocket();fireSpawnTimer=bioRand(2.8f,4.7f);}
        for(auto &r:fwRockets)if(r.active){
            r.fuse-=dt;
            if(r.waiting){
                r.hover-=dt;
                if(r.hover<=0.f || r.fuse<=0.f){explodeRocket(r);r.active=false;}
                continue;
            }
            const QVector2D previous=r.pos;
            r.pos+=r.vel*dt;
            r.vel+=QVector2D(0.f,r.gravity*dt);
            // A finale uses approximately one third of its former exhaust width:
            // fewer particles per frame and a much narrower lateral scatter.
            for(int t=0;t<(r.finale?5:4);t++){
                const int n=r.finale?5:4;
                QVector2D point=previous+(r.pos-previous)*float(t)/float(n);
                if(r.finale)point+=QVector2D(bioRand(-5.f,5.f),bioRand(-2.3f,2.3f));
                emitTrail(point,r.color);
            }
            // Do not detonate at a fixed time while still rising. Burst at apex.
            if(r.vel.y()>=-12.f || r.fuse<=0.f){
                if(r.hoverAtApex && r.fuse>0.f){
                    r.waiting=true;r.vel=QVector2D(0.f,0.f);
                }else{explodeRocket(r);r.active=false;}
            }
        }
        for(auto &s:fwSparks)if(s.active){
            s.life-=dt;if(s.life<=0.f){s.active=false;continue;}
            s.pos+=s.vel*dt;s.angle+=s.rotation*dt;
            s.vel*=std::pow(s.drag,dt*60.f);
            s.vel+=QVector2D(0.f,s.gravity*dt);
        }
        for(size_t i=0;i<fireCrackles.size();){
            auto &c=fireCrackles[i];c.pos+=c.vel*dt;c.vel*=std::pow(.97f,dt*60.f);
            c.delay-=dt;
            if(c.delay<=0.f){emitCrackle(c.pos,c.color,45+int(rng()%35));
                fireCrackles[i]=fireCrackles.back();fireCrackles.pop_back();
            }else ++i;
        }
    }
    struct FireGpuParticle{float x,y,size,life,r,g,b,shape,angle;};
    void paintFireworks(){
        // Simulation remains on the CPU; all spark rasterization and glow are GPU point sprites.
        if(!fireProgram){
            const auto vertex=read("fireworks.vert");
            const auto fragment=read("fireworks.frag");
            fireProgram=std::make_unique<QOpenGLShaderProgram>();
            if(!fireProgram->addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||
               !fireProgram->addShaderFromSourceCode(QOpenGLShader::Fragment,fragment)||
               !fireProgram->link()){
                error=QString("Fireworks GPU shader: %1").arg(fireProgram->log());
                fireProgram.reset();
                return;
            }
            glGenVertexArrays(1,&fireVao);
            glGenBuffers(1,&fireVbo);
            glBindVertexArray(fireVao);
            glBindBuffer(GL_ARRAY_BUFFER,fireVbo);
            const GLsizei stride=sizeof(FireGpuParticle);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void*>(offsetof(FireGpuParticle,x)));
            glEnableVertexAttribArray(1);glVertexAttribPointer(1,1,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void*>(offsetof(FireGpuParticle,size)));
            glEnableVertexAttribArray(2);glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void*>(offsetof(FireGpuParticle,life)));
            glEnableVertexAttribArray(3);glVertexAttribPointer(3,3,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void*>(offsetof(FireGpuParticle,r)));
            glEnableVertexAttribArray(4);glVertexAttribPointer(4,1,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void*>(offsetof(FireGpuParticle,shape)));
            glEnableVertexAttribArray(5);glVertexAttribPointer(5,1,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void*>(offsetof(FireGpuParticle,angle)));
            glBindVertexArray(0);
        }
        const int w=std::max(1,qRound(width()*devicePixelRatioF()));
        const int h=std::max(1,qRound(height()*devicePixelRatioF()));
        glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());
        glViewport(0,0,w,h);
        glDisable(GL_DEPTH_TEST);
        glClearColor(.015f,.008f,.035f,1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        std::vector<FireGpuParticle> particles;
        particles.reserve(6000);
        const float dpr=float(devicePixelRatioF());
        for(const auto &s:fwSparks)if(s.active){
            float life=std::clamp(s.life/std::max(.0001f,s.maxLife),0.f,1.f);
            float pointSize=s.shape==2?1.5f:std::clamp(s.size*5.0f,2.f,22.f);
            if(s.shape==1)pointSize=std::clamp(s.size*6.f,24.f,84.f);
            if(s.shape==3)pointSize=std::clamp(s.size*7.5f,5.f,19.f);
            particles.push_back({s.pos.x()*dpr,s.pos.y()*dpr,pointSize*dpr,life,
                float(s.color.redF()),float(s.color.greenF()),float(s.color.blueF()),
                float(s.shape),s.angle});
        }
        for(const auto &r:fwRockets)if(r.active)
            particles.push_back({r.pos.x()*dpr,r.pos.y()*dpr,28.f*dpr,1.f,
                float(r.color.redF()),float(r.color.greenF()),float(r.color.blueF()),0.f,0.f});
        constexpr float travel=1.85f, persistence=1.62f;
        std::erase_if(comets,[&](const Comet &c){return fireSeconds-c.start>=travel+persistence;});
        for(const auto &c:comets){
            const float age=fireSeconds-c.start;
            for(int i=0;i<150;++i){
                const float progress=i/149.f, born=progress*travel, elapsed=age-born;
                if(elapsed<0)break;
                if(elapsed>=persistence)continue;
                auto pos=c.origin+c.velocity*((1-std::exp(-.85f*born))/.85f);
                pos.setY(pos.y()+49*c.scale*born*born);
                float size=20+20*progress;
                float light=(.28f+.38f*progress)*std::clamp((persistence-elapsed)/.90f,0.f,1.f)
                            *std::clamp((travel+.10f-born)/.58f,0.f,1.f);
                if(age<travel && elapsed<travel/149.f){
                    const float fade=std::clamp((travel+.03f-age)/.57f,0.f,1.f);
                    size=60+10*fade;light=.95f*fade;
                }
                particles.push_back({pos.x()*dpr,pos.y()*dpr,size*c.scale*dpr,light,
                    float(c.color.redF()),float(c.color.greenF()),float(c.color.blueF()),1.f,0.f});
            }
        }
        glEnable(GL_PROGRAM_POINT_SIZE);
        glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);
        fireProgram->bind();fireProgram->setUniformValue("u_resolution",QVector2D(float(w),float(h)));fireProgram->setUniformValue("u_time",fireSeconds);
        glBindVertexArray(fireVao);glBindBuffer(GL_ARRAY_BUFFER,fireVbo);
        glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(particles.size()*sizeof(FireGpuParticle)),particles.data(),GL_STREAM_DRAW);
        glDrawArrays(GL_POINTS,0,GLsizei(particles.size()));
        glBindVertexArray(0);fireProgram->release();glDisable(GL_BLEND);
    }
    void paintGL() override {
        if (glFailureLatched || !glInitialized)
            return;
        // This is only reached after a valid context has been made current.
        if (!timer.isActive() && isVisible())
            timer.start();
        auto now=clock.elapsed();const double elapsed=std::max(0.,double(now-last)*.001);float dt=std::clamp(float(elapsed),0.f,.1f);last=now;
        energy+=(sound.energy-energy)*(1-std::exp(-dt/.22f));
        float target=.06f+4.8f*energy+1.2f*sound.mid+.6f*sound.treble+2*sound.pulse;
        speed+=(target-speed)*(1-std::exp(-dt/.25f));travel+=speed*dt;
        phase+=dt*(.025f+1.8f*energy+.5f*sound.mid+.35f*sound.treble);
        if(effect==13){
            const int w=std::max(1,qRound(width()*devicePixelRatioF())),h=std::max(1,qRound(height()*devicePixelRatioF()));
            if(!goldenTorus.paint(dt,w,h,defaultFramebufferObject(),sound.pulse)){
                QPainter p(this);p.fillRect(rect(),Qt::black);p.setPen(Qt::white);
                p.drawText(rect(),Qt::AlignCenter|Qt::TextWordWrap,goldenTorus.error());timer.stop();
            }
            return;
        }
        if(effect==12){
            const float fade=std::exp(-std::max(0.f,float(now-soundAt)*.001f-.12f)*6);
            const int w=std::max(1,qRound(width()*devicePixelRatioF())),h=std::max(1,qRound(height()*devicePixelRatioF()));
            if(!attractorPack.paint(elapsed,w,h,defaultFramebufferObject(),sound.energy*fade,sound.mid*fade,sound.treble*fade)){
                QPainter p(this);p.fillRect(rect(),Qt::black);p.setPen(Qt::white);
                p.drawText(rect(),Qt::AlignCenter|Qt::TextWordWrap,attractorPack.gpuError());timer.stop();
            }else if(attractorPack.hudVisible()){QPainter p(this);attractorPack.paintHud(p);}
            return;
        }
        if(effect==3){matrix(dt);return;}
        if(effect==7)updateBiolume(dt);
        if(effect==8){updateFireworks(dt);paintFireworks();return;}
        if(effect==9){auto w=std::max(1,qRound(width()*devicePixelRatioF())),h=std::max(1,qRound(height()*devicePixelRatioF()));circler.paint(dt,w,h);return;}
        if(effect==10 || effect==11){
            auto w=std::max(1,qRound(width()*devicePixelRatioF())),h=std::max(1,qRound(height()*devicePixelRatioF()));
            if(effect==10)fog.paint(dt,w,h,defaultFramebufferObject(),sound.energy,sound.mid,sound.treble);
            else {
                crawler.paint(dt,w,h,defaultFramebufferObject(),sound.energy,sound.mid,sound.treble);
                if(crawler.hudVisible()){
                    QPainter p(this);p.fillRect(QRect(12,12,350,132),QColor(5,5,20,180));
                    p.setPen(QColor("#a6fcff"));QFont font("Monospace",10);font.setStyleHint(QFont::TypeWriter);p.setFont(font);
                    const QStringList lines={
                        QString("CRAWLER  |  %1 balls  |  trail %2").arg(crawler.ballCount()).arg(crawler.trailAlpha()),
                        "H HUD  SPACE pause  C clear  R reset",
                        "UP/DOWN balls  LEFT/RIGHT trail",
                        "B plasma  L bloom  S scanlines  V vignette",
                        "F11 fullscreen  ESC close"};
                    for(int i=0;i<lines.size();++i)p.drawText(24,35+i*22,lines[i]);
                }
            }
            return;
        }
        if(effect>=4 && effect<=6){if(!laser)laser=std::make_unique<LaserScene>(laserVariant(effect));laser->paint(this,dt,sound);return;}
        if(!program)setup();
        if(!program || (effect==2 && !cube)){QPainter p(this);p.fillRect(rect(),QColor("#21132d"));p.setPen(Qt::white);p.drawText(rect(),Qt::AlignCenter,error);return;}
        auto w=std::max(1,qRound(width()*devicePixelRatioF())),h=std::max(1,qRound(height()*devicePixelRatioF()));
        glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glBindVertexArray(vao);
        if(effect==2){
            ensureFbo(w,h);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,w,h);
            cube->bind();cube->setUniformValue("resolution",QVector2D(w,h));cube->setUniformValue("angle",phase*.65f);glDrawArrays(GL_TRIANGLES,0,3);cube->release();
            glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());glViewport(0,0,w,h);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
            program->bind();program->setUniformValue("source",0);program->setUniformValue("resolution",QVector2D(w,h));program->setUniformValue("time",phase);
            program->setUniformValue("strength",.07f+.46f*energy+.26f*sound.mid+.22f*sound.pulse);
            program->setUniformValue("dispersion",.08f+.46f*sound.treble+.24f*sound.pulse);program->setUniformValue("turbulence",.48f+1.2f*sound.treble);
        }else{
            glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());glViewport(0,0,w,h);program->bind();
            if(effect==7){
                program->setUniformValue("u_resolution",QVector2D(w,h));
                program->setUniformValue("u_time",now*.001f);
                program->setUniformValue("u_bass",sound.energy);
                program->setUniformValue("u_treble",sound.treble);
                program->setUniformValue("u_pulse",bioPulse);
                program->setUniformValueArray("u_cells",bioCells.data(),8);
                program->setUniformValueArray("u_flies",bioFlies.data(),48);
                program->setUniformValueArray("u_cellColors",bioCellColor.data(),8);
                program->setUniformValueArray("u_glows",bioGlows.data(),16);
                program->setUniformValueArray("u_fragments",bioFragments.data(),72);
                program->setUniformValueArray("u_burstColors",bioBurstColor.data(),2);
                program->setUniformValueArray("u_sparks",bioSparks.data(),64);
            }
            else if(effect==0){float desired=std::clamp(sound.pulse,0.f,1.f);float tau=desired>kickEnvelope?.020f:.180f;kickEnvelope+=(desired-kickEnvelope)*(1-std::exp(-dt/tau));program->setUniformValue("u_kick",kickEnvelope);program->setUniformValue("u_resolution",QVector2D(w,h));program->setUniformValue("u_time",now*.001f);program->setUniformValue("u_density",1.4f);program->setUniformValue("u_speed",1.f);program->setUniformValue("u_pulse",sound.pulse);program->setUniformValue("u_flash",QVector3D(.7f,.2f,.8f));program->setUniformValue("u_mid",sound.mid);program->setUniformValue("u_treble",sound.treble);}
            else {program->setUniformValue("uResolution",QVector2D(w,h));program->setUniformValue("uTime",phase);program->setUniformValue("uCamera",QVector3D(.18f*std::sin(phase*.23f),.15f*std::cos(phase*.19f),travel));program->setUniformValue("uForward",QVector3D(0,0,1));program->setUniformValue("uRight",QVector3D(std::cos(phase*.08f),std::sin(phase*.08f),0));program->setUniformValue("uUp",QVector3D(-std::sin(phase*.08f),std::cos(phase*.08f),0));program->setUniformValue("uPaletteFrom",1);program->setUniformValue("uPaletteTo",1);program->setUniformValue("uPaletteMix",0.f);program->setUniformValue("uFlash",std::min(.65f,sound.pulse*.65f));}
        }
        glDrawArrays(GL_TRIANGLES,0,3);program->release();
        frames++;fpsSeconds+=dt;if(fpsSeconds>=1){setWindowTitle(QString("μSIK · %1 · %2 FPS · F11 / Esc").arg(names().value(effect)).arg(std::round(frames/fpsSeconds)));frames=0;fpsSeconds=0;}
    }
private:
    std::unique_ptr<QOpenGLShaderProgram> fireProgram;GLuint fireVao=0,fireVbo=0;
    std::array<FireRocket,12> fwRockets{};
    std::array<FireSpark,18000> fwSparks{};
    std::vector<CrackleBurst> fireCrackles;size_t fireParticleCursor=0;
    std::vector<Comet> comets;
    bool fireworksDebug=false;
    int fireLaunchCount=0;bool fireworksReady=false;float fireSpawnTimer=0,fireSeconds=0;
    std::array<QVector4D,8> bioCells{};
    std::array<int,8> bioMergeTarget{};
    std::array<float,8> bioMergeProgress{},bioMergeRadius{},bioMergeHostRadius{};
    std::array<QVector2D,8> bioCellVelocity{};
    std::array<QVector3D,8> bioCellColor{};
    std::array<QVector3D,8> bioPigmentSum{};
    std::array<float,8> bioPigmentWeight{};
    std::array<float,8> bioCellCooldown{};
    std::array<QVector2D,48> bioFlyVelocity{};
    std::array<int,48> bioFlyOwner{};
    std::array<float,48> bioFlyAge{};
    std::array<QVector4D,48> bioFlies{};
    std::array<QVector4D,16> bioGlows{};
    std::array<QVector4D,72> bioFragments{};
    std::array<QVector3D,2> bioBurstColor{};
    std::array<QVector2D,72> bioFragmentVelocity{};
    std::array<float,72> bioFragmentRadius{},bioFragmentDuration{};
    std::array<QVector4D,64> bioSparks{};
    std::array<QVector2D,64> bioSparkVelocity{};
    std::array<float,64> bioSparkDuration{};
    float bioPulse=0.f;
    bool bioReady=false;float bioSeconds=0;
    QTimer timer;QElapsedTimer clock; qint64 last=0;
    bool glInitialized=false;
    bool glFailureLatched=false;
    bool borderless=false;QRect savedGeometry;Qt::WindowFlags savedFlags;
#ifdef Q_OS_WIN
    LONG_PTR nativeStyle=0, nativeExStyle=0;
    WINDOWPLACEMENT nativePlacement{};
#endif
    SoundState sound;int effect=0,color=1;float energy=0,speed=0,travel=0,phase=0,kickEnvelope=0;int frames=0;float fpsSeconds=0;bool partyMode=false;int paletteBeats=16;
    std::unique_ptr<QOpenGLShaderProgram> program,cube;GLuint texture=0,fbo=0,vao=0;int fw=0,fh=0;QString error;
    AttractorPackScene attractorPack;GoldenTorusScene goldenTorus; qint64 soundAt=-100000;
    CirclerScene circler;FogScene fog;CrawlerScene crawler;std::unique_ptr<LaserScene> laser;std::mt19937 rng;std::vector<Stream> streams;std::vector<std::vector<QPixmap>> glyphCache;double pixelRatio=0;
};

