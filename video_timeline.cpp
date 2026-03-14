// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "video_timeline.h"

#include <QDir>
#include <QJsonArray>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Serialization helpers
// ═══════════════════════════════════════════════════════════════

QJsonObject TimelineClip::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")]    = id;
    o[QStringLiteral("type")]  = static_cast<int>(type);
    o[QStringLiteral("src")]   = sourcePath;
    o[QStringLiteral("start")] = startTime;
    o[QStringLiteral("dur")]   = duration;
    o[QStringLiteral("trimS")] = trimStart;
    o[QStringLiteral("trimE")] = trimEnd;
    o[QStringLiteral("speed")] = speed;
    o[QStringLiteral("alpha")] = opacity;
    o[QStringLiteral("track")] = trackIndex;
    o[QStringLiteral("text")]  = textContent;
    o[QStringLiteral("font")]  = fontFamily;
    o[QStringLiteral("fsize")] = fontSize;
    o[QStringLiteral("muted")] = muted;
    if (solidColor.isValid())
        o[QStringLiteral("color")] = solidColor.name(QColor::HexArgb);
    return o;
}

TimelineClip TimelineClip::fromJson(const QJsonObject &obj)
{
    TimelineClip c;
    c.id          = obj[QStringLiteral("id")].toInt(-1);
    c.type        = static_cast<ClipType>(obj[QStringLiteral("type")].toInt());
    c.sourcePath  = obj[QStringLiteral("src")].toString();
    c.startTime   = obj[QStringLiteral("start")].toDouble();
    c.duration    = obj[QStringLiteral("dur")].toDouble(5.0);
    c.trimStart   = obj[QStringLiteral("trimS")].toDouble();
    c.trimEnd     = obj[QStringLiteral("trimE")].toDouble(-1.0);
    c.speed       = obj[QStringLiteral("speed")].toDouble(1.0);
    c.opacity     = obj[QStringLiteral("alpha")].toDouble(1.0);
    c.trackIndex  = obj[QStringLiteral("track")].toInt();
    c.textContent = obj[QStringLiteral("text")].toString();
    c.fontFamily  = obj[QStringLiteral("font")].toString();
    c.fontSize    = obj[QStringLiteral("fsize")].toDouble(36.0);
    c.muted       = obj[QStringLiteral("muted")].toBool();
    if (obj.contains(QStringLiteral("color")))
        c.solidColor = QColor(obj[QStringLiteral("color")].toString());
    return c;
}

QJsonObject ClipTransition::toJson() const
{
    return QJsonObject{
        {QStringLiteral("type"), static_cast<int>(type)},
        {QStringLiteral("dur"),  duration},
        {QStringLiteral("from"), fromClipId},
        {QStringLiteral("to"),   toClipId}
    };
}

ClipTransition ClipTransition::fromJson(const QJsonObject &obj)
{
    ClipTransition t;
    t.type       = static_cast<TransitionType>(obj[QStringLiteral("type")].toInt());
    t.duration   = obj[QStringLiteral("dur")].toDouble(0.5);
    t.fromClipId = obj[QStringLiteral("from")].toInt(-1);
    t.toClipId   = obj[QStringLiteral("to")].toInt(-1);
    return t;
}

QJsonObject AudioTrack::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")]      = id;
    o[QStringLiteral("src")]     = sourcePath;
    o[QStringLiteral("start")]   = startTime;
    o[QStringLiteral("dur")]     = duration;
    o[QStringLiteral("trimS")]   = trimStart;
    o[QStringLiteral("vol")]     = volume;
    o[QStringLiteral("loop")]    = loop;
    o[QStringLiteral("fadeIn")]  = fadeIn;
    o[QStringLiteral("fadeOut")] = fadeOut;
    o[QStringLiteral("fiDur")]   = fadeInDur;
    o[QStringLiteral("foDur")]   = fadeOutDur;
    return o;
}

