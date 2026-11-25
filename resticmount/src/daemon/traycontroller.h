// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "traymenumodel.h"

#include <QObject>
#include <QPointer>

class KStatusNotifierItem;
class QMenu;
class QPoint;

namespace resticmount
{

class MountManager;

/**
 * Shows the tray icon while anything is mounted and ShowIcon is set (§5a),
 * and turns TrayMenuModel items into a menu.
 */
class TrayController final : public QObject
{
    Q_OBJECT
public:
    explicit TrayController(MountManager &manager, QObject *parent = nullptr);
    ~TrayController() override;
    TrayController(const TrayController &) = delete;
    TrayController &operator=(const TrayController &) = delete;
    TrayController(TrayController &&) = delete;
    TrayController &operator=(TrayController &&) = delete;

    /// Creates, updates or removes the tray item.
    void update();
    /// The tray item, if shown (for tests).
    [[nodiscard]] KStatusNotifierItem *item() const;
    /// Left-click: open the single mount, or show the menu at @p pos.
    void activate(const QPoint &pos);

Q_SIGNALS:
    void settingsRequested();

private:
    void fillMenu(QMenu *menu, const std::vector<TrayItem> &items);

    MountManager &m_manager;
    QPointer<KStatusNotifierItem> m_item;
};

} // namespace resticmount
