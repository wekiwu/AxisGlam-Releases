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