AudioTrack AudioTrack::fromJson(const QJsonObject &obj)
{
    AudioTrack a;
    a.id         = obj[QStringLiteral("id")].toInt(-1);
    a.sourcePath = obj[QStringLiteral("src")].toString();
    a.startTime  = obj[QStringLiteral("start")].toDouble();
    a.duration   = obj[QStringLiteral("dur")].toDouble(-1.0);
    a.trimStart  = obj[QStringLiteral("trimS")].toDouble();
    a.volume     = obj[QStringLiteral("vol")].toDouble(1.0);
    a.loop       = obj[QStringLiteral("loop")].toBool();
    a.fadeIn     = obj[QStringLiteral("fadeIn")].toBool();
    a.fadeOut    = obj[QStringLiteral("fadeOut")].toBool();
    a.fadeInDur  = obj[QStringLiteral("fiDur")].toDouble(1.0);
    a.fadeOutDur = obj[QStringLiteral("foDur")].toDouble(1.0);
    return a;
}

QJsonObject TimelineTrack::toJson() const
{
    return QJsonObject{
        {QStringLiteral("idx"),     index},
        {QStringLiteral("name"),    name},
        {QStringLiteral("vis"),     visible},
        {QStringLiteral("locked"),  locked},
        {QStringLiteral("alpha"),   opacity},
        {QStringLiteral("blend"),   static_cast<int>(blend)}
    };
}

TimelineTrack TimelineTrack::fromJson(const QJsonObject &obj)
{
    TimelineTrack t;
    t.index   = obj[QStringLiteral("idx")].toInt();
    t.name    = obj[QStringLiteral("name")].toString();
    t.visible = obj[QStringLiteral("vis")].toBool(true);
    t.locked  = obj[QStringLiteral("locked")].toBool();
    t.opacity = obj[QStringLiteral("alpha")].toDouble(1.0);
    t.blend   = static_cast<TimelineTrack::BlendMode>(obj[QStringLiteral("blend")].toInt());
    return t;
}

QJsonObject VideoExportSettings::toJson() const
{
    return QJsonObject{
        {QStringLiteral("w"), width}, {QStringLiteral("h"), height},
        {QStringLiteral("fps"), fps}, {QStringLiteral("fmt"), format},
        {QStringLiteral("codec"), codec}, {QStringLiteral("vbr"), videoBitrate},
        {QStringLiteral("abr"), audioBitrate}, {QStringLiteral("acodec"), audioCodec},
        {QStringLiteral("out"), outputPath}
    };
}

VideoExportSettings VideoExportSettings::fromJson(const QJsonObject &obj)
{
    VideoExportSettings s;
    s.width        = obj[QStringLiteral("w")].toInt(1920);
    s.height       = obj[QStringLiteral("h")].toInt(1080);
    s.fps          = obj[QStringLiteral("fps")].toDouble(30.0);
    s.format       = obj[QStringLiteral("fmt")].toString(QStringLiteral("mp4"));
    s.codec        = obj[QStringLiteral("codec")].toString(QStringLiteral("h264"));
    s.videoBitrate = obj[QStringLiteral("vbr")].toInt(8000);
    s.audioBitrate = obj[QStringLiteral("abr")].toInt(192);
    s.audioCodec   = obj[QStringLiteral("acodec")].toString(QStringLiteral("aac"));
    s.outputPath   = obj[QStringLiteral("out")].toString();
    return s;
}

QJsonObject ClipKeyframe::toJson() const
{
    return QJsonObject{
        {QStringLiteral("t"), time},
        {QStringLiteral("x"), x}, {QStringLiteral("y"), y},
        {QStringLiteral("sx"), scaleX}, {QStringLiteral("sy"), scaleY},
        {QStringLiteral("rot"), rotation}, {QStringLiteral("a"), opacity},
        {QStringLiteral("ease"), static_cast<int>(easing)}
    };
}

