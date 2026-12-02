#include <QPixmap>
#include "visual.h"
#include "crawler_scene.h"
#include "golden_torus_scene.h"
#include "idle_monitor.h"
#include "playback_audio.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QCloseEvent>
#include <QDebug>
#include <QKeyEvent>
#include <QOpenGLContext>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QOpenGLWidget>
#include <QPaintEvent>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStyle>
#include <QSurfaceFormat>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace {
constexpr auto service = "fi.musik.Skreensaver";
constexpr auto settingsPath = "/Settings";
constexpr auto lockService = "org.freedesktop.ScreenSaver";
constexpr auto lockPath = "/ScreenSaver";

constexpr int Random = -1;
constexpr int Crawler = 11;

struct Preferences {
    bool enabled = false;
    int seconds = 300;
    int preset = Crawler;
    bool reactToAudio = false;
    int switchSeconds = 60;
    bool rotate = false;

    static Preferences load() {
        QSettings settings;
        return {
            settings.value("enabled", false).toBool(),
            std::clamp(settings.value("timeoutSeconds", 300).toInt(), 5, 3600),
            settings.value("effectIndex", QList<int>{Crawler, 13, Random}.value(settings.value("preset", 0).toInt(), Crawler)).toInt(),
            settings.value("reactToAudio", false).toBool(),
            std::clamp(settings.value("switchSeconds", 60).toInt(), 1, 3600),
            settings.value("rotate", false).toBool()
        };
    }

    bool save() const {
        QSettings settings;
        settings.setValue("enabled", enabled);
        settings.setValue("timeoutSeconds", seconds);
        settings.setValue("effectIndex", preset);
        settings.setValue("switchSeconds", switchSeconds);
        settings.setValue("rotate", rotate);
        settings.setValue("reactToAudio", reactToAudio);
        settings.sync();
        return settings.status() == QSettings::NoError;
    }
};

bool configureAutostart(bool enabled) {
#ifdef Q_OS_WIN
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    if (enabled)
        run.setValue("Skreensaver", QString("\"%1\" --background").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())));
    else
        run.remove("Skreensaver");
    run.sync();
    return run.status() == QSettings::NoError;
#else
    const QDir config(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation));
    const QString path = config.filePath("autostart/fi.musik.Skreensaver.desktop");
    if (!enabled)
        return !QFile::exists(path) || QFile::remove(path);
    if (!config.mkpath("autostart"))
        return false;

    QString executable = QCoreApplication::applicationFilePath();
    executable.replace("\\", "\\\\").replace("\"", "\\\"").replace("$", "\\$").replace("`", "\\`");
    QString exec = "\"" + executable + "\" --background";
    // The desktop entry's string escaping runs before its Exec quoting parser.
    exec.replace("\\", "\\\\").replace("%", "%%").replace("\n", "\\n").replace("\r", "\\r");
    const QByteArray entry = QString("[Desktop Entry]\nType=Application\n"
        "Name=Skreensaver\nOnlyShowIn=KDE;\nTerminal=false\nExec=%1\n").arg(exec).toUtf8();
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(entry) == entry.size() && file.commit();
#endif
}

class SaverWindow : public Visual {
    Q_OBJECT
public:
    SaverWindow(int effect, bool preview) : preview_(preview) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setCursor(Qt::BlankCursor);
        setFocusPolicy(Qt::StrongFocus);
        setEffect(effect);
        elapsed_.start();
    }

    void usePlayback(const PlaybackLevels &levels) {
        const float pulse = .5f + .5f * std::sin(elapsed_.elapsed() * .00145f);
        const bool audible = levels.energy > 0;
        const float bass = audible ? levels.bass : pulse * .35f;
        setSound({audible ? levels.energy : .14f + .12f * pulse,
                  audible ? levels.mid : .12f, audible ? levels.treble : .09f, bass});
        if (audible)
            setWaveform(levels.waveform);
        if (audible)
            setSpectrum(levels.spectrum, PlaybackAudio::sampleRate);
        if (bass > previousBass_ + .05f && elapsed_.elapsed() - lastBeat_ > 180) {
            beat();
            lastBeat_ = elapsed_.elapsed();
        }
        previousBass_ = bass;
    }

signals:
    void dismissed();
    void renderFailed();

