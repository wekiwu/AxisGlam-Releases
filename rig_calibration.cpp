// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "rig_calibration.h"
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <cmath>

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
#  include <opencv2/core.hpp>
#  include <opencv2/imgproc.hpp>
#  include <opencv2/calib3d.hpp>
#  include <QImageReader>
#endif

namespace laserapp {

// ─────────────────────────────────────────────────────────────────────────────
// CameraIntrinsics helpers
// ─────────────────────────────────────────────────────────────────────────────
#ifdef LASERAPP_USE_PHOTOGRAMMETRY
cv::Mat CameraIntrinsics::K() const
{
    return (cv::Mat_<double>(3,3) << fx, 0, cx,
                                      0, fy, cy,
                                      0,  0, 1.0);
}
cv::Mat CameraIntrinsics::distCoeffs() const
{
    return (cv::Mat_<double>(4,1) << k1, k2, 0.0, 0.0);
}
cv::Mat CameraExtrinsic::Rcv() const
{
    cv::Mat m(3, 3, CV_64F);
    for (int i = 0; i < 9; ++i) m.at<double>(i/3, i%3) = R[i];
    return m;
}
cv::Mat CameraExtrinsic::Tcv() const
{
    return (cv::Mat_<double>(3,1) << T[0], T[1], T[2]);
}
#endif

double CameraExtrinsic::baselineMm() const
{
    return std::sqrt(T[0]*T[0] + T[1]*T[1] + T[2]*T[2]);
}

// ─────────────────────────────────────────────────────────────────────────────
// JSON serialization
// ─────────────────────────────────────────────────────────────────────────────
static QJsonArray arrFromDoubles(const double *d, int n)
{
    QJsonArray a;
    for (int i = 0; i < n; ++i) a.append(d[i]);
    return a;
}
static void doublesFromArr(const QJsonArray &a, double *d, int n)
{
    for (int i = 0; i < n && i < a.size(); ++i) d[i] = a[i].toDouble();
}

QJsonObject RigCalibration::toJson() const
{
    QJsonObject root;
    root[QStringLiteral("version")]    = 1;
    root[QStringLiteral("createdAt")]  = createdAt;
    QJsonArray cams, exts;
    for (const auto &c : cameras) {
        QJsonObject o;
        o[QStringLiteral("fx")] = c.fx; o[QStringLiteral("fy")] = c.fy;
        o[QStringLiteral("cx")] = c.cx; o[QStringLiteral("cy")] = c.cy;
        o[QStringLiteral("k1")] = c.k1; o[QStringLiteral("k2")] = c.k2;
        o[QStringLiteral("w")]  = c.imageWidth;
        o[QStringLiteral("h")]  = c.imageHeight;
        cams.append(o);
    }
    for (const auto &e : extrinsics) {
        QJsonObject o;
        o[QStringLiteral("R")] = arrFromDoubles(e.R.data(), 9);
        o[QStringLiteral("T")] = arrFromDoubles(e.T.data(), 3);
        exts.append(o);
    }
    root[QStringLiteral("cameras")]    = cams;
    root[QStringLiteral("extrinsics")] = exts;
    return root;
}

RigCalibration RigCalibration::fromJson(const QJsonObject &obj)
{
    RigCalibration r;
    r.createdAt = obj[QStringLiteral("createdAt")].toString();
    const QJsonArray cams = obj[QStringLiteral("cameras")].toArray();
    const QJsonArray exts = obj[QStringLiteral("extrinsics")].toArray();
    for (const QJsonValue &v : cams) {
        const QJsonObject o = v.toObject();
        CameraIntrinsics c;
        c.fx = o[QStringLiteral("fx")].toDouble();
        c.fy = o[QStringLiteral("fy")].toDouble();
        c.cx = o[QStringLiteral("cx")].toDouble();
        c.cy = o[QStringLiteral("cy")].toDouble();
        c.k1 = o[QStringLiteral("k1")].toDouble();
        c.k2 = o[QStringLiteral("k2")].toDouble();
        c.imageWidth  = o[QStringLiteral("w")].toInt();
        c.imageHeight = o[QStringLiteral("h")].toInt();
        r.cameras.append(c);
    }
    for (const QJsonValue &v : exts) {
        const QJsonObject o = v.toObject();
        CameraExtrinsic e;
        doublesFromArr(o[QStringLiteral("R")].toArray(), e.R.data(), 9);
        doublesFromArr(o[QStringLiteral("T")].toArray(), e.T.data(), 3);
        r.extrinsics.append(e);
    }
    r.valid = (r.cameras.size() >= 2 &&
               r.cameras.size() == r.extrinsics.size() &&
               r.cameras[0].isValid());
    return r;
}

bool RigCalibration::save(const QString &path, QString *errOut) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errOut) *errOut = QStringLiteral("Cannot write: ") + path;
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson());
    return true;
}