ClipKeyframe ClipKeyframe::fromJson(const QJsonObject &obj)
{
    ClipKeyframe kf;
    kf.time     = obj[QStringLiteral("t")].toDouble();
    kf.x        = obj[QStringLiteral("x")].toDouble();
    kf.y        = obj[QStringLiteral("y")].toDouble();
    kf.scaleX   = obj[QStringLiteral("sx")].toDouble(1.0);
    kf.scaleY   = obj[QStringLiteral("sy")].toDouble(1.0);
    kf.rotation = obj[QStringLiteral("rot")].toDouble();
    kf.opacity  = obj[QStringLiteral("a")].toDouble(1.0);
    kf.easing   = static_cast<ClipKeyframe::Easing>(obj[QStringLiteral("ease")].toInt());
    return kf;
}

// ═══════════════════════════════════════════════════════════════
//  VideoTimeline
// ═══════════════════════════════════════════════════════════════

VideoTimeline::VideoTimeline(QObject *parent) : QObject(parent)
{
    tracks_.append({0, QStringLiteral("Main"), true, false, 1.0, TimelineTrack::Normal});
}

VideoTimeline::~VideoTimeline() = default;

double VideoTimeline::totalDuration() const { return totalDuration_; }

void VideoTimeline::setCanvasSize(int w, int h) { canvasW_ = w; canvasH_ = h; }
int  VideoTimeline::canvasWidth() const  { return canvasW_; }
int  VideoTimeline::canvasHeight() const { return canvasH_; }
void VideoTimeline::setFrameRate(double fps) { fps_ = fps; }
double VideoTimeline::frameRate() const { return fps_; }

int VideoTimeline::nextClipId()  { return nextClipId_++; }
int VideoTimeline::nextAudioId() { return nextAudioId_++; }

void VideoTimeline::recalcDuration()
{
    double maxEnd = 0.0;
    for (const auto &c : clips_)
        maxEnd = std::max(maxEnd, c.startTime + c.duration);
    for (const auto &a : audioTracks_)
        if (a.duration > 0)
            maxEnd = std::max(maxEnd, a.startTime + a.duration);
    if (maxEnd != totalDuration_) {
        totalDuration_ = maxEnd;
        emit durationChanged(totalDuration_);
    }
}

// ── Clip management ────────────────────────────────────────────

int VideoTimeline::addClip(const TimelineClip &clip)
{
    TimelineClip c = clip;
    c.id = nextClipId();
    clips_.append(c);
    recalcDuration();
    emit clipAdded(c.id);
    return c.id;
}

bool VideoTimeline::removeClip(int clipId)
{
    for (int i = 0; i < clips_.size(); ++i) {
        if (clips_[i].id == clipId) {
            clips_.removeAt(i);
            // Remove related transitions
            transitions_.erase(
                std::remove_if(transitions_.begin(), transitions_.end(),
                    [clipId](const ClipTransition &t) {
                        return t.fromClipId == clipId || t.toClipId == clipId;
                    }),
                transitions_.end());
            clipKeyframes_.remove(clipId);
            recalcDuration();
            emit clipRemoved(clipId);
            return true;
        }
    }
    return false;
}

bool VideoTimeline::moveClip(int clipId, double newStartTime, int newTrack)
{
    for (auto &c : clips_) {
        if (c.id == clipId) {
            c.startTime  = std::max(0.0, newStartTime);
            c.trackIndex = newTrack;
            recalcDuration();
            emit clipChanged(clipId);
            return true;
        }
    }
    return false;
}

bool VideoTimeline::trimClip(int clipId, double newStart, double newEnd)
{
    for (auto &c : clips_) {
        if (c.id == clipId) {
            c.trimStart = std::max(0.0, newStart);
            c.trimEnd   = newEnd;
            if (c.trimEnd > 0 && c.trimEnd > c.trimStart)
                c.duration = (c.trimEnd - c.trimStart) / c.speed;
            emit clipChanged(clipId);
            recalcDuration();
            return true;
        }
    }
    return false;
}

