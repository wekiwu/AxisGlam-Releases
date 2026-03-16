// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

// ─── Shared camera utility functions ─────────────────────────────────────────
// Used by PhotoScanCameraPanel and MultiCameraSession.
// Header-only: all functions are inline with no external state.

#include <QImage>
#include <QString>

namespace laserapp {

// ─── Webcam FOV lookup ────────────────────────────────────────────────────────
// Webcams do not expose FOV through any standard USB/UVC, DirectShow, V4L2, or
// Qt 6 API. Qt's QCameraDevice has no fov/focalLength property.
// macOS AVFoundation is the only platform with a direct API; Android uses the
// Camera2 API (see android_camera_fov_bridge.h).
// For desktop webcams we match device description strings against published
// hardware specs for the most common models.
// Returns estimated HFOV (horizontal field of view) at widest setting in degrees,
// or 0.0 if the model is not in the table.
inline float fovForDevice(const QString &description)
{
    struct Entry { const char *frag; float hfov; };
    static const Entry kTable[] = {
        // Logitech
        { "BRIO 4K",          90.0f }, { "BRIO 500",         90.0f },
        { "BRIO 300",         70.0f }, { "C920",             78.0f },
        { "C922",             78.0f }, { "C930",             90.0f },
        { "C925",             78.0f }, { "C910",             78.0f },
        { "C270",             60.0f }, { "C310",             60.0f },
        { "C505",             60.0f }, { "C615",             78.0f },
        { "StreamCam",        78.0f }, { "MX Brio",          90.0f },
        // Microsoft
        { "LifeCam Cinema",   75.0f }, { "LifeCam HD",       68.5f },
        { "LifeCam Studio",   75.0f }, { "Microsoft Camera", 90.0f },
        { "Modern Webcam",    78.0f },
        // Razer
        { "Razer Kiyo Pro",  103.0f }, { "Razer Kiyo",       81.6f },
        // Elgato
        { "Facecam Pro",      90.0f }, { "Facecam",          84.0f },
        // AVerMedia
        { "PW315",            90.0f }, { "PW513",            94.0f },
        // Anker
        { "AnkerWork",        90.0f },
        // Jabra
        { "Jabra PanaCast",  180.0f }, { "Jabra Engage",     90.0f },
        // Laptop built-ins
        { "Integrated Camera",74.0f }, { "Integrated IR",    74.0f },
        { "HD Webcam",        70.0f }, { "HD Camera",        70.0f },
        { "FHD Webcam",       74.0f }, { "Front Camera",     70.0f },
    };
    const QString lower = description.toLower();
    for (const auto &e : kTable)
        if (lower.contains(QString::fromLatin1(e.frag).toLower()))
            return e.hfov;
    return 0.0f;
}

// ─── Elevation ring detection from image content ──────────────────────────────
// Estimates camera elevation ring (0=Low/−25°, 1=Mid/0°, 2=High/+25°) from
// the vertical centroid of per-row luminance variance in a captured frame.
// Downscales to 80×60 before analysis — fast enough to call on every capture.
inline int detectElevRingFromFrame(const QImage &frame)
{
    if (frame.isNull()) return 1;
    const QImage img = frame.scaled(80, 60, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                            .convertToFormat(QImage::Format_Grayscale8);
    const int w = img.width(), h = img.height();
    double sumVarY = 0.0, totalVar = 0.0;
    for (int y = 0; y < h; ++y) {
        const uchar *row = img.constScanLine(y);
        double mean = 0.0;
        for (int x = 0; x < w; ++x) mean += row[x];
        mean /= w;
        double var = 0.0;
        for (int x = 0; x < w; ++x) { const double d = row[x] - mean; var += d * d; }
        sumVarY  += var * y;
        totalVar += var;
    }
    if (totalVar < 1.0) return 1;
    const double centroid = (sumVarY / totalVar) / h;
    if (centroid < 0.40) return 2;   // subject in upper half → aimed down → High
    if (centroid > 0.60) return 0;   // subject in lower half → aimed up  → Low
    return 1;
}

} // namespace laserapp
