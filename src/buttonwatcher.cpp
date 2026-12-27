/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "buttonwatcher.h"

#include <QDebug>
#include <QDir>
#include <QLoggingCategory>
#include <QSocketNotifier>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(buttonWatcherGesture, "buttonwatcher.gesture", QtInfoMsg)

ButtonWatcher::ButtonWatcher(QString devicePath, int keyCode,
                             int longPressMs, int doublePressMs,
                             QObject *parent)
    : QObject(parent)
    , m_devicePath(std::move(devicePath))
    , m_keyCode(keyCode)
    , m_longPressMs(longPressMs)
    , m_doublePressMs(doublePressMs)
{
    m_longPressTimer.setSingleShot(true);
    m_longPressTimer.setTimerType(Qt::CoarseTimer);
    m_singlePressTimer.setSingleShot(true);
    m_singlePressTimer.setTimerType(Qt::CoarseTimer);
    m_reconnectTimer.setSingleShot(true);
    m_reconnectTimer.setTimerType(Qt::CoarseTimer);

    connect(&m_longPressTimer, &QTimer::timeout,
            this, &ButtonWatcher::handleLongPressTimeout);
    connect(&m_singlePressTimer, &QTimer::timeout,
            this, &ButtonWatcher::handleSinglePressTimeout);
    connect(&m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (open())
            m_reconnectDelayMs = kInitialReconnectDelayMs;
        else
            scheduleReconnect();
    });
}

ButtonWatcher::~ButtonWatcher()
{
    m_longPressTimer.stop();
    m_singlePressTimer.stop();
    m_reconnectTimer.stop();
    if (m_notifier) {
        m_notifier->setEnabled(false);
        delete m_notifier;
        m_notifier = nullptr;
    }
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

bool ButtonWatcher::hasKeyBit(int fd) const
{
    if (m_keyCode < 0 || m_keyCode > KEY_MAX)
        return false;

    unsigned char bits[(KEY_MAX + 7) / 8] = {};
    if (::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0)
        return false;
    return (bits[m_keyCode / 8] & (1u << (m_keyCode % 8))) != 0;
}

bool ButtonWatcher::openDevice(const QString &path)
{
    const int fd = ::open(path.toUtf8().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        qWarning() << "buttonwatcher: cannot open" << path << strerror(errno);
        return false;
    }

    if (!hasKeyBit(fd)) {
        qWarning() << "buttonwatcher:" << path
                   << "does not report keycode" << m_keyCode;
        ::close(fd);
        return false;
    }

    m_fd = fd;
    m_devicePath = path;
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &ButtonWatcher::handleInput);
    return true;
}

