#include "core/service/GitService.h"

#include <QCoreApplication>
#include <QDir>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QThreadPool>

namespace plm {

namespace {

struct ProcessResult {
    bool started = false;
    bool finished = false;
    int exitCode = -1;
    QString stdOut;
    QString stdErr;
};

ProcessResult runGitCommand(const QString& gitExe,
                            const QString& workingDir,
                            const QStringList& args,
                            int timeoutMs) {
    ProcessResult res;
    QProcess proc;
    proc.setWorkingDirectory(workingDir);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    proc.setProcessEnvironment(env);

    QStringList fullArgs;
    fullArgs.reserve(args.size() + 2);
    fullArgs << QStringLiteral("-c") << QStringLiteral("core.quotepath=false");
    fullArgs.append(args);

    proc.start(gitExe, fullArgs);
    if (!proc.waitForStarted(timeoutMs)) {
        res.stdErr = proc.errorString();
        return res;
    }
    res.started = true;

    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        res.stdErr = QStringLiteral("Git command timed out.");
        return res;
    }

    res.finished = true;
    res.exitCode = proc.exitCode();
    res.stdOut = QString::fromUtf8(proc.readAllStandardOutput());
    res.stdErr = QString::fromUtf8(proc.readAllStandardError());
    return res;
}

void parseBranchHeader(const QString& headerLine, GitStatusSummary& summary) {
    // Format examples:
    //   "## main"
    //   "## No commits yet on main"
    //   "## Initial commit on main"
    //   "## HEAD (no branch)"
    //   "## main...origin/main [ahead 2, behind 1]"
    //   "## feature/x...origin/feature/x [gone]"
    QString rest = headerLine.mid(3).trimmed();

    static const QRegularExpression kBracketRx(QStringLiteral(R"(\s*\[([^\]]+)\]\s*$)"));
    const auto bracketMatch = kBracketRx.match(rest);
    if (bracketMatch.hasMatch()) {
        const QString trackingInfo = bracketMatch.captured(1);
        rest = rest.left(bracketMatch.capturedStart()).trimmed();

        static const QRegularExpression kAheadRx(QStringLiteral(R"(ahead\s+(\d+))"));
        static const QRegularExpression kBehindRx(QStringLiteral(R"(behind\s+(\d+))"));
        if (const auto am = kAheadRx.match(trackingInfo); am.hasMatch()) {
            summary.aheadCount = am.captured(1).toInt();
        }
        if (const auto bm = kBehindRx.match(trackingInfo); bm.hasMatch()) {
            summary.behindCount = bm.captured(1).toInt();
        }
    }

    static const QString kNoCommits = QStringLiteral("No commits yet on ");
    static const QString kInitialCommit = QStringLiteral("Initial commit on ");

    if (rest.startsWith(kNoCommits)) {
        summary.branch = rest.mid(kNoCommits.size()).trimmed();
    } else if (rest.startsWith(kInitialCommit)) {
        summary.branch = rest.mid(kInitialCommit.size()).trimmed();
    } else {
        const int dotsIdx = rest.indexOf(QStringLiteral("..."));
        if (dotsIdx >= 0) {
            summary.branch = rest.left(dotsIdx).trimmed();
        } else {
            summary.branch = rest;
        }
    }
}

QString normalizePorcelainPath(QString path) {
    if (path.size() >= 2 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"'))) {
        path = path.mid(1, path.size() - 2);
        path.replace(QStringLiteral("\\\""), QStringLiteral("\""));
        path.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    }
    return path;
}

} // namespace

