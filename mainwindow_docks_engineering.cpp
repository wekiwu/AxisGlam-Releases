// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "assembly_document.h"
#include "collaboration_engine.h"
#include "parametric_feature_engine.h"
#include "pcb_autorouter.h"
#include "pcb_schematic.h"
#include "schematic_canvas.h"
#include "pcb_layout_canvas.h"
#include "gerber_exporter.h"
#include "engineering_helpers.h"
#include "canvas_2d_advanced_ops.h"
#include "mesh_boolean_ops.h"
#include "mesh_import.h"
#include "svg_structured.h"

#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

// ═══════════════════════════════════════════════════════════════
//  Assembly Dock — hierarchy, mates, BOM, drawings, PDM
// ═══════════════════════════════════════════════════════════════

void MainWindow::createAssemblyDock()
{
    if (assemblyDock_) return;

    assemblyDock_ = new QDockWidget(tr("Assembly && BOM"), this);
    assemblyDock_->setObjectName(QStringLiteral("AssemblyDock"));

    auto *tabs = new QTabWidget;

    // ── Tab 1: Component Tree ──
    auto *treeTab = new QWidget;
    auto *treeLayout = new QVBoxLayout(treeTab);
    auto *componentTree = new QTreeWidget;
    componentTree->setHeaderLabels({tr("Component"), tr("Part #"),
                                     tr("Material"), tr("Qty")});
    componentTree->header()->setStretchLastSection(true);
    treeLayout->addWidget(componentTree);

    auto *treeBtnRow = new QHBoxLayout;
    auto *addCompBtn = new QPushButton(tr("Add Component"));
    auto *removeCompBtn = new QPushButton(tr("Remove"));
    treeBtnRow->addWidget(addCompBtn);
    treeBtnRow->addWidget(removeCompBtn);
    treeBtnRow->addStretch();
    treeLayout->addLayout(treeBtnRow);

    connect(addCompBtn, &QPushButton::clicked, this, [this, componentTree]() {
        if (!activeAssemblyDoc_) {
            activeAssemblyDoc_ = new laserapp::AssemblyDocument;
        }
        bool ok = false;
        QString name = QInputDialog::getText(
            this, tr("Add Component"), tr("Component name:"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || name.isEmpty()) return;

        laserapp::AssemblyComponent comp;
        comp.name = name;
        int id = activeAssemblyDoc_->addComponent(comp);
        auto *item = new QTreeWidgetItem(componentTree,
            {name, QString::number(id), {}, QStringLiteral("1")});
        Q_UNUSED(item)
        statusBar()->showMessage(tr("Component '%1' added (ID %2)")
                                  .arg(name).arg(id), 3000);
    });

    tabs->addTab(treeTab, tr("Components"));

    // ── Tab 2: Mate Constraints ──
    auto *mateTab = new QWidget;
    auto *mateLayout = new QVBoxLayout(mateTab);
    auto *mateTable = new QTableWidget(0, 4);
    mateTable->setHorizontalHeaderLabels(
        {tr("Type"), tr("Comp A"), tr("Comp B"), tr("Value")});
    mateTable->horizontalHeader()->setStretchLastSection(true);
    mateLayout->addWidget(mateTable);

    auto *addMateBtn = new QPushButton(tr("Add Mate"));
    auto *solveMatesBtn = new QPushButton(tr("Solve"));
    auto *mateBtnRow = new QHBoxLayout;
    mateBtnRow->addWidget(addMateBtn);
    mateBtnRow->addWidget(solveMatesBtn);
    mateBtnRow->addStretch();
    mateLayout->addLayout(mateBtnRow);

    connect(solveMatesBtn, &QPushButton::clicked, this, [this]() {
        if (!activeAssemblyDoc_) return;
        activeAssemblyDoc_->solveMates();
        statusBar()->showMessage(tr("Mate constraints solved"), 3000);
    });

    tabs->addTab(mateTab, tr("Mates"));

    // ── Tab 3: Bill of Materials ──
    auto *bomTab = new QWidget;
    auto *bomLayout = new QVBoxLayout(bomTab);
    auto *bomTable = new QTableWidget(0, 5);
    bomTable->setHorizontalHeaderLabels(
        {tr("Part #"), tr("Name"), tr("Material"), tr("Qty"), tr("Cost")});
    bomTable->horizontalHeader()->setStretchLastSection(true);
    bomLayout->addWidget(bomTable);

    auto *genBomBtn = new QPushButton(tr("Generate BOM"));
    auto *exportCsvBtn = new QPushButton(tr("Export CSV"));
    auto *exportHtmlBtn = new QPushButton(tr("Export HTML"));
    auto *bomBtnRow = new QHBoxLayout;
    bomBtnRow->addWidget(genBomBtn);
    bomBtnRow->addWidget(exportCsvBtn);
    bomBtnRow->addWidget(exportHtmlBtn);
    bomBtnRow->addStretch();
    bomLayout->addLayout(bomBtnRow);

    connect(genBomBtn, &QPushButton::clicked, this, [this, bomTable]() {
        if (!activeAssemblyDoc_) return;
        auto bom = activeAssemblyDoc_->generateBOM();
        bomTable->setRowCount(bom.entries.size());
        for (int i = 0; i < bom.entries.size(); ++i) {
            const auto &e = bom.entries[i];
            bomTable->setItem(i, 0, new QTableWidgetItem(e.partNumber));
            bomTable->setItem(i, 1, new QTableWidgetItem(e.description));
            bomTable->setItem(i, 2, new QTableWidgetItem(e.material));
            bomTable->setItem(i, 3, new QTableWidgetItem(
                QString::number(e.quantity)));
            bomTable->setItem(i, 4, new QTableWidgetItem(
                QString::number(e.unitCost * e.quantity, 'f', 2)));
        }
        statusBar()->showMessage(tr("BOM generated: %1 entries, total $%2")
                                  .arg(bom.entries.size())
                                  .arg(bom.totalCost, 0, 'f', 2), 5000);
    });

    tabs->addTab(bomTab, tr("BOM"));

    // ── Tab 4: Technical Drawings ──
    auto *drawingTab = new QWidget;
    auto *drawingLayout = new QVBoxLayout(drawingTab);
    auto *drawingList = new QListWidget;
    drawingLayout->addWidget(drawingList);
    auto *autoDrawBtn = new QPushButton(tr("Auto-Generate 3-View"));
    drawingLayout->addWidget(autoDrawBtn);

    connect(autoDrawBtn, &QPushButton::clicked, this, [this]() {
        if (!activeAssemblyDoc_) return;
        auto sheet = activeAssemblyDoc_->autoGenerate3ViewDrawing(
            tr("Assembly 3-View Drawing"));
        activeAssemblyDoc_->addDrawingSheet(sheet);
        statusBar()->showMessage(tr("3-view drawing generated"), 3000);
    });

    tabs->addTab(drawingTab, tr("Drawings"));

    // ── Tab 5: PDM (Product Data Management) ──
    auto *pdmTab = new QWidget;
    auto *pdmLayout = new QVBoxLayout(pdmTab);
    auto *revisionList = new QListWidget;
    pdmLayout->addWidget(revisionList);

    auto *checkInBtn = new QPushButton(tr("Check In"));
    auto *checkOutBtn = new QPushButton(tr("Check Out"));
    auto *pdmBtnRow = new QHBoxLayout;
    pdmBtnRow->addWidget(checkInBtn);
    pdmBtnRow->addWidget(checkOutBtn);
    pdmBtnRow->addStretch();
    pdmLayout->addLayout(pdmBtnRow);

    connect(checkInBtn, &QPushButton::clicked, this, [this, revisionList]() {
        if (!activeAssemblyDoc_) return;
        bool ok = false;
        QString msg = QInputDialog::getText(
            this, tr("Check In"), tr("Commit message:"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || msg.isEmpty()) return;
        activeAssemblyDoc_->checkIn(QStringLiteral("user"), msg);
        revisionList->addItem(msg);
        statusBar()->showMessage(tr("Checked in: %1").arg(msg), 3000);
    });

    tabs->addTab(pdmTab, tr("PDM"));

    assemblyDock_->setWidget(tabs);
    assemblyDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, assemblyDock_);
}

// ═══════════════════════════════════════════════════════════════
//  Collaboration Dock — peers, comments, approvals, audit
// ═══════════════════════════════════════════════════════════════

void MainWindow::createCollaborationDock()
{
    if (collaborationDock_) return;

    collaborationDock_ = new QDockWidget(tr("Collaboration"), this);
    collaborationDock_->setObjectName(QStringLiteral("CollaborationDock"));

    if (!collaborationEngine_)
        collaborationEngine_ = new laserapp::CollaborationEngine(this);

    auto *tabs = new QTabWidget;

    // ── Tab 1: Peers ──
    auto *peersTab = new QWidget;
    auto *peersLayout = new QVBoxLayout(peersTab);
    auto *peerList = new QListWidget;
    peersLayout->addWidget(peerList);

    auto *connectBtn = new QPushButton(tr("Connect to Room"));
    auto *disconnectBtn = new QPushButton(tr("Disconnect"));
    auto *peerBtnRow = new QHBoxLayout;
    peerBtnRow->addWidget(connectBtn);
    peerBtnRow->addWidget(disconnectBtn);
    peerBtnRow->addStretch();
    peersLayout->addLayout(peerBtnRow);

    connect(connectBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        QString roomId = QInputDialog::getText(
            this, tr("Connect"), tr("Room ID:"),
            QLineEdit::Normal, QStringLiteral("default-room"), &ok);
        if (!ok || roomId.isEmpty()) return;
        collaborationEngine_->connectToRoom(
            QStringLiteral("wss://collab.axisglam.com"),
            roomId, QStringLiteral("User"));
    });

    connect(disconnectBtn, &QPushButton::clicked, this, [this]() {
        collaborationEngine_->disconnect();
    });

    connect(collaborationEngine_, &laserapp::CollaborationEngine::peerJoined,
            this, [peerList](const laserapp::CollabPeer &peer) {
        peerList->addItem(peer.displayName + QStringLiteral(" (")
                          + peer.peerId.left(8) + QStringLiteral(")"));
    });

    connect(collaborationEngine_, &laserapp::CollaborationEngine::peerLeft,
            this, [peerList](const QString &peerId) {
        for (int i = 0; i < peerList->count(); ++i) {
            if (peerList->item(i)->text().contains(peerId.left(8))) {
                delete peerList->takeItem(i);
                break;
            }
        }
    });

    tabs->addTab(peersTab, tr("Peers"));

    // ── Tab 2: Comments ──
    auto *commentsTab = new QWidget;
    auto *commentsLayout = new QVBoxLayout(commentsTab);
    auto *commentList = new QListWidget;
    commentsLayout->addWidget(commentList);

    auto *commentInput = new QLineEdit;
    commentInput->setPlaceholderText(tr("Add a comment..."));
    auto *addCommentBtn = new QPushButton(tr("Post"));
    auto *commentRow = new QHBoxLayout;
    commentRow->addWidget(commentInput);
    commentRow->addWidget(addCommentBtn);
    commentsLayout->addLayout(commentRow);

    connect(addCommentBtn, &QPushButton::clicked, this,
            [this, commentInput]() {
        QString text = commentInput->text().trimmed();
        if (text.isEmpty()) return;
        collaborationEngine_->addComment(text, QPointF(0, 0));
        commentInput->clear();
    });

    connect(collaborationEngine_,
            &laserapp::CollaborationEngine::commentAdded,
            this, [commentList](const laserapp::CollabComment &c) {
        commentList->addItem(c.authorName + QStringLiteral(": ") + c.text);
    });

    tabs->addTab(commentsTab, tr("Comments"));

    // ── Tab 3: Approvals ──
    auto *approvalTab = new QWidget;
    auto *approvalLayout = new QVBoxLayout(approvalTab);
    auto *approvalList = new QListWidget;
    approvalLayout->addWidget(approvalList);

    auto *requestApprovalBtn = new QPushButton(tr("Request Approval"));
    approvalLayout->addWidget(requestApprovalBtn);

    connect(requestApprovalBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        QString desc = QInputDialog::getText(
            this, tr("Request Approval"), tr("Description:"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || desc.isEmpty()) return;
        collaborationEngine_->requestApproval(desc);
    });

    connect(collaborationEngine_,
            &laserapp::CollaborationEngine::approvalRequested,
            this, [approvalList](const laserapp::ApprovalRequest &req) {
        approvalList->addItem(req.description + QStringLiteral(" [Pending]"));
    });

    tabs->addTab(approvalTab, tr("Approvals"));

    // ── Tab 4: Audit Trail ──
    auto *auditTab = new QWidget;
    auto *auditLayout = new QVBoxLayout(auditTab);
    auto *auditTable = new QTableWidget(0, 4);
    auditTable->setHorizontalHeaderLabels(
        {tr("Time"), tr("User"), tr("Action"), tr("Details")});
    auditTable->horizontalHeader()->setStretchLastSection(true);
    auditLayout->addWidget(auditTable);
    tabs->addTab(auditTab, tr("Audit Trail"));

    collaborationDock_->setWidget(tabs);
    collaborationDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, collaborationDock_);
}

