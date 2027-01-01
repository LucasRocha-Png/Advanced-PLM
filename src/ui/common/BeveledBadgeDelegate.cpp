#include "ui/common/BeveledBadgeDelegate.h"
#include "ui/common/AppSettings.h"
#include "ui/common/SemanticPalette.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QStyle>
#include <algorithm>
#include <optional>

namespace plm {
namespace {

struct BadgeColors {
    QColor bg;
    QColor fg;
    QColor bevelLight;
    QColor bevelDark;
};

QString normalizeKey(const QString& text) {
    QString base = text.trimmed();
    // Strip trailing parenthetical annotations like "Approved (3)" or "Mandatory (Must Have)"
    const int parenIdx = base.indexOf(QLatin1String(" ("));
    if (parenIdx > 0 && base.endsWith(QLatin1Char(')'))) {
        base = base.left(parenIdx);
    }
    base = base.trimmed();
    // Strip leading symbol prefixes such as "✖ Broken" or "⚠ Suspect"
    while (!base.isEmpty() && !base.at(0).isLetterOrNumber()) {
        base.remove(0, 1);
    }
    QString key = base.trimmed().toLower();
    key.remove(QLatin1Char(' '));
    key.remove(QLatin1Char('_'));
    key.remove(QLatin1Char('-'));
    return key;
}

QString extractParenKey(const QString& text) {
    const QString base = text.trimmed();
    const int parenIdx = base.indexOf(QLatin1String(" ("));
    if (parenIdx > 0 && base.endsWith(QLatin1Char(')'))) {
        return normalizeKey(base.mid(parenIdx + 2, base.size() - parenIdx - 3));
    }
    return {};
}

bool isEmptyOrDash(const QString& trimmed) {
    return trimmed.isEmpty() || trimmed == QLatin1String("-") || trimmed == QStringLiteral("—");
}

// Management-by-exception status highlighting:
// Only statuses that require engineering attention/action receive color;
// routine/normal workflow statuses return std::nullopt (plain native cell).
std::optional<SemanticTone> resolveStatusTone(const QString& k, const QString& rawTrimmed) {
    const QString rawLower = rawTrimmed.toLower();

    // Critical blockers, failures, broken links, missed gates -> Deep Crimson (#800000)
    if (k == QLatin1String("blocked") || k == QLatin1String("bloqueado")
        || k == QLatin1String("fail") || k == QLatin1String("failed")
        || k == QLatin1String("falhou") || k == QLatin1String("reprovado")
        || k == QLatin1String("missed") || k == QLatin1String("perdido")
        || k == QLatin1String("rejected") || k == QLatin1String("rejeitado")
        || k == QLatin1String("missingtarget") || k == QLatin1String("broken")
        || k == QLatin1String("quebrado") || k == QLatin1String("alvoausente")
        || k == QLatin1String("removed") || k == QLatin1String("removido")
        || k == QLatin1String("notmet") || k == QStringLiteral("nãoatendido") || k == QLatin1String("naoatendido")
        || k == QLatin1String("unmitigated") || k == QStringLiteral("semmitigação") || k == QLatin1String("semmitigacao")
        || rawLower.startsWith(QLatin1String("broken"))
        || rawLower.startsWith(QLatin1String("missing"))) {
        return SemanticTone::Crimson;
    }

    // Attention / review / risk / suspect / waiver -> Amber (#FF9800)
    if (k == QLatin1String("atrisk") || k == QLatin1String("emrisco")
        || k == QLatin1String("inreview") || k == QStringLiteral("emrevisão") || k == QLatin1String("emrevisao")
        || k == QLatin1String("readyforreview")
        || k == QStringLiteral("prontopararevisão") || k == QLatin1String("prontopararevisao")
        || k == QLatin1String("suspect") || k == QLatin1String("suspeito")
        || k == QLatin1String("mitigating") || k == QLatin1String("mitigando")
        || k == QLatin1String("conditionalpass")
        || k == QLatin1String("passedwithwaivers")
        || k == QLatin1String("modified") || k == QLatin1String("modificado")
        || k == QLatin1String("warning") || k == QLatin1String("aviso")
        || rawTrimmed.contains(QChar(0x2192))
        || rawTrimmed.contains(QLatin1String("->"))) {
        return SemanticTone::Amber;
    }

    // Routine statuses (New, Triaged, Ready, InProgress, Resolved, Verified, Closed, Deferred,
    // Draft, Approved, Implemented, Pass, OK, Met, Open, Planned, Active, Completed, etc.)
    // stay uncolored for a clean, low-noise engineering table.
    return std::nullopt;
}

std::optional<SemanticTone> resolveMitigationTypeTone(const QString& k) {
    if (k == QLatin1String("prevention") || k == QStringLiteral("prevenção") || k == QLatin1String("prevencao")) {
        return SemanticTone::Teal;
    }
    if (k == QLatin1String("detection") || k == QStringLiteral("detecção") || k == QLatin1String("deteccao")) {
        return SemanticTone::SteelBlue;
    }
    if (k == QLatin1String("severityreduction") || k == QStringLiteral("reduçãodeseveridade") || k == QLatin1String("reducaodeseveridade")) {
        return SemanticTone::Plum;
    }
    if (k == QLatin1String("containment") || k == QStringLiteral("contenção") || k == QLatin1String("contencao")) {
        return SemanticTone::Amber;
    }
    return std::nullopt;
}

std::optional<SemanticTone> resolveFullStatusTone(const QString& k, const QString& rawTrimmed) {
    if (const auto exc = resolveStatusTone(k, rawTrimmed)) {
        return exc;
    }
    if (const auto mitType = resolveMitigationTypeTone(k)) {
        return mitType;
    }
    if (k == QLatin1String("verified") || k == QLatin1String("verificado")
        || k == QLatin1String("approved") || k == QLatin1String("aprovado") || k == QLatin1String("aprovados")
        || k == QLatin1String("completed") || k == QStringLiteral("concluído") || k == QLatin1String("concluido")
        || k == QLatin1String("mitigated") || k == QLatin1String("mitigado")
        || k == QLatin1String("resolved") || k == QLatin1String("resolvido")
        || k == QLatin1String("pass") || k == QLatin1String("passed") || k == QLatin1String("passou")
        || k == QLatin1String("ok") || k == QLatin1String("met") || k == QLatin1String("atendido")) {
        return SemanticTone::MintGreen;
    }
    if (k == QLatin1String("implemented") || k == QLatin1String("implementado")
        || k == QLatin1String("accepted") || k == QLatin1String("aceito")
        || k == QLatin1String("inprogress") || k == QLatin1String("emandamento")
        || k == QLatin1String("active") || k == QLatin1String("ativo")) {
        return SemanticTone::SteelBlue;
    }
    if (k == QLatin1String("ready") || k == QLatin1String("pronto")) {
        return SemanticTone::Teal;
    }
    if (k == QLatin1String("new") || k == QLatin1String("novo") || k == QLatin1String("nova")
        || k == QLatin1String("triaged") || k == QLatin1String("triado")
        || k == QLatin1String("open") || k == QLatin1String("aberto")
        || k == QLatin1String("planned") || k == QLatin1String("planejado")) {
        return SemanticTone::Yellow;
    }
    if (k == QLatin1String("obsolete") || k == QLatin1String("obsoleto")
        || k == QLatin1String("closed") || k == QLatin1String("fechado")
        || k == QLatin1String("deprecated")) {
        return SemanticTone::Charcoal;
    }
    if (k == QLatin1String("draft") || k == QLatin1String("rascunho")
        || k == QLatin1String("deferred") || k == QLatin1String("adiado")) {
        return SemanticTone::MediumGray;
    }
    return std::nullopt;
}

SemanticTone resolveRiskKey(const QString& k, bool* matched = nullptr) {
    if (matched) *matched = true;
    if (k == QLatin1String("p1critical") || k == QStringLiteral("p1crítico") || k == QLatin1String("p1critico")
        || k == QLatin1String("critical") || k == QStringLiteral("crítico") || k == QLatin1String("critico")
        || k == QLatin1String("high") || k == QLatin1String("alto") || k == QLatin1String("alta")) {
        return SemanticTone::Crimson;
    }
    if (k == QLatin1String("medium") || k == QStringLiteral("médio") || k == QLatin1String("medio")
        || k == QStringLiteral("média") || k == QLatin1String("media")) {
        return SemanticTone::Yellow;
    }
    if (k == QLatin1String("low") || k == QLatin1String("baixo") || k == QLatin1String("baixa")) {
        return SemanticTone::MintGreen;
    }
    if (matched) *matched = false;
    return SemanticTone::MediumGray;
}

std::optional<SemanticTone> resolveTone(const QString& text, BadgeMode mode) {
    const QString rawTrimmed = text.trimmed();
    const QString k = normalizeKey(rawTrimmed);

    if (mode == BadgeMode::Priority) {
        if (k == QLatin1String("p1critical") || k == QStringLiteral("p1crítico") || k == QLatin1String("p1critico")
            || k == QLatin1String("critical") || k == QStringLiteral("crítico") || k == QLatin1String("critico")
            || k == QLatin1String("must") || k == QLatin1String("mandatory")
            || k == QStringLiteral("obrigatório") || k == QLatin1String("obrigatorio")) {
            return SemanticTone::Crimson;
        }
        if (k == QLatin1String("p2high") || k == QLatin1String("p2alto") || k == QLatin1String("p2alta")
            || k == QLatin1String("high") || k == QLatin1String("alto") || k == QLatin1String("alta")
            || k == QLatin1String("should") || k == QLatin1String("important")
            || k == QLatin1String("importante")) {
            return SemanticTone::Yellow;
        }
        if (k == QLatin1String("p3medium") || k == QStringLiteral("p3médio") || k == QLatin1String("p3medio")
            || k == QLatin1String("medium") || k == QStringLiteral("médio") || k == QLatin1String("medio")
            || k == QStringLiteral("média") || k == QLatin1String("media")
            || k == QLatin1String("could") || k == QLatin1String("desirable")
            || k == QStringLiteral("desejável") || k == QLatin1String("desejavel")) {
            return SemanticTone::SteelBlue;
        }
        if (k == QLatin1String("p4low") || k == QLatin1String("p4baixo") || k == QLatin1String("p4baixa")
            || k == QLatin1String("low") || k == QLatin1String("baixo") || k == QLatin1String("baixa")) {
            return SemanticTone::MintGreen;
        }
        return std::nullopt;
    }

    if (mode == BadgeMode::Risk) {
        bool matched = false;
        const SemanticTone tone = resolveRiskKey(k, &matched);
        if (matched) return tone;
        const QString parenKey = extractParenKey(rawTrimmed);
        if (!parenKey.isEmpty()) {
            const SemanticTone pTone = resolveRiskKey(parenKey, &matched);
            if (matched) return pTone;
        }
        return std::nullopt;
    }

    if (mode == BadgeMode::Status) {
        return resolveStatusTone(k, rawTrimmed);
    }

    if (mode == BadgeMode::StatusFull) {
        return resolveFullStatusTone(k, rawTrimmed);
    }

    // BadgeMode::Auto: combine Priority (P1..P4), Risk (High/Medium/Low), and Status
    if (k == QLatin1String("p1critical") || k == QStringLiteral("p1crítico") || k == QLatin1String("p1critico")
        || k == QLatin1String("critical") || k == QStringLiteral("crítico") || k == QLatin1String("critico")
        || k == QLatin1String("high") || k == QLatin1String("alto") || k == QLatin1String("alta")) {
        return SemanticTone::Crimson;
    }
    if (k == QLatin1String("p2high") || k == QLatin1String("p2alto") || k == QLatin1String("p2alta")) {
        return SemanticTone::Yellow;
    }
    if (k == QLatin1String("p3medium") || k == QStringLiteral("p3médio") || k == QLatin1String("p3medio")
        || k == QLatin1String("medium") || k == QStringLiteral("médio") || k == QLatin1String("medio")
        || k == QStringLiteral("média") || k == QLatin1String("media")) {
        return SemanticTone::SteelBlue;
    }
    if (k == QLatin1String("p4low") || k == QLatin1String("p4baixo") || k == QLatin1String("p4baixa")
        || k == QLatin1String("low") || k == QLatin1String("baixo") || k == QLatin1String("baixa")) {
        return SemanticTone::MintGreen;
    }

    if (const auto statusTone = resolveStatusTone(k, rawTrimmed)) {
        return statusTone;
    }
    if (const auto mitTypeTone = resolveMitigationTypeTone(k)) {
        return mitTypeTone;
    }
    if (k == QLatin1String("mitigated") || k == QLatin1String("mitigado")) {
        return SemanticTone::MintGreen;
    }
    if (k == QLatin1String("accepted") || k == QLatin1String("aceito")) {
        return SemanticTone::SteelBlue;
    }
    return std::nullopt;
}

BadgeColors colorsForTone(SemanticTone tone, const QPalette& pal) {
    const SemanticStyle st = semanticStyle(tone, pal);
    return {st.bg, st.fg, st.bevelLight, st.bevelDark};
}

QFont badgeFontFor(const QFont& base) {
    QFont f = AppSettings::makeBoldFont(base);
    if (f.pointSizeF() > 8.0) {
        f.setPointSizeF(std::max(8.0, f.pointSizeF() - 0.5));
    }
    return f;
}

} // namespace

BeveledBadgeDelegate::BeveledBadgeDelegate(QObject* parent)
    : QStyledItemDelegate(parent) {}

BeveledBadgeDelegate::BeveledBadgeDelegate(BadgeMode mode, QObject* parent)
    : QStyledItemDelegate(parent),
      m_mode(mode) {}

void BeveledBadgeDelegate::drawBeveledBadge(QPainter* p,
                                            const QRect& rect,
                                            const QString& text,
                                            const QFont& font,
                                            const QPalette& pal,
                                            BadgeMode mode) {
    if (!p || !rect.isValid() || rect.width() <= 2 || rect.height() <= 2) {
        return;
    }

    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    const auto tone = resolveTone(trimmed, mode);
    const BadgeColors colors = colorsForTone(tone.value_or(SemanticTone::NeutralGray), pal);

    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);

