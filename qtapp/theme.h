// 统一配色与字体，让四个页面风格一致
#pragma once

#include <QColor>
#include <QFont>
#include <QString>

namespace Theme {

// 中性色
inline const QColor Bg          (0xF5, 0xF6, 0xF8);
inline const QColor Card        (0xFF, 0xFF, 0xFF);
inline const QColor Border      (0xE2, 0xE5, 0xEA);
inline const QColor Text        (0x1F, 0x29, 0x37);
inline const QColor TextDim     (0x6B, 0x72, 0x80);
inline const QColor TextFaint   (0x9C, 0xA3, 0xAF);

// 强调色
inline const QColor Accent      (0x25, 0x63, 0xEB);   // 主蓝
inline const QColor AccentDark  (0x1D, 0x4E, 0xD8);
inline const QColor Danger      (0xC0, 0x39, 0x2B);   // 最高概率
inline const QColor Success     (0x16, 0xA3, 0x4A);
inline const QColor Warn        (0xD9, 0x77, 0x06);

// 曲线配色
inline const QColor Series1     (0x25, 0x63, 0xEB);
inline const QColor Series2     (0x16, 0xA3, 0x4A);
inline const QColor Series3     (0xD9, 0x77, 0x06);

inline QFont uiFont(int pt = 10, bool bold = false)
{
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPointSize(pt);
    f.setBold(bold);
    return f;
}

inline QFont monoFont(int pt = 9)
{
    QFont f(QStringLiteral("Consolas"));
    f.setPointSize(pt);
    f.setStyleHint(QFont::Monospace);
    return f;
}

} // namespace Theme
