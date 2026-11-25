// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "traycontroller.h"

#include "mountmanager.h"

#include <KLocalizedString>
#include <KStatusNotifierItem>

#include <QMenu>

#include <algorithm>

namespace resticmount
{

TrayController::TrayController(MountManager &manager, QObject *parent)
    : QObject(parent)
    , m_manager(manager)
{
    connect(&m_manager, &MountManager::mountsChanged, this, &TrayController::update);
    update();
}

TrayController::~TrayController()
{
    delete m_item;
}

KStatusNotifierItem *TrayController::item() const
{
    return m_item;
}

void TrayController::update()
{
    const std::vector<MountRecord> &mounts = m_manager.mounts();
    const bool anyMounted = std::ranges::any_of(mounts, [](const MountRecord &r) {
        return r.state == MountState::Mounted;
    });
    const bool show = m_manager.settings().showTrayIcon && anyMounted;
    if (!show) {
        delete m_item;
        return;
    }
    if (!m_item) {
        m_item = new KStatusNotifierItem(QStringLiteral("dolphin-restic-mount"), this);
        m_item->setCategory(KStatusNotifierItem::ApplicationStatus);
        m_item->setStatus(KStatusNotifierItem::Active);
        m_item->setIconByName(QStringLiteral("preferences-system-backup"));
        m_item->setTitle(i18nc("@title", "restic Repositories"));
        m_item->setStandardActionsEnabled(false);
        // Left-click is handled by activate(), not by showing a window.
        m_item->setAssociatedWindow(nullptr);
        connect(m_item, &KStatusNotifierItem::activateRequested, this, [this](bool, const QPoint &pos) {
            activate(pos);
        });
        m_item->setContextMenu(new QMenu);
    }
    QMenu *menu = m_item->contextMenu();
    menu->clear(); // deletes the actions, not the submenus
    for (QMenu *submenu : menu->findChildren<QMenu *>(Qt::FindDirectChildrenOnly)) {
        submenu->deleteLater();
    }
    fillMenu(menu, buildTrayMenu(mounts));
    m_item->setToolTip(QStringLiteral("preferences-system-backup"), i18nc("@title", "restic Repositories"), trayToolTip(mounts, [this](const QString &mp) {
                           return m_manager.idleRemaining(mp);
                       }));
}

void TrayController::activate(const QPoint &pos)
{
    if (const auto mountPoint = singleMount(m_manager.mounts())) {
        m_manager.openMount(*mountPoint);
        return;
    }
    if (m_item) {
        m_item->contextMenu()->popup(pos);
    }
}

void TrayController::fillMenu(QMenu *menu, const std::vector<TrayItem> &items)
{
    for (const TrayItem &item : items) {
        const QString mp = item.mountPoint;
        switch (item.kind) {
        case TrayItem::Kind::Separator:
            menu->addSeparator();
            break;
        case TrayItem::Kind::Submenu:
            fillMenu(menu->addMenu(item.text), item.children);
            break;
        case TrayItem::Kind::Open:
            connect(menu->addAction(QIcon::fromTheme(QStringLiteral("document-open-folder")), item.text), &QAction::triggered, this, [this, mp] {
                m_manager.openMount(mp);
            });
            break;
        case TrayItem::Kind::Unmount:
            connect(menu->addAction(QIcon::fromTheme(QStringLiteral("media-eject")), item.text), &QAction::triggered, this, [this, mp] {
                m_manager.unmount(mp, {}, {});
            });
            break;
        case TrayItem::Kind::KeepMounted:
            connect(menu->addAction(item.text), &QAction::triggered, this, [this, mp] {
                m_manager.keepMounted(mp);
            });
            break;
        case TrayItem::Kind::Pin: {
            QAction *pin = menu->addAction(item.text);
            pin->setCheckable(true);
            pin->setChecked(item.checked);
            connect(pin, &QAction::toggled, this, [this, mp](bool checked) {
                m_manager.setPinned(mp, checked);
            });
            break;
        }
        case TrayItem::Kind::UnmountAll:
            connect(menu->addAction(QIcon::fromTheme(QStringLiteral("media-eject")), item.text), &QAction::triggered, &m_manager, &MountManager::unmountAll);
            break;
        case TrayItem::Kind::Settings:
            connect(menu->addAction(QIcon::fromTheme(QStringLiteral("configure")), item.text), &QAction::triggered, this, &TrayController::settingsRequested);
            break;
        }
    }
}

} // namespace resticmount
