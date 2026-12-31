// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: config export sanitising (pure, unit-testable).

#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace ConfigExport {

// Remove every legacy uploadClientSecret line, however it is spaced
// or cased ("  UploadClientSecret \t = ..."), so an exported config
// can never carry the credential. All other lines are preserved
// exactly, including a single trailing newline: splitting and
// rejoining on '\n' neither adds a blank line per export nor eats
// the final newline.
inline QString stripUploadClientSecret(const QString& text)
{
    static const QRegularExpression secretLine(
      QStringLiteral(R"(^\s*uploadClientSecret\s*=)"),
      QRegularExpression::CaseInsensitiveOption);
    QStringList kept;
    for (const QString& line : text.split('\n')) {
        if (!secretLine.match(line).hasMatch()) {
            kept.append(line);
        }
    }
    return kept.join('\n');
}

} // namespace ConfigExport
