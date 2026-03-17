// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "patchmatch_mvs.h"

#ifndef M_PI
static constexpr double M_PI = 3.14159265358979323846;
#endif

#ifdef LASERAPP_USE_PHOTOGRAMMETRY

#include <QRandomGenerator>

namespace laserapp {

namespace {

// ── 7×7 Zero-Mean Normalised Cross-Correlation ───────────────────────────────
// Bilinear interpolation is used for the source patch.
// Returns a score in [-1, +1], or -1 on out-of-bounds / low-variance patches.
static float zncc7x7(const cv::Mat &ref, const cv::Mat &src,
                     int ru, int rv, float su, float sv)
{
    constexpr int R = 3;
    // Reference bounds (integer coordinates)
    if (ru < R || rv < R || ru + R >= ref.cols || rv + R >= ref.rows) return -1.0f;
    // Source bounds (bilinear neighbourhood)
    if (su < float(R+1) || sv < float(R+1) ||
        su + float(R+1) >= float(src.cols) ||
        sv + float(R+1) >= float(src.rows)) return -1.0f;

    constexpr int N  = (2*R+1)*(2*R+1);   // 49
    float sumR  = 0, sumS  = 0;
    float sumRR = 0, sumSS = 0, sumRS = 0;

    for (int dv = -R; dv <= R; ++dv) {
        const uchar *rrow = ref.ptr<uchar>(rv + dv);
        for (int du = -R; du <= R; ++du) {
            const float rv_ = float(rrow[ru + du]);
            // bilinear interpolation for source pixel
            const float fx = su + float(du), fy = sv + float(dv);
            const int   x0 = int(fx), y0 = int(fy);
            if (x0 < 0 || y0 < 0 || x0 + 1 >= src.cols || y0 + 1 >= src.rows)
                return -1.0f;
            const float wx = fx - float(x0), wy = fy - float(y0);
            const float sv_ =
                (1-wx)*(1-wy)*float(src.at<uchar>(y0,   x0  )) +
                   wx *(1-wy)*float(src.at<uchar>(y0,   x0+1)) +
                (1-wx)*   wy *float(src.at<uchar>(y0+1, x0  )) +
                   wx *   wy *float(src.at<uchar>(y0+1, x0+1));
            sumR  += rv_;  sumS  += sv_;
            sumRR += rv_*rv_;  sumSS += sv_*sv_;  sumRS += rv_*sv_;
        }
    }
    const float mR = sumR / float(N),  mS = sumS / float(N);
    const float vR = sumRR / float(N) - mR*mR;
    const float vS = sumSS / float(N) - mS*mS;
    // Reject flat patches — variance below 0.04 (~0.2 grey-level std) is noise.
    if (vR < 0.04f || vS < 0.04f) return 0.0f;
    return (sumRS / float(N) - mR*mS) / std::sqrt(vR * vS);
}

// ── Per-source relative pose (precomputed, float for inner-loop speed) ────────
struct SrcPose {
    float R[9];   // relative rotation (ref→src world-to-camera)
    float t[3];   // relative translation
    bool  valid;
};

// ── Score a depth hypothesis for pixel (ru, rv) in camera `r` ────────────────
// Projects the fronto-parallel 3-D point d·K⁻¹[u,v,1]ᵀ into each source view
// and averages the ZNCC patch similarity scores.  No cv::Mat allocation in the
// hot path — all arithmetic uses precomputed float arrays.
static float scoreDepth(int ru, int rv, float d,
                        const QVector<cv::Mat> &grays, int refIdx,
                        const QVector<SrcPose> &sp,
                        float fx, float fy, float cx, float cy)
{
    if (d <= 0.0f) return -1.0f;
    // 3-D point in reference camera space (fronto-parallel at depth d)
    const float px = d * (float(ru) - cx) / fx;
    const float py = d * (float(rv) - cy) / fy;
    // pz = d

    float total = 0.0f;  int cnt = 0;
    for (int s = 0; s < sp.size(); ++s) {
        if (!sp[s].valid) continue;
        const float *R = sp[s].R,  *t = sp[s].t;
        const float qx = R[0]*px + R[1]*py + R[2]*d + t[0];
        const float qy = R[3]*px + R[4]*py + R[5]*d + t[1];
        const float qz = R[6]*px + R[7]*py + R[8]*d + t[2];
        if (qz < 0.01f) continue;
        const float su = fx * qx / qz + cx;
        const float sv = fy * qy / qz + cy;
        const float sc = zncc7x7(grays[refIdx], grays[s], ru, rv, su, sv);
        if (sc > -0.5f) { total += sc; ++cnt; }
    }
    return cnt > 0 ? total / float(cnt) : -1.0f;
}

} // anonymous namespace

// ─────────────────────────────────────────────────────────────────────────────
QVector<DepthFrame> runPatchMatchMVS(
    const QVector<cv::Mat>     &grays,
    const QVector<cv::Mat>     &Rs,
    const QVector<cv::Mat>     &ts,
    const QVector<bool>        &valid,
    const cv::Mat              &K,
    const cv::Mat              & /*distCoeffs — already applied upstream*/,
    const PhotogrammetryParams & /*params*/)
{
    const int N = grays.size();
    QVector<DepthFrame> result;
    if (N < 2) return result;

    const float fx = float(K.at<double>(0,0));
    const float fy = float(K.at<double>(1,1));
    const float cx = float(K.at<double>(0,2));
    const float cy = float(K.at<double>(1,2));
    const int   W  = grays[0].cols,  H = grays[0].rows;

    // Depth range: [nearZ, farZ] in the same relative units as the SfM reconstruction.
    // The SfM normalises the initial translation to unit length; typical scene depth
    // is 0.05–100× that baseline.  ZNCC scoring naturally rejects bad hypotheses, so
    // a wide range is safe — it only affects initialisation randomness.
    constexpr float kNearZ = 0.05f;
    constexpr float kFarZ  = 100.0f;

    QRandomGenerator rng;

    for (int r = 0; r < N; ++r) {
        if (!valid[r]) continue;

        // Pre-compute relative poses: R_rel = Rs[s]·Rs[r]ᵀ, t_rel = ts[s] - R_rel·ts[r]
        QVector<SrcPose> sp(N);
        for (int s = 0; s < N; ++s) {
            sp[s].valid = (s != r && valid[s]);
            if (!sp[s].valid) continue;
            const cv::Mat Rrel = Rs[s] * Rs[r].t();
            const cv::Mat trel = ts[s] - Rrel * ts[r];
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    sp[s].R[i*3+j] = float(Rrel.at<double>(i,j));
            for (int i = 0; i < 3; ++i)
                sp[s].t[i] = float(trel.at<double>(i));
        }

        // ── Phase A: random depth initialisation (stride-2 grid) ─────────────
        cv::Mat depthMap(H, W, CV_32F, cv::Scalar(0.0f));
        cv::Mat scoreMap(H, W, CV_32F, cv::Scalar(-1.0f));
        for (int v = 3; v < H-3; v += 2)
            for (int u = 3; u < W-3; u += 2) {
                const float d = kNearZ + float(rng.generateDouble()) * (kFarZ - kNearZ);
                depthMap.at<float>(v, u) = d;
                scoreMap.at<float>(v, u) = scoreDepth(u, v, d, grays, r, sp, fx, fy, cx, cy);
            }

        // ── Phase B: propagation + refinement (3 passes, halving depth range each) ─
        for (int iter = 0; iter < 3; ++iter) {
            const float dRange = (kFarZ - kNearZ) * std::pow(0.5f, float(iter + 1));
            const bool  fwd    = (iter % 2 == 0);

            for (int vi = 3; vi < H-3; vi += 2) {
                const int v = fwd ? vi : (H - 3 - (vi - 3));
                for (int ui = 3; ui < W-3; ui += 2) {
                    const int u = fwd ? ui : (W - 3 - (ui - 3));

                    float bestD = depthMap.at<float>(v, u);
                    float bestS = scoreMap.at<float>(v, u);

                    // Spatial propagation: check 2 directional neighbours.
                    const std::pair<int,int> nbrs[2] = {
                        { v + (fwd ? -2 :  2), u },
                        { v,                   u + (fwd ? -2 : 2) }
                    };
                    for (const auto &nb : nbrs) {
                        const int nv = nb.first, nu = nb.second;
                        if (nv < 3 || nv >= H-3 || nu < 3 || nu >= W-3) continue;
                        const float nd = depthMap.at<float>(nv, nu);
                        if (nd <= 0.0f) continue;
                        const float ns = scoreDepth(u, v, nd, grays, r, sp, fx, fy, cx, cy);
                        if (ns > bestS) { bestS = ns; bestD = nd; }
                    }

                    // Refinement: perturbed depth hypothesis.
                    const float delta = (float(rng.generateDouble()) * 2.0f - 1.0f) * dRange;
                    const float candD = std::clamp(bestD + delta, kNearZ, kFarZ);
                    const float candS = scoreDepth(u, v, candD, grays, r, sp, fx, fy, cx, cy);
                    if (candS > bestS) { bestS = candS; bestD = candD; }

                    depthMap.at<float>(v, u) = bestD;
                    scoreMap.at<float>(v, u) = bestS;
                }
            }
        }

        // ── Joint bilateral depth filter (guided by source grayscale) ─────────
        // Smooths depth in textureless regions while preserving discontinuities
        // at edges.  Uses a 9×9 kernel: sigma_s=5 px (spatial), sigma_r=12 grey
        // levels (intensity range).  Only valid depth samples contribute to the
        // weighted average, preventing diffusion across depth discontinuities.
        {
            const cv::Mat &guide  = grays[r];
            cv::Mat       filt    = depthMap.clone();
            constexpr float kSigS = 5.0f,  kSigR = 12.0f;
            constexpr float kInvSS = 1.0f / (2.0f * kSigS * kSigS);
            constexpr float kInvSR = 1.0f / (2.0f * kSigR * kSigR);
            constexpr int   kRad   = 4;    // 9×9 support
            for (int v = kRad; v < H - kRad; ++v) {
                for (int u = kRad; u < W - kRad; ++u) {
                    if (scoreMap.at<float>(v, u) <= 0.15f) continue;
                    const float gC   = float(guide.at<uchar>(v, u));
                    float sumD = 0.0f, sumW = 0.0f;
                    for (int dv = -kRad; dv <= kRad; ++dv) {
                        for (int du = -kRad; du <= kRad; ++du) {
                            const float nd = depthMap.at<float>(v + dv, u + du);
                            if (nd <= 0.0f) continue;
                            if (scoreMap.at<float>(v + dv, u + du) <= 0.15f) continue;
                            const float gN    = float(guide.at<uchar>(v + dv, u + du));
                            const float dDiff = gC - gN;
                            const float w = std::exp(-float(dv*dv + du*du) * kInvSS
                                                     - dDiff * dDiff        * kInvSR);
                            sumD += w * nd; sumW += w;
                        }
                    }
                    if (sumW > 1e-6f) filt.at<float>(v, u) = sumD / sumW;
                }
            }
            depthMap = filt;
        }

        // ── Pack into DepthFrame (camera Z_cam depths) ────────────────────────
        DepthFrame df;
        df.width  = W;
        df.height = H;
        df.depth.resize(W * H, 0.0f);
        for (int v = 0; v < H; ++v) {
            const float *dr = depthMap.ptr<float>(v);
            const float *sr = scoreMap.ptr<float>(v);
            for (int u = 0; u < W; ++u)
                df.depth[v*W+u] = (sr[u] > 0.25f && dr[u] > kNearZ) ? dr[u] : 0.0f;
        }
        // Intrinsics
        df.K[0] = fx; df.K[1] = 0;  df.K[2] = cx;
        df.K[3] = 0;  df.K[4] = fy; df.K[5] = cy;
        df.K[6] = 0;  df.K[7] = 0;  df.K[8] = 1;
        // Camera-to-world pose (Rs[r] is world-to-cam)
        const cv::Mat Rcw = Rs[r].t();
        const cv::Mat tcw = -Rs[r].t() * ts[r];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                df.Rcw[i*3+j] = float(Rcw.at<double>(i,j));
        df.tcw[0] = float(tcw.at<double>(0));
        df.tcw[1] = float(tcw.at<double>(1));
        df.tcw[2] = float(tcw.at<double>(2));
        result.append(std::move(df));
    }
    return result;
}

} // namespace laserapp

#endif // LASERAPP_USE_PHOTOGRAMMETRY
