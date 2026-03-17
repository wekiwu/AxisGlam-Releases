// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "photogrammetry_pipeline.h"
#include "marching_cubes_surface.h"
#include "tsdf_volume.h"
#include <QHash>

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
#  include <opencv2/core.hpp>
#  include <opencv2/imgproc.hpp>
#  include <opencv2/features2d.hpp>
#  include <opencv2/calib3d.hpp>
#  include "patchmatch_mvs.h"
#endif
#include "mesh_texture.h"
#include <set>

#ifdef LASERAPP_USE_ONNXRUNTIME
#  include "ai/ai_model_runner.h"
#endif

#ifdef LASERAPP_USE_CERES_BA
#  include <ceres/ceres.h>
#  include <ceres/rotation.h>
#  include <QThread>  // QThread::idealThreadCount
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

#ifdef LASERAPP_USE_CERES_BA
// Pinhole + Brown-Conrady reprojection residual (Schönberger & Frahm CVPR 2016).
// Parameter blocks:
//   cam[6]  = [angle_axis×3, t×3]  camera pose (6 DOF)
//   f[1]    = focal length, shared across cameras (1 DOF)
//   dist[2] = [k1, k2], shared — radial distortion (2 DOF)
//   pt[3]   = world-space 3-D point (3 DOF)
// Brown-Conrady model: xd = xn*(1 + k1*r² + k2*r⁴).
// Joint refinement of (f, k1, k2) corrects the dominant barrel distortion in
// phone cameras that otherwise biases triangulation and BA convergence.
struct ReprojectionCost {
    double cx, cy, ox, oy;
    ReprojectionCost(double cx, double cy, double ox, double oy)
        : cx(cx), cy(cy), ox(ox), oy(oy) {}
    template <typename T>
    bool operator()(const T *const cam, const T *const f,
                    const T *const dist, const T *const pt, T *res) const {
        T q[3];
        ceres::AngleAxisRotatePoint(cam, pt, q);
        q[0] += cam[3]; q[1] += cam[4]; q[2] += cam[5];
        if (q[2] < T(1e-6)) return false;
        const T xn = q[0] / q[2];
        const T yn = q[1] / q[2];
        const T r2 = xn * xn + yn * yn;
        const T rd = T(1) + dist[0] * r2 + dist[1] * r2 * r2;
        res[0] = f[0] * xn * rd + T(cx) - T(ox);
        res[1] = f[0] * yn * rd + T(cy) - T(oy);
        return true;
    }
    static ceres::CostFunction *Create(double cx, double cy, double ox, double oy) {
        return new ceres::AutoDiffCostFunction<ReprojectionCost, 2, 6, 1, 2, 3>(
            new ReprojectionCost(cx, cy, ox, oy));
    }
};
#endif // LASERAPP_USE_CERES_BA

/// Stores one verified image pair with 2-D inlier correspondences and
/// keypoint indices for 2-D/3-D track management during incremental SfM.
struct MatchRecord {
    int                      imgA, imgB;
    std::vector<cv::Point2f> ptsA, ptsB;  ///< E-matrix inlier 2-D coordinates
    QVector<int>             kpA,  kpB;   ///< Corresponding keypoint indices
};

static float wrappedAngleDiffDeg(float aDeg, float bDeg)
{
    float d = std::fmod(std::fabs(aDeg - bDeg), 360.0f);
    if (d > 180.0f) d = 360.0f - d;
    return d;
}

static double imuPairDiversityScore(const PhotogrammetryShotMetadata &a,
                                    const PhotogrammetryShotMetadata &b)
{
    if (!a.hasOrientation || !b.hasOrientation) return 0.0;
    const float yawGap = wrappedAngleDiffDeg(a.yawDeg, b.yawDeg);      // 0..180
    const float pitchGap = std::fabs(a.pitchDeg - b.pitchDeg);         // unbounded
    const double yawNorm = std::clamp(double(yawGap) / 180.0, 0.0, 1.0);
    const double pitchNorm = std::clamp(double(pitchGap) / 70.0, 0.0, 1.0);
    const double conf = std::clamp(double(std::min(a.orientationConfidence, b.orientationConfidence)), 0.0, 1.0);
    return (0.75 * yawNorm + 0.25 * pitchNorm) * conf;
}

/// Internal result from SfM pipeline: sparse cloud + optional dense depth frames.
struct SfMResult {
    QVector<QVector3D> sparseCloud;
    QVector<DepthFrame> depthFrames;  ///< Populated when dense MVS + TSDF enabled
    // ── Fields for texture projection ──────────────────────────────────────────
    QVector<CameraPose> finalPoses;   ///< BA-refined world-to-camera poses (one per input image)
    double              fFinal = 0.0; ///< Final refined focal length (pixels)
    double              ccx    = 0.0; ///< Principal point cx
    double              ccy    = 0.0; ///< Principal point cy
    int                 imageW = 0;   ///< Downscaled image width feed to SfM
    int                 imageH = 0;
    QVector<double>     imgScales;    ///< Downscale factors (original/downscaled)
    bool ok() const { return !sparseCloud.isEmpty(); }
};

