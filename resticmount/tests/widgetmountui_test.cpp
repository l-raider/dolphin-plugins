// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonfixture.h"
#include "messages.h"
#include "widgetmountui.h"
#include "windowparent.h"

#include <KPasswordDialog>

#include <QApplication>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>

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

template<typename T>
T *waitForTopLevel()
{
    T *found = nullptr;
    (void)QTest::qWaitFor([&found] {
        found = findTopLevel<T>();
        return found != nullptr;
    });
    return found;
}

const QString configPath = QStringLiteral("/home/u/.config/dolphin-resticmountrc");
} // namespace

class WidgetMountUiTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void passwordAccepted()
    {
        WidgetMountUi ui(configPath);
        std::optional<std::pair<std::optional<QString>, bool>> answer;
        ui.askPassword({.repository = QStringLiteral("/r/backup"), .message = QStringLiteral("Wrong password."), .offerRemember = true, .parent = {}},
                       [&answer](std::optional<QString> pw, bool keep) {
                           answer = std::pair{pw, keep};
                       });
        auto *dialog = waitForTopLevel<KPasswordDialog>();
        QVERIFY(dialog);
        QVERIFY(dialog->prompt().contains(QStringLiteral("/r/backup")));
        dialog->setPassword(QStringLiteral("secret"));
        dialog->setKeepPassword(true);
        dialog->accept();
        QVERIFY(QTest::qWaitFor([&answer] {
            return answer.has_value();
        }));
        QCOMPARE(answer->first, std::optional<QString>{QStringLiteral("secret")});
        QVERIFY(answer->second);
    }

    void passwordCancelled()
    {
        WidgetMountUi ui(configPath);
        std::optional<std::optional<QString>> answer;
        ui.askPassword({.repository = QStringLiteral("/r/x"), .message = {}, .offerRemember = false, .parent = {}}, [&answer](std::optional<QString> pw, bool) {
            answer = pw;
        });
        auto *dialog = waitForTopLevel<KPasswordDialog>();
        QVERIFY(dialog);
        dialog->reject();
        QVERIFY(QTest::qWaitFor([&answer] {
            return answer.has_value();
        }));
        QVERIFY(!answer->has_value());
    }

    void binaryDialogBrowse()
    {
        QTemporaryDir tmp;
        QStringList picks{QString(), tmp.filePath(QStringLiteral("not-there")), fakeRestic};
        QStringList startDirs;
        WidgetMountUi ui(configPath, [&picks, &startDirs](QWidget *, const QString &start) {
            startDirs << start;
            return picks.takeFirst();
        });
        std::optional<std::optional<ResticBinary>> answer;
        const MountUi::BinaryChecker checker = [](const QString &path) {
            return checkResticBinary(path);
        };
        ui.resticBinaryError({.problem = BinaryProblem::NotFoundInPath, .path = {}, .detail = {}}, checker, {}, [&answer](std::optional<ResticBinary> b) {
            answer = b;
        });
        auto *dialog = waitForTopLevel<ResticBinaryDialog>();
        QVERIFY(dialog);
        QCOMPARE(dialog->windowTitle(), messages::binaryErrorTitle(BinaryProblem::NotFoundInPath));
        auto *fix = dialog->findChild<QLabel *>(QStringLiteral("fix"));
        QVERIFY(fix->text().contains(configPath));
        QVERIFY(fix->text().contains(QStringLiteral("ResticExecutable=")));
        auto *explanation = dialog->findChild<QLabel *>(QStringLiteral("explanation"));
        auto *browse = dialog->findChild<QPushButton *>(QStringLiteral("browse"));

        browse->click(); // picker cancelled: nothing changes
        QVERIFY(!answer);
        QCOMPARE(startDirs.last(), QStringLiteral("/usr/bin"));
        browse->click(); // a missing file: the dialog shows the new error
        QVERIFY(!answer);
        QVERIFY(explanation->text().contains(QStringLiteral("not-there")));
        browse->click(); // a good one: accepted
        QCOMPARE(startDirs.last(), tmp.path());
        QVERIFY(QTest::qWaitFor([&answer] {
            return answer.has_value();
        }));
        QVERIFY(answer->has_value());
        QCOMPARE((*answer)->path, fakeRestic);
    }

    void binaryDialogCancel()
    {
        WidgetMountUi ui(configPath);
        std::optional<std::optional<ResticBinary>> answer;
        ui.resticBinaryError(
            {.problem = BinaryProblem::TooOld, .path = QStringLiteral("/x/restic"), .detail = QStringLiteral("restic 0.9.0")},
            [](const QString &path) {
                return checkResticBinary(path);
            },
            {},
            [&answer](std::optional<ResticBinary> b) {
                answer = b;
            });
        auto *dialog = waitForTopLevel<ResticBinaryDialog>();
        QVERIFY(dialog);
        dialog->reject();
        QVERIFY(QTest::qWaitFor([&answer] {
            return answer.has_value();
        }));
        QVERIFY(!answer->has_value());
    }

    void busyDialog_data()
    {
        QTest::addColumn<bool>("anyway");
        QTest::newRow("unmount anyway") << true;
        QTest::newRow("cancel") << false;
    }
    void busyDialog()
    {
        QFETCH(bool, anyway);
        WidgetMountUi ui(configPath);
        std::optional<bool> answer;
        ui.confirmBusyUnmount(QStringLiteral("/m/x"), {{.pid = 9, .name = QStringLiteral("okular")}}, {}, [&answer](bool a) {
            answer = a;
        });
        auto *box = waitForTopLevel<QMessageBox>();
        QVERIFY(box);
        QVERIFY(box->text().contains(QStringLiteral("okular")));
        if (anyway) {
            box->findChild<QPushButton *>(QStringLiteral("unmountAnyway"))->click();
        } else {
            box->button(QMessageBox::Cancel)->click();
        }
        QVERIFY(QTest::qWaitFor([&answer] {
            return answer.has_value();
        }));
        QCOMPARE(*answer, anyway);
    }

    void parentWindow()
    {
        QCOMPARE(currentWindowPlatform(), WindowPlatform::Other); // offscreen
        QCOMPARE(windowPlatformFor(QStringLiteral("wayland")), WindowPlatform::Wayland);
        QCOMPARE(windowPlatformFor(QStringLiteral("wayland-egl")), WindowPlatform::Wayland);
        QCOMPARE(windowPlatformFor(QStringLiteral("xcb")), WindowPlatform::X11);
        QCOMPARE(windowPlatformFor(QStringLiteral("offscreen")), WindowPlatform::Other);
        for (const WindowPlatform p : {WindowPlatform::Wayland, WindowPlatform::X11, WindowPlatform::Other}) {
            for (const QString &handle : {QString(), QStringLiteral("12345"), QStringLiteral("wayland-handle")}) {
                QDialog dialog;
                applyParentWindow(&dialog, ParentWindow{.handle = handle, .activationToken = QStringLiteral("token")}, p);
                QCOMPARE(dialog.windowHandle() != nullptr, !handle.isEmpty());
            }
        }
        QDialog dialog;
        applyParentWindow(&dialog, {});
    }

    void realFilePicker()
    {
        QTimer::singleShot(200, [] {
            if (auto *d = findTopLevel<QFileDialog>()) {
                d->reject();
            }
        });
        QVERIFY(pickFileWithDialog(nullptr, QStringLiteral("/usr/bin")).isEmpty());
    }
};

QTEST_MAIN(WidgetMountUiTest)
#include "widgetmountui_test.moc"
