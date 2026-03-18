// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gerber_exporter.h"

#include <QDir>
#include <QFile>
#include <QPair>
#include <QVector>

namespace laserapp {

bool GerberFileWriter::exportBoard(const PcbBoard &board,
                                    const QString  &outputDir,
                                    const QString  &stem)
{
    QDir dir(outputDir);
    if (!dir.exists() && !dir.mkpath(outputDir))
        return false;

    // Use the in-memory Gerber generator from pcb_autorouter
    const GerberExporter::GerberFileSet files = GerberExporter::exportAll(board);

    bool ok = true;
    // (filename, content) pairs — iterate directly
    const QVector<QPair<QString, QByteArray>> layerFiles = {
        { stem + QStringLiteral("_copper_top.gtl"),     files.layerFiles.value(PcbLayer::TopCopper) },
        { stem + QStringLiteral("_copper_bot.gbl"),     files.layerFiles.value(PcbLayer::BottomCopper) },
        { stem + QStringLiteral("_silkscreen_top.gto"), files.layerFiles.value(PcbLayer::TopSilkscreen) },
        { stem + QStringLiteral("_outline.gko"),        files.layerFiles.value(PcbLayer::BoardOutline) },
    };

    for (const auto &entry : layerFiles) {
        if (entry.second.isEmpty()) continue;
        QFile f(dir.filePath(entry.first));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(entry.second);
        } else {
            ok = false;
        }
    }

    if (!files.drillFile.isEmpty()) {
        QFile drill(dir.filePath(stem + QStringLiteral(".drl")));
        if (drill.open(QIODevice::WriteOnly | QIODevice::Truncate))
            drill.write(files.drillFile);
        else
            ok = false;
    }

    return ok;
}

} // namespace laserapp