bool VideoTimeline::setClipSpeed(int clipId, double speed)
{
    if (speed <= 0.01) return false;
    for (auto &c : clips_) {
        if (c.id == clipId) {
            double oldSpeed = c.speed;
            c.speed = speed;
            c.duration *= oldSpeed / speed;
            recalcDuration();
            emit clipChanged(clipId);
            return true;
        }
    }
    return false;
}

bool VideoTimeline::splitClip(int clipId, double splitTime)
{
    TimelineClip *original = clip(clipId);
    if (!original) return false;
    double relSplit = splitTime - original->startTime;
    if (relSplit <= 0.01 || relSplit >= original->duration - 0.01)
        return false;

    TimelineClip second = *original;
    second.id = nextClipId();
    second.startTime  = splitTime;
    second.duration   = original->duration - relSplit;
    second.trimStart  = original->trimStart + relSplit * original->speed;
    original->duration = relSplit;

    clips_.append(second);
    emit clipChanged(clipId);
    emit clipAdded(second.id);
    return true;
}

TimelineClip *VideoTimeline::clip(int clipId)
{
    for (auto &c : clips_)
        if (c.id == clipId) return &c;
    return nullptr;
}

const TimelineClip *VideoTimeline::clip(int clipId) const
{
    for (const auto &c : clips_)
        if (c.id == clipId) return &c;
    return nullptr;
}

QVector<TimelineClip> VideoTimeline::allClips() const { return clips_; }

QVector<TimelineClip> VideoTimeline::clipsOnTrack(int trackIndex) const
{
    QVector<TimelineClip> result;
    for (const auto &c : clips_)
        if (c.trackIndex == trackIndex) result.append(c);
    return result;
}

QVector<TimelineClip> VideoTimeline::clipsAtTime(double time) const
{
    QVector<TimelineClip> result;
    for (const auto &c : clips_)
        if (time >= c.startTime && time < c.startTime + c.duration)
            result.append(c);
    std::sort(result.begin(), result.end(),
              [](const TimelineClip &a, const TimelineClip &b) {
                  return a.trackIndex < b.trackIndex;
              });
    return result;
}

// ── Track management ───────────────────────────────────────────

int VideoTimeline::addTrack(const QString &name)
{
    int idx = tracks_.size();
    tracks_.append({idx, name, true, false, 1.0, TimelineTrack::Normal});
    emit trackAdded(idx);
    return idx;
}

bool VideoTimeline::removeTrack(int index)
{
    if (index < 0 || index >= tracks_.size()) return false;
    // Don't allow removing the last track
    if (tracks_.size() <= 1) return false;
    tracks_.removeAt(index);
    // Renumber remaining tracks
    for (int i = 0; i < tracks_.size(); ++i)
        tracks_[i].index = i;
    // Remove clips on deleted track, shift higher tracks down
    clips_.erase(std::remove_if(clips_.begin(), clips_.end(),
        [index](const TimelineClip &c) { return c.trackIndex == index; }),
        clips_.end());
    for (auto &c : clips_)
        if (c.trackIndex > index) --c.trackIndex;
    emit trackRemoved(index);
    return true;
}

bool VideoTimeline::renameTrack(int index, const QString &name)
{
    if (index < 0 || index >= tracks_.size()) return false;
    tracks_[index].name = name;
    return true;
}

int  VideoTimeline::trackCount() const { return tracks_.size(); }
const QVector<TimelineTrack> &VideoTimeline::tracks() const { return tracks_; }

// ── Transitions ────────────────────────────────────────────────

void VideoTimeline::addTransition(const ClipTransition &trans)
{
    // Replace existing transition between same clips
    for (auto &t : transitions_) {
        if (t.fromClipId == trans.fromClipId && t.toClipId == trans.toClipId) {
            t = trans;
            return;
        }
    }
    transitions_.append(trans);
}