// ═══════════════════════════════════════════════════════════════
//  PCB Advanced Dock — autorouter, DRC, Gerber export
// ═══════════════════════════════════════════════════════════════

void MainWindow::createPcbAdvancedDock()
{
    if (pcbAdvancedDock_) return;

    pcbAdvancedDock_ = new QDockWidget(tr("PCB Advanced"), this);
    pcbAdvancedDock_->setObjectName(QStringLiteral("PcbAdvancedDock"));

    auto *tabs = new QTabWidget;

    // ── Tab 1: Autorouter ──
    auto *routerTab = new QWidget;
    auto *routerLayout = new QVBoxLayout(routerTab);
    routerLayout->addWidget(new QLabel(tr("A* Maze Router")));

    auto *routeAllBtn = new QPushButton(tr("Route All Nets"));
    routerLayout->addWidget(routeAllBtn);

    auto *routeResultLabel = new QLabel;
    routerLayout->addWidget(routeResultLabel);
    routerLayout->addStretch();

    connect(routeAllBtn, &QPushButton::clicked, this,
            [this, routeResultLabel, routeAllBtn]() {
        if (!pcbLayoutCanvas_ || !livePcbBoard_) {
            routeResultLabel->setText(tr("No board loaded. Use 'Sync to PCB Layout' in the schematic dock first."));
            return;
        }
        routeAllBtn->setEnabled(false);
        routeResultLabel->setText(tr("Routing… (please wait)"));
        connect(pcbLayoutCanvas_, &laserapp::PcbLayoutCanvas::routeCompleted,
                this, [routeResultLabel, routeAllBtn](int failed) {
            routeAllBtn->setEnabled(true);
            routeResultLabel->setText(
                failed == 0 ? tr("All nets routed successfully.")
                            : tr("%1 net(s) failed. Check ratsnest on the canvas.").arg(failed));
        }, Qt::SingleShotConnection);
        pcbLayoutCanvas_->autoRoute();
    });

    tabs->addTab(routerTab, tr("Autorouter"));

    // ── Tab 2: DRC ──
    auto *drcTab = new QWidget;
    auto *drcLayout = new QVBoxLayout(drcTab);
    auto *runDrcBtn = new QPushButton(tr("Run DRC"));
    auto *drcList = new QListWidget;
    drcLayout->addWidget(runDrcBtn);
    drcLayout->addWidget(drcList);

    connect(runDrcBtn, &QPushButton::clicked, this, [this, drcList, runDrcBtn]() {
        if (!pcbLayoutCanvas_ || !livePcbBoard_) {
            drcList->clear();
            drcList->addItem(tr("No board loaded. Use 'Sync to PCB Layout' first."));
            return;
        }
        runDrcBtn->setEnabled(false);
        drcList->clear();
        drcList->addItem(tr("Running DRC…"));
        connect(pcbLayoutCanvas_, &laserapp::PcbLayoutCanvas::drcCompleted,
                this, [this, drcList, runDrcBtn](int count) {
            runDrcBtn->setEnabled(true);
            drcList->clear();
            for (const auto &v : pcbLayoutCanvas_->lastViolations()) {
                auto *item = new QListWidgetItem(v.description, drcList);
                const bool isError = (v.severity == laserapp::PcbIssueSeverity::Error);
                item->setForeground(isError ? QColor(200, 40, 40) : QColor(160, 100, 0));
            }
            if (count == 0)
                drcList->addItem(tr("✓ No violations found."));
            statusBar()->showMessage(tr("DRC complete: %1 violation(s)").arg(count), 5000);
        }, Qt::SingleShotConnection);
        pcbLayoutCanvas_->runDrc();
    });

    tabs->addTab(drcTab, tr("DRC"));

    // ── Tab 3: Gerber Export ──
    auto *gerberTab = new QWidget;
    auto *gerberLayout = new QVBoxLayout(gerberTab);
    auto *exportGerberBtn = new QPushButton(tr("Export Gerber Files…"));
    auto *gerberStatusLabel = new QLabel(
        tr("Exports: copper layers, silkscreen, solder mask, board outline, drill file."), gerberTab);
    gerberStatusLabel->setWordWrap(true);
    gerberLayout->addWidget(exportGerberBtn);
    gerberLayout->addWidget(gerberStatusLabel);
    gerberLayout->addStretch();

    connect(exportGerberBtn, &QPushButton::clicked, this, [this, gerberStatusLabel]() {
        if (!pcbLayoutCanvas_ || !livePcbBoard_) {
            gerberStatusLabel->setText(tr("No board loaded. Use 'Sync to PCB Layout' in the schematic dock first."));
            return;
        }
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select Gerber Output Directory"));
        if (dir.isEmpty()) return;
        const bool ok = pcbLayoutCanvas_->exportGerber(dir, QStringLiteral("board"));
        gerberStatusLabel->setText(
            ok ? tr("✓ Exported to: %1").arg(dir)
               : tr("✗ Export failed — check directory permissions."));
        if (ok)
            QMessageBox::information(this, tr("Gerber Export"),
                tr("Gerber files exported successfully to:\n%1").arg(dir));
        else
            QMessageBox::warning(this, tr("Gerber Export Failed"),
                tr("Could not write Gerber files to:\n%1\nCheck directory permissions.").arg(dir));
        statusBar()->showMessage(ok ? tr("Gerber export complete.") : tr("Gerber export failed."), 5000);
    });

    tabs->addTab(gerberTab, tr("Gerber"));

    pcbAdvancedDock_->setWidget(tabs);
    pcbAdvancedDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, pcbAdvancedDock_);
}