QString ButtonWatcher::discoverDevice() const
{
    const QDir dir(QStringLiteral("/dev/input"));
    const QStringList entries = dir.entryList({ QStringLiteral("event*") }, QDir::Files, QDir::Name);
    for (const QString &entry : entries) {
        const QString path = dir.absoluteFilePath(entry);
        const int fd = ::open(path.toUtf8().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        const bool matches = hasKeyBit(fd);
        ::close(fd);
        if (matches)
            return path;
    }
    return QString();
}

void ButtonWatcher::resetGestureState()
{
    m_pressed = false;
    m_longPressFired = false;
    m_pendingSingle = false;
    m_doubleCandidate = false;
}

void ButtonWatcher::detachDevice()
{
    // Disabling unregisters the fd from the event dispatcher immediately;
    // deleteLater() avoids destroying the notifier inside its own callback.
    if (m_notifier) {
        m_notifier->setEnabled(false);
        m_notifier->deleteLater();
        m_notifier = nullptr;
    }
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

bool ButtonWatcher::open()
{
    m_longPressTimer.stop();
    m_singlePressTimer.stop();
    m_reconnectTimer.stop();
    resetGestureState();
    detachDevice();

    if (openDevice(m_devicePath)) {
        m_reconnectDelayMs = kInitialReconnectDelayMs;
        return true;
    }

    const QString discovered = discoverDevice();
    if (!discovered.isEmpty()) {
        qInfo() << "buttonwatcher: falling back to" << discovered;
        if (openDevice(discovered)) {
            m_reconnectDelayMs = kInitialReconnectDelayMs;
            return true;
        }
    }

    qWarning() << "buttonwatcher: no evdev device reports keycode" << m_keyCode;
    return false;
}

void ButtonWatcher::scheduleReconnect()
{
    resetGestureState();
    m_longPressTimer.stop();
    m_singlePressTimer.stop();
    detachDevice();
    m_reconnectDelayMs = std::min(m_reconnectDelayMs * 2, kMaxReconnectDelayMs);
    m_reconnectTimer.start(m_reconnectDelayMs);
}

void ButtonWatcher::handleInput()
{
    struct input_event ev {};
    int processed = 0;
    for (;;) {
        const ssize_t bytes = ::read(m_fd, &ev, sizeof(ev));
        if (bytes == static_cast<ssize_t>(sizeof(ev))) {
            if (ev.type == EV_KEY && static_cast<int>(ev.code) == m_keyCode)
                handleKeyEvent(static_cast<int>(ev.value));
            // Yield regularly so D-Bus messages and timers are not starved.
            if (++processed >= kMaxEventsPerCallback)
                return;
            continue;
        }
        if (bytes < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            return;

        if (bytes >= 0)
            qWarning() << "buttonwatcher: device disconnected" << m_devicePath;
        else
            qWarning() << "buttonwatcher: read error on" << m_devicePath << strerror(errno);
        scheduleReconnect();
        return;
    }
}

void ButtonWatcher::handleKeyEvent(int value)
{
    // value 2 is kernel auto-repeat while a key is held down.
    if (value == 2)
        return;

    const auto doubleWindow = std::chrono::milliseconds(m_doublePressMs);

    if (value == 1) {
        if (m_pressed)
            return;
        m_pressed = true;
        m_longPressFired = false;
        m_pressStartTime = Clock::now();

        if (m_pendingSingle && (m_pressStartTime - m_lastReleaseTime) <= doubleWindow) {
            m_doubleCandidate = true;
            m_singlePressTimer.stop();
        } else {
            m_pendingSingle = false;
            m_doubleCandidate = false;
            m_singlePressTimer.stop();
        }
        m_longPressTimer.start(m_longPressMs);
        return;
    }

    if (value != 0 || !m_pressed)
        return;

    m_pressed = false;
    m_longPressTimer.stop();

    if (m_longPressFired) {
        m_pendingSingle = false;
        m_doubleCandidate = false;
        return;
    }

    if (m_doubleCandidate) {
        m_doubleCandidate = false;
        m_pendingSingle = false;
        m_singlePressTimer.stop();
        emit doublePress();
        emitGesture(QStringLiteral("doublepress"));
        return;
    }

    m_pendingSingle = true;
    m_lastReleaseTime = Clock::now();
    m_singlePressTimer.start(m_doublePressMs);
}

void ButtonWatcher::handleLongPressTimeout()
{
    if (!m_pressed || m_longPressFired)
        return;

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - m_pressStartTime).count();
    if (elapsed < m_longPressMs) {
        // Coarse timers may fire slightly early; wait out the remainder.
        m_longPressTimer.start(m_longPressMs - static_cast<int>(elapsed));
        return;
    }

    m_longPressFired = true;
    m_pendingSingle = false;
    m_doubleCandidate = false;
    m_singlePressTimer.stop();
    emit longPress();
    emitGesture(QStringLiteral("longpress"));
}

void ButtonWatcher::handleSinglePressTimeout()
{
    if (!m_pendingSingle || m_pressed)
        return;

    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - m_lastReleaseTime).count();
    if (elapsed < m_doublePressMs) {
        m_singlePressTimer.start(m_doublePressMs - static_cast<int>(elapsed));
        return;
    }

    m_pendingSingle = false;
    emit singlePress();
    emitGesture(QStringLiteral("singlepress"));
}

void ButtonWatcher::emitGesture(const QString &name)
{
    // Disabled by default to avoid journal writes on every button press;
    // enable with QT_LOGGING_RULES=buttonwatcher.gesture.debug=true
    qCDebug(buttonWatcherGesture) << "gesture:" << name;
    emit gesture(name);
}
