// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonfixture.h"
#include "loadsettings.h"
#include "resticmountsettings.h"
#include "settingsdialog.h"
#include "version.h"

#include <KConfigGroup>

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStandardPaths>

#include <unistd.h>

using namespace resticmount;
using namespace resticmount::test;

namespace
{
template<typename T>
T *findTopLevel()
{
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (auto *t = qobject_cast<T *>(w); t != nullptr && t->isVisible()) {
            return t;
        }
    }
    return nullptr;
}

struct DialogFixture {
    QTemporaryDir tmp;
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QString::fromLatin1(configFileName));
    ResticMountSettings skeleton{config};
    FakePasswordStore store;
    QStringList filePicks;
    QStringList folderPicks;
    bool resticInPath = true;
    std::unique_ptr<SettingsDialog> dialog;

    DialogFixture()
    {
        skeleton.load();
        dialog = std::make_unique<SettingsDialog>(&skeleton,
                                                  SettingsDialog::Services{
                                                      .passwords = store,
                                                      .runtimeDir = tmp.filePath(QStringLiteral("runtime")),
                                                      .checkBinary =
                                                          [this](const QString &configured) {
                                                              return checkResticBinary(configured, [this](const QString &) {
                                                                  return resticInPath ? fakeRestic : QString();
                                                              });
                                                          },
                                                      .pickFile =
                                                          [this](QWidget *, const QString &) {
                                                              return filePicks.isEmpty() ? QString() : filePicks.takeFirst();
                                                          },
                                                      .pickFolder =
                                                          [this](QWidget *, const QString &) {
                                                              return folderPicks.isEmpty() ? QString() : folderPicks.takeFirst();
                                                          },
                                                  });
        dialog->show();
    }
    template<typename T>
    T *child(const char *name) const
    {
        return dialog->findChild<T *>(QString::fromLatin1(name));
    }
    QPushButton *button(QDialogButtonBox::StandardButton which) const
    {
        return dialog->findChild<QDialogButtonBox *>()->button(which);
    }
};
} // namespace

class SettingsDialogTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + QString::fromLatin1(configFileName));
        KSharedConfig::openConfig(QString::fromLatin1(configFileName))->reparseConfiguration();
    }

    void loadsAndSaves()
    {
        {
            KConfigGroup idle = KSharedConfig::openConfig(QString::fromLatin1(configFileName))->group(QStringLiteral("Idle"));
            idle.writeEntry("TimeoutMinutes", 45);
            idle.sync();
        }
        DialogFixture f;
        QCOMPARE(f.child<QSpinBox>("kcfg_TimeoutMinutes")->value(), 45);
        QVERIFY(f.child<QLineEdit>("kcfg_BaseDirectory")->placeholderText().endsWith(QStringLiteral("dolphin-restic-mount")));
        QVERIFY(f.child<QLabel>("resticStatus")->text().contains(QStringLiteral("0.19.1")));
        QVERIFY(f.dialog->isValid());

        f.child<QSpinBox>("kcfg_TimeoutMinutes")->setValue(0);
        f.child<QCheckBox>("kcfg_ShowIcon")->setChecked(false);
        f.child<QCheckBox>("kcfg_SkipSlowFilesystems")->setChecked(true);
        f.child<QLineEdit>("kcfg_BaseDirectory")->setText(f.tmp.filePath(QStringLiteral("mounts")));
        QVERIFY(f.button(QDialogButtonBox::Apply)->isEnabled());
        f.button(QDialogButtonBox::Apply)->click();

        const ValidatedSettings saved = loadSettings(KSharedConfig::openConfig(QString::fromLatin1(configFileName)), QStringLiteral("/run/x"));
        QCOMPARE(saved.settings.idleTimeout, std::chrono::minutes{0});
        QVERIFY(!saved.settings.showTrayIcon);
        QVERIFY(saved.settings.skipSlowFilesystems);
        QCOMPARE(saved.settings.baseDirectory, f.tmp.filePath(QStringLiteral("mounts")));

        // Restore Defaults, then OK.
        f.button(QDialogButtonBox::RestoreDefaults)->click();
        QCOMPARE(f.child<QSpinBox>("kcfg_TimeoutMinutes")->value(), 30);
        f.button(QDialogButtonBox::Ok)->click();
        QVERIFY(!f.dialog->isVisible());
        QCOMPARE(loadSettings(KSharedConfig::openConfig(QString::fromLatin1(configFileName)), QStringLiteral("/run/x")).settings.idleTimeout,
                 std::chrono::minutes{30});
    }

    void idleTimeoutLimitMatchesTheCore()
    {
        DialogFixture f;
        QCOMPARE(f.child<QSpinBox>("kcfg_TimeoutMinutes")->maximum(), maxIdleTimeoutMinutes);
    }

    void cancelDiscards()
    {
        DialogFixture f;
        f.child<QSpinBox>("kcfg_TimeoutMinutes")->setValue(99);
        f.button(QDialogButtonBox::Cancel)->click();
        QCOMPARE(loadSettings(KSharedConfig::openConfig(QString::fromLatin1(configFileName)), QStringLiteral("/run/x")).settings.idleTimeout,
                 std::chrono::minutes{30});
    }

    void titleShowsTheVersion()
    {
        DialogFixture f;
        QCOMPARE(f.dialog->windowTitle(), QStringLiteral("restic Mount Settings ") + QString::fromLatin1(versionString));
        QCOMPARE(QString::fromLatin1(versionString), QStringLiteral(PROJECT_VERSION_FOR_TEST));
    }

    void sizeAndButtons()
    {
        DialogFixture f;
        QVERIFY(f.dialog->width() >= SettingsDialog::defaultSize.width());
        QVERIFY(f.dialog->height() >= SettingsDialog::defaultSize.height());
        QVERIFY(!f.button(QDialogButtonBox::Help)); // no handbook
        QVERIFY(f.button(QDialogButtonBox::Ok) && f.button(QDialogButtonBox::Apply) && f.button(QDialogButtonBox::Cancel)
                && f.button(QDialogButtonBox::RestoreDefaults));
        // No page needs a vertical scroll bar at that size (once laid out),
        // while a too-small dialog does (so the check can fail).
        const auto scrollBarShown = [&f] {
            QCoreApplication::processEvents();
            const auto areas = f.dialog->findChildren<QScrollArea *>();
            return std::ranges::any_of(areas, [](const QScrollArea *area) {
                return area->verticalScrollBar()->isVisible();
            });
        };
        QVERIFY(QTest::qWaitForWindowExposed(f.dialog.get()));
        QVERIFY(!scrollBarShown());
        f.dialog->resize(300, 200);
        QVERIFY(QTest::qWaitFor(scrollBarShown));
    }

    void validation()
    {
        DialogFixture f;
        auto *base = f.child<QLineEdit>("kcfg_BaseDirectory");
        auto *restic = f.child<QLineEdit>("kcfg_ResticExecutable");
        auto *baseError = f.child<QLabel>("baseError");

        base->setText(QStringLiteral("relative"));
        QVERIFY(!f.dialog->isValid());
        QVERIFY(!baseError->text().isEmpty());
        QVERIFY(!f.button(QDialogButtonBox::Ok)->isEnabled());
        QVERIFY(!f.button(QDialogButtonBox::Apply)->isEnabled());
        f.dialog->accept(); // refused while invalid
        QVERIFY(f.dialog->isVisible());

        QFile file(f.tmp.filePath(QStringLiteral("file")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        base->setText(file.fileName());
        QVERIFY(!f.dialog->isValid());
        if (::geteuid() != 0) { // root may write anywhere
            base->setText(QStringLiteral("/proc/1/nope"));
            QVERIFY(!f.dialog->isValid());
        }
        base->clear();
        QVERIFY(f.dialog->isValid());
        QVERIFY(baseError->text().isEmpty());

        restic->setText(f.tmp.filePath(QStringLiteral("no-restic")));
        QVERIFY(!f.dialog->isValid());
        QVERIFY(f.child<QLabel>("resticStatus")->text().contains(QStringLiteral("no-restic")));
        restic->setText(fakeRestic);
        QVERIFY(f.dialog->isValid());
        // Empty and not in PATH: allowed (restic may be installed later), but shown.
        restic->clear();
        f.resticInPath = false;
        f.dialog->validate();
        QVERIFY(f.dialog->isValid());
        QVERIFY(f.child<QLabel>("resticStatus")->text().contains(QStringLiteral("PATH")));
    }

    void noRuntimeDirNeedsABaseDirectory()
    {
        KSharedConfig::Ptr config = KSharedConfig::openConfig(QString::fromLatin1(configFileName));
        ResticMountSettings skeleton(config);
        skeleton.load();
        FakePasswordStore store;
        SettingsDialog dialog(&skeleton, {.passwords = store, .runtimeDir = {}, .checkBinary = [](const QString &configured) {
                                              return checkResticBinary(configured);
                                          }});
        QVERIFY(!dialog.isValid());
        QVERIFY(!dialog.findChild<QLabel *>(QStringLiteral("baseError"))->text().isEmpty());
    }

    void browseButtons()
    {
        DialogFixture f;
        f.folderPicks = {QString(), f.tmp.filePath(QStringLiteral("chosen"))};
        f.child<QPushButton>("browseBase")->click(); // cancelled
        QVERIFY(f.child<QLineEdit>("kcfg_BaseDirectory")->text().isEmpty());
        f.child<QPushButton>("browseBase")->click();
        QCOMPARE(f.child<QLineEdit>("kcfg_BaseDirectory")->text(), f.tmp.filePath(QStringLiteral("chosen")));
        f.folderPicks = {QString()};
        f.child<QPushButton>("browseBase")->click(); // starts from the current value

        f.filePicks = {QString(), fakeRestic};
        f.child<QPushButton>("browseRestic")->click();
        QVERIFY(f.child<QLineEdit>("kcfg_ResticExecutable")->text().isEmpty());
        f.child<QPushButton>("browseRestic")->click();
        QCOMPARE(f.child<QLineEdit>("kcfg_ResticExecutable")->text(), fakeRestic);
        f.filePicks = {QString()};
        f.child<QPushButton>("browseRestic")->click();
    }

    void forgetPasswords_data()
    {
        QTest::addColumn<bool>("confirm");
        QTest::newRow("forget") << true;
        QTest::newRow("cancel") << false;
    }
    void forgetPasswords()
    {
        QFETCH(bool, confirm);
        DialogFixture f;
        f.child<QPushButton>("forgetPasswords")->click();
        QMessageBox *box = nullptr;
        QVERIFY(QTest::qWaitFor([&box] {
                    box = findTopLevel<QMessageBox>();
                    return box != nullptr;
                })
                || (box = f.dialog->findChild<QMessageBox *>()) != nullptr);
        if (confirm) {
            box->findChild<QPushButton *>(QStringLiteral("forget"))->click();
        } else {
            box->button(QMessageBox::Cancel)->click();
        }
        QVERIFY(QTest::qWaitFor([&f, confirm] {
            return f.store.forgets == (confirm ? 1 : 0);
        }));
    }

    void realFolderPicker()
    {
        QTimer::singleShot(200, [] {
            if (auto *d = findTopLevel<QFileDialog>()) {
                d->reject();
            }
        });
        QVERIFY(pickFolderWithDialog(nullptr, QStringLiteral("/tmp")).isEmpty());
    }
};

QTEST_MAIN(SettingsDialogTest)
#include "settingsdialog_test.moc"