RigCalibration RigCalibration::load(const QString &path, QString *errOut)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errOut) *errOut = QStringLiteral("Cannot read: ") + path;
        return {};
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (doc.isNull()) {
        if (errOut) *errOut = QStringLiteral("JSON parse error: ") + pe.errorString();
        return {};
    }
    return fromJson(doc.object());
}

// ─────────────────────────────────────────────────────────────────────────────
// Board calibration via OpenCV checkerboard (calib3d)
// ─────────────────────────────────────────────────────────────────────────────
#ifdef LASERAPP_USE_PHOTOGRAMMETRY

/// Load an image file → CV_8UC1 grayscale.
static cv::Mat loadGray(const QString &path)
{
    QImageReader rdr(path);
    rdr.setAutoTransform(true);
    const QImage qi = rdr.read();
    if (qi.isNull()) return {};
    const QImage g = qi.convertToFormat(QImage::Format_Grayscale8);
    cv::Mat m(g.height(), g.width(), CV_8UC1);
    for (int r = 0; r < g.height(); ++r)
        memcpy(m.ptr(r), g.constScanLine(r), (size_t)g.width());
    return m;
}

RigCalibration RigCalibration::calibrate(
    const QVector<QVector<QString>> &imageSets,
    int    numCameras,
    double markerSizeMm,
    QString *errorOut)
{
    if (imageSets.isEmpty() || numCameras < 2) {
        if (errorOut) *errorOut = QStringLiteral("Need ≥2 cameras and ≥1 position");
        return {};
    }
    for (const auto &s : imageSets) {
        if (s.size() != numCameras) {
            if (errorOut) *errorOut = QStringLiteral(
                "Each position set must have exactly %1 images").arg(numCameras);
            return {};
        }
    }

    // ── Checkerboard calibration (9×6 inner corners, calib3d only) ────────────
    // Print a standard 10×7 checkerboard (9 inner corners wide, 6 tall).
    // squareSizeMm = physical side length of one square, measured with calipers.
    // We use findChessboardCornersSB (OpenCV 4.0+) — more robust than the classic
    // version: handles blurred prints, partial occlusion, and lens distortion.
    const cv::Size boardSize(9, 6);  // interior corners
    const float squareSz = float(markerSizeMm);  // parameter reused as squareSizeMm

    // Pre-build the fixed 3-D object points for one board pose.
    std::vector<cv::Point3f> boardObjPts;
    boardObjPts.reserve(boardSize.width * boardSize.height);
    for (int row = 0; row < boardSize.height; ++row)
        for (int col = 0; col < boardSize.width; ++col)
            boardObjPts.emplace_back(col * squareSz, row * squareSz, 0.0f);

    // Per-camera: accumulated 2D corner vectors + replicated 3D object points.
    QVector<std::vector<std::vector<cv::Point2f>>> allCornersPerCam(numCameras);
    QVector<std::vector<std::vector<cv::Point3f>>> allObjPtsPerCam(numCameras);
    cv::Size imgSize;  // set on first valid detection

    for (int pos = 0; pos < imageSets.size(); ++pos) {
        for (int cam = 0; cam < numCameras; ++cam) {
            cv::Mat gray = loadGray(imageSets[pos][cam]);
            if (gray.empty()) {
                if (errorOut) *errorOut = QStringLiteral("Cannot load: ") + imageSets[pos][cam];
                return {};
            }
            if (imgSize.width == 0) imgSize = gray.size();

            std::vector<cv::Point2f> corners;
            const bool found = cv::findChessboardCornersSB(
                gray, boardSize, corners,
                cv::CALIB_CB_EXHAUSTIVE | cv::CALIB_CB_ACCURACY);
            if (!found || (int)corners.size() != boardSize.area()) continue;

            allCornersPerCam[cam].push_back(corners);
            allObjPtsPerCam[cam].push_back(boardObjPts);
        }
    }

    // Check minimum observations per camera.
    for (int cam = 0; cam < numCameras; ++cam) {
        if ((int)allCornersPerCam[cam].size() < 3) {
            if (errorOut) *errorOut = QStringLiteral(
                "Camera %1 found the checkerboard in fewer than 3 positions. "
                "Ensure all 9×6 inner corners are visible and the board is flat.").arg(cam);
            return {};
        }
    }

    // ── Per-camera intrinsic calibration ─────────────────────────────────────
    RigCalibration result;
    QVector<cv::Mat> camKs(numCameras), camDs(numCameras), camRvecs(numCameras), camTvecs(numCameras);

    for (int cam = 0; cam < numCameras; ++cam) {
        cv::Mat K = cv::Mat::eye(3, 3, CV_64F);
        K.at<double>(0,0) = imgSize.width;   // initial f guess
        K.at<double>(1,1) = imgSize.width;
        K.at<double>(0,2) = imgSize.width  * 0.5;
        K.at<double>(1,2) = imgSize.height * 0.5;
        cv::Mat dist = cv::Mat::zeros(4, 1, CV_64F);

        std::vector<cv::Mat> rvecs, tvecs;
        const double rpe = cv::calibrateCamera(
            allObjPtsPerCam[cam],
            allCornersPerCam[cam],
            imgSize, K, dist, rvecs, tvecs,
            cv::CALIB_USE_INTRINSIC_GUESS |
            cv::CALIB_FIX_ASPECT_RATIO    |
            cv::CALIB_FIX_K3              |
            cv::CALIB_ZERO_TANGENT_DIST
        );
        Q_UNUSED(rpe)

        // Clamp distortion to physical range.
        dist.at<double>(0) = std::clamp(dist.at<double>(0), -0.6, 0.6);
        dist.at<double>(1) = std::clamp(dist.at<double>(1), -0.3, 0.3);

        CameraIntrinsics ci;
        ci.fx = K.at<double>(0,0); ci.fy = K.at<double>(1,1);
        ci.cx = K.at<double>(0,2); ci.cy = K.at<double>(1,2);
        ci.k1 = dist.at<double>(0); ci.k2 = dist.at<double>(1);
        ci.imageWidth  = imgSize.width;
        ci.imageHeight = imgSize.height;
        result.cameras.append(ci);
        camKs[cam] = K.clone(); camDs[cam] = dist.clone();
    }

    // Camera 0 is identity. Compute extrinsics for cameras 1..N-1 via
    // stereoCalibrate against camera 0 on positions where both saw the board.
    result.extrinsics.resize(numCameras);
    // Camera 0: identity extrinsic.
    result.extrinsics[0].R = {1,0,0, 0,1,0, 0,0,1};
    result.extrinsics[0].T = {0,0,0};

    for (int cam = 1; cam < numCameras; ++cam) {
        // Find positions where both cam0 AND cam detected the board.
        std::vector<std::vector<cv::Point3f>> commonObj;
        std::vector<std::vector<cv::Point2f>> pts0, ptsC;

        for (int pos = 0; pos < imageSets.size(); ++pos) {
            // Re-run detection for cam0 and camC to get per-position pair.
            cv::Mat gray0 = loadGray(imageSets[pos][0]);
            cv::Mat grayC = loadGray(imageSets[pos][cam]);
            if (gray0.empty() || grayC.empty()) continue;

            std::vector<cv::Point2f> corners0, cornersC;
            const bool f0 = cv::findChessboardCornersSB(
                gray0, boardSize, corners0,
                cv::CALIB_CB_EXHAUSTIVE | cv::CALIB_CB_ACCURACY);
            const bool fc = cv::findChessboardCornersSB(
                grayC, boardSize, cornersC,
                cv::CALIB_CB_EXHAUSTIVE | cv::CALIB_CB_ACCURACY);
            if (!f0 || !fc) continue;
            if ((int)corners0.size() != boardSize.area()) continue;

            commonObj.push_back(boardObjPts);
            pts0.push_back(corners0);
            ptsC.push_back(cornersC);
        }

        if ((int)commonObj.size() < 3) {
            if (errorOut) *errorOut = QStringLiteral(
                "Insufficient common board positions for cameras 0 and %1. "
                "Ensure both cameras see the full board simultaneously.").arg(cam);
            return {};
        }

        cv::Mat R, T, E, F;
        cv::stereoCalibrate(
            commonObj, pts0, ptsC,
            camKs[0], camDs[0], camKs[cam], camDs[cam],
            imgSize, R, T, E, F,
            cv::CALIB_FIX_INTRINSIC   // intrinsics already calibrated above
        );

        // T is in markerSizeMm units — exactly what we want for the scale anchor.
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                result.extrinsics[cam].R[r*3+c] = R.at<double>(r,c);
        for (int i = 0; i < 3; ++i)
            result.extrinsics[cam].T[i] = T.at<double>(i);
    }

    result.createdAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    result.valid = true;
    return result;
}

#else // !LASERAPP_USE_PHOTOGRAMMETRY

RigCalibration RigCalibration::calibrate(
    const QVector<QVector<QString>> &,
    int, double, QString *errorOut)
{
    if (errorOut) *errorOut = QStringLiteral(
        "Rig calibration requires OpenCV (LASERAPP_USE_PHOTOGRAMMETRY).");
    return {};
}

#endif // LASERAPP_USE_PHOTOGRAMMETRY

} // namespace laserapp
