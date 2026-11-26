// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resticbinary.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace resticmount;
using namespace std::chrono_literals;

namespace
{
QString script(const QTemporaryDir &tmp, const QString &name, const QByteArray &body, bool executable = true)
{
    const QString path = tmp.filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return {};
    }
    f.write("#!/bin/sh\n" + body + '\n');
    f.close();
    QFileDevice::Permissions perms = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    if (executable) {
        perms |= QFileDevice::ExeOwner;
    }
    QFile::setPermissions(path, perms);
    return path;
}

QString noLookup(const QString &)
{
    return {};
}
} // namespace

class ResticBinaryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parseVersions()
    {
        QCOMPARE(parseResticVersion(QStringLiteral("restic 0.19.1 compiled with go1.27 on linux/amd64\n")), (Version{0, 19, 1}));
        QCOMPARE(parseResticVersion(QStringLiteral("restic 1.2.3-dev (compiled manually)")), (Version{1, 2, 3}));
        QVERIFY(!parseResticVersion(QStringLiteral("rustic 0.9.0")));
        QVERIFY(!parseResticVersion(QStringLiteral("restic 0.19")));
        QVERIFY(Version(0, 16, 9) < minimumResticVersion);
        QVERIFY(!(Version(0, 17, 0) < minimumResticVersion));
    }

    void good()
    {
        QTemporaryDir tmp;
        const QString path = script(tmp, QStringLiteral("restic"), "echo 'restic 0.19.1 compiled with go'");
        const auto result = checkResticBinary(path, noLookup);
        QVERIFY(result);
        QCOMPARE(result->path, path);
        QCOMPARE(result->version, (Version{0, 19, 1}));
    }

    void lookupInPath()
    {
        QTemporaryDir tmp;
        const QString path = script(tmp, QStringLiteral("restic"), "echo 'restic 0.17.0'");
        const auto result = checkResticBinary(QString(), [&path](const QString &name) {
            return name == QLatin1String("restic") ? path : QString();
        });
        QVERIFY(result);
        QCOMPARE(result->path, path);

        const auto missing = checkResticBinary(QString(), noLookup);
        QVERIFY(!missing);
        QCOMPARE(missing.error().problem, BinaryProblem::NotFoundInPath);
    }

    void realPathLookup()
    {
        // findInPath() is QStandardPaths::findExecutable: "sh" exists everywhere.
        QVERIFY(!findInPath(QStringLiteral("sh")).isEmpty());
        QVERIFY(findInPath(QStringLiteral("no-such-program-xyz")).isEmpty());
    }

    void problems()
    {
        QTemporaryDir tmp;
        auto problem = [](const QString &configured) {
            const auto r = checkResticBinary(configured, noLookup);
            return r ? std::optional<BinaryProblem>{} : std::optional<BinaryProblem>{r.error().problem};
        };
        QCOMPARE(problem(QStringLiteral("restic")), BinaryProblem::NotAbsolute);
        QCOMPARE(problem(tmp.filePath(QStringLiteral("missing"))), BinaryProblem::Missing);
        QCOMPARE(problem(tmp.path()), BinaryProblem::NotAFile);
        QCOMPARE(problem(script(tmp, QStringLiteral("noexec"), "echo 'restic 0.19.1'", false)), BinaryProblem::NotExecutable);
        QCOMPARE(problem(script(tmp, QStringLiteral("fails"), "exit 3")), BinaryProblem::VersionFailed);
        QCOMPARE(problem(script(tmp, QStringLiteral("crashes"), "kill -9 $$")), BinaryProblem::VersionFailed);

        const auto garbage = checkResticBinary(script(tmp, QStringLiteral("garbage"), "echo hello"), noLookup);
        QCOMPARE(garbage.error().problem, BinaryProblem::VersionFailed);
        QCOMPARE(garbage.error().detail, QStringLiteral("hello"));

        const auto old = checkResticBinary(script(tmp, QStringLiteral("old"), "echo 'restic 0.16.4 compiled'"), noLookup);
        QCOMPARE(old.error().problem, BinaryProblem::TooOld);
        QCOMPARE(old.error().detail, QStringLiteral("restic 0.16.4 compiled"));
    }

    void resolveDoesNotRun()
    {
        QTemporaryDir tmp;
        // Would fail the version check if it were run.
        const QString path = script(tmp, QStringLiteral("fails"), "exit 3");
        QCOMPARE(resolveResticBinary(path, noLookup), path);
        QCOMPARE(resolveResticBinary(QString(),
                                     [&path](const QString &) {
                                         return path;
                                     }),
                 path);
        QCOMPARE(resolveResticBinary(tmp.filePath(QStringLiteral("missing")), noLookup).error().problem, BinaryProblem::Missing);
    }

    void hangingVersionTimesOut()
    {
        QTemporaryDir tmp;
        const QString path = script(tmp, QStringLiteral("hang"), "exec sleep 30");
        QVERIFY(!runVersion(path, 300ms));
        const auto r = checkResticBinary(path, noLookup, [](const QString &program) {
            return runVersion(program, 300ms);
        });
        QCOMPARE(r.error().problem, BinaryProblem::VersionFailed);
    }
};

QTEST_GUILESS_MAIN(ResticBinaryTest)
#include "resticbinary_test.moc"
