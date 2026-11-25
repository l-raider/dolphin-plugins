// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "services.h"

#include <QDialog>

#include <functional>

class QLabel;

namespace resticmount
{

/// Picks a file (QFileDialog in the daemon; replaced in tests). Empty: cancelled.
using FilePicker = std::function<QString(QWidget *parent, const QString &startDir)>;

/// The default FilePicker: QFileDialog::getOpenFileName.
[[nodiscard]] QString pickFileWithDialog(QWidget *parent, const QString &startDir);

/**
 * §6b: explains why restic can't be used and how to fix it in the config
 * file, with Browse… (checks the chosen file, continues on success, shows the
 * new error otherwise) and Cancel.
 */
class ResticBinaryDialog final : public QDialog
{
    Q_OBJECT
public:
    ResticBinaryDialog(const BinaryError &error, MountUi::BinaryChecker checker, QString configPath, FilePicker picker, QWidget *parent = nullptr);

    /// Shows @p error (title, explanation).
    void showError(const BinaryError &error);
    /// Browse…: pick, check, accept or show the new error.
    void browse();

Q_SIGNALS:
    void chosen(const resticmount::ResticBinary &binary);

private:
    MountUi::BinaryChecker m_checker;
    QString m_configPath;
    FilePicker m_picker;
    QLabel *m_explanation = nullptr;
    QLabel *m_fix = nullptr;
    QString m_lastPath;
};

/// The real dialogs: KPasswordDialog, ResticBinaryDialog, a busy question.
class WidgetMountUi final : public MountUi
{
public:
    /// @p configPath is shown in the §6b dialog.
    explicit WidgetMountUi(QString configPath, FilePicker picker = pickFileWithDialog);

    void askPassword(const PasswordRequest &request, PasswordCallback callback) override;
    void resticBinaryError(const BinaryError &error, BinaryChecker checker, const ParentWindow &parent, BinaryCallback callback) override;
    void confirmBusyUnmount(const QString &mountPoint, const std::vector<ProcessUse> &users, const ParentWindow &parent, BusyCallback callback) override;

private:
    QString m_configPath;
    FilePicker m_picker;
};

} // namespace resticmount