// ═══════════════════════════════════════════════════════════════
//  Advanced 2D Path Operations
// ═══════════════════════════════════════════════════════════════

void MainWindow::filletSelectedPaths()
{
    if (!structuredDoc_.has_value()) return;
    if (!preview_) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.isEmpty()) {
        statusBar()->showMessage(tr("No shapes selected"), 3000);
        return;
    }

    bool ok = false;
    double radius = QInputDialog::getDouble(
        this, tr("Fillet"), tr("Fillet radius (mm):"),
        filletRadiusSpin_ ? filletRadiusSpin_->value() : 2.0,
        0.1, 1000.0, 2, &ok);
    if (!ok) return;

    auto before = structuredDoc_.value();
    auto after  = structuredDoc_.value();

    int processedCount = 0;
    int totalSkipped   = 0;

    for (int idx : sel) {
        if (idx < 0 || idx >= after.shapes.size()) continue;
        auto &shape = after.shapes[idx];
        if (shape.type != laserapp::SvgShapeType::Path
            && shape.type != laserapp::SvgShapeType::Polygon) continue;

        QPainterPath pp;
        if (shape.type == laserapp::SvgShapeType::Path && !shape.path.isEmpty()) {
            pp = shape.path;
        } else if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {
            pp.moveTo(shape.points.first());
            for (int pi = 1; pi < shape.points.size(); ++pi)
                pp.lineTo(shape.points[pi]);
            pp.closeSubpath();
        }
        if (pp.isEmpty()) continue;

        int skipped = 0;
        QPainterPath filleted = laserapp::canvas_2d_ops::filletPath(pp, radius, {}, &skipped);
        if (filleted.isEmpty()) continue;

        shape.type  = laserapp::SvgShapeType::Path;
        shape.path  = filleted;
        shape.points.clear();
        totalSkipped += skipped;
        ++processedCount;
    }

    if (processedCount == 0) {
        statusBar()->showMessage(
            tr("No paths to fillet — select Path or Polygon shapes"), 4000);
        return;
    }

    undoStack_.push(new ReplaceDocumentCommand(
        this, QStringLiteral("Fillet"), before, after));

    if (totalSkipped > 0) {
        statusBar()->showMessage(
            tr("Fillet applied — %1 corner(s) skipped: radius %2 mm too large for adjacent edge")
                .arg(totalSkipped).arg(radius, 0, 'f', 2),
            8000);
    } else {
        statusBar()->showMessage(
            tr("Fillet applied to %1 shape(s) at radius %2 mm")
                .arg(processedCount).arg(radius, 0, 'f', 2),
            4000);
    }
}

