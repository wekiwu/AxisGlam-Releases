// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Implementations rely on MainWindow friendship (defined in main.cpp).
#include "commands.h"
#include "svg_view.h"
#include "load_image_from_href.h"
#include <QDebug>

void MoveShapeCommand::undo() {
    if (!window_) return;
    if (!window_->structuredDoc_.has_value()) return;
    laserapp::SvgDocument doc = *window_->structuredDoc_;
    if (shapeIndex_ < 0 || shapeIndex_ >= doc.shapes.size()) return;
    const bool isImage = (doc.shapes[shapeIndex_].type == laserapp::SvgShapeType::Image);
    if (isImage) {
        window_->structuredDoc_->shapes[shapeIndex_].translate = before_;
        window_->pendingReselectIndices_.clear();
        window_->pendingReselectIndices_.push_back(shapeIndex_);
        if (window_->preview_) {
            window_->preview_->setShapeTranslate(shapeIndex_, before_);
        }
        window_->setDirty(true);
        return;
    }
    doc.shapes[shapeIndex_].translate = before_;
    window_->pendingReselectIndices_.clear();
    window_->pendingReselectIndices_.push_back(shapeIndex_);
    window_->applyDocument(doc, true);
}

void MoveShapeCommand::redo() {
    if (!window_) return;
    if (!window_->structuredDoc_.has_value()) return;
    laserapp::SvgDocument doc = *window_->structuredDoc_;
    if (shapeIndex_ < 0 || shapeIndex_ >= doc.shapes.size()) return;
    
    qDebug() << "[MoveShapeCommand::redo] shapeIndex:" << shapeIndex_
             << "before_:" << before_
             << "after_:" << after_
             << "current shape.translate:" << doc.shapes[shapeIndex_].translate
             << "current shape.transform:" << doc.shapes[shapeIndex_].transform;
    
    const bool isImage = (doc.shapes[shapeIndex_].type == laserapp::SvgShapeType::Image);
    if (isImage) {
        window_->structuredDoc_->shapes[shapeIndex_].translate = after_;
        window_->pendingReselectIndices_.clear();
        window_->pendingReselectIndices_.push_back(shapeIndex_);
        if (window_->preview_) {
            window_->preview_->setShapeTranslate(shapeIndex_, after_);
        }
        window_->setDirty(true);
        return;
    }
    
    // The after_ value comes from item->pos() which already has the correct
    // delta applied (scene delta converted to local delta in mouseMoveEvent).
    // Just use it directly.
    doc.shapes[shapeIndex_].translate = after_;
    window_->pendingReselectIndices_.clear();
    window_->pendingReselectIndices_.push_back(shapeIndex_);
    window_->applyDocument(doc, true);
}

void BooleanCommand::undo() {
    if (!window_) return;
    window_->pendingReselectIndices_ = selectionBefore_;
    window_->applyDocument(before_, true);
}

void BooleanCommand::redo() {
    if (!window_) return;
    window_->pendingReselectIndices_ = selectionAfter_;
    window_->applyDocument(after_, true);
}

void TransformShapeCommand::undo() {
    if (!window_) return;
    if (!window_->structuredDoc_.has_value()) return;
    if (shapeIndex_ < 0 || shapeIndex_ >= window_->structuredDoc_->shapes.size()) return;
    const bool isImage = (window_->structuredDoc_->shapes[shapeIndex_].type == laserapp::SvgShapeType::Image);
    if (isImage) {
        // For images, update document model and preview item directly without full rebuild
        window_->structuredDoc_->shapes[shapeIndex_].translate = translateBefore_;
        window_->structuredDoc_->shapes[shapeIndex_].transform = transformBefore_;
        window_->structuredDoc_->shapes[shapeIndex_].rect = rectBefore_;
        window_->pendingReselectIndices_.clear();
        window_->pendingReselectIndices_.push_back(shapeIndex_);
        if (window_->preview_) {
            window_->preview_->setShapePositionAndTransform(shapeIndex_, translateBefore_, transformBefore_);
        }
        window_->setDirty(true);
        return;
    }
    // Non-image: fall back to full document rebuild
    laserapp::SvgDocument doc = *window_->structuredDoc_;
    doc.shapes[shapeIndex_].translate = translateBefore_;
    doc.shapes[shapeIndex_].transform = transformBefore_;
    doc.shapes[shapeIndex_].rect = rectBefore_;
    window_->pendingReselectIndices_.clear();
    window_->pendingReselectIndices_.push_back(shapeIndex_);
    window_->applyDocument(doc, true);
}

void TransformShapeCommand::redo() {
    if (!window_) return;
    if (!window_->structuredDoc_.has_value()) return;
    if (shapeIndex_ < 0 || shapeIndex_ >= window_->structuredDoc_->shapes.size()) return;
    const bool isImage = (window_->structuredDoc_->shapes[shapeIndex_].type == laserapp::SvgShapeType::Image);
    if (isImage) {
        // For images, update document model and preview item directly without full rebuild
        window_->structuredDoc_->shapes[shapeIndex_].translate = translateAfter_;
        window_->structuredDoc_->shapes[shapeIndex_].transform = transformAfter_;
        window_->structuredDoc_->shapes[shapeIndex_].rect = rectAfter_;
        window_->pendingReselectIndices_.clear();
        window_->pendingReselectIndices_.push_back(shapeIndex_);
        if (window_->preview_) {
            window_->preview_->setShapePositionAndTransform(shapeIndex_, translateAfter_, transformAfter_);
        }
        window_->setDirty(true);
        return;
    }
    // Non-image: fall back to full document rebuild
    laserapp::SvgDocument doc = *window_->structuredDoc_;
    doc.shapes[shapeIndex_].translate = translateAfter_;
    doc.shapes[shapeIndex_].transform = transformAfter_;
    doc.shapes[shapeIndex_].rect = rectAfter_;
    window_->pendingReselectIndices_.clear();
    window_->pendingReselectIndices_.push_back(shapeIndex_);
    window_->applyDocument(doc, true);
}

