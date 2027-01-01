#pragma once

#include <QColor>
#include <QPalette>

namespace plm {

// Single source of truth for semantic colors across Tags, Tables, Kanban, and Calendar.
enum class SemanticTone {
    Crimson,     // #800000 — P1-Critical / Overdue / Fail / Missing
    Burgundy,    // #8E1B54 — Blocked auto-tag
    Amber,       // #FF9800 — InReview / AtRisk / High Risk / Standard Tasks
    Yellow,      // #FFCC00 — P2-High / New / Triaged / Due Soon / Sprints
    MintGreen,   // #008000 — Resolved / Verified / P4-Low / Pass / Approved / Completed
    Teal,        // #008080 — Ready / Untraced auto-tag
    SteelBlue,   // #000099 — InProgress / P3-Medium / Milestones / Unassigned auto-tag
    Plum,        // #5B2182 — Suspect Link auto-tag
    Slate,       // #4A586A — Stale auto-tag
    MediumGray,  // #808080 — Deferred / Draft / NotRun
    Charcoal,    // #404040 — Closed
    NeutralGray  // #DDDDD9 — Manual tags / neutral fallback
};

struct SemanticStyle {
    QColor bg;
    QColor fg;         // Contrasting black or white text
    QColor bevelLight; // Classic 3D top/left highlight
    QColor bevelDark;  // Classic 3D bottom/right shadow
    QColor iconFill;   // Inner fill for diagonal tag / semantic icons
    QColor iconStroke; // Outline for diagonal tag / semantic icons
};

inline QColor contrastingTextColor(const QColor& bg) {
    const double lum = 0.299 * bg.red() + 0.587 * bg.green() + 0.114 * bg.blue();
    return (lum < 140.0) ? QColor(Qt::white) : QColor(Qt::black);
}

inline QColor semanticTextColor(SemanticTone tone, const QPalette& pal) {
    const bool dark = pal.color(QPalette::Base).lightness() < 128;
    switch (tone) {
    case SemanticTone::Crimson:
        return dark ? QColor(240, 106, 106) : QColor(186, 40, 40);
    case SemanticTone::Burgundy:
        return dark ? QColor(244, 114, 182) : QColor(158, 28, 91);
    case SemanticTone::Amber:
        return dark ? QColor(255, 169, 77) : QColor(192, 86, 0);
    case SemanticTone::Plum:
        return dark ? QColor(192, 132, 252) : QColor(107, 33, 168);
    case SemanticTone::Yellow:
        return dark ? QColor(250, 204, 21) : QColor(154, 103, 0);
    case SemanticTone::Teal:
        return dark ? QColor(77, 212, 212) : QColor(0, 110, 110);
    case SemanticTone::SteelBlue:
        return dark ? QColor(122, 167, 255) : QColor(29, 78, 216);
    case SemanticTone::Slate:
        return dark ? QColor(154, 165, 177) : QColor(82, 96, 109);
    default:
        return pal.color(QPalette::Text);
    }
}

inline QColor overdueTextColor(const QPalette& pal) {
    return semanticTextColor(SemanticTone::Crimson, pal);
}

inline SemanticStyle semanticStyle(SemanticTone tone, const QPalette& pal) {
    const bool dark = pal.color(QPalette::Base).lightness() < 128;

    auto make = [](const QColor& bg,
                   const QColor& bevelLight,
                   const QColor& bevelDark,
                   const QColor& iconFill,
                   const QColor& iconStroke) -> SemanticStyle {
        return {bg, contrastingTextColor(bg), bevelLight, bevelDark, iconFill, iconStroke};
    };

    switch (tone) {
    case SemanticTone::Crimson:
        return make(QColor(0x80, 0x00, 0x00), QColor(0xB8, 0x33, 0x33), QColor(0x46, 0x00, 0x00),
                    QColor(0xE1, 0x3A, 0x3A), QColor(0xFF, 0xD2, 0xD2));

    case SemanticTone::Burgundy:
        return make(QColor(0x8E, 0x1B, 0x54), QColor(0xC2, 0x4B, 0x86), QColor(0x52, 0x0A, 0x2E),
                    QColor(0xE8, 0x5D, 0xA2), QColor(0xFF, 0xD6, 0xEB));

    case SemanticTone::Amber:
        return make(QColor(0xFF, 0x98, 0x00), QColor(0xFF, 0xC4, 0x66), QColor(0xA8, 0x60, 0x00),
                    QColor(0xFF, 0xB8, 0x4D), QColor(0x70, 0x3E, 0x00));

    case SemanticTone::Yellow:
        return make(QColor(0xFF, 0xCC, 0x00), QColor(0xFF, 0xE6, 0x7A), QColor(0xB0, 0x8A, 0x00),
                    QColor(0xFF, 0xDE, 0x59), QColor(0x7A, 0x5E, 0x00));

    case SemanticTone::MintGreen:
        return make(QColor(0x00, 0x80, 0x00), QColor(0x38, 0xB0, 0x38), QColor(0x00, 0x4A, 0x00),
                    QColor(0x4C, 0xC9, 0x4C), QColor(0xD8, 0xFA, 0xD8));

    case SemanticTone::Teal:
        return make(QColor(0x00, 0x80, 0x80), QColor(0x38, 0xB0, 0xB0), QColor(0x00, 0x4A, 0x4A),
                    QColor(0x4C, 0xC9, 0xC9), QColor(0xD8, 0xFA, 0xFA));

    case SemanticTone::SteelBlue:
        return make(QColor(0x00, 0x00, 0x99), QColor(0x3B, 0x3B, 0xCC), QColor(0x00, 0x00, 0x54),
                    QColor(0x66, 0x66, 0xEE), QColor(0xDC, 0xDC, 0xFF));

    case SemanticTone::Plum:
        return make(QColor(0x5B, 0x21, 0x82), QColor(0x8A, 0x54, 0xB4), QColor(0x34, 0x10, 0x4E),
                    QColor(0xC0, 0x84, 0xFC), QColor(0xF3, 0xE8, 0xFF));

    case SemanticTone::Slate:
        return make(QColor(0x4A, 0x58, 0x6A), QColor(0x70, 0x80, 0x94), QColor(0x2A, 0x34, 0x40),
                    QColor(0xA8, 0xB8, 0xCC), QColor(0xEB, 0xF2, 0xFA));

    case SemanticTone::MediumGray:
        return make(QColor(0x80, 0x80, 0x80), QColor(0xAA, 0xAA, 0xAA), QColor(0x4E, 0x4E, 0x4E),
                    QColor(0xB8, 0xB8, 0xB8), QColor(0xF0, 0xF0, 0xF0));

    case SemanticTone::Charcoal:
        return make(QColor(0x40, 0x40, 0x40), QColor(0x6E, 0x6E, 0x6E), QColor(0x1E, 0x1E, 0x1E),
                    QColor(0x88, 0x88, 0x88), QColor(0xE0, 0xE0, 0xE0));

    case SemanticTone::NeutralGray:
    default:
        return dark
            ? make(QColor(68, 72, 78),   QColor(96, 102, 110), QColor(38, 40, 44),  QColor(160, 166, 174),QColor(220, 224, 230))
            : make(QColor(221, 221, 217),QColor(245, 245, 243),QColor(132, 132, 128),QColor(180, 180, 176),QColor(88, 90, 94));
    }
}

} // namespace plm
