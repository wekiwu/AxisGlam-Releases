// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "pcb_autorouter.h"
#include <QString>

namespace laserapp {

/**
 * Writes a PcbBoard's Gerber/NC-Drill data to files on disk.
 *
 * Uses GerberExporter::exportAll() (from pcb_autorouter.h) to produce
 * in-memory byte arrays, then writes them to the given output directory.
 *
 * Output files (using <stem> as base name):
 *   <stem>_copper_top.gtl       — Top copper (RS-274X)
 *   <stem>_copper_bot.gbl       — Bottom copper (RS-274X)
 *   <stem>_silkscreen_top.gto   — Top silkscreen (RS-274X)
 *   <stem>_outline.gko          — Board outline (RS-274X)
 *   <stem>.drl                  — NC Drill (Excellon)
 */
class GerberFileWriter
{
public:
    GerberFileWriter() = delete; // all-static utility class

    /**
     * Export the board to Gerber + drill files in outputDir.
     * @return true on full success, false if any file write failed.
     */
    static bool exportBoard(const PcbBoard &board,
                            const QString  &outputDir,
                            const QString  &stem);
};

} // namespace laserapp
