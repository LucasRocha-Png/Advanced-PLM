#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace plm {

struct WikiHeading {
    int level = 1;
    QString title;
    int lineNumber = 0;
    QString anchor;
};

struct WikiTemplateInfo {
    QString id;
    QString name;
    QString description;
    QString suggestedFolder;
};

class WikiService {
public:
    static QList<WikiHeading> extractHeadings(const QString& markdown);
    static QStringList extractReferencedIds(const QString& markdown);
    static QList<WikiTemplateInfo> availableTemplates();
    static QString renderTemplate(const QString& templateId,
                                  const QString& title,
                                  const QString& projectName = {});
};

} // namespace plm
