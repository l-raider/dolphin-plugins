// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "resticbinary.h"
#include "widgetmountui.h"

#include <KConfigDialog>

#include <QDateTime>
#include <QSize>

#include <expected>
#include <functional>
#include <memory>
#include <vector>

class KCoreConfigSkeleton;

namespace Ui
{
class MountingPage;
class IdlePage;
class ContextMenuPage;
class TrayPage;
class PasswordsPage;
}

namespace resticmount
{

class PasswordStore;

/// Picks a folder (QFileDialog in the daemon; replaced in tests). Empty: cancelled.
using FolderPicker = std::function<QString(QWidget *parent, const QString &startDir)>;

/// The default FolderPicker: QFileDialog::getExistingDirectory.
[[nodiscard]] QString pickFolderWithDialog(QWidget *parent, const QString &startDir);

/**
 * The settings dialog (§6a), opened from the tray. A convenience over the
 * config file: KConfigDialog binds the kcfg_ widgets of the .ui pages. While
 * a value is invalid (base directory, restic program) OK and Apply are
 * disabled and the problem is shown on the page.
 */
class SettingsDialog final : public KConfigDialog
{
    Q_OBJECT
public:
    /// The KConfigDialog name (one instance at a time).
    static constexpr auto dialogName = "settings";
    /// The size the dialog opens with (larger if its contents need it).
    static constexpr QSize defaultSize{760, 540};

    struct Services {
        PasswordStore &passwords;
        QString runtimeDir;
        /// Finds restic in PATH (for an empty ResticExecutable).
        PathLookup findRestic = findInPath;
        /// Runs `restic version`; only on purpose, never per keystroke.
        VersionRunner runVersion = [](const QString &program) {
            return resticmount::runVersion(program);
        };
        FilePicker pickFile = pickFileWithDialog;
        FolderPicker pickFolder = pickFolderWithDialog;
    };

    SettingsDialog(KCoreConfigSkeleton *config, Services services, QWidget *parent = nullptr);
    ~SettingsDialog() override;
    SettingsDialog(const SettingsDialog &) = delete;
    SettingsDialog &operator=(const SettingsDialog &) = delete;
    SettingsDialog(SettingsDialog &&) = delete;
    SettingsDialog &operator=(SettingsDialog &&) = delete;

    /// When validate() may run `restic version` for a path it hasn't checked.
    enum class VersionCheck {
        /// Not while the restic field is being edited (shown as pending).
        UnlessEditing,
        /// Now (OK, Enter, leaving the field).
        Now,
    };

    /// Whether the current widget values can be saved.
    [[nodiscard]] bool isValid() const;
    /// Re-checks the values; updates the messages and the OK/Apply buttons.
    /// The file checks are cheap and always run; `restic version` runs once
    /// per binary (cached by path, size and modification time).
    void validate(VersionCheck when = VersionCheck::UnlessEditing);
    /// "Forget all remembered passwords" after a confirmation.
    void forgetPasswords();

public Q_SLOTS:
    void accept() override;

private:
    /// A `restic version` result for one binary file.
    struct CheckedBinary {
        QString path;
        QDateTime modified;
        qint64 size = 0;
        std::expected<ResticBinary, BinaryError> result;
    };

    /// The cached result for @p path, if the file hasn't changed since.
    [[nodiscard]] const CheckedBinary *cachedCheck(const QString &path) const;
    /// Stores the result and enables/disables OK and Apply.
    void updateValidity(bool valid);

    Services m_services;
    std::vector<CheckedBinary> m_checked;
    std::unique_ptr<Ui::MountingPage> m_mounting;
    std::unique_ptr<Ui::IdlePage> m_idle;
    std::unique_ptr<Ui::ContextMenuPage> m_contextMenu;
    std::unique_ptr<Ui::TrayPage> m_tray;
    std::unique_ptr<Ui::PasswordsPage> m_passwords;
    bool m_valid = true;
};

} // namespace resticmount