protected:
    void renderFailure() override { emit renderFailed(); }
    void keyPressEvent(QKeyEvent *event) override {
        if (!preview_ || event->key() == Qt::Key_Escape)
            emit dismissed();
    }

    void mousePressEvent(QMouseEvent *) override {
        if (!preview_)
            emit dismissed();
    }

    void closeEvent(QCloseEvent *event) override {
        QOpenGLWidget::closeEvent(event);
        if (event->isAccepted())
            emit dismissed();
    }

private:
    bool preview_;
    QElapsedTimer elapsed_;
    qint64 lastBeat_ = -300;
    float previousBass_ = 0;
};
}

class Saver : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "fi.musik.Skreensaver.Settings")

public:
    Saver() : idle_(this), audio_(this), preferences_(Preferences::load()) {
        #ifndef Q_OS_WIN
        auto bus = QDBusConnection::sessionBus();
        bus.connect(lockService, lockPath, lockService, "ActiveChanged", this, SLOT(lockChanged(bool)));
        auto *lockWatcher = new QDBusServiceWatcher(lockService, bus,
            QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(lockWatcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
            stop();
            restartIdleTimer();
        });
        #endif
        connect(&idle_, &IdleMonitor::idled, this, [this] {
            if (windows_.empty() && plasmaUnlocked())
                start(preferences_, false);
        });
        connect(&idle_, &IdleMonitor::resumed, this, [this] {
            if (!preview_)
                stop();
        });
        connect(&idle_, &IdleMonitor::availabilityChanged, this, [this] {
            if (!idle_.available() && !preview_)
                stop();
            updateStatus();
        });
        connect(qApp, &QGuiApplication::screenRemoved, this, [this] { stop(); });
        connect(qApp, &QGuiApplication::screenAdded, this, [this] { stop(); });
        connect(&rotation_, &QTimer::timeout, this, [this] {
            const int count = int(Visual::names().size());
            currentEffect_ = (currentEffect_ + 1 + QRandomGenerator::global()->bounded(count-1)) % count;
            for (auto &window : windows_)
                window->setEffect(currentEffect_);
        });
        connect(&animation_, &QTimer::timeout, this, [this] {
            const PlaybackLevels levels = audio_.levels();
            for (auto &window : windows_)
                window->usePlayback(levels);
        });
        tray_.setIcon(QIcon::fromTheme("preferences-desktop-screensaver",
                                     qApp->style()->standardIcon(QStyle::SP_DesktopIcon)));
        tray_.setToolTip("Skreensaver");
        trayMenu_.addAction("Settings", this, &Saver::Show);
        trayMenu_.addAction("Preview", this, [this] {
            stop();
            start(preferences_, true);
        });
        trayMenu_.addSeparator();
        trayMenu_.addAction("Quit", qApp, &QApplication::quit);
        tray_.setContextMenu(&trayMenu_);
        connect(&tray_, &QSystemTrayIcon::activated, this, [this](auto reason) {
            if (reason == QSystemTrayIcon::Trigger)
                Show();
        });
        tray_.show();
        restartIdleTimer();
    }

