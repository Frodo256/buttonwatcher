/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "buttonwatcher.h"
#include "buttonwatcher_adaptor.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDebug>
#include <QSocketNotifier>
#include <QStringList>

#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <unistd.h>

namespace {

const char *kService = "org.asteroidos.ButtonWatcher";
const char *kPath = "/org/asteroidos/ButtonWatcher";

volatile sig_atomic_t signalWriteFd = -1;

void signalHandler(int)
{
    if (signalWriteFd >= 0) {
        const char byte = 0;
        // Non-blocking pipe: never stall inside the signal handler.
        ssize_t result = ::write(signalWriteFd, &byte, 1);
        Q_UNUSED(result)
    }
}

bool installSignalHandler(QCoreApplication &app, int pipeFds[2])
{
    if (pipe(pipeFds) != 0)
        return false;

    ::fcntl(pipeFds[0], F_SETFL, O_NONBLOCK | O_CLOEXEC);
    ::fcntl(pipeFds[1], F_SETFL, O_NONBLOCK | O_CLOEXEC);
    signalWriteFd = pipeFds[1];
    struct sigaction action {};
    action.sa_handler = &signalHandler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);

    auto *notifier = new QSocketNotifier(pipeFds[0], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [&app, notifier]() {
        notifier->setEnabled(false);
        app.quit();
    });
    return true;
}

const char *kUsage =
    "Usage: buttonwatcher [--device /dev/input/event2] [--keycode 139]\n"
    "                     [--long-press-ms 700] [--double-press-ms 350]\n";

bool parseInt(const QString &text, int &value, int minimum)
{
    bool ok = false;
    const int parsed = text.toInt(&ok);
    if (!ok || parsed < minimum)
        return false;
    value = parsed;
    return true;
}

bool parseArgs(const QStringList &args, QString &device, int &keyCode,
               int &longPressMs, int &doublePressMs)
{
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg == QStringLiteral("--device") && i + 1 < args.size()) {
            device = args.at(++i);
        } else if (arg == QStringLiteral("--keycode") && i + 1 < args.size()) {
            if (!parseInt(args.at(++i), keyCode, 0) || keyCode > KEY_MAX)
                return false;
        } else if (arg == QStringLiteral("--long-press-ms") && i + 1 < args.size()) {
            if (!parseInt(args.at(++i), longPressMs, 1))
                return false;
        } else if (arg == QStringLiteral("--double-press-ms") && i + 1 < args.size()) {
            if (!parseInt(args.at(++i), doublePressMs, 1))
                return false;
        } else {
            std::fputs(kUsage, stderr);
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("buttonwatcher"));

    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--help")) || args.contains(QStringLiteral("-h"))) {
        std::fputs(kUsage, stdout);
        return 0;
    }

    QString device = QStringLiteral("/dev/input/event2");
    int keyCode = ButtonWatcher::kDefaultKeyCode;
    int longPressMs = ButtonWatcher::kDefaultLongPressMs;
    int doublePressMs = ButtonWatcher::kDefaultDoublePressMs;
    if (!parseArgs(args, device, keyCode, longPressMs, doublePressMs))
        return 2;

    int pipeFds[2] = { -1, -1 };
    if (!installSignalHandler(app, pipeFds)) {
        qCritical() << "buttonwatcher: unable to install signal handler";
        return 1;
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        qCritical() << "buttonwatcher: no system bus";
        return 1;
    }

    ButtonWatcher watcher(device, keyCode, longPressMs, doublePressMs);
    if (!watcher.open())
        return 1;

    auto *adaptor = new ButtonWatcherAdaptor(&watcher);
    QObject::connect(&watcher, &ButtonWatcher::singlePress,
                     adaptor, &ButtonWatcherAdaptor::SinglePress);
    QObject::connect(&watcher, &ButtonWatcher::doublePress,
                     adaptor, &ButtonWatcherAdaptor::DoublePress);
    QObject::connect(&watcher, &ButtonWatcher::longPress,
                     adaptor, &ButtonWatcherAdaptor::LongPress);
    QObject::connect(&watcher, &ButtonWatcher::gesture,
                     adaptor, &ButtonWatcherAdaptor::Gesture);

    if (!bus.registerService(QString::fromLatin1(kService))) {
        qCritical() << "buttonwatcher: unable to register" << kService
                    << bus.lastError().message();
        return 1;
    }

    if (!bus.registerObject(QString::fromLatin1(kPath), &watcher,
                            QDBusConnection::ExportAdaptors)) {
        qCritical() << "buttonwatcher: unable to register object" << kPath
                    << bus.lastError().message();
        return 1;
    }

    qInfo() << "buttonwatcher: ready on" << kService << kPath
            << "reading" << watcher.devicePath() << "keycode" << watcher.keyCode();
    return app.exec();
}
