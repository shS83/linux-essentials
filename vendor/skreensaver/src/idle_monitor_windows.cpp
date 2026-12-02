
#include "idle_monitor.h"

#include <QTimer>
#include <QString>
#include <QDebug>
#include <windows.h>

IdleMonitor::IdleMonitor(QObject *parent)
    : QObject(parent)
{
    timer_ = new QTimer(this);
    timer_->setInterval(250);

    connect(timer_, &QTimer::timeout, this, [this] {
        LASTINPUTINFO info{};
        info.cbSize = sizeof(LASTINPUTINFO);

        if (!GetLastInputInfo(&info))
            return;

        HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
        wchar_t name[256]{};
        const bool unlocked = desktop && GetUserObjectInformationW(desktop, UOI_NAME, name, sizeof(name), nullptr)
            && QString::fromWCharArray(name).compare("Default", Qt::CaseInsensitive) == 0;
        if (desktop) CloseDesktop(desktop);
        if (!unlocked) {
            if (isIdle_) { isIdle_ = false; emit resumed(); }
            return;
        }
        const DWORD elapsed = GetTickCount() - info.dwTime;
        const bool idle = timeout_ > 0 &&
                          elapsed >= static_cast<DWORD>(timeout_);

        if (idle && !isIdle_) {
            isIdle_ = true;
            qInfo() << "Windows idle timeout reached:" << elapsed << "ms";
            emit idled();
        } else if (!idle && isIdle_) {
            isIdle_ = false;
            emit resumed();
        }
    });

    timer_->start();
}

IdleMonitor::~IdleMonitor() = default;

bool IdleMonitor::available() const
{
    return true;
}

void IdleMonitor::setTimeout(int milliseconds)
{
    timeout_ = milliseconds;
    isIdle_ = false;
}
