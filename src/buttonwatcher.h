/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>

class QSocketNotifier;

class ButtonWatcher : public QObject
{
    Q_OBJECT

public:
    // On catfish (TicWatch Pro) the lower button is "multi_function_key"
    // (GPIO 98) exposed as KEY_MENU / keycode 139.
    static constexpr int kDefaultKeyCode = 139;
    static constexpr int kDefaultLongPressMs = 700;
    static constexpr int kDefaultDoublePressMs = 350;

    explicit ButtonWatcher(QString devicePath = QStringLiteral("/dev/input/event2"),
                           int keyCode = kDefaultKeyCode,
                           int longPressMs = kDefaultLongPressMs,
                           int doublePressMs = kDefaultDoublePressMs,
                           QObject *parent = nullptr);
    ~ButtonWatcher() override;

    QString devicePath() const { return m_devicePath; }
    int keyCode() const { return m_keyCode; }

    bool open();

signals:
    void singlePress();
    void doublePress();
    void longPress();
    void gesture(const QString &name);

private slots:
    void handleInput();

private:
    void handleKeyEvent(int value);
    void handleLongPressTimeout();
    void handleSinglePressTimeout();
    void resetGestureState();
    void detachDevice();
    void scheduleReconnect();
    void emitGesture(const QString &name);
    bool hasKeyBit(int fd) const;
    bool openDevice(const QString &path);
    QString discoverDevice() const;

    using Clock = std::chrono::steady_clock;

    static constexpr int kInitialReconnectDelayMs = 500;
    static constexpr int kMaxReconnectDelayMs = 8000;
    static constexpr int kMaxEventsPerCallback = 64;

    QString m_devicePath;
    int m_keyCode;
    int m_longPressMs;
    int m_doublePressMs;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;

    // Coarse timers let the kernel batch timer wakeups; timeout handlers
    // verify elapsed monotonic time so early firing is harmless.
    QTimer m_longPressTimer;
    QTimer m_singlePressTimer;
    QTimer m_reconnectTimer;
    int m_reconnectDelayMs = kInitialReconnectDelayMs;

    bool m_pressed = false;
    bool m_longPressFired = false;
    bool m_pendingSingle = false;
    bool m_doubleCandidate = false;
    Clock::time_point m_pressStartTime;
    Clock::time_point m_lastReleaseTime;
};
