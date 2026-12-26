#pragma once

#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

namespace plm {

struct WikiPage {
    QString id;           // e.g. "WIKI:architecture/overview.md"
    QString relativePath; // Relative to project wiki/ dir, e.g. "index.md"
    QString title;
    QString content;      // Pure Markdown
    QString updatedAt;

    static QStringList extractReferencedArtifactIds(const QString& markdown) {
        static const QRegularExpression rx(QStringLiteral(R"(\[\[([A-Za-z0-9_-]+)\]\])"));
        QSet<QString> unique;
        auto it = rx.globalMatch(markdown);
        while (it.hasNext()) {
            const auto m = it.next();
            unique.insert(m.captured(1));
        }
        QStringList out(unique.begin(), unique.end());
        out.sort();
        return out;
    }

    static QString extractTitle(const QString& markdown, const QString& fallbackName) {
        const QStringList lines = markdown.split(QLatin1Char('\n'));
        for (const QString& line : lines) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1String("# "))) {
                return trimmed.mid(2).trimmed();
            }
        }
        return fallbackName;
    }
};

} // namespace plm
