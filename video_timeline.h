// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Video Timeline Engine — clip composition and export
//    (Canva video editing parity)
// ═══════════════════════════════════════════════════════════════

/// Clip media type.
enum class ClipType {
    Video,      ///< Media file (MP4, WebM, etc.)
    Image,      ///< Still image displayed for a duration
    SvgDesign,  ///< AxisGlam SvgDocument rendered as frame
    Solid,      ///< Solid color background
    Text,       ///< Animated title/text overlay
};

/// Transition between clips.
enum class TransitionType {
    None,
    Cut,
    Dissolve,
    FadeBlack,
    FadeWhite,
    SlideLeft,
    SlideRight,
    SlideUp,
    SlideDown,
    Wipe,
    Zoom,
    Blur
};

/// A single clip on the timeline.
struct TimelineClip {
    int       id         = -1;
    ClipType  type       = ClipType::Image;
    QString   sourcePath;        ///< File path or resource URI
    double    startTime  = 0.0;  ///< Position on timeline (seconds)
    double    duration   = 5.0;  ///< Display duration (seconds)
    double    trimStart  = 0.0;  ///< In-point within source media
    double    trimEnd    = -1.0; ///< Out-point (-1 = natural end)
    double    speed      = 1.0;  ///< Playback speed multiplier
    double    opacity    = 1.0;
    int       trackIndex = 0;    ///< Which track (layer) this clip is on
    QRectF    cropRect;          ///< Crop region (normalized 0..1)
    QColor    solidColor;        ///< Used when type == Solid
    QString   textContent;       ///< Used when type == Text
    QString   fontFamily;
    double    fontSize   = 36.0;
    bool      muted      = false;

    QJsonObject toJson() const;
    static TimelineClip fromJson(const QJsonObject &obj);
};

/// Transition spec between two clips.
struct ClipTransition {
    TransitionType type     = TransitionType::None;
    double         duration = 0.5;  ///< Overlap duration (seconds)
    int            fromClipId = -1;
    int            toClipId   = -1;

    QJsonObject toJson() const;
    static ClipTransition fromJson(const QJsonObject &obj);
};

/// Audio track entry.
struct AudioTrack {
    int     id          = -1;
    QString sourcePath;
    double  startTime   = 0.0;
    double  duration    = -1.0;  ///< -1 = full file length
    double  trimStart   = 0.0;
    double  volume      = 1.0;
    bool    loop        = false;
    bool    fadeIn       = false;
    bool    fadeOut      = false;
    double  fadeInDur    = 1.0;
    double  fadeOutDur   = 1.0;

    QJsonObject toJson() const;
    static AudioTrack fromJson(const QJsonObject &obj);
};

/// A named track (layer) in the timeline.
struct TimelineTrack {
    int     index    = 0;
    QString name;
    bool    visible  = true;
    bool    locked   = false;
    double  opacity  = 1.0;
    enum BlendMode { Normal, Multiply, Screen, Overlay, Darken, Lighten };
    BlendMode blend  = Normal;

    QJsonObject toJson() const;
    static TimelineTrack fromJson(const QJsonObject &obj);
};

/// Video export configuration.
struct VideoExportSettings {
    int     width       = 1920;
    int     height      = 1080;
    double  fps         = 30.0;
    QString format      = QStringLiteral("mp4");    ///< "mp4", "webm", "gif"
    QString codec       = QStringLiteral("h264");   ///< "h264", "vp9", "gif"
    int     videoBitrate = 8000;      ///< kbps
    int     audioBitrate = 192;       ///< kbps
    QString audioCodec  = QStringLiteral("aac");
    QString outputPath;

    QJsonObject toJson() const;
    static VideoExportSettings fromJson(const QJsonObject &obj);
};

/// Keyframe for clip animation (position, scale, rotation, opacity over time).
struct ClipKeyframe {
    double time     = 0.0;   ///< Time offset from clip start (seconds)
    double x        = 0.0;
    double y        = 0.0;
    double scaleX   = 1.0;
    double scaleY   = 1.0;
    double rotation = 0.0;
    double opacity  = 1.0;
    enum Easing { Linear, EaseIn, EaseOut, EaseInOut };
    Easing easing   = Linear;