void ImageHrefCommand::undo() {
    if (!window_) return;
    if (!window_->structuredDoc_.has_value()) return;
    if (shapeIndex_ < 0 || shapeIndex_ >= window_->structuredDoc_->shapes.size()) return;
    auto &shape = window_->structuredDoc_->shapes[shapeIndex_];
    if (shape.type != laserapp::SvgShapeType::Image) return;
    shape.href = hrefBefore_;
    window_->pendingReselectIndices_.clear();
    window_->pendingReselectIndices_.push_back(shapeIndex_);
    // Load the image and update the preview
    if (window_->preview_) {
        QImage img = loadImageFromHref(hrefBefore_);
        if (!img.isNull()) {
            window_->preview_->setImageShapePixmap(shapeIndex_, QPixmap::fromImage(img));
        }
    }
    window_->setDirty(true);
}

void ImageHrefCommand::redo() {
    if (!window_) return;
    if (!window_->structuredDoc_.has_value()) return;
    if (shapeIndex_ < 0 || shapeIndex_ >= window_->structuredDoc_->shapes.size()) return;
    auto &shape = window_->structuredDoc_->shapes[shapeIndex_];
    if (shape.type != laserapp::SvgShapeType::Image) return;
    shape.href = hrefAfter_;
    window_->pendingReselectIndices_.clear();
    window_->pendingReselectIndices_.push_back(shapeIndex_);
    // Load the image and update the preview
    if (window_->preview_) {
        QImage img = loadImageFromHref(hrefAfter_);
        if (!img.isNull()) {
            window_->preview_->setImageShapePixmap(shapeIndex_, QPixmap::fromImage(img));
        }
    }
    window_->setDirty(true);
}

void ReplaceDocumentCommand::undo() {
    if (!window_) return;
    window_->applyDocument(before_, true);
}

void ReplaceDocumentCommand::redo() {
    if (!window_) return;
    static bool inRedo = false;
    if (inRedo) {
        qDebug() << "ReplaceDocumentCommand::redo: BLOCKED recursive call!";
        return;
    }
    qDebug() << "ReplaceDocumentCommand::redo: start";
    QElapsedTimer _t_redo; _t_redo.start();
    inRedo = true;
    window_->applyDocument(after_, true);
    inRedo = false;
    qDebug() << "ReplaceDocumentCommand::redo: finished ms:" << _t_redo.elapsed();
}

void ReplaceScene3dCommand::undo() {
    if (!window_) return;
    if (before_.isEmpty()) return;

    window_->scene3dUndoApplying_ = true;
    window_->scene3dDoc_ = laserapp::Scene3dDocument::deserialize(before_);
    window_->update3dCanvasFromScene();
    window_->scene3dUndoApplying_ = false;

    window_->lastScene3dSnapshot_ = before_;
    window_->setDirty(true);
    window_->store3dTabState();
    window_->syncCurrentTabInfo();
}

void ReplaceScene3dCommand::redo() {
    if (!window_) return;
    if (after_.isEmpty()) return;

    window_->scene3dUndoApplying_ = true;
    window_->scene3dDoc_ = laserapp::Scene3dDocument::deserialize(after_);
    window_->update3dCanvasFromScene();
    window_->scene3dUndoApplying_ = false;

    window_->lastScene3dSnapshot_ = after_;
    window_->setDirty(true);
    window_->store3dTabState();
    window_->syncCurrentTabInfo();
}

bool ReplaceScene3dCommand::mergeWith(const QUndoCommand *other) {
    const auto *rhs = dynamic_cast<const ReplaceScene3dCommand *>(other);
    if (!rhs) return false;
    if (window_ != rhs->window_) return false;

    const QString lhsLabel = mergeLabel_.trimmed();
    const QString rhsLabel = rhs->mergeLabel_.trimmed();
    if (lhsLabel.isEmpty() || rhsLabel.isEmpty()) return false;
    if (lhsLabel != rhsLabel) return false;

    const QString lhsKey = mergeKey_.trimmed();
    const QString rhsKey = rhs->mergeKey_.trimmed();
    if (lhsKey.isEmpty() || rhsKey.isEmpty()) return false;
    if (lhsKey != rhsKey) return false;

    // Lightweight coalescing window: collapse rapid repeated operations
    // (e.g., repeated sketch drags) into a single undo step.
    const qint64 maxMergeGapMs = 2000;
    if (rhs->createdAtMs_ > createdAtMs_ + maxMergeGapMs) return false;

    after_ = rhs->after_;
    createdAtMs_ = rhs->createdAtMs_;
    return true;
}