static SfMResult runSfMPipeline(
    const QVector<QString>      &imagePaths,
    const PhotogrammetryParams   &params,
    const QVector<PhotogrammetryShotMetadata> *shotMetadata,
    PhotogrammetryProgressFn      progress,
    QString                      *errorOut)
{
    const int N = imagePaths.size();
    if (N < 2) {
        if (errorOut) *errorOut = QStringLiteral("Need at least 2 photos for SfM");
        return {};
    }

    // Steps: load(1) + K(1) + features(N) + matching(1) + initPair(1)
    //        + register×(up to N−2) + BA(0|1) + dense(0|1) = 2·N+2 baseline
    const int totalSteps = 2 * N + 2
                         + (params.enableBundleAdjustment ? 1 : 0)
                         + (params.enableDenseMVS         ? 1 : 0);
    int step = 0;
    const auto report = [&](const QString &msg) {
        if (progress) progress({++step, totalSteps, msg});
    };

    // ── Phase 1: Load & downscale ─────────────────────────────────────────────
    // Mobile builds use a smaller ceiling to keep RAM and CPU time in check.
#ifdef LASERAPP_PHOTOGRAMMETRY_MOBILE
    constexpr int kMaxEdge = 1280;
#else
    constexpr int kMaxEdge = 1920;
#endif
    report(QStringLiteral("Loading images…"));
    QVector<cv::Mat> grays(N);
    QVector<double>  scales(N, 1.0);
    for (int i = 0; i < N; ++i) {
        QImageReader rdr(imagePaths[i]);
        rdr.setAutoTransform(true);     // respect EXIF orientation — portrait
        const QImage qi = rdr.read();   // phone photos have the wrong K matrix axes otherwise
        if (qi.isNull()) {
            if (errorOut) *errorOut = QStringLiteral("Cannot load: ") + imagePaths[i];
            return {};
        }
        grays[i] = qtToGray(qi, kMaxEdge, &scales[i]);
    }

    // ── Phase 2: Intrinsic guess (Ceres BA will refine focal length) ──────────
    report(QStringLiteral("Initialising camera intrinsics…"));
    const cv::Size imgSize = grays[0].size();
    // f0: initial estimate from user-supplied FOV.  fShared is the mutable
    // copy that Ceres will optimise; stored as a single double so Ceres can
    // take its address as a parameter block.
    const double f0   = imgSize.width / (2.0 * std::tan(params.depthFovDeg * M_PI / 360.0));
    double       fShared = f0;
    const double ccx  = imgSize.width  * 0.5;
    const double ccy  = imgSize.height * 0.5;
    // Lambda that rebuilds K from the current fShared value.
    auto makeK = [&]() -> cv::Mat {
        return (cv::Mat_<double>(3, 3) << fShared, 0,       ccx,
                                           0,       fShared, ccy,
                                           0,       0,       1.0);
    };
    cv::Mat K = makeK();

    // ── Rig calibration: seed intrinsics from cam0 if provided ──────────────────
    // hasRigCal is visible from here through Phase 7 via the enclosing lambda scope.
    const bool hasRigCal = params.rigCalibration
                        && params.rigCalibration->valid
                        && params.imageCamera.size() == N;
    if (hasRigCal && params.rigCalibration->cameras[0].isValid()) {
        // Override the FOV-derived focal guess with the calibrated value.
        // Ceres will still refine fShared slightly, but from a known-good starting point.
        fShared = params.rigCalibration->cameras[0].fx;
        K = makeK();
    }

    // ── Phase 3: SIFT features ────────────────────────────────────────────────
    auto sift = cv::SIFT::create(params.maxFeatures);
    QVector<std::vector<cv::KeyPoint>> allKps(N);
    QVector<cv::Mat>                   allDesc(N);
    for (int i = 0; i < N; ++i) {
        report(QStringLiteral("Detecting features in image %1/%2…").arg(i + 1).arg(N));
        sift->detectAndCompute(grays[i], cv::noArray(), allKps[i], allDesc[i]);
    }

    // ── Phase 4: All-pairs geometric matching ─────────────────────────────────
    // Implements "Structure-from-Motion Revisited" (Schönberger & Frahm, CVPR 2016):
    //   • Exhaustive N*(N-1)/2 pairs for N≤16; sequential+skip-1+loop-closure
    //     for larger sets (avoids O(N²) cost while covering important pairs).
    //   • Essential-matrix RANSAC filters out mismatches (geometric verification).
    //   • Homography RANSAC scores each pair: high eInliers/hInliers means genuine
    //     3-D parallax — critical for stable init-pair selection (§3.1).
    // Storing all verified pairs lets the incremental stage use the full match
    // graph instead of sequential order, giving far more BA constraints.
    struct PairMatch {
        int i, j;
        std::vector<cv::Point2f> ptsI, ptsJ;
        std::vector<int>         kpI,  kpJ;
        int    eInliers   = 0;
        double score      = 0.0;  ///< eInliers / max(1, hInliers): pure parallax → high
        bool   triangulated = false;
    };

    report(QStringLiteral("Matching image pairs…"));
    auto flann = cv::FlannBasedMatcher::create();
    QVector<PairMatch> allPairs;

    auto tryMatchPair = [&](int a, int b) {
        if (allDesc[a].empty() || allDesc[b].empty()) return;
        std::vector<std::vector<cv::DMatch>> knn;
        flann->knnMatch(allDesc[a], allDesc[b], knn, 2);
        std::vector<cv::Point2f> rawA, rawB;
        std::vector<int>         rawKA, rawKB;
        rawA.reserve(knn.size());
        for (const auto &pair : knn) {
            if (pair.size() == 2 && pair[0].distance < 0.75f * pair[1].distance) {
                rawA.push_back(allKps[a][pair[0].queryIdx].pt);
                rawB.push_back(allKps[b][pair[0].trainIdx].pt);
                rawKA.push_back(pair[0].queryIdx);
                rawKB.push_back(pair[0].trainIdx);
            }
        }
        if ((int)rawA.size() < params.minInliers) return;

        cv::Mat eMask;
        const cv::Mat E = cv::findEssentialMat(rawA, rawB, K, cv::RANSAC, 0.999, 1.0, eMask);
        if (E.empty()) return;

        PairMatch pm;
        pm.i = a; pm.j = b;
        for (int k = 0; k < (int)eMask.total(); ++k) {
            if (eMask.at<uchar>(k)) {
                pm.ptsI.push_back(rawA[k]); pm.ptsJ.push_back(rawB[k]);
                pm.kpI.push_back(rawKA[k]); pm.kpJ.push_back(rawKB[k]);
                ++pm.eInliers;
            }
        }
        if (pm.eInliers < params.minInliers) return;

        // Homography degeneracy check (Schönberger 2016 §3.1):
        // if hInliers ≈ eInliers the scene is planar → bad init pair candidate.
        cv::Mat hMask;
        cv::findHomography(rawA, rawB, cv::RANSAC, 4.0, hMask);
        int hInliers = 0;
        if (!hMask.empty())
            for (int k = 0; k < (int)hMask.total(); ++k)
                if (hMask.at<uchar>(k)) ++hInliers;
        pm.score = double(pm.eInliers) / std::max(1, hInliers);
        allPairs.append(std::move(pm));
    };

    if (N <= 16) {
        // Exhaustive: all N*(N-1)/2 pairs (max 120 for N=16)
        for (int a = 0; a < N; ++a)
            for (int b = a + 1; b < N; ++b)
                tryMatchPair(a, b);
    } else {
        // BoW-lite: build a 128-D mean-descriptor signature per image, rank all
        // pairs by L2 signature distance (cheap proxy for visual similarity),
        // then run full geometric verification on the top-K neighbours only.
        // Covers cross-ring pairs (e.g. image 0 ↔ image 35 around a car) that
        // sequential+skip-1 misses, without O(N²) full SIFT matching cost.
        const int kTop = std::min(N - 1, 12);
        QVector<cv::Mat> sigs(N);
        for (int i = 0; i < N; ++i) {
            const int rows = std::min(200, allDesc[i].rows);
            if (rows > 0)
                cv::reduce(allDesc[i].rowRange(0, rows), sigs[i], 0, cv::REDUCE_AVG, CV_32F);
            else
                sigs[i] = cv::Mat::zeros(1, 128, CV_32F);
        }
        std::set<std::pair<int,int>> attempted;
        auto tryUnique = [&](int a, int b) {
            if (a > b) std::swap(a, b);
            if (!attempted.insert({a, b}).second) return;
            tryMatchPair(a, b);
        };
        for (int a = 0; a < N; ++a) {
            std::vector<std::pair<float, int>> dists;
            dists.reserve(N - 1);
            for (int b = 0; b < N; ++b) {
                if (b == a) continue;
                dists.emplace_back(float(cv::norm(sigs[a] - sigs[b])), b);
            }
            const int take = std::min(kTop, (int)dists.size());
            std::partial_sort(dists.begin(), dists.begin() + take, dists.end());
            for (int k = 0; k < take; ++k)
                tryUnique(a, dists[k].second);
        }
        // Always guarantee loop-closure pairs regardless of signature similarity.
        tryUnique(N - 1, 0);
        if (N >= 3) tryUnique(N - 2, 0);
    }

    if (allPairs.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral(
            "No overlapping image pairs found. Ensure ≥40% overlap between photos.");
        return {};
    }

    // Per-image adjacency: adjacency[i] = indices into allPairs involving image i.
    QVector<QVector<int>> adjacent(N);
    for (int k = 0; k < allPairs.size(); ++k) {
        adjacent[allPairs[k].i].append(k);
        adjacent[allPairs[k].j].append(k);
    }

    // ── Phase 5: Best init pair selection (Schönberger 2016 §3.2) ────────────
    // Score = parallax_quality × log(1 + eInliers): maximises 3-D information
    // content while weighting toward pairs with more feature evidence.
    int    bestPairIdx   = 0;
    double bestPairScore = -1.0;
    const bool hasShotMetadata = shotMetadata && (shotMetadata->size() == N);
    const double imuWeight = std::max(0.0, double(params.imuPairScoreWeight));
    for (int k = 0; k < allPairs.size(); ++k) {
        const PairMatch &pm = allPairs[k];
        const double visionScore = pm.score * std::log(1.0 + pm.eInliers);
        double s = visionScore;
        if (params.enableImuPriors && hasShotMetadata) {
            const double imuDiversity = imuPairDiversityScore((*shotMetadata)[pm.i], (*shotMetadata)[pm.j]);
            s = visionScore * (1.0 + imuWeight * imuDiversity);
        }
        if (s > bestPairScore) { bestPairScore = s; bestPairIdx = k; }
    }
    PairMatch &initPM = allPairs[bestPairIdx];
    const int  imgA   = initPM.i;
    const int  imgB   = initPM.j;

    report(QStringLiteral("Init reconstruction from images %1↔%2…")
           .arg(imgA + 1).arg(imgB + 1));

    cv::Mat initMask;
    const cv::Mat E_init = cv::findEssentialMat(
        initPM.ptsI, initPM.ptsJ, K, cv::RANSAC, 0.999, 1.0, initMask);
    if (E_init.empty()) {
        if (errorOut) *errorOut = QStringLiteral("Essential matrix failed on init pair.");
        return {};
    }
    cv::Mat R_init, t_init;
    const int nInit = cv::recoverPose(
        E_init, initPM.ptsI, initPM.ptsJ, K, R_init, t_init, initMask);
    if (nInit < params.minInliers) {
        if (errorOut) *errorOut =
            QStringLiteral("Too few inliers on init pair (%1).").arg(nInit);
        return {};
    }

    QVector<CameraPose> poses(N);
    poses[imgA].R     = cv::Mat::eye  (3, 3, CV_64F);
    poses[imgA].t     = cv::Mat::zeros(3, 1, CV_64F);
    poses[imgA].valid = true;
    poses[imgB].R     = R_init;
    poses[imgB].t     = t_init;
    poses[imgB].valid = true;

    // Per-(image, keypoint) world-space 3-D point register.
    // QHash gives O(1) lookup vs QMap's O(log n) — critical for the incremental
    // registration inner loop which calls contains()/find() millions of times.
    QVector<QHash<int, cv::Point3d>> point3dForKp(N);

    // Triangulate the init pair and seed the track map.
    {
        const cv::Mat PA = buildP(K, poses[imgA]);
        const cv::Mat PB = buildP(K, poses[imgB]);
        cv::Mat pts4D;
        cv::triangulatePoints(PA, PB, initPM.ptsI, initPM.ptsJ, pts4D);
        for (int j = 0; j < pts4D.cols; ++j) {
            const double w = pts4D.at<double>(3, j);
            if (std::abs(w) < 1e-10) continue;
            const double X = pts4D.at<double>(0, j) / w;
            const double Y = pts4D.at<double>(1, j) / w;
            const double Z = pts4D.at<double>(2, j) / w;
            const double d = poses[imgA].R.at<double>(2, 0) * X
                           + poses[imgA].R.at<double>(2, 1) * Y
                           + poses[imgA].R.at<double>(2, 2) * Z
                           + poses[imgA].t.at<double>(2);
            if (d <= 0.0 || d > 1e5) continue;
            const cv::Point3d wp(X, Y, Z);
            point3dForKp[imgA][initPM.kpI[j]] = wp;
            point3dForKp[imgB][initPM.kpJ[j]] = wp;
        }
        initPM.triangulated = true;
    }

    QVector<MatchRecord> matchRecords;
    matchRecords.append({imgA, imgB,
                         initPM.ptsI, initPM.ptsJ,
                         QVector<int>(initPM.kpI.begin(), initPM.kpI.end()),
                         QVector<int>(initPM.kpJ.begin(), initPM.kpJ.end())});

    // ── Phase 6: Incremental match-graph registration ─────────────────────────
    // Each iteration selects the unregistered image that has the most visible
    // 3-D tracks (from the match graph), registers it via solvePnPRansac, then
    // triangulates all untriangulated pairs between it and already-registered
    // cameras.  This "best-next-image" ordering (Schönberger 2016 §3.3) gives
    // far better accuracy and completeness than sequential order.
    int registered = 2;
    while (registered < N) {
        // Find unregistered image with the most observable 3-D tracks.
        int bestImg = -1, bestCount = 0;
        for (int i = 0; i < N; ++i) {
            if (poses[i].valid) continue;
            int cnt = 0;
            for (int pk : adjacent[i]) {
                const PairMatch &pm = allPairs[pk];
                const int other    = (pm.i == i) ? pm.j : pm.i;
                if (!poses[other].valid) continue;
                const bool iIsI = (pm.i == i);
                for (int k = 0; k < (int)pm.kpI.size(); ++k) {
                    const int kpOther = iIsI ? pm.kpJ[k] : pm.kpI[k];
                    if (point3dForKp[other].contains(kpOther)) ++cnt;
                }
            }
            if (cnt > bestCount) { bestCount = cnt; bestImg = i; }
        }
        if (bestImg < 0 || bestCount < 6) break;

        report(QStringLiteral("Registering image %1/%2…").arg(bestImg + 1).arg(N));

        // Collect 3-D/2-D correspondences from all registered neighbours.
        std::vector<cv::Point3f> objPts;
        std::vector<cv::Point2f> imgCoords;
        for (int pk : adjacent[bestImg]) {
            const PairMatch &pm = allPairs[pk];
            const int other   = (pm.i == bestImg) ? pm.j : pm.i;
            if (!poses[other].valid) continue;
            const bool iIsI = (pm.i == bestImg);
            for (int k = 0; k < (int)pm.kpI.size(); ++k) {
                const int kpOther = iIsI ? pm.kpJ[k] : pm.kpI[k];
                auto it = point3dForKp[other].find(kpOther);
                if (it == point3dForKp[other].end()) continue;
                objPts.push_back(cv::Point3f(float(it->x), float(it->y), float(it->z)));
                imgCoords.push_back(iIsI ? pm.ptsI[k] : pm.ptsJ[k]);
            }
        }

        cv::Mat rvec, tvec, pnpMask;
        const bool ok = cv::solvePnPRansac(objPts, imgCoords, K, cv::Mat(),
                                            rvec, tvec, false, 200, 4.0f, 0.99, pnpMask);
        if (ok) {
            cv::Rodrigues(rvec, poses[bestImg].R);
            poses[bestImg].t     = tvec;
            poses[bestImg].valid = true;
        } else {
            poses[bestImg].valid = false;
        }
        ++registered;
        if (!poses[bestImg].valid) continue;

        // Triangulate all untriangulated pairs connecting bestImg to registered cameras.
        for (int pk : adjacent[bestImg]) {
            PairMatch &pm   = allPairs[pk];
            if (pm.triangulated) continue;
            const int other = (pm.i == bestImg) ? pm.j : pm.i;
            if (!poses[other].valid) continue;

            // Always use pm.i → pm.j convention for projection matrices.
            const cv::Mat PA = buildP(K, poses[pm.i]);
            const cv::Mat PB = buildP(K, poses[pm.j]);
            cv::Mat pts4D;
            cv::triangulatePoints(PA, PB, pm.ptsI, pm.ptsJ, pts4D);
            const CameraPose &ref = poses[pm.i];
            for (int j = 0; j < pts4D.cols; ++j) {
                const double w = pts4D.at<double>(3, j);
                if (std::abs(w) < 1e-10) continue;
                const double X = pts4D.at<double>(0, j) / w;
                const double Y = pts4D.at<double>(1, j) / w;
                const double Z = pts4D.at<double>(2, j) / w;
                const double d = ref.R.at<double>(2, 0) * X
                               + ref.R.at<double>(2, 1) * Y
                               + ref.R.at<double>(2, 2) * Z
                               + ref.t.at<double>(2);
                if (d <= 0.0 || d > 1e5) continue;
                const cv::Point3d wp(X, Y, Z);
                point3dForKp[pm.i][pm.kpI[j]] = wp;
                point3dForKp[pm.j][pm.kpJ[j]] = wp;
            }
            matchRecords.append({pm.i, pm.j,
                                 pm.ptsI, pm.ptsJ,
                                 QVector<int>(pm.kpI.begin(), pm.kpI.end()),
                                 QVector<int>(pm.kpJ.begin(), pm.kpJ.end())});
            pm.triangulated = true;
        }
    }

    // ── Union-Find multi-view track merging ─────────────────────────────────────
    // Keypoint kp_A[i] may appear in pairs A↔B and A↔C with independently
    // triangulated 3-D positions.  Path-halving Union-Find identifies all
    // observations of the same 3-D point and replaces them with their centroid,
    // reducing duplicate cloud entries and tightening BA 2D↔3D constraints.
    QVector<QVector3D> cloud;
    {
        const int uf_s = params.maxFeatures + 1;  // stride: safe upper bound on kp index
        std::vector<int> uf_p(N * uf_s);
        for (int i = 0; i < N * uf_s; ++i) uf_p[i] = i;
        auto uf_find = [&](int x) {   // path-halving: non-recursive, O(α) amortised
            while (uf_p[x] != x) { uf_p[x] = uf_p[uf_p[x]]; x = uf_p[x]; }
            return x;
        };
        for (const auto &mr : matchRecords) {
            if (!poses[mr.imgA].valid || !poses[mr.imgB].valid) continue;
            for (int j = 0; j < int(mr.kpA.size()); ++j)
                uf_p[uf_find(mr.imgA*uf_s + mr.kpA[j])] = uf_find(mr.imgB*uf_s + mr.kpB[j]);
        }
        // Accumulate: sum 3-D coords per root node.
        QHash<int, std::pair<cv::Point3d,int>> acc;
        for (int i = 0; i < N; ++i)
            for (auto it = point3dForKp[i].constBegin(); it != point3dForKp[i].constEnd(); ++it) {
                auto &e = acc[uf_find(i*uf_s + it.key())];
                e.first.x += it->x; e.first.y += it->y; e.first.z += it->z; ++e.second;
            }
        // Build canonical merged positions.
        QHash<int,cv::Point3d> merged;
        merged.reserve(acc.size());
        for (auto it = acc.constBegin(); it != acc.constEnd(); ++it) {
            const int n = it.value().second;
            merged[it.key()] = { it.value().first.x/n, it.value().first.y/n, it.value().first.z/n };
        }
        // Write merged positions back and rebuild cloud.
        for (int i = 0; i < N; ++i) {
            if (!poses[i].valid) continue;
            for (auto it = point3dForKp[i].begin(); it != point3dForKp[i].end(); ++it) {
                const auto m = merged.constFind(uf_find(i*uf_s + it.key()));
                if (m != merged.constEnd()) *it = m.value();
            }
        }
        for (int i = 0; i < N; ++i) {
            if (!poses[i].valid) continue;
            for (auto it = point3dForKp[i].constBegin(); it != point3dForKp[i].constEnd(); ++it)
                cloud.append(QVector3D(float(it->x), float(it->y), float(it->z)));
        }
    }
    cloud = removeOutliers(cloud, 3.0);

    // ── Phase 6.5: Loop closure ────────────────────────────────────────────────
    // After all cameras are registered, scan for unmatched pairs of registered
    // cameras.  BoW-lite signature distance pre-filters candidates cheaply; full
    // geometric verification runs only on the top-3 candidates per camera.
    // Handles closure on looped trajectories (e.g. 360° around an object) where
    // the first and last registered images share content but were not adjacent in
    // the Phase 4 match graph.
    if (N > 4) {
        // Build set of already-matched pairs for O(1) lookup
        QSet<quint64> matched;
        matched.reserve(allPairs.size());
        for (const auto &pm : allPairs) {
            const int lo = std::min(pm.i, pm.j), hi = std::max(pm.i, pm.j);
            matched.insert(quint64(lo) * quint64(N) + quint64(hi));
        }
        // BoW-lite signatures (mean over ≤200 descriptors per image)
        QVector<cv::Mat> lcSigs(N);
        for (int i = 0; i < N; ++i) {
            const int rows = std::min(200, allDesc[i].rows);
            if (rows > 0)
                cv::reduce(allDesc[i].rowRange(0, rows), lcSigs[i], 0, cv::REDUCE_AVG, CV_32F);
            else
                lcSigs[i] = cv::Mat::zeros(1, 128, CV_32F);
        }
        std::set<std::pair<int,int>> lcAttempted;
        int lcAdded = 0;
        for (int i = 0; i < N; ++i) {
            if (!poses[i].valid) continue;
            std::vector<std::pair<float,int>> dists;
            dists.reserve(N);
            for (int j = i + 1; j < N; ++j) {
                if (!poses[j].valid) continue;
                if (matched.contains(quint64(i) * quint64(N) + quint64(j))) continue;
                dists.emplace_back(float(cv::norm(lcSigs[i] - lcSigs[j])), j);
            }
            if (dists.empty()) continue;
            const int take = std::min(3, int(dists.size()));
            std::partial_sort(dists.begin(), dists.begin() + take, dists.end());
            for (int k = 0; k < take; ++k) {
                if (dists[k].first > 2.0f) break;   // BoW L2 threshold: reject very dissimilar views
                const int j = dists[k].second;
                if (!lcAttempted.insert({i, j}).second) continue;
                const int prevCount = allPairs.size();
                tryMatchPair(i, j);
                if (allPairs.size() == prevCount) continue;   // geometric verification failed
                const int newIdx = allPairs.size() - 1;
                PairMatch &pm = allPairs[newIdx];
                // Note: tryMatchPair already guarantees eInliers >= params.minInliers before appending.
                // Triangulate new loop-closure correspondence set
                const cv::Mat PA = buildP(K, poses[pm.i]);
                const cv::Mat PB = buildP(K, poses[pm.j]);
                cv::Mat pts4D;
                cv::triangulatePoints(PA, PB, pm.ptsI, pm.ptsJ, pts4D);
                const CameraPose &ref = poses[pm.i];
                for (int jj = 0; jj < pts4D.cols; ++jj) {
                    const double w = pts4D.at<double>(3, jj);
                    if (std::abs(w) < 1e-10) continue;
                    const double X = pts4D.at<double>(0, jj) / w;
                    const double Y = pts4D.at<double>(1, jj) / w;
                    const double Z = pts4D.at<double>(2, jj) / w;
                    const double d = ref.R.at<double>(2,0)*X + ref.R.at<double>(2,1)*Y
                                   + ref.R.at<double>(2,2)*Z + ref.t.at<double>(2);
                    if (d <= 0.0 || d > 1e5) continue;
                    point3dForKp[pm.i][pm.kpI[jj]] = cv::Point3d(X, Y, Z);
                    point3dForKp[pm.j][pm.kpJ[jj]] = cv::Point3d(X, Y, Z);
                }
                matchRecords.append({pm.i, pm.j,
                                     pm.ptsI, pm.ptsJ,
                                     QVector<int>(pm.kpI.begin(), pm.kpI.end()),
                                     QVector<int>(pm.kpJ.begin(), pm.kpJ.end())});
                pm.triangulated = true;
                matched.insert(quint64(i) * quint64(N) + quint64(j));
                adjacent[pm.i].append(newIdx);
                adjacent[pm.j].append(newIdx);
                ++lcAdded;
            }
        }
        if (lcAdded > 0)
            report(QStringLiteral("Loop closure: %1 new constraint(s) added").arg(lcAdded));
    }

    // Radial distortion (k1,k2) — zero initially, updated by Ceres BA, used in MVS.
    cv::Mat distCoeffs = cv::Mat::zeros(4, 1, CV_64F);

    // ── Phase 7: Bundle adjustment ─────────────────────────────────────────────
    // Ceres path: joint Levenberg-Marquardt over poses + 3-D points + focal length.
    //   fShared is a single scalar shared by all cameras.  Refining it corrects
    //   the initial FOV-derived estimate, which is typically wrong for phone
    //   cameras and causes systematic triangulation errors in every prior step.
    // Fallback path: alternating solvePnP block-coordinate descent (no Ceres).
    if (params.enableBundleAdjustment && !matchRecords.isEmpty()) {
#ifdef LASERAPP_USE_CERES_BA
        report(QStringLiteral("Bundle adjustment: Ceres LM + focal-length refinement…"));

        // Pack: cameras[i*6 .. i*6+5] = [aa0,aa1,aa2,tx,ty,tz] for camera i.
        std::vector<double> cameras(N * 6, 0.0);
        for (int i = 0; i < N; ++i) {
            if (!poses[i].valid) continue;
            cv::Mat rv;
            cv::Rodrigues(poses[i].R, rv);
            cameras[i*6+0] = rv.at<double>(0);
            cameras[i*6+1] = rv.at<double>(1);
            cameras[i*6+2] = rv.at<double>(2);
            cameras[i*6+3] = poses[i].t.at<double>(0);
            cameras[i*6+4] = poses[i].t.at<double>(1);
            cameras[i*6+5] = poses[i].t.at<double>(2);
        }

        // Re-triangulate all match records with current K → build obs arrays.
        K = makeK();
        std::vector<double> pts3d;
        std::vector<int>    obsCam, obsPt;
        std::vector<double> obsX, obsY;
        for (const auto &mr : matchRecords) {
            if (!poses[mr.imgA].valid || !poses[mr.imgB].valid) continue;
            const cv::Mat PA = buildP(K, poses[mr.imgA]);
            const cv::Mat PB = buildP(K, poses[mr.imgB]);
            cv::Mat pts4D;
            cv::triangulatePoints(PA, PB, mr.ptsA, mr.ptsB, pts4D);
            for (int j = 0; j < pts4D.cols; ++j) {
                const double w = pts4D.at<double>(3, j);
                if (std::abs(w) < 1e-10) continue;
                const double X = pts4D.at<double>(0, j) / w;
                const double Y = pts4D.at<double>(1, j) / w;
                const double Z = pts4D.at<double>(2, j) / w;
                const double dA = poses[mr.imgA].R.at<double>(2, 0) * X
                                + poses[mr.imgA].R.at<double>(2, 1) * Y
                                + poses[mr.imgA].R.at<double>(2, 2) * Z
                                + poses[mr.imgA].t.at<double>(2);
                if (dA <= 0.0 || dA > 1e5) continue;
                const int ptIdx = int(pts3d.size()) / 3;
                pts3d.push_back(X); pts3d.push_back(Y); pts3d.push_back(Z);
                obsCam.push_back(mr.imgA); obsPt.push_back(ptIdx);
                obsX.push_back(double(mr.ptsA[j].x)); obsY.push_back(double(mr.ptsA[j].y));
                obsCam.push_back(mr.imgB); obsPt.push_back(ptIdx);
                obsX.push_back(double(mr.ptsB[j].x)); obsY.push_back(double(mr.ptsB[j].y));
            }
        }

        if (pts3d.size() >= 60) {   // ≥20 valid 3-D points required
            // k1,k2 per-camera (mixed rigs) or shared (typical single-sensor usage).
            const bool perCamDist = params.enablePerCameraDistortion;
            std::vector<double> camDist(perCamDist ? N*2 : 2, 0.0);
            // Seed distortion coefficients from rig calibration if available.
            if (hasRigCal) {
                const int nc_r = params.rigCalibration->numCameras();
                if (perCamDist) {
                    for (int i = 0; i < N; ++i) {
                        const int ci = params.imageCamera[i];
                        if (ci < nc_r) {
                            camDist[i*2]   = params.rigCalibration->cameras[ci].k1;
                            camDist[i*2+1] = params.rigCalibration->cameras[ci].k2;
                        }
                    }
                } else {
                    camDist[0] = params.rigCalibration->cameras[0].k1;
                    camDist[1] = params.rigCalibration->cameras[0].k2;
                }
            }
            // Per-camera principal point (from rig calibration when available).
            const int nc_rig = hasRigCal ? params.rigCalibration->numCameras() : 0;
            auto rigCamIdx = [&](int imgIdx) -> int {
                return (hasRigCal && imgIdx < params.imageCamera.size())
                       ? params.imageCamera[imgIdx] : 0;
            };
            ceres::Problem problem;
            for (int k = 0; k < int(obsCam.size()); ++k) {
                const int    ci = rigCamIdx(obsCam[k]);
                const double px = (hasRigCal && ci < nc_rig)
                                  ? params.rigCalibration->cameras[ci].cx : ccx;
                const double py = (hasRigCal && ci < nc_rig)
                                  ? params.rigCalibration->cameras[ci].cy : ccy;
                problem.AddResidualBlock(
                    ReprojectionCost::Create(px, py, obsX[k], obsY[k]),
                    new ceres::HuberLoss(2.0),
                    cameras.data() + obsCam[k] * 6,                  // pose — 6 DOF
                    &fShared,                                         // focal length — 1 DOF
                    camDist.data() + (perCamDist ? obsCam[k]*2 : 0), // k1,k2 — 2 DOF
                    pts3d.data()   + obsPt[k]  * 3                   // 3-D point — 3 DOF
                );
            }
            // Fix the init camera to define the world coordinate frame.
            // Focal length is left free — that is the key improvement here.
            problem.SetParameterBlockConstant(cameras.data() + imgA * 6);

            ceres::Solver::Options opts;
            opts.linear_solver_type           = ceres::SPARSE_NORMAL_CHOLESKY;
            opts.max_num_iterations           = 200;
            opts.num_threads                  = QThread::idealThreadCount();
            opts.minimizer_progress_to_stdout = false;
            ceres::Solver::Summary summary;
            ceres::Solve(opts, &problem, &summary);

            // Clamp refined f to ±50% of initial guess (prevents degenerate collapse).
            fShared = std::clamp(fShared, f0 * 0.5, f0 * 2.0);
            // Clamp distortion; per-camera mode builds a mean k1,k2 for MVS stereoRectify.
            {
                const int nc = perCamDist ? N : 1;
                double k1 = 0, k2 = 0;
                for (int i = 0; i < nc; ++i) {
                    camDist[i*2]   = std::clamp(camDist[i*2],   -0.5,  0.5);
                    camDist[i*2+1] = std::clamp(camDist[i*2+1], -0.25, 0.25);
                    k1 += camDist[i*2]; k2 += camDist[i*2+1];
                }
                distCoeffs = (cv::Mat_<double>(4,1) << k1/nc, k2/nc, 0.0, 0.0);
            }

            // Extract refined poses.
            for (int i = 0; i < N; ++i) {
                if (!poses[i].valid) continue;
                cv::Mat rv = (cv::Mat_<double>(3, 1)
                              << cameras[i*6+0], cameras[i*6+1], cameras[i*6+2]);
                cv::Rodrigues(rv, poses[i].R);
                poses[i].t = (cv::Mat_<double>(3, 1)
                              << cameras[i*6+3], cameras[i*6+4], cameras[i*6+5]);
            }
            // ── Rig scale injection ──────────────────────────────────────────────────
            // SfM produces a unit-norm initial translation. When rig calibration is
            // available the known physical baseline (e.g. 350 mm) gives us the scale
            // factor needed to make all translations real-world units (mm).
            // This enables 1:N-scale 3-D prints from a single corrected reconstruction.
            if (hasRigCal && params.rigCalibration->numCameras() >= 2) {
                const int nc_r = params.rigCalibration->numCameras();
                double scaleFactor = -1.0;
                for (int burst = 0; burst < N / nc_r && scaleFactor < 0.0; ++burst) {
                    const int i0 = burst * nc_r;      // cam0 image in this burst
                    const int i1 = burst * nc_r + 1;  // cam1 image
                    if (i1 >= N) break;
                    if (!poses[i0].valid || !poses[i1].valid) continue;
                    // Confirm image-to-camera mapping is as expected.
                    if (params.imageCamera[i0] != 0 || params.imageCamera[i1] != 1) continue;
                    // Camera centre in world = -Rᵀ · t
                    const cv::Mat c0 = -poses[i0].R.t() * poses[i0].t;
                    const cv::Mat c1 = -poses[i1].R.t() * poses[i1].t;
                    const double d   = cv::norm(c1 - c0);
                    const double bMm = params.rigCalibration->extrinsics[1].baselineMm();
                    if (d > 1e-9 && bMm > 1.0) scaleFactor = bMm / d;
                }
                if (scaleFactor > 0.0 && scaleFactor < 1e9) {
                    for (int i = 0; i < N; ++i)
                        if (poses[i].valid) poses[i].t *= scaleFactor;
                }
            }
            // Rebuild K with the Ceres-refined focal length.
            K = makeK();
        }

        // Re-triangulate sparse cloud with refined poses + K.
        cloud.clear();
        for (int i = 0; i < N; ++i) point3dForKp[i].clear();
        for (const auto &mr : matchRecords) {
            if (!poses[mr.imgA].valid || !poses[mr.imgB].valid) continue;
            const cv::Mat PA = buildP(K, poses[mr.imgA]);
            const cv::Mat PB = buildP(K, poses[mr.imgB]);
            cv::Mat pts4D;
            cv::triangulatePoints(PA, PB, mr.ptsA, mr.ptsB, pts4D);
            appendTriangulated(pts4D, poses[mr.imgA], cloud);
            for (int j = 0; j < pts4D.cols; ++j) {
                const double w = pts4D.at<double>(3, j);
                if (std::abs(w) < 1e-10) continue;
                cv::Point3d wp(pts4D.at<double>(0, j) / w,
                               pts4D.at<double>(1, j) / w,
                               pts4D.at<double>(2, j) / w);
                point3dForKp[mr.imgA][mr.kpA[j]] = wp;
                point3dForKp[mr.imgB][mr.kpB[j]] = wp;
            }
        }
        cloud = removeOutliers(cloud, 3.0);

#else   // ── Fallback: alternating solvePnP block-coordinate descent ──────────
        report(QStringLiteral("Bundle adjustment: refining poses (%1 passes)…")
               .arg(params.baIterations));
        for (int iter = 0; iter < params.baIterations; ++iter) {
            for (int i = 0; i < N; ++i) {
                if (!poses[i].valid || i == imgA || point3dForKp[i].isEmpty()) continue;
                std::vector<cv::Point3f> objPts;
                std::vector<cv::Point2f> imgPts;
                for (auto it = point3dForKp[i].constBegin(); it != point3dForKp[i].constEnd(); ++it) {
                    objPts.push_back(cv::Point3f(float(it->x), float(it->y), float(it->z)));
                    imgPts.push_back(allKps[i][it.key()].pt);
                }
                if ((int)objPts.size() < 6) continue;
                cv::Mat rvec, tvec, pnpMask;
                cv::Rodrigues(poses[i].R, rvec);
                tvec = poses[i].t.clone();
                if (cv::solvePnPRansac(objPts, imgPts, K, cv::Mat(), rvec, tvec,
                                        true, 200, 3.0f, 0.999, pnpMask)) {
                    cv::Rodrigues(rvec, poses[i].R);
                    poses[i].t = tvec;
                }
            }
            cloud.clear();
            for (int i = 0; i < N; ++i) point3dForKp[i].clear();
            for (const auto &mr : matchRecords) {
                if (!poses[mr.imgA].valid || !poses[mr.imgB].valid) continue;
                const cv::Mat PA = buildP(K, poses[mr.imgA]);
                const cv::Mat PB = buildP(K, poses[mr.imgB]);
                cv::Mat pts4D;
                cv::triangulatePoints(PA, PB, mr.ptsA, mr.ptsB, pts4D);
                appendTriangulated(pts4D, poses[mr.imgA], cloud);
                for (int j = 0; j < pts4D.cols; ++j) {
                    const double w = pts4D.at<double>(3, j);
                    if (std::abs(w) < 1e-10) continue;
                    cv::Point3d wp(pts4D.at<double>(0, j) / w,
                                   pts4D.at<double>(1, j) / w,
                                   pts4D.at<double>(2, j) / w);
                    point3dForKp[mr.imgA][mr.kpA[j]] = wp;
                    point3dForKp[mr.imgB][mr.kpB[j]] = wp;
                }
            }
            cloud = removeOutliers(cloud, 3.0);
        }
#endif  // LASERAPP_USE_CERES_BA
    }

    // ── Phase 7.5: Second-pass loop closure (refined poses) ───────────────────
    // After BA has refined K and all camera poses, re-run the same BoW-lite loop
    // closure logic to catch pairs that failed geometric verification on the
    // noisy initial poses but now verify cleanly on BA-refined poses.
    // This is particularly effective on looped trajectories where images 0 and N-1
    // share content but phase-6.5 missed them due to poor pose estimates at the
    // time of first registration.
    if (N > 4) {
        QSet<quint64> matched2;
        matched2.reserve(allPairs.size());
        for (const auto &pm : allPairs) {
            const int lo = std::min(pm.i, pm.j), hi = std::max(pm.i, pm.j);
            matched2.insert(quint64(lo) * quint64(N) + quint64(hi));
        }
        QVector<cv::Mat> lcSigs2(N);
        for (int i = 0; i < N; ++i) {
            const int rows = std::min(200, allDesc[i].rows);
            if (rows > 0)
                cv::reduce(allDesc[i].rowRange(0, rows), lcSigs2[i], 0, cv::REDUCE_AVG, CV_32F);
            else
                lcSigs2[i] = cv::Mat::zeros(1, 128, CV_32F);
        }
        std::set<std::pair<int,int>> lcAttempted2;
        int lcAdded2 = 0;
        for (int i = 0; i < N; ++i) {
            if (!poses[i].valid) continue;
            std::vector<std::pair<float,int>> dists;
            dists.reserve(N);
            for (int j = i + 1; j < N; ++j) {
                if (!poses[j].valid) continue;
                if (matched2.contains(quint64(i) * quint64(N) + quint64(j))) continue;
                dists.emplace_back(float(cv::norm(lcSigs2[i] - lcSigs2[j])), j);
            }
            if (dists.empty()) continue;
            const int take = std::min(3, int(dists.size()));
            std::partial_sort(dists.begin(), dists.begin() + take, dists.end());
            for (int k = 0; k < take; ++k) {
                if (dists[k].first > 2.0f) break;
                const int j = dists[k].second;
                if (!lcAttempted2.insert({i, j}).second) continue;
                const int prevCount = allPairs.size();
                tryMatchPair(i, j);
                if (allPairs.size() == prevCount) continue;
                const int newIdx = allPairs.size() - 1;
                PairMatch &pm = allPairs[newIdx];
                const cv::Mat PA = buildP(K, poses[pm.i]);
                const cv::Mat PB = buildP(K, poses[pm.j]);
                cv::Mat pts4D;
                cv::triangulatePoints(PA, PB, pm.ptsI, pm.ptsJ, pts4D);
                const CameraPose &ref = poses[pm.i];
                for (int jj = 0; jj < pts4D.cols; ++jj) {
                    const double w = pts4D.at<double>(3, jj);
                    if (std::abs(w) < 1e-10) continue;
                    const double X = pts4D.at<double>(0, jj) / w;
                    const double Y = pts4D.at<double>(1, jj) / w;
                    const double Z = pts4D.at<double>(2, jj) / w;
                    const double d = ref.R.at<double>(2,0)*X + ref.R.at<double>(2,1)*Y
                                   + ref.R.at<double>(2,2)*Z + ref.t.at<double>(2);
                    if (d <= 0.0 || d > 1e5) continue;
                    point3dForKp[pm.i][pm.kpI[jj]] = cv::Point3d(X, Y, Z);
                    point3dForKp[pm.j][pm.kpJ[jj]] = cv::Point3d(X, Y, Z);
                }
                matchRecords.append({pm.i, pm.j,
                                     pm.ptsI, pm.ptsJ,
                                     QVector<int>(pm.kpI.begin(), pm.kpI.end()),
                                     QVector<int>(pm.kpJ.begin(), pm.kpJ.end())});
                pm.triangulated = true;
                matched2.insert(quint64(i) * quint64(N) + quint64(j));
                adjacent[pm.i].append(newIdx);
                adjacent[pm.j].append(newIdx);
                ++lcAdded2;
            }
        }
        if (lcAdded2 > 0)
            report(QStringLiteral("Loop closure (2nd pass, refined poses): %1 new constraint(s)").arg(lcAdded2));
    }

    // ── Phase 8: Dense MVS ─────────────────────────────────────────────────────
    // SGBM stereo on verified matchRecord pairs using BA-refined poses.
    // Baseline filter: only pairs with baseline in [0.15×, 4×] median baseline —
    // too-short baselines give noisy disparity; too-wide baselines push disparities
    // beyond numDisparities.  The all-pairs match graph means wide-angle pairs
    // (e.g. images 0↔7 in a circular walk) contribute depth maps that fill regions
    // missed by consecutive-only stereo.
    QVector<DepthFrame> depthFrames;   // Retained for TSDF fusion
    if (params.enableDenseMVS && N >= 2) {
        // Compute median baseline first.
        std::vector<double> blVec;
        blVec.reserve(matchRecords.size());
        for (const auto &mr : matchRecords) {
            if (!poses[mr.imgA].valid || !poses[mr.imgB].valid) continue;
            const cv::Mat R_rel = poses[mr.imgB].R * poses[mr.imgA].R.t();
            const cv::Mat t_rel = poses[mr.imgB].t - R_rel * poses[mr.imgA].t;
            blVec.push_back(cv::norm(t_rel));
        }
        if (!blVec.empty()) {
            std::sort(blVec.begin(), blVec.end());
            const double medBL = blVec[blVec.size() / 2];
            const double minBL = 0.15 * medBL;
            const double maxBL = 4.0  * medBL;

            report(QStringLiteral("Dense MVS: stereo depth for %1 pairs…")
                   .arg(matchRecords.size()));
            const int numDisp = ((params.sgbmNumDisparities + 15) / 16) * 16;
            const int blkSz   = (params.sgbmBlockSize | 1);
            auto sgbm = cv::StereoSGBM::create(
                0, numDisp, blkSz,
                8  * blkSz * blkSz,
                32 * blkSz * blkSz,
                1, 0, 10, 100, 32,
                cv::StereoSGBM::MODE_SGBM_3WAY
            );
            const cv::Size imgSz    = grays[0].size();

            for (const auto &mr : matchRecords) {
                if (!poses[mr.imgA].valid || !poses[mr.imgB].valid) continue;
                const cv::Mat R_rel   = poses[mr.imgB].R * poses[mr.imgA].R.t();
                const cv::Mat t_rel   = poses[mr.imgB].t - R_rel * poses[mr.imgA].t;
                const double  baseline = cv::norm(t_rel);
                if (baseline < minBL || baseline > maxBL) continue;

                cv::Mat R1, R2, P1D, P2D, Q;
                cv::Rect roi1, roi2;
                cv::stereoRectify(K, distCoeffs, K, distCoeffs, imgSz,
                                  R_rel, t_rel, R1, R2, P1D, P2D, Q,
                                  cv::CALIB_ZERO_DISPARITY, -1, imgSz, &roi1, &roi2);
                cv::Mat m1x, m1y, m2x, m2y;
                cv::initUndistortRectifyMap(K, distCoeffs, R1, P1D, imgSz, CV_32FC1, m1x, m1y);
                cv::initUndistortRectifyMap(K, distCoeffs, R2, P2D, imgSz, CV_32FC1, m2x, m2y);

                cv::Mat rect1, rect2;
                cv::remap(grays[mr.imgA], rect1, m1x, m1y, cv::INTER_LINEAR);
                cv::remap(grays[mr.imgB], rect2, m2x, m2y, cv::INTER_LINEAR);

                const cv::Rect roi = roi1 & roi2;
                if (roi.width < 50 || roi.height < 50) continue;

                // Pre-allocate to avoid repeated QVector reallocations in the
                // stride-2 inner loop (up to roi.area()/4 new points per pair).
                cloud.reserve(cloud.size() + (roi.width / 2) * (roi.height / 2));

                cv::Mat disp, pts3D;
                sgbm->compute(rect1, rect2, disp);
                cv::reprojectImageTo3D(disp, pts3D, Q, true);

                // World-frame transform: p_world = R_i^T * R1^T * p_rect - R_i^T * t_i
                const cv::Mat Rwr64 = poses[mr.imgA].R.t() * R1.t();
                const cv::Mat tc64  = -poses[mr.imgA].R.t() * poses[mr.imgA].t;
                float Rwr[9], tc[3];
                for (int r = 0; r < 3; ++r) {
                    tc[r] = float(tc64.at<double>(r));
                    for (int c = 0; c < 3; ++c)
                        Rwr[r*3+c] = float(Rwr64.at<double>(r, c));
                }
                const float depthMin = float(0.05 * baseline);
                const float depthMax = float(60.0 * baseline);

                for (int r = roi.y; r < roi.y + roi.height; r += 2) {
                    const cv::Vec3f *row = pts3D.ptr<cv::Vec3f>(r);
                    for (int c = roi.x; c < roi.x + roi.width; c += 2) {
                        const float px = row[c][0], py = row[c][1], pz = row[c][2];
                        if (pz > 9000.f || pz < depthMin || pz > depthMax) continue;
                        cloud.append(QVector3D(
                            Rwr[0]*px + Rwr[1]*py + Rwr[2]*pz + tc[0],
                            Rwr[3]*px + Rwr[4]*py + Rwr[5]*pz + tc[1],
                            Rwr[6]*px + Rwr[7]*py + Rwr[8]*pz + tc[2]
                        ));
                    }
                }

                // ── Capture depth frame for TSDF fusion ──────────────────
                if (params.enableTsdfFusion) {
                    DepthFrame df;
                    df.width  = pts3D.cols;
                    df.height = pts3D.rows;
                    df.depth.resize(df.width * df.height);
                    // Extract Z channel from the rectified 3D reprojection.
                    // pts3D is in rectified camera A space.
                    for (int r = 0; r < df.height; ++r) {
                        const cv::Vec3f *row = pts3D.ptr<cv::Vec3f>(r);
                        for (int c = 0; c < df.width; ++c) {
                            const float pz = row[c][2];
                            df.depth[r * df.width + c] =
                                (pz > depthMin && pz < depthMax && pz < 9000.f)
                                    ? pz : 0.0f;
                        }
                    }
                    // Intrinsics from rectified projection matrix P1D:
                    // P1D is 3×4, [fx 0 cx tx; 0 fy cy 0; 0 0 1 0]
                    df.K[0] = float(P1D.at<double>(0, 0)); // fx
                    df.K[1] = 0.0f;
                    df.K[2] = float(P1D.at<double>(0, 2)); // cx
                    df.K[3] = 0.0f;
                    df.K[4] = float(P1D.at<double>(1, 1)); // fy
                    df.K[5] = float(P1D.at<double>(1, 2)); // cy
                    df.K[6] = 0.0f;
                    df.K[7] = 0.0f;
                    df.K[8] = 1.0f;
                    // Camera-to-world pose for rectified camera A:
                    // Rrect_cam_to_world = R_A^T * R1^T  (= Rwr64)
                    // t_rect_cam_to_world = -R_A^T * t_A (= tc64)
                    for (int r = 0; r < 3; ++r)
                        for (int c = 0; c < 3; ++c)
                            df.Rcw[r * 3 + c] = Rwr[r * 3 + c];
                    df.tcw[0] = tc[0];
                    df.tcw[1] = tc[1];
                    df.tcw[2] = tc[2];
                    depthFrames.append(std::move(df));
                }
            }
        }
        cloud = removeOutliers(cloud, 2.5);

        // PatchMatch MVS: replace SGBM depth frames with denser ones for TSDF.
        // The SGBM sparse cloud is preserved for meshing; only depthFrames changes.
        if (params.enablePatchMatchMVS) {
            QVector<cv::Mat> pmRs(N), pmTs(N); QVector<bool> pmV(N);
            for (int i = 0; i < N; ++i) { pmRs[i]=poses[i].R; pmTs[i]=poses[i].t; pmV[i]=poses[i].valid; }
            depthFrames = runPatchMatchMVS(grays, pmRs, pmTs, pmV, K, distCoeffs, params);
        }
    }

    if (cloud.size() < 20) {
        if (errorOut)
            *errorOut = QStringLiteral("SfM produced too few 3-D points (%1). "
                "Try more photos with \u226550% overlap between consecutive shots.").arg(cloud.size());
        return {};
    }

    // Populate pose data for downstream texture projection.
    SfMResult sfmOut;
    sfmOut.sparseCloud = std::move(cloud);
    sfmOut.depthFrames = std::move(depthFrames);
    sfmOut.finalPoses  = std::move(poses);
    sfmOut.fFinal      = fShared;
    sfmOut.ccx         = ccx;
    sfmOut.ccy         = ccy;
    sfmOut.imageW      = imgSize.width;
    sfmOut.imageH      = imgSize.height;
    sfmOut.imgScales   = scales;
    return sfmOut;
}
#endif // LASERAPP_USE_PHOTOGRAMMETRY

