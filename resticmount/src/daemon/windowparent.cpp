// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowparent.h"

#include <KWindowSystem>

#include <QGuiApplication>
#include <QWidget>
#include <QWindow>

namespace resticmount
{

WindowPlatform currentWindowPlatform()
{
    return windowPlatformFor(QGuiApplication::platformName());
}

void applyParentWindow(QWidget *dialog, const ParentWindow &parent, WindowPlatform platform)
{
    if (!parent.activationToken.isEmpty()) {
        KWindowSystem::setCurrentXdgActivationToken(parent.activationToken);
    }
    if (parent.handle.isEmpty()) {
        return;
    }
    dialog->winId(); // creates the native window, so windowHandle() exists
    QWindow *window = dialog->windowHandle();
    switch (platform) {
    case WindowPlatform::Wayland:
        KWindowSystem::setMainWindow(window, parent.handle);
        return;
    case WindowPlatform::X11: {
        bool ok = false;
        const qulonglong id = parent.handle.toULongLong(&ok);
        if (ok) {
            KWindowSystem::setMainWindow(window, static_cast<WId>(id));
        }
        return;
    }
    case WindowPlatform::Other:
        break;
    }
}

} // namespace resticmount