void VideoTimeline::removeTransition(int fromClipId, int toClipId)
{
    transitions_.erase(
        std::remove_if(transitions_.begin(), transitions_.end(),
            [fromClipId, toClipId](const ClipTransition &t) {
                return t.fromClipId == fromClipId && t.toClipId == toClipId;
            }),
        transitions_.end());
}

ClipTransition VideoTimeline::transition(int fromClipId, int toClipId) const
{
    for (const auto &t : transitions_)
        if (t.fromClipId == fromClipId && t.toClipId == toClipId) return t;
    return {};
}

QVector<ClipTransition> VideoTimeline::allTransitions() const { return transitions_; }

// ── Audio ──────────────────────────────────────────────────────

int VideoTimeline::addAudioTrack(const AudioTrack &track)
{
    AudioTrack a = track;
    a.id = nextAudioId();
    audioTracks_.append(a);
    recalcDuration();
    return a.id;
}

bool VideoTimeline::removeAudioTrack(int id)
{
    for (int i = 0; i < audioTracks_.size(); ++i) {
        if (audioTracks_[i].id == id) {
            audioTracks_.removeAt(i);
            recalcDuration();
            return true;
        }
    }
    return false;
}

AudioTrack *VideoTimeline::audioTrack(int id)
{
    for (auto &a : audioTracks_)
        if (a.id == id) return &a;
    return nullptr;
}

QVector<AudioTrack> VideoTimeline::allAudioTracks() const { return audioTracks_; }

// ── Keyframe animation ────────────────────────────────────────

void VideoTimeline::addKeyframe(int clipId, const ClipKeyframe &kf)
{
    auto &kfs = clipKeyframes_[clipId];
    // Insert sorted by time
    auto it = std::lower_bound(kfs.begin(), kfs.end(), kf,
        [](const ClipKeyframe &a, const ClipKeyframe &b) { return a.time < b.time; });
    kfs.insert(it, kf);
}

void VideoTimeline::removeKeyframes(int clipId)
{
    clipKeyframes_.remove(clipId);
}

QVector<ClipKeyframe> VideoTimeline::keyframes(int clipId) const
{
    return clipKeyframes_.value(clipId);
}

double VideoTimeline::applyEasing(double t, ClipKeyframe::Easing easing)
{
    switch (easing) {
    case ClipKeyframe::EaseIn:    return t * t;
    case ClipKeyframe::EaseOut:   return t * (2.0 - t);
    case ClipKeyframe::EaseInOut: return t < 0.5 ? 2 * t * t : -1 + (4 - 2 * t) * t;
    default:                      return t;
    }
}

ClipKeyframe VideoTimeline::interpolateAt(int clipId, double time) const
{
    auto kfs = clipKeyframes_.value(clipId);
    if (kfs.isEmpty()) return {};
    if (kfs.size() == 1) return kfs.first();
    if (time <= kfs.first().time) return kfs.first();
    if (time >= kfs.last().time) return kfs.last();

    for (int i = 0; i + 1 < kfs.size(); ++i) {
        if (time >= kfs[i].time && time <= kfs[i + 1].time) {
            double span = kfs[i + 1].time - kfs[i].time;
            double t = (span > 1e-9) ? (time - kfs[i].time) / span : 0.0;
            t = applyEasing(t, kfs[i + 1].easing);
            ClipKeyframe result;
            result.time     = time;
            result.x        = kfs[i].x + (kfs[i + 1].x - kfs[i].x) * t;
            result.y        = kfs[i].y + (kfs[i + 1].y - kfs[i].y) * t;
            result.scaleX   = kfs[i].scaleX + (kfs[i + 1].scaleX - kfs[i].scaleX) * t;
            result.scaleY   = kfs[i].scaleY + (kfs[i + 1].scaleY - kfs[i].scaleY) * t;
            result.rotation = kfs[i].rotation + (kfs[i + 1].rotation - kfs[i].rotation) * t;
            result.opacity  = kfs[i].opacity + (kfs[i + 1].opacity - kfs[i].opacity) * t;
            return result;
        }
    }
    return kfs.last();
}

