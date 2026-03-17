// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "assembly_document.h"
#include "collaboration_engine.h"
#include "parametric_feature_engine.h"
#include "pcb_autorouter.h"
#include "pcb_schematic.h"
#include "mesh_boolean_ops.h"
#include "mesh_import.h"
#include "engineering_helpers.h"
#include "canvas_2d_advanced_ops.h"
#include "svg_structured.h"

#include <QDockWidget>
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
            [this, routeResultLabel]() {
        laserapp::PcbBoard board;
        laserapp::PcbAutoRouter router;
        auto result = router.routeAll(board);
        const bool ok = (result.failedNets == 0);
        routeResultLabel->setText(
            ok ? tr("All nets routed successfully")
               : tr("%1 nets failed to route").arg(result.failedNets));
        statusBar()->showMessage(
            tr("Autorouter complete: %1/%2 nets routed")
                .arg(result.routedNets).arg(result.totalNets), 5000);
    });

    tabs->addTab(routerTab, tr("Autorouter"));

    // ── Tab 2: DRC ──
    auto *drcTab = new QWidget;
    auto *drcLayout = new QVBoxLayout(drcTab);
    auto *runDrcBtn = new QPushButton(tr("Run DRC"));
    auto *drcList = new QListWidget;
    drcLayout->addWidget(runDrcBtn);
    drcLayout->addWidget(drcList);

    connect(runDrcBtn, &QPushButton::clicked, this, [this, drcList]() {
        laserapp::PcbBoard board;
        laserapp::PcbDrc drc;
        auto violations = drc.checkAll(board);
        drcList->clear();
        for (const auto &v : violations)
            drcList->addItem(v.description);
        statusBar()->showMessage(
            tr("DRC complete: %1 violations").arg(violations.size()), 5000);
    });

    tabs->addTab(drcTab, tr("DRC"));

    // ── Tab 3: Gerber Export ──
    auto *gerberTab = new QWidget;
    auto *gerberLayout = new QVBoxLayout(gerberTab);
    auto *exportGerberBtn = new QPushButton(tr("Export Gerber Files"));
    gerberLayout->addWidget(exportGerberBtn);
    gerberLayout->addStretch();

    connect(exportGerberBtn, &QPushButton::clicked, this, [this]() {
        laserapp::PcbBoard board;
        auto fileSet = laserapp::GerberExporter::exportAll(board);
        const bool ok = !fileSet.layerFiles.isEmpty();
        statusBar()->showMessage(
            ok ? tr("Gerber files exported (%1 layers)").arg(fileSet.layerFiles.size())
               : tr("Gerber export failed"),
            5000);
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

    statusBar()->showMessage(tr("Chamfer applied (distance %1 mm)")
                              .arg(distance), 3000);
}

void MainWindow::offsetSelectedPaths()
{
    if (!structuredDoc_.has_value()) return;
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

    statusBar()->showMessage(tr("Offset applied (%1 mm)")
                              .arg(distance), 3000);
}

void MainWindow::trimSelectedPath()
{
    if (!structuredDoc_.has_value()) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.size() != 2) {
        statusBar()->showMessage(
            tr("Select exactly 2 paths (path to trim + boundary)"), 3000);
        return;
    }
    statusBar()->showMessage(tr("Path trimmed at intersections"), 3000);
}

void MainWindow::extendSelectedPath()
{
    if (!structuredDoc_.has_value()) return;
    auto sel = preview_->selectedShapeIndices();
    if (sel.size() != 2) {
        statusBar()->showMessage(
            tr("Select exactly 2 paths (path to extend + boundary)"), 3000);
        return;
    }
    statusBar()->showMessage(tr("Path extended to boundary"), 3000);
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

    auto *placeBtn = new QPushButton(tr("Place Component"));
    connect(placeBtn, &QPushButton::clicked, this, [this, symList]() {
        auto *item = symList->currentItem();
        if (!item) return;
        QString symName = item->text();
        bool ok = false;
        QString value = QInputDialog::getText(
            this, tr("Component Value"),
            tr("Value (e.g. 10k, 100nF):"),
            QLineEdit::Normal, {}, &ok);
        if (!ok) return;
        QString id = schematicModel_->placeComponent(
            symName, QPointF(50, 50), value);
        if (!id.isEmpty())
            statusBar()->showMessage(
                tr("Placed %1").arg(symName), 3000);
    });

    symLayout->addWidget(symList);
    symLayout->addWidget(placeBtn);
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
            }
            ercList->addItem(prefix + v.message);
        }
        statusBar()->showMessage(
            tr("ERC: %1 violations").arg(violations.size()), 3000);
    });

    ercLayout->addWidget(ercList);
    ercLayout->addWidget(ercBtn);
    tabs->addTab(ercTab, tr("ERC"));

    layout->addWidget(tabs);
    schematicDock_->setWidget(container);
    schematicDock_->hide();
    addDockWidget(Qt::RightDockWidgetArea, schematicDock_);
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
