// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settingsdialog.h"

#include "messages.h"
#include "mountpoint.h"
#include "passwordstore.h"
#include "settings.h"
#include "version.h"

#include "ui_contextmenupage.h"
#include "ui_idlepage.h"
#include "ui_mountingpage.h"
#include "ui_passwordspage.h"
#include "ui_traypage.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>
#include <utility>

namespace resticmount
{
namespace
{
QString baseDirectoryProblemText(BaseDirectoryProblem problem)
{
    switch (problem) {
    case BaseDirectoryProblem::NoRuntimeDirectory:
        return i18nc("@info", "$XDG_RUNTIME_DIR is not set: choose a mount folder.");
    case BaseDirectoryProblem::NotAbsolute:
        return i18nc("@info", "The mount folder must be an absolute path.");
    case BaseDirectoryProblem::NotADirectory:
        return i18nc("@info", "The mount folder is not a folder.");
    case BaseDirectoryProblem::NotWritable:
        break;
    }
    return i18nc("@info", "The mount folder can't be written.");
}
} // namespace

QString pickFolderWithDialog(QWidget *parent, const QString &startDir)
{
    return QFileDialog::getExistingDirectory(parent, i18nc("@title:window", "Choose the Mount Folder"), startDir);
}

SettingsDialog::SettingsDialog(KCoreConfigSkeleton *config, Services services, QWidget *parent)
    : KConfigDialog(parent, QString::fromLatin1(dialogName), config)
    , m_services(std::move(services))
    , m_mounting(std::make_unique<Ui::MountingPage>())
    , m_idle(std::make_unique<Ui::IdlePage>())
    , m_contextMenu(std::make_unique<Ui::ContextMenuPage>())
    , m_tray(std::make_unique<Ui::TrayPage>())
    , m_passwords(std::make_unique<Ui::PasswordsPage>())
{
    setWindowTitle(i18nc("@title:window %1 version", "restic Mount Settings %1", QString::fromLatin1(versionString)));
    setFaceType(KPageDialog::List);

    auto *mounting = new QWidget(this);
    m_mounting->setupUi(mounting);
    m_mounting->kcfg_BaseDirectory->setPlaceholderText(runtimeDirectory(m_services.runtimeDir));
    m_mounting->kcfg_ResticExecutable->setPlaceholderText(i18nc("@info:placeholder", "Look up restic in PATH"));
    addPage(mounting, i18nc("@title:tab", "Mounting"), QStringLiteral("drive-harddisk"));

    auto *idle = new QWidget(this);
    m_idle->setupUi(idle);
    m_idle->kcfg_TimeoutMinutes->setMaximum(maxIdleTimeoutMinutes);
    m_idle->kcfg_CheckIntervalSeconds->setRange(minCheckIntervalSeconds, maxCheckIntervalSeconds);
    addPage(idle, i18nc("@title:tab", "Idle Unmount"), QStringLiteral("chronometer"));

    auto *contextMenu = new QWidget(this);
    m_contextMenu->setupUi(contextMenu);
    addPage(contextMenu, i18nc("@title:tab", "Context Menu"), QStringLiteral("system-file-manager"));

    auto *tray = new QWidget(this);
    m_tray->setupUi(tray);
    addPage(tray, i18nc("@title:tab", "System Tray"), QStringLiteral("preferences-desktop-notification"));

    auto *passwords = new QWidget(this);
    m_passwords->setupUi(passwords);
    addPage(passwords, i18nc("@title:tab", "Passwords"), QStringLiteral("kwalletmanager"));

    // There is no handbook: no Help button. (Only remove it: replacing the
    // standard buttons would cut KConfigDialog's connections to the others.)
    if (QPushButton *help = buttonBox()->button(QDialogButtonBox::Help)) {
        buttonBox()->removeButton(help);
        delete help;
    }
    // Big enough that no page needs scroll bars and labels don't wrap early.
    resize(sizeHint().expandedTo(defaultSize));

    connect(m_mounting->browseBase, &QPushButton::clicked, this, [this] {
        const QString current = m_mounting->kcfg_BaseDirectory->text();
        const QString dir = m_services.pickFolder(this, current.isEmpty() ? runtimeDirectory(m_services.runtimeDir) : current);
        if (!dir.isEmpty()) {
            m_mounting->kcfg_BaseDirectory->setText(dir);
        }
    });
    connect(m_mounting->browseRestic, &QPushButton::clicked, this, [this] {
        const QString current = m_mounting->kcfg_ResticExecutable->text();
        const QString file = m_services.pickFile(this, current.isEmpty() ? QStringLiteral("/usr/bin") : QFileInfo(current).absolutePath());
        if (!file.isEmpty()) {
            m_mounting->kcfg_ResticExecutable->setText(file);
        }
    });
    connect(m_passwords->forgetPasswords, &QPushButton::clicked, this, &SettingsDialog::forgetPasswords);
    // After KConfigDialog's own handler (which re-enables Apply on changes).
    connect(this, &KConfigDialog::widgetModified, this, [this] {
        validate();
    });
    // Leaving the field (also by clicking OK/Apply, which takes the focus
    // first) or pressing Enter: now run the typed restic.
    connect(m_mounting->kcfg_ResticExecutable, &QLineEdit::editingFinished, this, [this] {
        validate(VersionCheck::Now);
    });
    validate();
}

SettingsDialog::~SettingsDialog() = default;

bool SettingsDialog::isValid() const
{
    return m_valid;
}

void SettingsDialog::validate(VersionCheck when)
{
    bool valid = true;

    const auto base = checkBaseDirectory(m_mounting->kcfg_BaseDirectory->text(), m_services.runtimeDir);
    if (base) {
        m_mounting->baseError->clear();
    } else {
        m_mounting->baseError->setText(baseDirectoryProblemText(base.error()));
        valid = false;
    }

    QLineEdit *resticEdit = m_mounting->kcfg_ResticExecutable;
    const QString configured = resticEdit->text();
    std::expected<ResticBinary, BinaryError> binary = std::unexpected(BinaryError{});
    if (auto resolved = resolveResticBinary(configured, m_services.findRestic); !resolved) {
        binary = std::unexpected(resolved.error());
    } else if (const CheckedBinary *cached = cachedCheck(*resolved)) {
        binary = cached->result;
    } else if (when == VersionCheck::UnlessEditing && resticEdit->hasFocus()) {
        // Being typed: don't run whatever program the half-typed path names.
        // The file checks passed; editingFinished (or OK) runs restic.
        m_mounting->resticStatus->setText(i18nc("@info", "restic is checked when you leave the field or press Enter."));
        updateValidity(valid);
        return;
    } else {
        const QFileInfo info(*resolved);
        binary = checkResticBinary(*resolved, m_services.findRestic, m_services.runVersion);
        std::erase_if(m_checked, [&resolved](const CheckedBinary &c) {
            return c.path == *resolved;
        });
        m_checked.push_back({.path = *resolved, .modified = info.lastModified(), .size = info.size(), .result = binary});
    }
    if (binary) {
        m_mounting->resticStatus->setText(i18nc("@info %1 version, %2 path",
                                                "restic %1 (%2)",
                                                QStringLiteral("%1.%2.%3").arg(binary->version.major).arg(binary->version.minor).arg(binary->version.patch),
                                                binary->path));
    } else {
        m_mounting->resticStatus->setText(messages::binaryErrorExplanation(binary.error()));
        // Empty means "look up in PATH": allowed even if restic isn't
        // installed yet; a configured path must work.
        valid = valid && configured.isEmpty();
    }
    updateValidity(valid);
}

void SettingsDialog::updateValidity(bool valid)
{
    m_valid = valid;
    buttonBox()->button(QDialogButtonBox::Ok)->setEnabled(valid);
    if (!valid) {
        buttonBox()->button(QDialogButtonBox::Apply)->setEnabled(false);
    }
}

const SettingsDialog::CheckedBinary *SettingsDialog::cachedCheck(const QString &path) const
{
    const QFileInfo info(path);
    const auto it = std::ranges::find_if(m_checked, [&](const CheckedBinary &c) {
        return c.path == path && c.modified == info.lastModified() && c.size == info.size();
    });
    return it == m_checked.end() ? nullptr : &*it;
}

void SettingsDialog::accept()
{
    validate(VersionCheck::Now);
    if (!m_valid) {
        return;
    }
    KConfigDialog::accept();
}

void SettingsDialog::forgetPasswords()
{
    auto *box = new QMessageBox(QMessageBox::Question,
                                i18nc("@title:window", "Forget Passwords"),
                                i18nc("@info", "Forget all remembered restic repository passwords?"),
                                QMessageBox::NoButton,
                                this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QPushButton *forget = box->addButton(i18nc("@action:button", "Forget"), QMessageBox::DestructiveRole);
    forget->setObjectName(QStringLiteral("forget"));
    box->addButton(QMessageBox::Cancel);
    connect(box, &QMessageBox::finished, this, [this, box, forget] {
        if (box->clickedButton() == forget) {
            m_services.passwords.forgetAll();
        }
    });
    box->open();
}

} // namespace resticmount