// ── Playback ───────────────────────────────────────────────────

void VideoTimeline::setPlayheadTime(double time)
{
    playhead_ = std::max(0.0, std::min(time, totalDuration_));
    emit playheadChanged(playhead_);
}

double VideoTimeline::playheadTime() const { return playhead_; }

QImage VideoTimeline::renderFrame(double time) const
{
    QImage frame(canvasW_, canvasH_, QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::black);
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    auto visibleClips = clipsAtTime(time);

    for (const auto &clip : visibleClips) {
        // Skip invisible tracks
        if (clip.trackIndex < tracks_.size() && !tracks_[clip.trackIndex].visible)
            continue;

        double trackOpacity = (clip.trackIndex < tracks_.size())
                                  ? tracks_[clip.trackIndex].opacity : 1.0;

        painter.save();
        painter.setOpacity(clip.opacity * trackOpacity);

        // Apply keyframe animation
        auto kf = interpolateAt(clip.id, time - clip.startTime);
        if (!clipKeyframes_.value(clip.id).isEmpty()) {
            painter.translate(kf.x, kf.y);
            painter.translate(canvasW_ / 2.0, canvasH_ / 2.0);
            painter.rotate(kf.rotation);
            painter.scale(kf.scaleX, kf.scaleY);
            painter.translate(-canvasW_ / 2.0, -canvasH_ / 2.0);
            painter.setOpacity(painter.opacity() * kf.opacity);
        }

        switch (clip.type) {
        case ClipType::Solid:
            painter.fillRect(0, 0, canvasW_, canvasH_, clip.solidColor);
            break;
        case ClipType::Image: {
            QImage img(clip.sourcePath);
            if (!img.isNull())
                painter.drawImage(QRectF(0, 0, canvasW_, canvasH_), img);
            break;
        }
        case ClipType::Text: {
            QFont font(clip.fontFamily, static_cast<int>(clip.fontSize));
            painter.setFont(font);
            painter.setPen(Qt::white);
            painter.drawText(QRectF(0, 0, canvasW_, canvasH_),
                             Qt::AlignCenter | Qt::TextWordWrap, clip.textContent);
            break;
        }
        default:
            break;
        }
        painter.restore();
    }
    return frame;
}

// ── Export ──────────────────────────────────────────────────────

bool VideoTimeline::exportVideo(const VideoExportSettings &,
                                 std::function<void(int, int)>)
{
    // Video encoding requires FFmpeg integration (platform-specific).
    // This method provides the timeline rendering infrastructure;
    // actual encoding is delegated to FFmpeg CLI or libavcodec.
    return false;
}

bool VideoTimeline::exportGif(const QString &outputPath, int width, int height,
                               double fps, int)
{
    if (totalDuration_ <= 0 || fps <= 0) return false;
    int totalFrames = static_cast<int>(totalDuration_ * fps);
    if (totalFrames <= 0) return false;

    // Save frame sequence, then combine (GIF assembly via external tool)
    QDir dir(outputPath + QStringLiteral(".frames"));
    dir.mkpath(QStringLiteral("."));

    int saved = canvasW_; int savedH = canvasH_;
    canvasW_ = width; canvasH_ = height;

    for (int f = 0; f < totalFrames; ++f) {
        double t = f / fps;
        QImage frame = renderFrame(t);
        frame.save(dir.filePath(QStringLiteral("frame_%1.png").arg(f, 5, 10, QLatin1Char('0'))));
        emit exportProgress(f, totalFrames);
    }

    canvasW_ = saved; canvasH_ = savedH;
    return true;
}