void MainWindow::chamferSelectedPaths()
{
    if (!structuredDoc_.has_value()) return;
    if (!preview_) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.isEmpty()) {
        statusBar()->showMessage(tr("No shapes selected"), 3000);
        return;
    }

    bool ok = false;
    double distance = QInputDialog::getDouble(
        this, tr("Chamfer"), tr("Chamfer distance (mm):"),
        2.0, 0.1, 1000.0, 2, &ok);
    if (!ok) return;

    auto before = structuredDoc_.value();
    auto after  = structuredDoc_.value();

    auto toPath = [](const laserapp::SvgShape &s) {
        QPainterPath pp;
        if (s.type == laserapp::SvgShapeType::Path) return s.path;
        if (s.type == laserapp::SvgShapeType::Polygon && !s.points.isEmpty()) {
            pp.moveTo(s.points.first());
            for (int i = 1; i < s.points.size(); ++i) pp.lineTo(s.points[i]);
            pp.closeSubpath();
        }
        return pp;
    };

    int processedCount = 0;
    for (int idx : sel) {
        if (idx < 0 || idx >= after.shapes.size()) continue;
        QPainterPath pp = toPath(after.shapes[idx]);
        if (pp.isEmpty()) continue;
        QPainterPath chamfered = laserapp::canvas_2d_ops::chamferPath(pp, distance);
        if (chamfered.isEmpty()) continue;
        after.shapes[idx].type = laserapp::SvgShapeType::Path;
        after.shapes[idx].path = chamfered;
        after.shapes[idx].points.clear();
        ++processedCount;
    }

    if (processedCount == 0) {
        statusBar()->showMessage(tr("No paths to chamfer — select Path or Polygon shapes"), 4000);
        return;
    }
    undoStack_.push(new ReplaceDocumentCommand(
        this, QStringLiteral("Chamfer"), before, after));
    statusBar()->showMessage(
        tr("Chamfer applied to %1 shape(s) at distance %2 mm")
            .arg(processedCount).arg(distance, 0, 'f', 2), 4000);
}