public slots:
    Q_SCRIPTABLE void Show() {
        if (!settings_) {
            settingsOwner_ = std::make_unique<QDialog>();
            settings_ = settingsOwner_.get();
            settings_->setWindowTitle("Skreensaver");
            auto *layout = new QVBoxLayout(settings_);
            auto *logo = new QLabel(settings_);
            const QPixmap original(":/assets/skreensaver.png");
            const auto dpr = settings_->devicePixelRatioF();
            auto header = original.scaledToWidth(qRound(640 * dpr),
                                                  Qt::SmoothTransformation);
            header.setDevicePixelRatio(dpr);
            logo->setPixmap(header);
            logo->setAccessibleName("Skreensaver");
            layout->addWidget(logo, 0, Qt::AlignHCenter);
            auto *form = new QFormLayout;
            enabled_ = new QCheckBox("Enable automatic screensaver");
            enabled_->setChecked(preferences_.enabled);
            preset_ = new QComboBox;
            preset_->addItems(Visual::names());
            preset_->addItem("Random");
            preset_->setCurrentIndex(preferences_.preset == Random ? preset_->count()-1 : preferences_.preset);
            delay_ = new QSpinBox;
            delay_->setRange(5, 3600);
            delay_->setSuffix(" s");
            delay_->setValue(preferences_.seconds);
            playback_ = new QCheckBox("React to system audio");
            playback_->setChecked(preferences_.reactToAudio);
            status_ = new QLabel;
            status_->setWordWrap(true);
            form->addRow(enabled_);
            form->addRow("Visualizer", preset_);
            rotate_ = new QCheckBox("Switch visualizers automatically");
            rotate_->setChecked(preferences_.rotate);
            interval_ = new QSpinBox;
            interval_->setRange(1, 3600);
            interval_->setSuffix(" s");
            interval_->setValue(preferences_.switchSeconds);
            form->addRow(rotate_);
            form->addRow("Switch interval", interval_);
            form->addRow("Idle timeout", delay_);
            form->addRow(playback_);
			layout->addLayout(form);
            layout->addWidget(status_);
            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Close);
            auto *apply = buttons->button(QDialogButtonBox::Apply);
            auto *close = buttons->button(QDialogButtonBox::Close);
            apply->setText("Apply");
            close->setText("Close");
            auto *previewButton = buttons->addButton("Preview", QDialogButtonBox::ActionRole);
			auto *about = buttons->addButton("About", QDialogButtonBox::HelpRole);
				connect(about, &QPushButton::clicked, settings_, [this] {
			    QMessageBox dialog(settings_);
			    dialog.setWindowTitle("About Skreensaver");
			    dialog.setTextFormat(Qt::PlainText);
			    dialog.setText("Skreensaver v0.9.9b\n"
                   "Planning: shS\n"
                   "Coding: shS & Astra\n"
                   "Implementation: shS\n"
                   "Compiled in Nov '26	-> Enjoy!");
			    dialog.setStandardButtons(QMessageBox::Ok);
			    dialog.exec();
			});
            layout->addWidget(buttons);
            connect(apply, &QPushButton::clicked, this, &Saver::apply);
            connect(close, &QPushButton::clicked, settings_, &QDialog::close);
            connect(previewButton, &QPushButton::clicked, this, [this] {
                stop();
                start(draft(), true);
            });
            connect(playback_, &QCheckBox::toggled, this, &Saver::updateStatus);
            settings_->setMinimumWidth(410);
        }
        updateStatus();
        settings_->showNormal();
        settings_->raise();
        settings_->activateWindow();
    }

private slots:
    void lockChanged(bool active) {
        if (active)
            stop();
        else
            restartIdleTimer();
    }

private:
    bool plasmaUnlocked() const {
#ifdef Q_OS_WIN
        HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
        if (!desktop)
            return false;
        wchar_t name[256]{};
        const BOOL ok = GetUserObjectInformationW(desktop, UOI_NAME, name, sizeof(name), nullptr);
        CloseDesktop(desktop);
        return ok && QString::fromWCharArray(name).compare("Default", Qt::CaseInsensitive) == 0;
#else
        auto call = QDBusMessage::createMethodCall(lockService, lockPath, lockService, "GetActive");
        QDBusReply<bool> reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 500);
        return reply.isValid() && !reply.value();
