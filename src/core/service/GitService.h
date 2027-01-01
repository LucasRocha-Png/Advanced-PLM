#pragma once

#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

namespace plm {

struct GitStatusSummary {
    bool available = false;
    bool isRepo = false;
    QString branch;
    int stagedCount = 0;
    int modifiedCount = 0;
    int untrackedCount = 0;
    int aheadCount = 0;
    int behindCount = 0;
    QStringList changedFiles;
    QString error;
};

class GitService {
public:
    static GitStatusSummary inspectStatus(const QString& workspaceRoot, int timeoutMs = 2000);
    static QString fileDiff(const QString& workspaceRoot,
                            const QString& relativePath,
                            int timeoutMs = 2000);
    static void inspectStatusAsync(const QString& workspaceRoot,
                                   QObject* context,
                                   std::function<void(GitStatusSummary)> callback);
};

} // namespace plm

Q_DECLARE_METATYPE(plm::GitStatusSummary)
