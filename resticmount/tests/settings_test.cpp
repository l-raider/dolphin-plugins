// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "loadsettings.h"
#include "resticmountsettings.h"
#include "settings.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <limits>
#include <unistd.h>

using namespace resticmount;
using namespace std::chrono_literals;

namespace
{
const QString runtime = QStringLiteral("/run/user/1000");
}

class SettingsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void kcfgDefaultsMatchCore()
    {
        ResticMountSettings s(KSharedConfig::openConfig(QStringLiteral("unused-test-rc"), KConfig::SimpleConfig));
        s.load();
        // Empty string defaults have no default getter: read them from an empty file.
        QCOMPARE(s.baseDirectory(), QString());
        QCOMPARE(s.resticExecutable(), QString());
        QCOMPARE(s.defaultOpenAfterMountValue(), defaults::openAfterMount);
        QCOMPARE(s.defaultNoLockValue(), defaults::noLock);
        QCOMPARE(s.defaultTimeoutMinutesValue(), defaults::idleTimeoutMinutes);
        QCOMPARE(s.defaultCheckIntervalSecondsValue(), defaults::checkIntervalSeconds);
        QCOMPARE(s.defaultWarnBeforeUnmountValue(), defaults::warnBeforeUnmount);
        QCOMPARE(s.defaultShowIconValue(), defaults::showTrayIcon);
        QCOMPARE(s.defaultSkipSlowFilesystemsValue(), defaults::skipSlowFilesystems);
    }

    void defaultsAreValid()
    {
        const ValidatedSettings v = validateSettings(RawSettings{}, runtime);
        QVERIFY(v.warnings.isEmpty());
        QCOMPARE(v.settings.baseDirectory, QStringLiteral("/run/user/1000/dolphin-restic-mount"));
        QCOMPARE(v.settings.idleTimeout, 30min);
        QCOMPARE(v.settings.checkInterval, 60s);
        QVERIFY(v.settings.showTrayIcon);
    }

    void invalidValuesFallBack()
    {
        RawSettings raw;
        raw.baseDirectory = QStringLiteral("relative/dir");
        raw.resticExecutable = QStringLiteral("restic");
        raw.idleTimeoutMinutes = -5;
        raw.checkIntervalSeconds = 1;
        const ValidatedSettings v = validateSettings(raw, runtime);
        QCOMPARE(v.warnings.size(), 4);
        QCOMPARE(v.settings.baseDirectory, QStringLiteral("/run/user/1000/dolphin-restic-mount"));
        QVERIFY(v.settings.resticExecutable.isEmpty());
        QCOMPARE(v.settings.idleTimeout, 30min);
        QCOMPARE(v.settings.checkInterval, 60s);

        raw = RawSettings{};
        raw.checkIntervalSeconds = 100000;
        QCOMPARE(validateSettings(raw, runtime).warnings.size(), 1);
    }

    void idleTimeoutUpperBound()
    {
        // Converting minutes to steady_clock ticks overflowed above about
        // 153 million minutes and unmounted at once (review finding 6).
        RawSettings raw;
        raw.idleTimeoutMinutes = maxIdleTimeoutMinutes;
        ValidatedSettings v = validateSettings(raw, runtime);
        QVERIFY(v.warnings.isEmpty());
        QCOMPARE(v.settings.idleTimeout, std::chrono::minutes{maxIdleTimeoutMinutes});
        for (const int tooLong : {maxIdleTimeoutMinutes + 1, 200000000, std::numeric_limits<int>::max()}) {
            raw.idleTimeoutMinutes = tooLong;
            v = validateSettings(raw, runtime);
            QCOMPARE(v.warnings.size(), 1);
            QCOMPARE(v.settings.idleTimeout, std::chrono::minutes{defaults::idleTimeoutMinutes});
        }
        QCOMPARE(maxIdleTimeoutMinutes, 10080); // one week, as in the settings dialog
    }

    void validValuesKept()
    {
        RawSettings raw;
        raw.baseDirectory = QStringLiteral("/mnt/restic/");
        raw.resticExecutable = QStringLiteral("/opt/restic");
        raw.idleTimeoutMinutes = 0;
        raw.checkIntervalSeconds = 5;
        raw.openAfterMount = false;
        raw.noLock = true;
        raw.warnBeforeUnmount = false;
        raw.showTrayIcon = false;
        raw.skipSlowFilesystems = true;
        const Settings s = validateSettings(raw, runtime).settings;
        QCOMPARE(s.baseDirectory, QStringLiteral("/mnt/restic"));
        QCOMPARE(s.resticExecutable, QStringLiteral("/opt/restic"));
        QCOMPARE(s.idleTimeout, 0min);
        QCOMPARE(s.checkInterval, 5s);
        QVERIFY(!s.openAfterMount && s.noLock && !s.warnBeforeUnmount && !s.showTrayIcon && s.skipSlowFilesystems);
    }

    void noRuntimeDir()
    {
        QCOMPARE(resolveBaseDirectory(QString(), QString()).error(), BaseDirectoryProblem::NoRuntimeDirectory);
        QVERIFY(validateSettings(RawSettings{}, QString()).settings.baseDirectory.isEmpty());
        // Configured explicitly: fine without a runtime dir.
        QCOMPARE(*resolveBaseDirectory(QStringLiteral("/x"), QString()), QStringLiteral("/x"));
        RawSettings raw;
        raw.baseDirectory = QStringLiteral("rel");
        QVERIFY(validateSettings(raw, QString()).settings.baseDirectory.isEmpty());
    }

    void checkBase()
    {
        QTemporaryDir tmp;
        QCOMPARE(*checkBaseDirectory(tmp.filePath(QStringLiteral("new/sub")), runtime), tmp.filePath(QStringLiteral("new/sub")));
        QCOMPARE(*checkBaseDirectory(tmp.path(), runtime), tmp.path());
        QCOMPARE(checkBaseDirectory(QStringLiteral("rel"), runtime).error(), BaseDirectoryProblem::NotAbsolute);
        QFile file(tmp.filePath(QStringLiteral("file")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QCOMPARE(checkBaseDirectory(file.fileName(), runtime).error(), BaseDirectoryProblem::NotADirectory);
        QCOMPARE(checkBaseDirectory(file.fileName() + QStringLiteral("/sub"), runtime).error(), BaseDirectoryProblem::NotADirectory);
        if (::geteuid() != 0) {
            QCOMPARE(checkBaseDirectory(QStringLiteral("/proc/1/x"), runtime).error(), BaseDirectoryProblem::NotWritable);
        }
        QCOMPARE(checkBaseDirectory(QString(), QString()).error(), BaseDirectoryProblem::NoRuntimeDirectory);
    }

    void loadFromFile()
    {
        KSharedConfig::Ptr config = KSharedConfig::openConfig(QString::fromLatin1(configFileName));
        KConfigGroup mount = config->group(QStringLiteral("Mount"));
        mount.writeEntry("BaseDirectory", "/srv/m");
        mount.writeEntry("NoLock", true);
        KConfigGroup idle = config->group(QStringLiteral("Idle"));
        idle.writeEntry("TimeoutMinutes", "garbage");
        idle.writeEntry("CheckIntervalSeconds", -3);
        config->group(QStringLiteral("Tray")).writeEntry("ShowIcon", false);
        config->group(QStringLiteral("ContextMenu")).writeEntry("SkipSlowFilesystems", true);
        config->sync();

        const ValidatedSettings v = loadSettings(KSharedConfig::openConfig(QString::fromLatin1(configFileName)), runtime);
        QCOMPARE(v.settings.baseDirectory, QStringLiteral("/srv/m"));
        QVERIFY(v.settings.noLock);
        QCOMPARE(v.settings.idleTimeout, 30min); // garbage int reads as default
        QCOMPARE(v.settings.checkInterval, 60s);
        QCOMPARE(v.warnings.size(), 1);
        QVERIFY(!v.settings.showTrayIcon);
        QVERIFY(v.settings.skipSlowFilesystems);
    }

    void runtimeFromEnv()
    {
        qputenv("XDG_RUNTIME_DIR", "/run/test");
        QCOMPARE(runtimeDirFromEnvironment(), QStringLiteral("/run/test"));
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "settings_test.moc"