void MainWindow::offsetSelectedPaths()
{
    if (!structuredDoc_.has_value()) return;
    if (!preview_) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.isEmpty()) {
        statusBar()->showMessage(tr("No shapes selected"), 3000);
        return;
    }

    bool ok = false;
    double distance = QInputDialog::getDouble(
        this, tr("Offset"), tr("Offset distance (mm, + outward):"),
        1.0, -100.0, 100.0, 2, &ok);
    if (!ok) return;

    auto before = structuredDoc_.value();
    auto after  = structuredDoc_.value();

    auto toPath = [](const laserapp::SvgShape &s) {
        QPainterPath pp;
        if (s.type == laserapp::SvgShapeType::Path) return s.path;
        if (s.type == laserapp::SvgShapeType::Polygon && !s.points.isEmpty()) {
            pp.moveTo(s.points.first());
            for (int i = 1; i < s.points.size(); ++i) pp.lineTo(s.points[i]);
            pp.closeSubpath();
        }
        return pp;
    };

    int processedCount = 0;
    for (int idx : sel) {
        if (idx < 0 || idx >= after.shapes.size()) continue;
        QPainterPath pp = toPath(after.shapes[idx]);
        if (pp.isEmpty()) continue;
        auto results = laserapp::canvas_2d_ops::offsetPath(pp, distance);
        if (results.isEmpty()) continue;
        after.shapes[idx].type = laserapp::SvgShapeType::Path;
        after.shapes[idx].path = results.first();
        after.shapes[idx].points.clear();
        ++processedCount;
    }

    if (processedCount == 0) {
        statusBar()->showMessage(tr("No paths to offset — select Path or Polygon shapes"), 4000);
        return;
    }
    undoStack_.push(new ReplaceDocumentCommand(
        this, QStringLiteral("Offset"), before, after));
    statusBar()->showMessage(
        tr("Offset applied to %1 shape(s) by %2 mm")
            .arg(processedCount).arg(distance, 0, 'f', 2), 4000);
}

void MainWindow::trimSelectedPath()
{
    if (!structuredDoc_.has_value()) return;
    if (!preview_) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.size() != 2) {
        statusBar()->showMessage(
            tr("Select exactly 2 paths (path to trim + boundary)"), 3000);
        return;
    }

    auto before = structuredDoc_.value();
    auto after  = structuredDoc_.value();

    const int trimIdx  = sel[0];
    const int boundIdx = sel[1];
    if (trimIdx < 0 || trimIdx >= after.shapes.size()) return;
    if (boundIdx < 0 || boundIdx >= after.shapes.size()) return;

    auto toPath = [](const laserapp::SvgShape &s) {
        QPainterPath pp;
        if (s.type == laserapp::SvgShapeType::Path) return s.path;
        if (s.type == laserapp::SvgShapeType::Polygon && !s.points.isEmpty()) {
            pp.moveTo(s.points.first());
            for (int i = 1; i < s.points.size(); ++i) pp.lineTo(s.points[i]);
            pp.closeSubpath();
        }
        return pp;
    };

    QPainterPath pathToTrim = toPath(after.shapes[trimIdx]);
    QPainterPath boundary   = toPath(after.shapes[boundIdx]);
    if (pathToTrim.isEmpty() || boundary.isEmpty()) {
        statusBar()->showMessage(tr("Trim requires Path or Polygon shapes"), 4000);
        return;
    }

    auto segments = laserapp::canvas_2d_ops::trimPath(pathToTrim, boundary);
    if (segments.isEmpty()) {
        statusBar()->showMessage(tr("No intersections found — paths do not cross"), 4000);
        return;
    }

    after.shapes[trimIdx].type = laserapp::SvgShapeType::Path;
    after.shapes[trimIdx].path = segments.first();
    after.shapes[trimIdx].points.clear();
    undoStack_.push(new ReplaceDocumentCommand(
        this, QStringLiteral("Trim Path"), before, after));
    statusBar()->showMessage(
        tr("Path trimmed — %1 segment(s) at intersections").arg(segments.size()), 4000);
}

void MainWindow::extendSelectedPath()
{
    if (!structuredDoc_.has_value()) return;
    if (!preview_) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.size() != 2) {
        statusBar()->showMessage(
            tr("Select exactly 2 paths (path to extend + boundary)"), 3000);
        return;
    }

    auto before = structuredDoc_.value();
    auto after  = structuredDoc_.value();

    const int extIdx   = sel[0];
    const int boundIdx = sel[1];
    if (extIdx < 0 || extIdx >= after.shapes.size()) return;
    if (boundIdx < 0 || boundIdx >= after.shapes.size()) return;

    auto toPath = [](const laserapp::SvgShape &s) {
        QPainterPath pp;
        if (s.type == laserapp::SvgShapeType::Path) return s.path;
        if (s.type == laserapp::SvgShapeType::Polygon && !s.points.isEmpty()) {
            pp.moveTo(s.points.first());
            for (int i = 1; i < s.points.size(); ++i) pp.lineTo(s.points[i]);
            pp.closeSubpath();
        }
        return pp;
    };

    QPainterPath origPath = toPath(after.shapes[extIdx]);
    QPainterPath boundary = toPath(after.shapes[boundIdx]);
    if (origPath.isEmpty() || boundary.isEmpty()) {
        statusBar()->showMessage(tr("Extend requires Path or Polygon shapes"), 4000);
        return;
    }

    QPainterPath extended = laserapp::canvas_2d_ops::extendPath(origPath, boundary,
                                                                 false, true);
    if (extended.isEmpty() || extended == origPath) {
        statusBar()->showMessage(
            tr("Path endpoint does not reach boundary when extended"), 4000);
        return;
    }

    after.shapes[extIdx].type = laserapp::SvgShapeType::Path;
    after.shapes[extIdx].path = extended;
    after.shapes[extIdx].points.clear();
    undoStack_.push(new ReplaceDocumentCommand(
        this, QStringLiteral("Extend Path"), before, after));
    statusBar()->showMessage(tr("Path extended to boundary"), 4000);
}

