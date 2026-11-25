// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "widgetmountui.h"

#include "messages.h"
#include "windowparent.h"

#include <KLocalizedString>
#include <KPasswordDialog>

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <memory>
#include <utility>

namespace resticmount
{

QString pickFileWithDialog(QWidget *parent, const QString &startDir)
{
    return QFileDialog::getOpenFileName(parent, i18nc("@title:window", "Choose the restic Program"), startDir);
}

ResticBinaryDialog::ResticBinaryDialog(const BinaryError &error, MountUi::BinaryChecker checker, QString configPath, FilePicker picker, QWidget *parent)
    : QDialog(parent)
    , m_checker(std::move(checker))
    , m_configPath(std::move(configPath))
    , m_picker(std::move(picker))
    , m_explanation(new QLabel(this))
    , m_fix(new QLabel(messages::binaryErrorFix(m_configPath), this))
{
    auto *layout = new QVBoxLayout(this);
    m_explanation->setObjectName(QStringLiteral("explanation"));
    m_explanation->setWordWrap(true);
    m_explanation->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_explanation);
    m_fix->setObjectName(QStringLiteral("fix"));
    m_fix->setWordWrap(true);
    m_fix->setTextFormat(Qt::PlainText);
    m_fix->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_fix);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    QPushButton *browseButton = buttons->addButton(i18nc("@action:button", "Browse…"), QDialogButtonBox::ActionRole);
    browseButton->setObjectName(QStringLiteral("browse"));
    connect(browseButton, &QPushButton::clicked, this, &ResticBinaryDialog::browse);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    showError(error);
}

void ResticBinaryDialog::showError(const BinaryError &error)
{
    setWindowTitle(messages::binaryErrorTitle(error.problem));
    m_explanation->setText(messages::binaryErrorExplanation(error));
    m_lastPath = error.path;
}

void ResticBinaryDialog::browse()
{
    const QString start = m_lastPath.isEmpty() ? QStringLiteral("/usr/bin") : QFileInfo(m_lastPath).absolutePath();
    const QString path = m_picker(this, start);
    if (path.isEmpty()) {
        return;
    }
    const auto result = m_checker(path);
    if (!result) {
        showError(result.error());
        return;
    }
    Q_EMIT chosen(*result);
    accept();
}

WidgetMountUi::WidgetMountUi(QString configPath, FilePicker picker)
    : m_configPath(std::move(configPath))
    , m_picker(std::move(picker))
{
}

void WidgetMountUi::askPassword(const PasswordRequest &request, PasswordCallback callback)
{
    const KPasswordDialog::KPasswordDialogFlags flags = request.offerRemember ? KPasswordDialog::ShowKeepPassword : KPasswordDialog::NoFlags;
    auto *dialog = new KPasswordDialog(nullptr, flags);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18nc("@title:window", "Mount restic Repository"));
    dialog->setPrompt(messages::passwordPrompt(request.repository));
    if (!request.message.isEmpty()) {
        dialog->showErrorMessage(request.message, KPasswordDialog::PasswordError);
    }
    // Shared, so whichever of accepted/rejected comes first answers once.
    auto shared = std::make_shared<PasswordCallback>(std::move(callback));
    QObject::connect(dialog, &KPasswordDialog::gotPassword, dialog, [shared](const QString &password, bool keep) {
        if (*shared) {
            std::exchange(*shared, {})(password, keep);
        }
    });
    QObject::connect(dialog, &QDialog::rejected, dialog, [shared] {
        if (*shared) {
            std::exchange(*shared, {})(std::nullopt, false);
        }
    });
    applyParentWindow(dialog, request.parent);
    dialog->open();
}

void WidgetMountUi::resticBinaryError(const BinaryError &error, BinaryChecker checker, const ParentWindow &parent, BinaryCallback callback)
{
    auto *dialog = new ResticBinaryDialog(error, std::move(checker), m_configPath, m_picker);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto shared = std::make_shared<BinaryCallback>(std::move(callback));
    QObject::connect(dialog, &ResticBinaryDialog::chosen, dialog, [shared](const ResticBinary &binary) {
        if (*shared) {
            std::exchange(*shared, {})(binary);
        }
    });
    QObject::connect(dialog, &QDialog::rejected, dialog, [shared] {
        if (*shared) {
            std::exchange(*shared, {})(std::nullopt);
        }
    });
    applyParentWindow(dialog, parent);
    dialog->open();
}

void WidgetMountUi::confirmBusyUnmount(const QString &mountPoint, const std::vector<ProcessUse> &users, const ParentWindow &parent, BusyCallback callback)
{
    auto *box = new QMessageBox(QMessageBox::Warning, i18nc("@title:window", "Repository in Use"), messages::busyUnmountText(mountPoint, users));
    box->setAttribute(Qt::WA_DeleteOnClose);
    QPushButton *anyway = box->addButton(i18nc("@action:button", "Unmount Anyway"), QMessageBox::DestructiveRole);
    anyway->setObjectName(QStringLiteral("unmountAnyway"));
    box->addButton(QMessageBox::Cancel);
    QObject::connect(box, &QMessageBox::finished, box, [box, anyway, callback = std::move(callback)] {
        callback(box->clickedButton() == anyway);
    });
    applyParentWindow(box, parent);
    box->open();
}

} // namespace resticmount
