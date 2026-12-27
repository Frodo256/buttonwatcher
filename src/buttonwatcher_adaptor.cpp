/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "buttonwatcher_adaptor.h"
#include "buttonwatcher.h"

ButtonWatcherAdaptor::ButtonWatcherAdaptor(ButtonWatcher *parent)
    : QDBusAbstractAdaptor(parent)
{
}

ButtonWatcher *ButtonWatcherAdaptor::watcher() const
{
    return qobject_cast<ButtonWatcher *>(parent());
}

QString ButtonWatcherAdaptor::Device() const
{
    return watcher() ? watcher()->devicePath() : QString();
}

int ButtonWatcherAdaptor::KeyCode() const
{
    return watcher() ? watcher()->keyCode() : 0;
}
