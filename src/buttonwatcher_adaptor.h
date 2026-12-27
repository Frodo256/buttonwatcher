/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#pragma once

#include <QDBusAbstractAdaptor>
#include <QString>

class ButtonWatcher;

class ButtonWatcherAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.asteroidos.ButtonWatcher")

public:
    explicit ButtonWatcherAdaptor(ButtonWatcher *parent);

public slots:
    QString Device() const;
    int KeyCode() const;

signals:
    void SinglePress();
    void DoublePress();
    void LongPress();
    void Gesture(const QString &name);

private:
    ButtonWatcher *watcher() const;
};
