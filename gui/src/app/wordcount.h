#pragma once
#include <QString>

namespace rustaaja {
inline QString formatWordCount(qint64 count) {
    auto text = QString::number(count);
    const int firstDigit = count < 0 ? 1 : 0;
    for (auto pos = text.size() - 3; pos > firstDigit; pos -= 3)
        text.insert(pos, ' ');
    return text;
}
} // namespace rustaaja