GitStatusSummary GitService::inspectStatus(const QString& workspaceRoot, int timeoutMs) {
    GitStatusSummary summary;

    const QString gitExe = QStandardPaths::findExecutable(QStringLiteral("git"));
    if (gitExe.isEmpty()) {
        summary.available = false;
        summary.isRepo = false;
        return summary;
    }

    summary.available = true;

    if (workspaceRoot.trimmed().isEmpty() || !QDir(workspaceRoot).exists()) {
        summary.isRepo = false;
        return summary;
    }

    const ProcessResult res = runGitCommand(
        gitExe,
        workspaceRoot,
        {QStringLiteral("status"), QStringLiteral("--porcelain=v1"), QStringLiteral("-b")},
        timeoutMs);

    if (!res.started || !res.finished) {
        summary.isRepo = false;
        summary.error = res.stdErr;
        return summary;
    }

    if (res.exitCode != 0) {
        summary.isRepo = false;
        // Gracefully return isRepo=false without error when folder is not a git repo
        if (!res.stdErr.contains(QStringLiteral("not a git repository"), Qt::CaseInsensitive)) {
            summary.error = res.stdErr.trimmed();
        }
        return summary;
    }

    summary.isRepo = true;

    QSet<QString> seenFiles;
    const QStringList lines = res.stdOut.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        if (line.isEmpty()) {
            continue;
        }
        if (line.startsWith(QStringLiteral("## "))) {
            parseBranchHeader(line, summary);
            continue;
        }
        if (line.size() < 4) {
            continue;
        }

        const QChar x = line.at(0);
        const QChar y = line.at(1);
        if (x == QLatin1Char('!') && y == QLatin1Char('!')) {
            continue; // Ignored file
        }

        QString path = line.mid(3);
        if ((x == QLatin1Char('R') || x == QLatin1Char('C') || y == QLatin1Char('R') || y == QLatin1Char('C')) &&
            path.contains(QStringLiteral(" -> "))) {
            path = path.section(QStringLiteral(" -> "), 1);
        }
        path = normalizePorcelainPath(path);

        if (x == QLatin1Char('?') && y == QLatin1Char('?')) {
            ++summary.untrackedCount;
        } else {
            if (x != QLatin1Char(' ') && x != QLatin1Char('?')) {
                ++summary.stagedCount;
            }
            if (y != QLatin1Char(' ') && y != QLatin1Char('?')) {
                ++summary.modifiedCount;
            }
        }

        if (!path.isEmpty() && !seenFiles.contains(path)) {
            seenFiles.insert(path);
            summary.changedFiles.append(path);
        }
    }

    return summary;
}

QString GitService::fileDiff(const QString& workspaceRoot,
                             const QString& relativePath,
                             int timeoutMs) {
    if (workspaceRoot.trimmed().isEmpty() || relativePath.trimmed().isEmpty() || !QDir(workspaceRoot).exists()) {
        return {};
    }

    const QString gitExe = QStandardPaths::findExecutable(QStringLiteral("git"));
    if (gitExe.isEmpty()) {
        return {};
    }

    // First try working-tree diff
    const ProcessResult worktreeRes = runGitCommand(
        gitExe,
        workspaceRoot,
        {QStringLiteral("diff"), QStringLiteral("--"), relativePath},
        timeoutMs);

    if (worktreeRes.finished && worktreeRes.exitCode == 0 && !worktreeRes.stdOut.isEmpty()) {
        return worktreeRes.stdOut;
    }

    // Fallback to staged (--cached) diff if working tree has no unstaged changes
    const ProcessResult stagedRes = runGitCommand(
        gitExe,
        workspaceRoot,
        {QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"), relativePath},
        timeoutMs);

    if (stagedRes.finished && stagedRes.exitCode == 0) {
        return stagedRes.stdOut;
    }

    return {};
}

void GitService::inspectStatusAsync(const QString& workspaceRoot,
                                    QObject* context,
                                    std::function<void(GitStatusSummary)> callback) {
    if (!callback) {
        return;
    }

    const bool hasContext = (context != nullptr);
    QPointer<QObject> guard(context);

    QThreadPool::globalInstance()->start(
        [workspaceRoot, hasContext, guard, cb = std::move(callback)]() mutable {
            GitStatusSummary summary = GitService::inspectStatus(workspaceRoot);

            if (hasContext) {
                if (!guard) {
                    return;
                }
                QMetaObject::invokeMethod(
                    guard.data(),
                    [guard, fn = std::move(cb), res = std::move(summary)]() mutable {
                        if (guard) {
                            fn(std::move(res));
                        }
                    },
                    Qt::QueuedConnection);
            } else if (auto* app = QCoreApplication::instance()) {
                QMetaObject::invokeMethod(
                    app,
                    [fn = std::move(cb), res = std::move(summary)]() mutable {
                        fn(std::move(res));
                    },
                    Qt::QueuedConnection);
            } else {
                cb(std::move(summary));
            }
        });
}

} // namespace plm