// ─────────────────────────────────────────────────────────────────────────────
TriangleMesh runPhotogrammetry(const QVector<QString>       &imagePaths,
                                const PhotogrammetryParams   &params,
                                const QVector<PhotogrammetryShotMetadata> *shotMetadata,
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
        auto result = runSfMPipeline(imagePaths, params, shotMetadata, progress, &sfmError);
        if (result.ok()) {
            // Iso-Splat Fusion path: sparse TSDF + Gaussian splat anchoring.
            if (params.enableIsoSplatFusion && !result.depthFrames.isEmpty()) {
                auto isfResult = runIsoSplatFusion(
                    result.depthFrames, result.sparseCloud,
                    params.isoSplatParams,
                    progress ? [&](const IsoSplatProgress &p) {
                        progress({p.step, p.totalSteps, p.message});
                    } : IsoSplatProgressFn{});
                if (!isfResult.error.isEmpty() && errorOut)
                    *errorOut = isfResult.error;
                return isfResult.mesh;
            }
            // TSDF fusion path: sub-millimetre accuracy for CNC/3D printing.
            if (params.enableTsdfFusion && !result.depthFrames.isEmpty()) {
                return tsdfFusionToMesh(result.depthFrames,
                                        result.sparseCloud,
                                        params.tsdfResolution);
            }
            // Legacy path: binary-voxel Surface Nets (faster, lower accuracy).
            const int res = (params.enableDenseMVS && result.sparseCloud.size() > 10000)
                            ? params.denseMeshResolution : params.meshResolution;
            return pointCloudToMesh(result.sparseCloud, res);
        }
        // SfM failed — fall through to single-image depth fallback
        if (errorOut)
            *errorOut = sfmError + QStringLiteral("\nFalling back to single-image depth.");
    }