    // Classic 0px-radius fill with crisp 1px raised 3D bevel
    p->fillRect(rect, colors.bg);

    p->setPen(colors.bevelLight);
    p->drawLine(rect.left(), rect.top(), rect.right() - 1, rect.top());
    p->drawLine(rect.left(), rect.top(), rect.left(), rect.bottom() - 1);

    p->setPen(colors.bevelDark);
    p->drawLine(rect.left(), rect.bottom(), rect.right(), rect.bottom());
    p->drawLine(rect.right(), rect.top(), rect.right(), rect.bottom());

    const QFont bFont = badgeFontFor(font);
    p->setRenderHint(QPainter::TextAntialiasing, true);
    p->setFont(bFont);
    p->setPen(colors.fg);

    const QRect textRect = rect.adjusted(4, 0, -4, 0);
    const QFontMetrics fm(bFont);
    const QString elided = fm.elidedText(trimmed, Qt::ElideRight, std::max(0, textRect.width()));
    p->drawText(textRect, Qt::AlignCenter | Qt::TextSingleLine, elided);

    p->restore();
}

void BeveledBadgeDelegate::paint(QPainter* painter,
                                 const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const {
    const QString text = index.data(Qt::DisplayRole).toString().trimmed();
    if (isEmptyOrDash(text)) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const auto tone = resolveTone(text, m_mode);
    if (!tone.has_value()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);

    const BadgeColors colors = colorsForTone(*tone, opt.palette);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);

    // Full-cell flat solid fill (no bevel, no inset)
    painter->fillRect(option.rect, colors.bg);

    if (option.state & QStyle::State_Selected) {
        QColor sel = opt.palette.highlight().color();
        sel.setAlpha(64);
        painter->fillRect(option.rect, sel);
    }

    // Crisp black or white text based on background luminance; regular font matching other cells
    const double lum = 0.299 * colors.bg.red() + 0.587 * colors.bg.green() + 0.114 * colors.bg.blue();
    const QColor textCol = (lum < 140.0) ? QColor(Qt::white) : QColor(Qt::black);

    painter->setRenderHint(QPainter::TextAntialiasing, true);
    painter->setFont(opt.font);
    painter->setPen(textCol);

    const QRect textRect = option.rect.adjusted(6, 0, -6, 0);
    const QFontMetrics fm(opt.font);
    const QString elided = fm.elidedText(text, Qt::ElideRight, std::max(0, textRect.width()));
    painter->drawText(textRect, Qt::AlignCenter | Qt::TextSingleLine, elided);

    painter->restore();
}

QSize BeveledBadgeDelegate::sizeHint(const QStyleOptionViewItem& option,
                                     const QModelIndex& index) const {
    const QSize base = QStyledItemDelegate::sizeHint(option, index);
    const QString text = index.data(Qt::DisplayRole).toString().trimmed();
    if (isEmptyOrDash(text)) {
        return base;
    }

    const QFontMetrics fm(option.font);
    const int minW = fm.horizontalAdvance(text) + 14;
    const int minH = fm.height() + 4;
    return QSize(std::max(base.width(), minW), std::max(base.height(), minH));
}

} // namespace plm