bool VideoTimeline::exportFrameSequence(const QString &outputDir,
                                         int width, int height, double fps)
{
    if (totalDuration_ <= 0 || fps <= 0) return false;
    QDir dir(outputDir);
    if (!dir.exists()) dir.mkpath(QStringLiteral("."));

    int totalFrames = static_cast<int>(totalDuration_ * fps);
    int saved = canvasW_; int savedH = canvasH_;
    canvasW_ = width; canvasH_ = height;

    for (int f = 0; f < totalFrames; ++f) {
        double t = f / fps;
        QImage frame = renderFrame(t);
        frame.save(dir.filePath(QStringLiteral("frame_%1.png").arg(f, 5, 10, QLatin1Char('0'))));
        emit exportProgress(f, totalFrames);
    }

    canvasW_ = saved; canvasH_ = savedH;
    return true;
}

// ── Persistence ────────────────────────────────────────────────

QJsonObject VideoTimeline::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("w")] = canvasW_;
    o[QStringLiteral("h")] = canvasH_;
    o[QStringLiteral("fps")] = fps_;

    QJsonArray ca;
    for (const auto &c : clips_) ca.append(c.toJson());
    o[QStringLiteral("clips")] = ca;

    QJsonArray ta;
    for (const auto &t : transitions_) ta.append(t.toJson());
    o[QStringLiteral("trans")] = ta;

    QJsonArray aa;
    for (const auto &a : audioTracks_) aa.append(a.toJson());
    o[QStringLiteral("audio")] = aa;

    QJsonArray tra;
    for (const auto &t : tracks_) tra.append(t.toJson());
    o[QStringLiteral("tracks")] = tra;

    QJsonObject kfo;
    for (auto it = clipKeyframes_.cbegin(); it != clipKeyframes_.cend(); ++it) {
        QJsonArray kfa;
        for (const auto &kf : it.value()) kfa.append(kf.toJson());
        kfo[QString::number(it.key())] = kfa;
    }
    o[QStringLiteral("keyframes")] = kfo;

    return o;
}

VideoTimeline *VideoTimeline::fromJson(const QJsonObject &obj, QObject *parent)
{
    auto *tl = new VideoTimeline(parent);
    tl->canvasW_ = obj[QStringLiteral("w")].toInt(1920);
    tl->canvasH_ = obj[QStringLiteral("h")].toInt(1080);
    tl->fps_     = obj[QStringLiteral("fps")].toDouble(30.0);

    tl->clips_.clear();
    for (const auto &v : obj[QStringLiteral("clips")].toArray()) {
        auto c = TimelineClip::fromJson(v.toObject());
        if (c.id >= tl->nextClipId_) tl->nextClipId_ = c.id + 1;
        tl->clips_.append(c);
    }

    for (const auto &v : obj[QStringLiteral("trans")].toArray())
        tl->transitions_.append(ClipTransition::fromJson(v.toObject()));

    tl->audioTracks_.clear();
    for (const auto &v : obj[QStringLiteral("audio")].toArray()) {
        auto a = AudioTrack::fromJson(v.toObject());
        if (a.id >= tl->nextAudioId_) tl->nextAudioId_ = a.id + 1;
        tl->audioTracks_.append(a);
    }

    tl->tracks_.clear();
    for (const auto &v : obj[QStringLiteral("tracks")].toArray())
        tl->tracks_.append(TimelineTrack::fromJson(v.toObject()));
    if (tl->tracks_.isEmpty())
        tl->tracks_.append({0, QStringLiteral("Main"), true, false, 1.0, TimelineTrack::Normal});

    const auto kfo = obj[QStringLiteral("keyframes")].toObject();
    for (auto it = kfo.constBegin(); it != kfo.constEnd(); ++it) {
        int clipId = it.key().toInt();
        for (const auto &v : it.value().toArray())
            tl->clipKeyframes_[clipId].append(ClipKeyframe::fromJson(v.toObject()));
    }

    tl->recalcDuration();
    return tl;
}

} // namespace laserapp
