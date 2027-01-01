#pragma once

#include "core/model/LifecycleArtifacts.h"

#include <QChar>
#include <QString>
#include <optional>

namespace plm {

class WorkspaceService;

class ExportService {
public:
    // RFC 4180 CSV/TSV helper
    static QString escapeCsvField(const QString& value, QChar sep = QLatin1Char(','));

    // CSV / TSV Exporters
    static QString exportRequirementsCsv(const WorkspaceService& ws,
                                         const QString& projectPath,
                                         bool includeSubprojects = true,
                                         QChar sep = QLatin1Char(','));
    static QString exportWorkItemsCsv(const WorkspaceService& ws,
                                      const QString& projectPath,
                                      bool includeSubprojects = true,
                                      QChar sep = QLatin1Char(','));
    static QString exportFmeaCsv(const WorkspaceService& ws,
                                 const QString& projectPath,
                                 bool includeSubprojects = true,
                                 QChar sep = QLatin1Char(','));
    static QString exportFmeaMitigationsCsv(const WorkspaceService& ws,
                                            const QString& projectPath,
                                            bool includeSubprojects = true,
                                            QChar sep = QLatin1Char(','));
    static QString exportTestsCsv(const WorkspaceService& ws,
                                  const QString& projectPath,
                                  bool includeSubprojects = true,
                                  QChar sep = QLatin1Char(','));
    static QString exportTraceabilityMatrixCsv(const WorkspaceService& ws,
                                               const QString& projectPath,
                                               bool includeSubprojects = true,
                                               QChar sep = QLatin1Char(','));

    // Rich Markdown & Self-Contained HTML Exporters
    static QString exportRequirementSpecMarkdown(const WorkspaceService& ws,
                                                 const QString& projectPath,
                                                 bool includeSubprojects = true,
                                                 const QString& specId = {});
    static QString exportRequirementSpecHtml(const WorkspaceService& ws,
                                             const QString& projectPath,
                                             bool includeSubprojects = true,
                                             const QString& specId = {});

    static QString exportTestReportMarkdown(const WorkspaceService& ws,
                                            const QString& projectPath,
                                            bool includeSubprojects = true,
                                            const QString& testPlanId = {});
    static QString exportTestReportHtml(const WorkspaceService& ws,
                                        const QString& projectPath,
                                        bool includeSubprojects = true,
                                        const QString& testPlanId = {});

    static QString exportFmeaReportMarkdown(const WorkspaceService& ws,
                                            const QString& projectPath,
                                            bool includeSubprojects = true,
                                            const QString& analysisId = {});
    static QString exportFmeaReportHtml(const WorkspaceService& ws,
                                        const QString& projectPath,
                                        bool includeSubprojects = true,
                                        const QString& analysisId = {});

    static QString exportBaselinePackageMarkdown(const WorkspaceService& ws,
                                                 const Baseline& baseline,
                                                 const std::optional<Baseline>& previousBaseline = std::nullopt);
    static QString exportBaselinePackageHtml(const WorkspaceService& ws,
                                             const Baseline& baseline,
                                             const std::optional<Baseline>& previousBaseline = std::nullopt);

    // File Write & PDF Export
    static bool writeTextFile(const QString& filePath,
                              const QString& content,
                              QString* errorOut = nullptr);
    static bool exportHtmlToPdf(const QString& html,
                                const QString& pdfPath,
                                const QString& documentTitle = {},
                                QString* errorOut = nullptr);
};

} // namespace plm
