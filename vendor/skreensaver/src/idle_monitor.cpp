#include "idle_monitor.h"
#include "idle-notify-client.h"

#include <QGuiApplication>
#include <QSocketNotifier>
#include <cerrno>
#include <cstring>

IdleMonitor::IdleMonitor(QObject *parent) : QObject(parent) {
    if (!QGuiApplication::platformName().startsWith("wayland"))
        return;
    display_ = wl_display_connect(nullptr);
    if (!display_)
        return;

    registry_ = wl_display_get_registry(display_);
    static const wl_registry_listener registryListener{globalAdded, globalRemoved};
    wl_registry_add_listener(registry_, &registryListener, this);
    connected_ = wl_display_roundtrip(display_) >= 0;
    if (!connected_)
        return;

    socket_ = new QSocketNotifier(wl_display_get_fd(display_), QSocketNotifier::Read, this);
    connect(socket_, &QSocketNotifier::activated, this, [this] {
        if (wl_display_dispatch(display_) < 0) {
            connected_ = false;
            socket_->setEnabled(false);
            emit availabilityChanged();
        }
    });
}

IdleMonitor::~IdleMonitor() {
    if (socket_)
        socket_->setEnabled(false);
    if (notification_)
        ext_idle_notification_v1_destroy(notification_);
    if (notifier_)
        ext_idle_notifier_v1_destroy(notifier_);
    if (seat_)
        wl_seat_destroy(seat_);
    if (registry_)
        wl_registry_destroy(registry_);
    if (display_)
        wl_display_disconnect(display_);
}

bool IdleMonitor::available() const {
    return connected_ && notifier_ && seat_;
}

void IdleMonitor::setTimeout(int milliseconds) {
    timeout_ = milliseconds;
    updateSubscription();
}

void IdleMonitor::updateSubscription() {
    if (notification_) {
        ext_idle_notification_v1_destroy(notification_);
        notification_ = nullptr;
    }
    if (available() && timeout_ > 0) {
        notification_ = ext_idle_notifier_v1_get_idle_notification(notifier_, timeout_, seat_);
        static const ext_idle_notification_v1_listener idleListener{
            [](void *data, ext_idle_notification_v1 *) { emit static_cast<IdleMonitor *>(data)->idled(); },
            [](void *data, ext_idle_notification_v1 *) { emit static_cast<IdleMonitor *>(data)->resumed(); }
        };
        if (notification_)
            ext_idle_notification_v1_add_listener(notification_, &idleListener, this);
    }
    if (connected_ && wl_display_flush(display_) < 0 && errno != EAGAIN) {
        connected_ = false;
        socket_->setEnabled(false);
        emit availabilityChanged();
    }
}

void IdleMonitor::globalAdded(void *data, wl_registry *registry, uint32_t name,
                              const char *interface, uint32_t) {
    auto &self = *static_cast<IdleMonitor *>(data);
    const bool wasAvailable = self.available();
    if (!self.seat_ && std::strcmp(interface, wl_seat_interface.name) == 0) {
        self.seat_ = static_cast<wl_seat *>(wl_registry_bind(registry, name, &wl_seat_interface, 1));
        self.seatName_ = name;
    } else if (!self.notifier_ && std::strcmp(interface, ext_idle_notifier_v1_interface.name) == 0) {
        self.notifier_ = static_cast<ext_idle_notifier_v1 *>(
            wl_registry_bind(registry, name, &ext_idle_notifier_v1_interface, 1));
        self.notifierName_ = name;
    }
    if (!wasAvailable && self.available()) {
        self.updateSubscription();
        emit self.availabilityChanged();
    }
}

void IdleMonitor::globalRemoved(void *data, wl_registry *, uint32_t name) {
    auto &self = *static_cast<IdleMonitor *>(data);
    if (self.seat_ && name == self.seatName_) {
        wl_seat_destroy(self.seat_);
        self.seat_ = nullptr;
    } else if (self.notifier_ && name == self.notifierName_) {
        ext_idle_notifier_v1_destroy(self.notifier_);
        self.notifier_ = nullptr;
    } else {
        return;
    }
    self.updateSubscription();
    emit self.availabilityChanged();
}
