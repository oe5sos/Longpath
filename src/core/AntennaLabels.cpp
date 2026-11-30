#include "AntennaLabels.h"
#include "BoardCapabilities.h"

namespace Longpath {

QStringList antennaLabels(const BoardCapabilities& caps)
{
    if (!caps.hasAlex || caps.antennaInputCount < 1) {
        return {};
    }
    QStringList out;
    out.reserve(caps.antennaInputCount);
    for (int i = 1; i <= caps.antennaInputCount; ++i) {
        out << QStringLiteral("ANT%1").arg(i);
    }
    return out;
}

QStringList antennaLabelsFor(const BoardCapabilities& caps,
                             const SkuUiProfile& sku, bool rx)
{
    QStringList out;
    if (!caps.hasAlex && !caps.hasAlex2) { return out; }
    const int haupt = qMin(caps.antennaInputCount, 3);
    for (int i = 1; i <= haupt; ++i) {
        out << QStringLiteral("ANT%1").arg(i);
    }
    if (rx && caps.rxOnlyAntennaCount > 0) {
        const int n = qMin(static_cast<int>(sku.rxOnlyLabels.size()),
                           caps.rxOnlyAntennaCount);
        for (int i = 0; i < n; ++i) {
            const QString& l = sku.rxOnlyLabels[static_cast<size_t>(i)];
            if (!l.isEmpty()) { out << l; }
        }
    }
    return out;
}

std::array<QString, 3> rxOnlyLabels(const SkuUiProfile& sku)
{
    return sku.rxOnlyLabels;
}

} // namespace Longpath
