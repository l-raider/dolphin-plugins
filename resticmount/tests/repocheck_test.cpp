// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "repocheck.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

using namespace resticmount;

namespace
{
const QString keyName = QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");

void writeFile(const QString &path, qsizetype size)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(size, 'x'));
}

/// A minimal valid repository layout in @p dir.
void makeRepo(const QString &dir)
{
    QDir d(dir);
    QVERIFY(d.mkpath(QStringLiteral("keys")));
    QVERIFY(d.mkpath(QStringLiteral("snapshots")));
    QVERIFY(d.mkpath(QStringLiteral("data")));
    writeFile(d.filePath(QStringLiteral("config")), 155);
    writeFile(d.filePath(QStringLiteral("keys/") + keyName), 400);
}

bool isRoot()
{
    return ::geteuid() == 0;
}
} // namespace

class RepoCheckTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void validRepo()
    {
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::Repo);
    }

    void missingDirectory()
    {
        QCOMPARE(isResticRepo(QStringLiteral("/nonexistent/path/xyz")), RepoCheck::NotRepo);
    }

    void configSizes_data()
    {
        QTest::addColumn<int>("size");
        QTest::addColumn<bool>("isRepo");
        QTest::newRow("too small") << 32 << false;
        QTest::newRow("min") << 33 << true;
        QTest::newRow("max") << 4096 << true;
        QTest::newRow("too big") << 4097 << false;
    }
    void configSizes()
    {
        QFETCH(int, size);
        QFETCH(bool, isRepo);
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        writeFile(tmp.filePath(QStringLiteral("config")), size);
        QCOMPARE(isResticRepo(tmp.path()) == RepoCheck::Repo, isRepo);
    }

    void configIsDirectory()
    {
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QVERIFY(QFile::remove(tmp.filePath(QStringLiteral("config"))));
        QVERIFY(QDir(tmp.path()).mkdir(QStringLiteral("config")));
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::NotRepo);
    }

    void missingSubdirs_data()
    {
        QTest::addColumn<QString>("subdir");
        QTest::newRow("snapshots") << QStringLiteral("snapshots");
        QTest::newRow("data") << QStringLiteral("data");
    }
    void missingSubdirs()
    {
        QFETCH(QString, subdir);
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QVERIFY(QDir(tmp.filePath(subdir)).removeRecursively());
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::NotRepo);
    }

    void subdirIsFile()
    {
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QVERIFY(QDir(tmp.filePath(QStringLiteral("data"))).removeRecursively());
        writeFile(tmp.filePath(QStringLiteral("data")), 1);
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::NotRepo);
    }

    void keys_data()
    {
        QTest::addColumn<QStringList>("names");
        QTest::addColumn<bool>("isRepo");
        QTest::newRow("none") << QStringList{} << false;
        QTest::newRow("uppercase") << QStringList{keyName.toUpper()} << false;
        QTest::newRow("short") << QStringList{QStringLiteral("abc")} << false;
        QTest::newRow("non-hex") << QStringList{QString(keyName).replace(0, 1, QLatin1Char('g'))} << false;
        QTest::newRow("decoy then key") << QStringList{QStringLiteral("README"), keyName} << true;
    }
    void keys()
    {
        QFETCH(QStringList, names);
        QFETCH(bool, isRepo);
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QVERIFY(QFile::remove(tmp.filePath(QStringLiteral("keys/") + keyName)));
        for (const QString &name : std::as_const(names)) {
            writeFile(tmp.filePath(QStringLiteral("keys/") + name), 10);
        }
        QCOMPARE(isResticRepo(tmp.path()) == RepoCheck::Repo, isRepo);
    }

    void keyIsDirectory()
    {
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QVERIFY(QFile::remove(tmp.filePath(QStringLiteral("keys/") + keyName)));
        QVERIFY(QDir(tmp.filePath(QStringLiteral("keys"))).mkdir(keyName));
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::NotRepo);
    }

    void keysIsFile()
    {
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        QVERIFY(QDir(tmp.filePath(QStringLiteral("keys"))).removeRecursively());
        writeFile(tmp.filePath(QStringLiteral("keys")), 1);
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::NotRepo);
    }

    void notSearchable()
    {
        if (isRoot()) {
            QSKIP("root ignores permissions");
        }
        QTemporaryDir tmp;
        const QString repo = tmp.filePath(QStringLiteral("repo"));
        makeRepo(repo);
        QVERIFY(QFile::setPermissions(repo, QFileDevice::ReadOwner));
        QCOMPARE(isResticRepo(repo), RepoCheck::NotSearchable);
        QVERIFY(QFile::setPermissions(repo, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }

    void subdirNotReadable()
    {
        if (isRoot()) {
            QSKIP("root ignores permissions");
        }
        QTemporaryDir tmp;
        makeRepo(tmp.path());
        // A key-named entry in keys/ we can list but not stat.
        const QString keys = tmp.filePath(QStringLiteral("keys"));
        QVERIFY(QFile::setPermissions(keys, QFileDevice::ReadOwner));
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::RepoNotReadable);
        QVERIFY(QFile::setPermissions(keys, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

        // keys/ not listable at all.
        QVERIFY(QFile::setPermissions(keys, QFileDevice::ExeOwner));
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::RepoNotReadable);
        QVERIFY(QFile::setPermissions(keys, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

        // snapshots/ inside a directory we can't search.
        const QString inner = tmp.filePath(QStringLiteral("inner"));
        QVERIFY(QDir(tmp.path()).mkdir(QStringLiteral("inner")));
        QVERIFY(QFile::rename(tmp.filePath(QStringLiteral("snapshots")), inner + QStringLiteral("/snapshots")));
        QVERIFY(QFile::link(inner + QStringLiteral("/snapshots"), tmp.filePath(QStringLiteral("snapshots"))));
        QVERIFY(QFile::setPermissions(inner, QFileDevice::ReadOwner));
        QCOMPARE(isResticRepo(tmp.path()), RepoCheck::RepoNotReadable);
        QVERIFY(QFile::setPermissions(inner, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }
};

QTEST_GUILESS_MAIN(RepoCheckTest)
#include "repocheck_test.moc"
