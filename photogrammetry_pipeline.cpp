#include "pch.h"
#include "photogrammetry_pipeline.h"
#include "marching_cubes_surface.h"

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
#  include <opencv2/core.hpp>
#  include <opencv2/imgproc.hpp>
#  include <opencv2/features2d.hpp>
#  include <opencv2/calib3d.hpp>
#endif

#ifdef LASERAPP_USE_ONNXRUNTIME
#  include "ai/ai_model_runner.h"
#endif

#ifndef M_PI
static constexpr double M_PI = 3.14159265358979323846;
#endif

namespace laserapp {

// ─────────────────────────────────────────────────────────────────────────────
bool isPhotogrammetryAvailable()
{
#ifdef LASERAPP_USE_PHOTOGRAMMETRY
    return true;
#else
    return false;
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
TriangleMesh singleImageToMesh(const QImage              &image,
                                const PhotogrammetryParams &params,
                                QString                   *errorOut)
{
#ifdef LASERAPP_USE_ONNXRUNTIME
    QString err;
    const QImage depthMap = laserapp::ai::AiModelRunner::instance().estimateDepth(image, &err);
    if (depthMap.isNull()) {
        if (errorOut) *errorOut = QStringLiteral("Depth estimation failed: ") + err;
        return {};
    }
    auto pts = depthMapToPointCloud(depthMap, params.depthFovDeg, params.depthRange);
    if (pts.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No points from depth map");
        return {};
    }
    return pointCloudToMesh(pts, params.meshResolution);
#else
    (void)image;
    (void)params;
    if (errorOut) *errorOut = QStringLiteral(
        "Single-image 3D requires ONNX Runtime (Windows desktop only). "
        "Please install OpenCV to enable multi-photo SfM on this platform.");
    return {};
#endif
}

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
// ── OpenCV SfM pipeline ───────────────────────────────────────────────────────
//
// Strategy: incremental SfM with scale-consistent global poses.
//
//  1. Initialise with pair 0↔1 using recoverPose (unit-translation world scale).
//  2. For every subsequent image i+1:
//     a. Match image i descriptors against image i+1.
//     b. Find which matched keypoints in image i already have a 3D world point
//        (from prior triangulation).  These 2D↔3D correspondences feed solvePnP,
//        which recovers the pose of image i+1 in the WORLD frame — with the
//        correct scale, because the 3D points already carry it.
//     c. Triangulate newly matched inlier correspondences and add them to the
//        world point cloud.
//  3. Loop-closure: after all sequential pairs, also match image N-1 ↔ image 0
//     and triangulate (both poses are now world-frame, so this is free).
//  4. Outlier filter: remove points > 3σ from the centroid in any axis.

struct CameraPose {
    cv::Mat R;   // 3×3 world-to-camera rotation   (CV_64F)
    cv::Mat t;   // 3×1 world-to-camera translation (CV_64F)
    bool valid = false;
};

// Build a 3×4 projection matrix P = K * [R | t].
static cv::Mat buildP(const cv::Mat &K, const CameraPose &pose)
{
    cv::Mat Rt(3, 4, CV_64F, cv::Scalar(0.0));
    pose.R.copyTo(Rt(cv::Rect(0, 0, 3, 3)));
    pose.t.copyTo(Rt(cv::Rect(3, 0, 1, 3)));
    return K * Rt;
}

/// Rescale image so longest edge ≤ maxEdge. Returns scale factor (1.0 if no change).
static cv::Mat downscale(const cv::Mat &src, int maxEdge, double *scaleOut)
{
    const int longest = std::max(src.cols, src.rows);
    if (longest <= maxEdge) {
        if (scaleOut) *scaleOut = 1.0;
        return src;
    }
    const double s = double(maxEdge) / longest;
    cv::Mat dst;
    cv::resize(src, dst, cv::Size(), s, s, cv::INTER_AREA);
    if (scaleOut) *scaleOut = s;
    return dst;
}

/// Convert a Qt image to a downscaled OpenCV grayscale Mat.
static cv::Mat qtToGray(const QImage &qimg, int maxEdge, double *scaleOut)
{
    const QImage gray = qimg.convertToFormat(QImage::Format_Grayscale8);
    cv::Mat full(gray.height(), gray.width(), CV_8UC1);
    for (int r = 0; r < gray.height(); ++r)
        memcpy(full.ptr(r), gray.constScanLine(r), (size_t)gray.width());
    return downscale(full, maxEdge, scaleOut);
}

/// Add valid triangulated points from a 4×N homogeneous matrix to `cloud`.
/// Points behind the camera (z≤0) or at near-infinity are discarded.
static void appendTriangulated(const cv::Mat &pts4D,
                                const CameraPose &pose,
                                QVector<QVector3D> &cloud)
{
    // Precompute camera centre in world space for depth check: C = -R' * t
    const cv::Mat R_inv = pose.R.t();
    const cv::Mat C = -R_inv * pose.t;

    for (int j = 0; j < pts4D.cols; ++j) {
        const double w = pts4D.at<double>(3, j);
        if (std::abs(w) < 1e-10) continue;
        const double wx = pts4D.at<double>(0, j) / w;
        const double wy = pts4D.at<double>(1, j) / w;
        const double wz = pts4D.at<double>(2, j) / w;

        // Depth in camera space: d = R[2] · (X - C)
        const double dx = wx - C.at<double>(0);
        const double dy = wy - C.at<double>(1);
        const double dz = wz - C.at<double>(2);
        const double depth = pose.R.at<double>(2,0)*dx
                           + pose.R.at<double>(2,1)*dy
                           + pose.R.at<double>(2,2)*dz;

        if (depth > 0.0 && depth < 1e5)
            cloud.append(QVector3D(float(wx), float(wy), float(wz)));
    }
}

/// Remove statistical outliers: keep points within `sigmas` std-deviations
/// from the centroid in each axis independently.
static QVector<QVector3D> removeOutliers(const QVector<QVector3D> &pts, double sigmas = 3.0)
{
    if (pts.size() < 8) return pts;

    // Compute per-axis mean and std
    double meanX = 0, meanY = 0, meanZ = 0;
    for (const auto &p : pts) { meanX += p.x(); meanY += p.y(); meanZ += p.z(); }
    const double inv = 1.0 / pts.size();
    meanX *= inv; meanY *= inv; meanZ *= inv;

    double varX = 0, varY = 0, varZ = 0;
    for (const auto &p : pts) {
        varX += (p.x()-meanX)*(p.x()-meanX);
        varY += (p.y()-meanY)*(p.y()-meanY);
        varZ += (p.z()-meanZ)*(p.z()-meanZ);
    }
    const double stdX = std::sqrt(varX * inv);
    const double stdY = std::sqrt(varY * inv);
    const double stdZ = std::sqrt(varZ * inv);

    const double limX = sigmas * stdX;
    const double limY = sigmas * stdY;
    const double limZ = sigmas * stdZ;

    QVector<QVector3D> out;
    out.reserve(pts.size());
    for (const auto &p : pts) {
        if (std::abs(p.x()-meanX) <= limX &&
            std::abs(p.y()-meanY) <= limY &&
            std::abs(p.z()-meanZ) <= limZ)
            out.append(p);
    }
    return out;
}

/// Match two descriptor sets, sort by distance, keep top `maxKeep`.
/// Returns empty if fewer than `minMatches` survive.
static std::vector<cv::DMatch> matchDescriptors(
    const cv::Ptr<cv::BFMatcher> &matcher,
    const cv::Mat &descA,
    const cv::Mat &descB,
    int maxKeep,
    int minMatches)
{
    if (descA.empty() || descB.empty()) return {};
    std::vector<cv::DMatch> m;
    matcher->match(descA, descB, m);
    if ((int)m.size() < minMatches) return {};
    std::sort(m.begin(), m.end(),
              [](const cv::DMatch &a, const cv::DMatch &b){ return a.distance < b.distance; });
    if ((int)m.size() > maxKeep) m.resize(maxKeep);
    return m;
}

static QVector<QVector3D> runSfMPipeline(
    const QVector<QString>      &imagePaths,
    const PhotogrammetryParams   &params,
    PhotogrammetryProgressFn      progress,
    QString                      *errorOut)
{
    const int N = imagePaths.size();
    if (N < 2) {
        if (errorOut) *errorOut = QStringLiteral("Need at least 2 photos for SfM");
        return {};
    }

    // Steps: load(1) + K(1) + features(N) + init-pair(1) + images-2..N-1(N-2) + loop-close(1) + outlier(1) = N+4
    const int totalSteps = N + 4;
    int step = 0;
    const auto report = [&](const QString &msg) {
        if (progress) progress({++step, totalSteps, msg});
    };

    // ── Load & downscale images ───────────────────────────────────────────────
    // Phone photos are commonly 10-50 MP. Rescale to ≤1920px for sane perf.
    constexpr int kMaxEdge = 1920;
    report(QStringLiteral("Loading images…"));
    QVector<cv::Mat>   grays(N);
    QVector<double>    scales(N, 1.0);   // downsample factors per image
    for (int i = 0; i < N; ++i) {
        const QImage qi(imagePaths[i]);
        if (qi.isNull()) {
            if (errorOut) *errorOut = QStringLiteral("Cannot load: ") + imagePaths[i];
            return {};
        }
        grays[i] = qtToGray(qi, kMaxEdge, &scales[i]);
    }

    // ── Intrinsic matrix (shared across all images) ───────────────────────────
    // Use width of the (already-downscaled) first image.
    report(QStringLiteral("Estimating camera intrinsics…"));
    const cv::Size imgSize = grays[0].size();
    const double fx = imgSize.width / (2.0 * std::tan(params.depthFovDeg * M_PI / 360.0));
    const cv::Mat K = (cv::Mat_<double>(3, 3) << fx, 0, imgSize.width  * 0.5,
                                                  0, fx, imgSize.height * 0.5,
                                                  0, 0,  1.0);

    // ── Detect ORB features in all images ────────────────────────────────────
    auto orb = cv::ORB::create(params.maxFeatures);
    QVector<std::vector<cv::KeyPoint>> allKps(N);
    QVector<cv::Mat>                   allDesc(N);
    for (int i = 0; i < N; ++i) {
        report(QStringLiteral("Detecting features in image %1 of %2…").arg(i+1).arg(N));
        orb->detectAndCompute(grays[i], cv::noArray(), allKps[i], allDesc[i]);
    }

    // ── Initialise: pair 0↔1 via recoverPose (defines world scale) ───────────
    auto matcher = cv::BFMatcher::create(cv::NORM_HAMMING, /*crossCheck=*/true);
    const int kMaxPairMatches = params.maxFeatures / 3;

    QVector<CameraPose> poses(N);
    poses[0].R = cv::Mat::eye(3, 3, CV_64F);
    poses[0].t = cv::Mat::zeros(3, 1, CV_64F);
    poses[0].valid = true;

    // Stores world-space 3D position for each keypoint index in image i.
    // point3dForKp[i][kpIdx] = world point, or empty Mat if not yet triangulated.
    QVector<QMap<int, cv::Point3d>> point3dForKp(N);

    QVector<QVector3D> cloud;

    {
        report(QStringLiteral("Initialising reconstruction from images 1↔2…"));
        const auto matches01 = matchDescriptors(matcher, allDesc[0], allDesc[1],
                                                kMaxPairMatches, params.minInliers);
        if (matches01.empty()) {
            if (errorOut) *errorOut = QStringLiteral(
                "Too few matches between images 1 and 2. Ensure ≥40% overlap.");
            return {};
        }

        std::vector<cv::Point2f> pts0, pts1;
        for (const auto &m : matches01) {
            pts0.push_back(allKps[0][m.queryIdx].pt);
            pts1.push_back(allKps[1][m.trainIdx].pt);
        }

        cv::Mat mask;
        const cv::Mat E = cv::findEssentialMat(pts0, pts1, K, cv::RANSAC, 0.999, 1.0, mask);
        if (E.empty()) {
            if (errorOut) *errorOut = QStringLiteral("Essential matrix failed on images 1↔2.");
            return {};
        }
        cv::Mat R01, t01;
        const int inliers = cv::recoverPose(E, pts0, pts1, K, R01, t01, mask);
        if (inliers < params.minInliers) {
            if (errorOut) *errorOut = QStringLiteral("Insufficient inliers on images 1↔2 (%1).").arg(inliers);
            return {};
        }

        poses[1].R = R01;
        poses[1].t = t01;
        poses[1].valid = true;

        const cv::Mat P0 = buildP(K, poses[0]);
        const cv::Mat P1 = buildP(K, poses[1]);

        std::vector<cv::Point2f> ip0, ip1;
        QVector<int> kpIdx0, kpIdx1;
        for (int j = 0; j < (int)pts0.size(); ++j) {
            if (!mask.at<uchar>(j)) continue;
            ip0.push_back(pts0[j]);
            ip1.push_back(pts1[j]);
            kpIdx0.push_back(matches01[j].queryIdx);
            kpIdx1.push_back(matches01[j].trainIdx);
        }

        cv::Mat pts4D;
        cv::triangulatePoints(P0, P1, ip0, ip1, pts4D);
        appendTriangulated(pts4D, poses[0], cloud);

        // Register world points for both images' keypoint indices
        for (int j = 0; j < pts4D.cols; ++j) {
            const double w = pts4D.at<double>(3, j);
            if (std::abs(w) < 1e-10) continue;
            cv::Point3d wp(pts4D.at<double>(0,j)/w,
                           pts4D.at<double>(1,j)/w,
                           pts4D.at<double>(2,j)/w);
            point3dForKp[0][kpIdx0[j]] = wp;
            point3dForKp[1][kpIdx1[j]] = wp;
        }
    }

    // ── Incremental: add images 2…N-1 using solvePnP for scale-correct poses ─
    for (int i = 1; i < N - 1; ++i) {
        report(QStringLiteral("Registering image %1 of %2…").arg(i+2).arg(N));

        const auto matches = matchDescriptors(matcher, allDesc[i], allDesc[i+1],
                                              kMaxPairMatches, 8);
        if (matches.empty()) {
            // Carry over previous pose — better than crashing
            poses[i+1] = poses[i];
            poses[i+1].valid = false;
            continue;
        }

        // Split into: correspondences with known 3D (for PnP) vs unknown (for triangulation)
        std::vector<cv::Point3f> objPts;   // known 3D world points
        std::vector<cv::Point2f> imgPts;   // corresponding 2D in image i+1
        std::vector<cv::Point2f> newPts_i, newPts_i1;  // untracked points for triangulation
        QVector<int> newKpIdx_i, newKpIdx_i1;

        for (const auto &m : matches) {
            auto it = point3dForKp[i].find(m.queryIdx);
            if (it != point3dForKp[i].end()) {
                objPts.push_back(cv::Point3f(float(it->x), float(it->y), float(it->z)));
                imgPts.push_back(allKps[i+1][m.trainIdx].pt);
            } else {
                newPts_i.push_back(allKps[i][m.queryIdx].pt);
                newPts_i1.push_back(allKps[i+1][m.trainIdx].pt);
                newKpIdx_i.push_back(m.queryIdx);
                newKpIdx_i1.push_back(m.trainIdx);
            }
        }

        // Need at least 6 PnP correspondences for a reliable pose
        if ((int)objPts.size() >= 6) {
            cv::Mat rvec, tvec, pnpMask;
            const bool ok = cv::solvePnPRansac(objPts, imgPts, K, cv::Mat(),
                                               rvec, tvec,
                                               /*useExtrinsicGuess=*/false,
                                               /*iterationsCount=*/200,
                                               /*reprojectionError=*/4.0f,
                                               /*confidence=*/0.99,
                                               pnpMask);
            if (ok) {
                cv::Rodrigues(rvec, poses[i+1].R);
                poses[i+1].t = tvec;
                poses[i+1].valid = true;
            } else {
                poses[i+1] = poses[i];
                poses[i+1].valid = false;
            }
        } else {
            // Not enough tracked points — fall back to recoverPose (loses scale for this pair only)
            std::vector<cv::Point2f> all_i, all_i1;
            for (const auto &m : matches) {
                all_i.push_back(allKps[i][m.queryIdx].pt);
                all_i1.push_back(allKps[i+1][m.trainIdx].pt);
            }
            cv::Mat mask;
            const cv::Mat E = cv::findEssentialMat(all_i, all_i1, K, cv::RANSAC, 0.999, 1.0, mask);
            if (!E.empty()) {
                cv::Mat R, t;
                cv::recoverPose(E, all_i, all_i1, K, R, t, mask);
                poses[i+1].R = R * poses[i].R;
                poses[i+1].t = R * poses[i].t + t;
                poses[i+1].valid = true;
            } else {
                poses[i+1] = poses[i];
                poses[i+1].valid = false;
            }
        }

        // Triangulate new points between i and i+1 using the now world-frame poses
        if (poses[i+1].valid && (int)newPts_i.size() >= 4) {
            cv::Mat P_i  = buildP(K, poses[i]);
            cv::Mat P_i1 = buildP(K, poses[i+1]);
            cv::Mat pts4D;
            cv::triangulatePoints(P_i, P_i1, newPts_i, newPts_i1, pts4D);
            appendTriangulated(pts4D, poses[i], cloud);

            for (int j = 0; j < pts4D.cols; ++j) {
                const double w = pts4D.at<double>(3, j);
                if (std::abs(w) < 1e-10) continue;
                cv::Point3d wp(pts4D.at<double>(0,j)/w,
                               pts4D.at<double>(1,j)/w,
                               pts4D.at<double>(2,j)/w);
                point3dForKp[i][newKpIdx_i[j]]   = wp;
                point3dForKp[i+1][newKpIdx_i1[j]] = wp;
            }
        }
    }

    // ── Loop closure: match image N-1 ↔ image 0 if N≥3 ──────────────────────
    if (N >= 3 && poses[0].valid && poses[N-1].valid) {
        report(QStringLiteral("Loop closure: linking last image back to first…"));
        const auto lcMatches = matchDescriptors(matcher, allDesc[N-1], allDesc[0],
                                                kMaxPairMatches, 8);
        if (!lcMatches.empty()) {
            std::vector<cv::Point2f> lcPts0, lcPts1;
            for (const auto &m : lcMatches) {
                lcPts0.push_back(allKps[N-1][m.queryIdx].pt);
                lcPts1.push_back(allKps[0][m.trainIdx].pt);
            }
            cv::Mat P_last = buildP(K, poses[N-1]);
            cv::Mat P_first = buildP(K, poses[0]);
            cv::Mat pts4D;
            cv::triangulatePoints(P_last, P_first, lcPts0, lcPts1, pts4D);
            appendTriangulated(pts4D, poses[0], cloud);
        }
    }

    // ── Outlier removal ───────────────────────────────────────────────────────
    report(QStringLiteral("Filtering outliers…"));
    cloud = removeOutliers(cloud, 3.0);

    if (cloud.size() < 20) {
        if (errorOut)
            *errorOut = QStringLiteral("SfM produced too few 3D points (%1). "
                "Try more photos with ≥50% overlap between consecutive shots.").arg(cloud.size());
        return {};
    }
    return cloud;
}
#endif // LASERAPP_USE_PHOTOGRAMMETRY

// ─────────────────────────────────────────────────────────────────────────────
TriangleMesh runPhotogrammetry(const QVector<QString>       &imagePaths,
                                const PhotogrammetryParams   &params,
                                PhotogrammetryProgressFn      progress,
                                QString                      *errorOut)
{
    if (imagePaths.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No images provided");
        return {};
    }

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
    if (!params.singleImageMode && imagePaths.size() >= 2) {
        if (progress) progress({0, 1, QStringLiteral("Starting SfM reconstruction…")});
        QString sfmError;
        auto pts = runSfMPipeline(imagePaths, params, progress, &sfmError);
        if (!pts.isEmpty())
            return pointCloudToMesh(pts, params.meshResolution);
        // SfM failed — fall through to single-image depth fallback
        if (errorOut)
            *errorOut = sfmError + QStringLiteral("\nFalling back to single-image depth.");
    }
#endif

    // Single-image or fallback: depth AI on the first image
    const QImage img(imagePaths[0]);
    if (img.isNull()) {
        if (errorOut) *errorOut = QStringLiteral("Cannot load: ") + imagePaths[0];
        return {};
    }
    if (errorOut) errorOut->clear();
    return singleImageToMesh(img, params, errorOut);
}

} // namespace laserapp