// ═══════════════════════════════════════════════════════════════
//  Schematic Capture Dock
// ═══════════════════════════════════════════════════════════════

void MainWindow::createSchematicDock()
{
    if (schematicDock_) return;

    schematicDock_ = new QDockWidget(tr("Schematic"), this);
    schematicDock_->setObjectName(QStringLiteral("SchematicDock"));

    auto *container = new QWidget;
    auto *layout = new QVBoxLayout(container);

    auto *tabs = new QTabWidget;

    // ── Symbols tab ──
    auto *symTab = new QWidget;
    auto *symLayout = new QVBoxLayout(symTab);
    auto *symList = new QListWidget;

    if (!schematicModel_) {
        schematicModel_ = new laserapp::SchematicModel;
        schematicModel_->loadBuiltinSymbols();
    }

    for (const auto &name : schematicModel_->symbolNames())
        symList->addItem(name);

    auto *placeBtn = new QPushButton(tr("Place onto Canvas"));
    placeBtn->setToolTip(tr("Select a symbol then click to place it on the schematic canvas"));
    connect(placeBtn, &QPushButton::clicked, this, [this, symList]() {
        auto *item = symList->currentItem();
        if (!item) return;
        if (!schematicCanvas_) return;
        schematicCanvas_->beginPlacement(item->text());
        schematicCanvas_->setFocus();
        statusBar()->showMessage(
            tr("Click on canvas to place %1 — Esc to cancel").arg(item->text()), 4000);
    });

    // Wire tool button
    auto *wireBtn = new QPushButton(tr("Draw Wire (W)"));
    wireBtn->setToolTip(tr("Switch to wire drawing mode — click to start, click to end (press W)"));
    connect(wireBtn, &QPushButton::clicked, this, [this]() {
        if (schematicCanvas_) {
            schematicCanvas_->setTool(laserapp::SchematicCanvas::Tool::Wire);
            schematicCanvas_->setFocus();
        }
    });

    // Select tool button
    auto *selectBtn = new QPushButton(tr("Select (Esc)"));
    selectBtn->setToolTip(tr("Switch to select/move mode (press Esc)"));
    connect(selectBtn, &QPushButton::clicked, this, [this]() {
        if (schematicCanvas_)
            schematicCanvas_->setTool(laserapp::SchematicCanvas::Tool::Select);
    });

    auto *toolRow = new QHBoxLayout;
    toolRow->addWidget(placeBtn);
    toolRow->addWidget(wireBtn);
    toolRow->addWidget(selectBtn);

    symLayout->addWidget(symList);
    symLayout->addLayout(toolRow);
    tabs->addTab(symTab, tr("Symbols"));

    // ── Components tab ──
    auto *compTab = new QWidget;
    auto *compLayout = new QVBoxLayout(compTab);
    auto *compTable = new QTableWidget(0, 4);
    compTable->setHorizontalHeaderLabels(
        {tr("Ref"), tr("Symbol"), tr("Value"), tr("Pins")});
    compTable->horizontalHeader()->setStretchLastSection(true);
    compLayout->addWidget(compTable);

    auto *refreshBtn = new QPushButton(tr("Refresh"));
    refreshBtn->setToolTip(tr("Refresh the component list from the current schematic"));
    connect(refreshBtn, &QPushButton::clicked, this, [this, compTable]() {
        if (!schematicModel_) return;
        const auto &sheet = schematicModel_->activeSheet();
        compTable->setRowCount(sheet.instances.size());
        for (int r = 0; r < sheet.instances.size(); ++r) {
            const auto &inst = sheet.instances[r];
            compTable->setItem(r, 0, new QTableWidgetItem(inst.reference));
            compTable->setItem(r, 1, new QTableWidgetItem(inst.symbolName));
            compTable->setItem(r, 2, new QTableWidgetItem(inst.value));
            compTable->setItem(r, 3, new QTableWidgetItem(
                QString::number(inst.pins.size())));
        }
    });
    compLayout->addWidget(refreshBtn);
    tabs->addTab(compTab, tr("Components"));

    // ── Netlist tab ──
    auto *netTab = new QWidget;
    auto *netLayout = new QVBoxLayout(netTab);
    auto *netTable = new QTableWidget(0, 3);
    netTable->setHorizontalHeaderLabels(
        {tr("Net"), tr("Connections"), tr("Pins")});
    netTable->horizontalHeader()->setStretchLastSection(true);

    auto *extractBtn = new QPushButton(tr("Extract Netlist"));
    extractBtn->setToolTip(tr("Assign nets to wires and extract a netlist from the schematic"));
    connect(extractBtn, &QPushButton::clicked, this, [this, netTable]() {
        if (!schematicModel_) return;
        schematicModel_->autoAssignNets();
        auto nl = schematicModel_->extractNetlist();
        netTable->setRowCount(nl.nets.size());
        for (int r = 0; r < nl.nets.size(); ++r) {
            const auto &net = nl.nets[r];
            netTable->setItem(r, 0, new QTableWidgetItem(net.netName));
            netTable->setItem(r, 1, new QTableWidgetItem(
                QString::number(net.connections.size())));
            QStringList pinRefs;
            for (const auto &conn : net.connections)
                pinRefs.append(conn.componentRef + QStringLiteral(".") + conn.pinName);
            netTable->setItem(r, 2, new QTableWidgetItem(pinRefs.join(QStringLiteral(", "))));
        }
        statusBar()->showMessage(
            tr("Extracted %1 nets").arg(nl.nets.size()), 3000);
    });

    netLayout->addWidget(netTable);
    netLayout->addWidget(extractBtn);

    // Sync schematic → PCB Layout
    auto *syncBtn = new QPushButton(tr("Sync to PCB Layout \u2192"));
    syncBtn->setToolTip(tr("Populate the PCB Layout tab with components and nets from the schematic"));
    connect(syncBtn, &QPushButton::clicked, this, [this]() {
        if (!schematicModel_ || !livePcbBoard_ || !pcbLayoutCanvas_) return;
        schematicModel_->autoAssignNets();
        const auto nl = schematicModel_->extractNetlist();
        if (nl.components.isEmpty()) {
            statusBar()->showMessage(tr("No components to sync to PCB Layout"), 3000);
            return;
        }
        // Rebuild components; preserve any existing traces/vias from prior routing
        livePcbBoard_->components.clear();
        livePcbBoard_->nets.clear();
        // Arrange components in a 5-column grid with 15 mm pitch
        const double stepX = 15.0, stepY = 15.0;
        const int maxCols = 5;
        int col = 0, row = 0;
        for (const auto &inst : nl.components) {
            laserapp::PcbPlacedComponent comp;
            comp.reference = inst.reference;
            comp.value     = inst.value;
            comp.footprint = inst.symbolName; // symbol name as placeholder footprint
            comp.position  = QPointF(5.0 + col * stepX, 5.0 + row * stepY);
            // Create one through-hole pad per schematic pin, laid out in a row
            int padIdx = 0;
            for (const auto &pin : inst.pins) {
                laserapp::PcbPad pad;
                pad.componentRef  = inst.reference;
                pad.pinName       = pin.name;
                pad.netName       = pin.netName;
                pad.position      = QPointF(padIdx * 2.54, 0.0); // 2.54 mm pitch
                pad.width         = 1.6;
                pad.height        = 1.6;
                pad.drillDiameter = 0.8;
                pad.isThrough     = true;
                comp.pads.append(pad);
                ++padIdx;
            }
            livePcbBoard_->components.append(std::move(comp));
            if (++col >= maxCols) { col = 0; ++row; }
        }
        // Transfer nets from netlist
        for (const auto &net : nl.nets) {
            laserapp::PcbNet pcbNet;
            pcbNet.name = net.netName;
            for (const auto &conn : net.connections)
                pcbNet.nodes.append(conn.componentRef + QLatin1Char('.') + conn.pinName);
            livePcbBoard_->nets.append(std::move(pcbNet));
        }
        pcbLayoutCanvas_->setBoard(livePcbBoard_);
        pcbLayoutCanvas_->refreshAll();
        statusBar()->showMessage(
            tr("Synced %1 component(s) and %2 net(s) to PCB Layout")
                .arg(nl.components.size()).arg(nl.nets.size()), 4000);
    });
    netLayout->addWidget(syncBtn);
    tabs->addTab(netTab, tr("Netlist"));

    // ── ERC tab ──
    auto *ercTab = new QWidget;
    auto *ercLayout = new QVBoxLayout(ercTab);
    auto *ercList = new QListWidget;

    auto *ercBtn = new QPushButton(tr("Run ERC"));
    connect(ercBtn, &QPushButton::clicked, this, [this, ercList]() {
        if (!schematicModel_) return;
        auto violations = schematicModel_->runErc();
        ercList->clear();
        for (const auto &v : violations) {
            QString prefix;
            switch (v.type) {
            case laserapp::SchematicModel::ErcViolation::UnconnectedPin:
                prefix = QStringLiteral("[UNCONNECTED] "); break;
            case laserapp::SchematicModel::ErcViolation::MultipleDrivers:
                prefix = QStringLiteral("[MULTI-DRIVER] "); break;
            case laserapp::SchematicModel::ErcViolation::NoDriver:
                prefix = QStringLiteral("[NO DRIVER] "); break;
            case laserapp::SchematicModel::ErcViolation::PowerPinUnconnected:
                prefix = QStringLiteral("[POWER UNCONN] "); break;
            case laserapp::SchematicModel::ErcViolation::DuplicateReference:
                prefix = QStringLiteral("[DUP REF] "); break;
            case laserapp::SchematicModel::ErcViolation::MissingValue:
                prefix = QStringLiteral("[NO VALUE] "); break;
            case laserapp::SchematicModel::ErcViolation::FloatingNet:
                prefix = QStringLiteral("[FLOATING] "); break;
            default:
                prefix = QStringLiteral("[ERC] "); break;
            }
            ercList->addItem(prefix + v.message);
        }
        statusBar()->showMessage(
            tr("ERC: %1 violations").arg(violations.size()), 3000);
    });

    ercLayout->addWidget(ercList);
    ercLayout->addWidget(ercBtn);
    tabs->addTab(ercTab, tr("ERC"));

    // ── Schematic Canvas tab ──
    schematicCanvas_ = new laserapp::SchematicCanvas(schematicModel_);
    connect(schematicCanvas_, &laserapp::SchematicCanvas::modelChanged,
            this, [this, compTable, refreshBtn]() {
                Q_UNUSED(refreshBtn)
                if (!schematicModel_) return;
                const auto &sheet = schematicModel_->activeSheet();
                compTable->setRowCount(sheet.instances.size());
                for (int r = 0; r < sheet.instances.size(); ++r) {
                    const auto &inst = sheet.instances[r];
                    compTable->setItem(r, 0, new QTableWidgetItem(inst.reference));
                    compTable->setItem(r, 1, new QTableWidgetItem(inst.symbolName));
                    compTable->setItem(r, 2, new QTableWidgetItem(inst.value));
                    compTable->setItem(r, 3, new QTableWidgetItem(
                        QString::number(inst.pins.size())));
                }
            });
    tabs->insertTab(0, schematicCanvas_, tr("Canvas"));
    tabs->setCurrentIndex(0);

    // ── PCB Layout canvas tab ──
    livePcbBoard_ = new laserapp::PcbBoard();
    livePcbBoard_->width  = 80.0;  // default 80×60 mm board
    livePcbBoard_->height = 60.0;
    livePcbBoard_->layerCount = 2;

    pcbLayoutCanvas_ = new laserapp::PcbLayoutCanvas(livePcbBoard_);
    // livePcbBoard_ is a plain struct (not QObject) — delete it when the dock is destroyed
    connect(schematicDock_, &QObject::destroyed, this, [this]() {
        delete livePcbBoard_;
        livePcbBoard_ = nullptr;
    });

    auto *pcbControls  = new QWidget;
    auto *pcbCtrlLayout = new QVBoxLayout(pcbControls);
    auto *pcbBtnRow    = new QHBoxLayout;
    auto *autoRouteBtn = new QPushButton(tr("Autoroute"));
    autoRouteBtn->setToolTip(tr("Run A* maze autorouter on all unrouted nets"));
    auto *drcBtn       = new QPushButton(tr("Run DRC"));
    drcBtn->setToolTip(tr("Check design rules: clearance, short circuits, and annular ring violations"));
    auto *clearDrcBtn  = new QPushButton(tr("Clear DRC"));
    clearDrcBtn->setToolTip(tr("Remove all DRC violation markers from the canvas"));
    auto *exportGbrBtn = new QPushButton(tr("Export Gerber…"));
    exportGbrBtn->setToolTip(tr("Export Gerber RS-274X files suitable for PCB fabrication"));
    pcbBtnRow->addWidget(autoRouteBtn);
    pcbBtnRow->addWidget(drcBtn);
    pcbBtnRow->addWidget(clearDrcBtn);
    pcbBtnRow->addWidget(exportGbrBtn);
    pcbBtnRow->addStretch();
    pcbCtrlLayout->setContentsMargins(0, 0, 0, 0);
    pcbCtrlLayout->addWidget(pcbLayoutCanvas_);
    pcbCtrlLayout->addLayout(pcbBtnRow);

    connect(autoRouteBtn, &QPushButton::clicked, this, [this]() {
        if (pcbLayoutCanvas_) pcbLayoutCanvas_->autoRoute();
    });
    connect(drcBtn, &QPushButton::clicked, this, [this]() {
        if (pcbLayoutCanvas_) pcbLayoutCanvas_->runDrc();
    });
    connect(clearDrcBtn, &QPushButton::clicked, this, [this]() {
        if (pcbLayoutCanvas_) pcbLayoutCanvas_->clearDrcOverlay();
    });
    connect(exportGbrBtn, &QPushButton::clicked, this, [this]() {
        if (!pcbLayoutCanvas_) return;
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select Gerber Output Folder"),
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        if (!dir.isEmpty()) {
            const bool ok = pcbLayoutCanvas_->exportGerber(dir, QStringLiteral("AxisGlam_Board"));
            if (ok)
                QMessageBox::information(this, tr("Gerber Export"),
                    tr("Gerber files exported successfully to:\n%1").arg(dir));
            else
                QMessageBox::warning(this, tr("Gerber Export Failed"),
                    tr("Failed to write Gerber files.\nCheck that the folder is writable:\n%1").arg(dir));
        }
    });
    connect(pcbLayoutCanvas_, &laserapp::PcbLayoutCanvas::statusMessage,
            this, [this](const QString &msg) { statusBar()->showMessage(msg, 4000); });
    connect(pcbLayoutCanvas_, &laserapp::PcbLayoutCanvas::routeCompleted,
            this, [this](int unrouted) {
                statusBar()->showMessage(
                    unrouted == 0
                        ? tr("Autoroute: all nets connected.")
                        : tr("Autoroute: %1 net(s) remain unrouted.").arg(unrouted),
                    4000);
            });
    connect(pcbLayoutCanvas_, &laserapp::PcbLayoutCanvas::drcCompleted,
            this, [this](int violations) {
                statusBar()->showMessage(
                    violations == 0
                        ? tr("DRC: no violations.")
                        : tr("DRC: %1 violation(s) found.").arg(violations),
                    4000);
            });

    tabs->addTab(pcbControls, tr("PCB Layout"));

    layout->addWidget(tabs);
    schematicDock_->setWidget(container);
    schematicDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, schematicDock_);

    // Sync toggle action checked state when dock is shown/hidden externally
    connect(schematicDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (toggleSchematicDockAction_)
            toggleSchematicDockAction_->setChecked(visible);
    });
}

// ═══════════════════════════════════════════════════════════════
//  3D Boolean / CSG Operations
// ═══════════════════════════════════════════════════════════════

void MainWindow::booleanUnionMeshes()
{
    statusBar()->showMessage(tr("3D Boolean Union — select two 3D objects"), 3000);
}

void MainWindow::booleanSubtractMeshes()
{
    statusBar()->showMessage(tr("3D Boolean Subtract — select two 3D objects"), 3000);
}

void MainWindow::booleanIntersectMeshes()
{
    statusBar()->showMessage(tr("3D Boolean Intersect — select two 3D objects"), 3000);
}