    QJsonObject toJson() const;
    static ClipKeyframe fromJson(const QJsonObject &obj);
};

/// The complete video project.
class VideoTimeline : public QObject {
    Q_OBJECT
public:
    explicit VideoTimeline(QObject *parent = nullptr);
    ~VideoTimeline() override;

    // ── Project settings ───────────────────────────────────────
    double totalDuration() const;
    void   setCanvasSize(int width, int height);
    int    canvasWidth() const;
    int    canvasHeight() const;
    void   setFrameRate(double fps);
    double frameRate() const;

    // ── Clip management ────────────────────────────────────────
    int  addClip(const TimelineClip &clip);
    bool removeClip(int clipId);
    bool moveClip(int clipId, double newStartTime, int newTrack);
    bool trimClip(int clipId, double newStart, double newEnd);
    bool setClipSpeed(int clipId, double speed);
    bool splitClip(int clipId, double splitTime);
    TimelineClip *clip(int clipId);
    const TimelineClip *clip(int clipId) const;
    QVector<TimelineClip> allClips() const;
    QVector<TimelineClip> clipsOnTrack(int trackIndex) const;
    QVector<TimelineClip> clipsAtTime(double time) const;

    // ── Track management ───────────────────────────────────────
    int  addTrack(const QString &name);
    bool removeTrack(int index);
    bool renameTrack(int index, const QString &name);
    int  trackCount() const;
    const QVector<TimelineTrack> &tracks() const;

    // ── Transitions ────────────────────────────────────────────
    void addTransition(const ClipTransition &trans);
    void removeTransition(int fromClipId, int toClipId);
    ClipTransition transition(int fromClipId, int toClipId) const;
    QVector<ClipTransition> allTransitions() const;

    // ── Audio ──────────────────────────────────────────────────
    int  addAudioTrack(const AudioTrack &track);
    bool removeAudioTrack(int id);
    AudioTrack *audioTrack(int id);
    QVector<AudioTrack> allAudioTracks() const;

    // ── Clip keyframe animation ────────────────────────────────
    void addKeyframe(int clipId, const ClipKeyframe &kf);
    void removeKeyframes(int clipId);
    QVector<ClipKeyframe> keyframes(int clipId) const;
    ClipKeyframe interpolateAt(int clipId, double time) const;

    // ── Playback / scrubbing ───────────────────────────────────
    void   setPlayheadTime(double time);
    double playheadTime() const;

    /// Render a single frame at the given time as a QImage.
    QImage renderFrame(double time) const;

    // ── Export ──────────────────────────────────────────────────
    /// Export the timeline to a video file (blocking).
    bool exportVideo(const VideoExportSettings &settings,
                     std::function<void(int frame, int totalFrames)> progress = {});

    /// Export timeline as an animated GIF.
    bool exportGif(const QString &outputPath, int width, int height,
                   double fps = 15.0, int loopCount = 0);

    /// Export all frames as numbered PNG sequence.
    bool exportFrameSequence(const QString &outputDir, int width, int height,
                             double fps = 30.0);

    // ── Persistence ────────────────────────────────────────────
    QJsonObject toJson() const;
    static VideoTimeline *fromJson(const QJsonObject &obj,
                                    QObject *parent = nullptr);

signals:
    void clipAdded(int clipId);
    void clipRemoved(int clipId);
    void clipChanged(int clipId);
    void trackAdded(int index);
    void trackRemoved(int index);
    void playheadChanged(double time);
    void durationChanged(double total);
    void exportProgress(int frame, int totalFrames);

private:
    int nextClipId();
    int nextAudioId();
    void recalcDuration();
    static double applyEasing(double t, ClipKeyframe::Easing easing);

    QVector<TimelineClip>    clips_;
    QVector<ClipTransition>  transitions_;
    QVector<AudioTrack>      audioTracks_;
    QVector<TimelineTrack>   tracks_;
    QHash<int, QVector<ClipKeyframe>> clipKeyframes_;
    int    nextClipId_  = 1;
    int    nextAudioId_ = 1;
    int    canvasW_     = 1920;
    int    canvasH_     = 1080;
    double fps_         = 30.0;
    double playhead_    = 0.0;
    double totalDuration_ = 0.0;
};

} // namespace laserapp