#endif
    }

    Preferences draft() const {
        return {enabled_->isChecked(), delay_->value(),
                preset_->currentIndex() == preset_->count()-1 ? Random : preset_->currentIndex(),
                playback_->isChecked(), interval_->value(), rotate_->isChecked()};
    }

    void apply() {
        const auto next = draft();
        if (!configureAutostart(next.enabled)) {
            QMessageBox::warning(settings_, "Skreensaver", "Could not save the autostart settings.");
            return;
        }
        if (!next.save()) {
            configureAutostart(preferences_.enabled);
            QMessageBox::warning(settings_, "Skreensaver", "Could not save your settings.");
            return;
        }
        preferences_ = next;
        stop();
        restartIdleTimer();
        renderProblem_ = false;
        updateStatus();
    }

    void restartIdleTimer() {
        idle_.setTimeout(preferences_.enabled ? preferences_.seconds * 1000 : 0);
    }

    void updateStatus() {
        if (!status_)
            return;
        QStringList notices;
        if (!idle_.available())
            notices << "Automatic activation requires a Plasma Wayland session.";
        if (renderProblem_)
            notices << "Rendering requires an OpenGL 3.3 Core context. See the startup log for details.";
        if (playback_->isChecked() && !PlaybackAudio::available())
            notices << "System audio requires parec. On Arch Linux, install libpulse.";
        status_->setText(notices.join('\n'));
        status_->setVisible(!notices.isEmpty());
    }

    void start(const Preferences &options, bool preview) {
        auto screens = QGuiApplication::screens();
        if (preview) {
            auto *screen = settings_ && settings_->isVisible()
                ? settings_->screen() : QGuiApplication::screenAt(QCursor::pos());
            if (!screen)
                screen = QGuiApplication::primaryScreen();
            if (!screen)
                return;
            screens = {screen};
        }
        if (screens.isEmpty())
            return;
        preview_ = preview;
        renderProblem_ = false;
        const auto preset = options.preset == Random
            ? QRandomGenerator::global()->bounded(int(Visual::names().size())) : options.preset;
        for (auto *screen : screens) {
            auto window = std::make_unique<SaverWindow>(preset, preview);
            auto *source = window.get();
            connect(source, &SaverWindow::dismissed, this, [this] { stop(); }, Qt::QueuedConnection);
            connect(source, &SaverWindow::renderFailed, this, [this] {
                stop();
                renderProblem_ = true;
                updateStatus();
            }, Qt::QueuedConnection);
            window->setScreen(screen);
            window->showFullScreen();
            if (preview)
                window->activateWindow();
            windows_.push_back(std::move(window));
        }
        if (options.reactToAudio && PlaybackAudio::available())
            audio_.start();
        currentEffect_ = preset;
        if (options.rotate)
            rotation_.start(options.switchSeconds * 1000);
        animation_.start(16);
    }

    void stop() {
        rotation_.stop();
        animation_.stop();
        windows_.clear();
        audio_.stop();
        preview_ = false;
    }

    QMenu trayMenu_;
    QSystemTrayIcon tray_;
    IdleMonitor idle_;
    PlaybackAudio audio_;
    Preferences preferences_;
    QTimer animation_, rotation_;
    int currentEffect_ = Crawler;
    QCheckBox *rotate_ = nullptr;
    QSpinBox *interval_ = nullptr;
    bool preview_ = false;
    bool renderProblem_ = false;
    std::vector<std::unique_ptr<SaverWindow>> windows_;
    std::unique_ptr<QDialog> settingsOwner_;
    QDialog *settings_ = nullptr;
    QCheckBox *enabled_ = nullptr;
    QCheckBox *playback_ = nullptr;
    QComboBox *preset_ = nullptr;
    QSpinBox *delay_ = nullptr;
    QLabel *status_ = nullptr;
};

int main(int argc, char **argv) {
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication app(argc, argv);
    app.setOrganizationName("Skreensaver");
    app.setApplicationName("Skreensaver");
    app.setDesktopFileName("skreensaver");
    app.setQuitOnLastWindowClosed(false);
    const bool background = app.arguments().contains("--background");
    #ifndef Q_OS_WIN
    if (background && !QGuiApplication::platformName().startsWith("wayland"))
        return 0;

    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(service)) {
        if (background)
            return 0;
        QDBusInterface instance(service, settingsPath, "fi.musik.Skreensaver.Settings", bus);
        instance.setTimeout(1500);
        const QDBusMessage result = instance.call("Show");
        if (result.type() == QDBusMessage::ReplyMessage)
            return 0;
        qCritical().noquote() << result.errorMessage();
        return 1;
    }
    Saver saver;
    if (!bus.registerObject(settingsPath, &saver, QDBusConnection::ExportScriptableSlots)) {
        qCritical("Could not register the Skreensaver settings object on the session bus.");
        return 1;
    }
    #else
    // A per-session mutex prevents duplicate tray processes and idle monitors.
    HANDLE instanceMutex = CreateMutexW(nullptr, FALSE, L"Local\\Skreensaver.SingleInstance");
    if (!instanceMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (instanceMutex) CloseHandle(instanceMutex);
        return 0;
    }
    Saver saver;
    #endif
    if (!background)
        saver.Show();
    return app.exec();
}

#include "main.moc"