#endif

    // Single-image or fallback: depth AI on the first image.
    // Use QImageReader with EXIF auto-rotation for consistency with the SfM
    // load path (both must interpret portrait photos the same way).
    QImageReader rdr0(imagePaths[0]);
    rdr0.setAutoTransform(true);
    const QImage img = rdr0.read();
    if (img.isNull()) {
        if (errorOut) *errorOut = QStringLiteral("Cannot load: ") + imagePaths[0];
        return {};
    }
    // Preserve any SfM failure context already written to *errorOut — append
    // the AI fallback error rather than replacing the full context.
    QString fallbackErr;
    TriangleMesh fallbackMesh = singleImageToMesh(img, params, &fallbackErr);
    if (!fallbackErr.isEmpty() && errorOut)
        *errorOut += (errorOut->isEmpty() ? QString() : QStringLiteral("\n")) + fallbackErr;
    return fallbackMesh;
}

// ─── runPhotogrammetryFull ────────────────────────────────────────────────────
// Like runPhotogrammetry() but also attempts photo texture projection onto the
// mesh using the BA-refined camera poses.  The TexturedMesh in the result is
// valid only when OpenCV SfM ran (not in single-image fallback mode).

PhotogrammetryResult runPhotogrammetryFull(
    const QVector<QString>                    &imagePaths,
    const PhotogrammetryParams                &params,
    const QVector<PhotogrammetryShotMetadata> *shotMetadata,
    PhotogrammetryProgressFn                   progress)
{
    PhotogrammetryResult out;
    if (imagePaths.isEmpty()) { out.error = QStringLiteral("No images provided"); return out; }

#ifdef LASERAPP_USE_PHOTOGRAMMETRY
    if (!params.singleImageMode && imagePaths.size() >= 2) {
        if (progress) progress({0, 1, QStringLiteral("Starting SfM reconstruction...")});
        QString sfmError;
        SfMResult result = runSfMPipeline(imagePaths, params, shotMetadata, progress, &sfmError);
        if (result.ok()) {
            // Mesh extraction (same logic as runPhotogrammetry)
            if (params.enableIsoSplatFusion && !result.depthFrames.isEmpty()) {
                auto isfResult = runIsoSplatFusion(
                    result.depthFrames, result.sparseCloud, params.isoSplatParams,
                    progress ? [&](const IsoSplatProgress &p) {
                        progress({p.step, p.totalSteps, p.message});
                    } : IsoSplatProgressFn{});
                out.error = isfResult.error;
                out.mesh  = isfResult.mesh;
            } else if (params.enableTsdfFusion && !result.depthFrames.isEmpty()) {
                out.mesh = tsdfFusionToMesh(result.depthFrames, result.sparseCloud,
                                             params.tsdfResolution);
            } else {
                const int res = (params.enableDenseMVS && result.sparseCloud.size() > 10000)
                                ? params.denseMeshResolution : params.meshResolution;
                out.mesh = pointCloudToMesh(result.sparseCloud, res);
            }

            // Texture projection using BA-refined poses
            if (out.mesh.isValid()) {
                if (progress) progress({0, 1, QStringLiteral("Projecting textures...")});
                const int N = imagePaths.size();
                QVector<CameraTextureRecord> camRecs;
                camRecs.reserve(N);
                for (int i = 0; i < N; ++i) {
                    const CameraPose &p = result.finalPoses[i];
                    if (!p.valid) continue;
                    CameraTextureRecord rec;
                    for (int r = 0; r < 3; ++r)
                        for (int c = 0; c < 3; ++c)
                            rec.R[r * 3 + c] = float(p.R.at<double>(r, c));
                    for (int r = 0; r < 3; ++r)
                        rec.t[r] = float(p.t.at<double>(r));
                    // Intrinsics: undo downscale to map to original image coordinates
                    const double s = (i < result.imgScales.size()) ? result.imgScales[i] : 1.0;
                    rec.fx = float(result.fFinal / s);
                    rec.fy = float(result.fFinal / s);
                    rec.cx = float(result.ccx    / s);
                    rec.cy = float(result.ccy    / s);
                    // Actual original image dimensions (read quickly via header only)
                    QImageReader rdr(imagePaths[i]);
                    rdr.setAutoTransform(true);
                    const QSize sz = rdr.size();
                    rec.imageW = sz.isValid() ? sz.width()  : int(result.imageW / s);
                    rec.imageH = sz.isValid() ? sz.height() : int(result.imageH / s);
                    camRecs.append(rec);
                }
                QVector<QString> validPaths;
                validPaths.reserve(N);
                for (int i = 0; i < N; ++i)
                    if (result.finalPoses[i].valid) validPaths.append(imagePaths[i]);
                out.texturedMesh = projectTextures(out.mesh, validPaths, camRecs, 2048);
            }
            return out;
        }
        out.error = sfmError + QStringLiteral("\nFalling back to single-image depth.");
    }
#endif

    // Single-image fallback — no texture
    QImageReader rdr0(imagePaths[0]);
    rdr0.setAutoTransform(true);
    const QImage img = rdr0.read();
    if (img.isNull()) { out.error = QStringLiteral("Cannot load: ") + imagePaths[0]; return out; }
    QString fallbackErr;
    out.mesh = singleImageToMesh(img, params, &fallbackErr);
    if (!fallbackErr.isEmpty())
        out.error += (out.error.isEmpty() ? QString() : QStringLiteral("\n")) + fallbackErr;
    return out;
}

} // namespace laserapp
