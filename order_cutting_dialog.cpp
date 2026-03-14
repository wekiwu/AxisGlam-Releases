// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "order_cutting_dialog.h"
#include "svg_structured.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QSpinBox>
#include <QPushButton>
#include <QListWidget>
#include <QGroupBox>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QSaveFile>
#include <QMessageBox>

// ── Service directory ──
// Generic entries — no trademarks used until affiliate partnerships are signed.
// Each entry: { display name, website URL, upload page URL, supported formats }
struct CuttingService {
	QString name;
	QString description;
	QString websiteUrl;
	QString uploadUrl;        // direct upload page if known
	QStringList formats;      // e.g. {"SVG", "DXF", "AI"}
	QStringList materials;    // common materials
};

static const QVector<CuttingService> kServices = {
	{QStringLiteral("SendCutSend"),
	 QStringLiteral("US-based laser, waterjet, CNC. Fast turnaround, no minimum order."),
	 QStringLiteral("https://sendcutsend.com"),
	 QStringLiteral("https://sendcutsend.com/pricing/"),
	 {QStringLiteral("SVG"), QStringLiteral("DXF"), QStringLiteral("AI")},
	 {QStringLiteral("Steel"), QStringLiteral("Aluminum"), QStringLiteral("Stainless"), QStringLiteral("Acrylic"), QStringLiteral("Brass"), QStringLiteral("Copper"), QStringLiteral("Titanium")}},

	{QStringLiteral("OSH Cut"),
	 QStringLiteral("Instant quoting for laser-cut parts. Ships from USA."),
	 QStringLiteral("https://oshcut.com"),
	 QStringLiteral("https://app.oshcut.com/cart"),
	 {QStringLiteral("SVG"), QStringLiteral("DXF")},
	 {QStringLiteral("Steel"), QStringLiteral("Aluminum"), QStringLiteral("Stainless")}},

	{QStringLiteral("Xometry"),
	 QStringLiteral("Global manufacturing network. Laser, CNC, 3D printing."),
	 QStringLiteral("https://xometry.com"),
	 QStringLiteral("https://xometry.com/instant-quote/"),
	 {QStringLiteral("DXF"), QStringLiteral("SVG"), QStringLiteral("STEP")},
	 {QStringLiteral("Steel"), QStringLiteral("Aluminum"), QStringLiteral("Stainless"), QStringLiteral("Acrylic"), QStringLiteral("Wood")}},

	{QStringLiteral("LaserBoost"),
	 QStringLiteral("EU-based precision laser cutting. Ships worldwide."),
	 QStringLiteral("https://laserboost.com"),
	 QStringLiteral("https://laserboost.com/en/laser-cutting-online"),
	 {QStringLiteral("SVG"), QStringLiteral("DXF"), QStringLiteral("AI")},
	 {QStringLiteral("Steel"), QStringLiteral("Aluminum"), QStringLiteral("Stainless"), QStringLiteral("Brass"), QStringLiteral("Copper")}},

	{QStringLiteral("Ponoko"),
	 QStringLiteral("Laser cutting + engraving for makers. Acrylic, wood, metal."),
	 QStringLiteral("https://ponoko.com"),
	 QStringLiteral("https://ponoko.com/designs/make#/design"),
	 {QStringLiteral("SVG"), QStringLiteral("DXF"), QStringLiteral("AI")},
	 {QStringLiteral("Acrylic"), QStringLiteral("Wood"), QStringLiteral("MDF"), QStringLiteral("Steel"), QStringLiteral("Leather")}},

	{QStringLiteral("Sculpteo"),
	 QStringLiteral("Online 3D printing & laser cutting service. Ships globally."),
	 QStringLiteral("https://sculpteo.com"),
	 QStringLiteral("https://sculpteo.com/en/laser-cutting/laser-cutting-materials/"),
	 {QStringLiteral("SVG"), QStringLiteral("DXF")},
	 {QStringLiteral("Acrylic"), QStringLiteral("Wood"), QStringLiteral("Metal"), QStringLiteral("Cardboard")}},
};

// ── Dialog ──

OrderCuttingDialog::OrderCuttingDialog(const laserapp::SvgDocument *doc, QWidget *parent)
	: QDialog(parent), doc_(doc)
{
	setWindowTitle(QStringLiteral("Order Professional Cutting"));
	setMinimumSize(560, 520);
	resize(600, 580);

	auto *root = new QVBoxLayout(this);
	root->setSpacing(12);

	// ── Header ──
	auto *header = new QLabel(
		QStringLiteral("<h3 style='color:#38bdf8; margin:0;'>No Machine? No Problem.</h3>"
					   "<p style='color:#94a3b8; margin:4px 0 0 0;'>"
					   "Export your design and send it to a professional cutting service. "
					   "Your file is saved locally — nothing is uploaded automatically.</p>"));
	header->setWordWrap(true);
	root->addWidget(header);

	// ── Service list ──
	auto *serviceGroup = new QGroupBox(QStringLiteral("Choose a Cutting Service"));
	auto *sLay = new QVBoxLayout(serviceGroup);

	serviceList_ = new QListWidget;
	serviceList_->setAlternatingRowColors(true);
	serviceList_->setStyleSheet(QStringLiteral(
		"QListWidget { background: #0f1729; border: 1px solid #1e293b; border-radius: 6px; }"
		"QListWidget::item { padding: 8px; border-bottom: 1px solid #1e293b; color: #e2e8f0; }"
		"QListWidget::item:selected { background: rgba(56,189,248,0.15); border-left: 3px solid #38bdf8; }"
		"QListWidget::item:hover { background: rgba(56,189,248,0.08); }"));

	for (const auto &svc : kServices) {
		auto *item = new QListWidgetItem(
			QStringLiteral("%1  —  %2").arg(svc.name, svc.description));
		item->setData(Qt::UserRole, svc.websiteUrl);
		serviceList_->addItem(item);
	}
	serviceList_->setCurrentRow(0);
	sLay->addWidget(serviceList_);
	root->addWidget(serviceGroup);

	// ── Design info ──
	auto *infoGroup = new QGroupBox(QStringLiteral("Your Design"));
	auto *infoLay = new QHBoxLayout(infoGroup);

	double w = doc_ ? doc_->width.toDouble() : 0;
	double h = doc_ ? doc_->height.toDouble() : 0;
	int shapeCount = doc_ ? static_cast<int>(doc_->shapes.size()) : 0;

	sizeLabel_ = new QLabel(QStringLiteral("Size: %1 x %2 mm  |  %3 shapes")
								.arg(w, 0, 'f', 1).arg(h, 0, 'f', 1).arg(shapeCount));
	sizeLabel_->setStyleSheet(QStringLiteral("color: #cbd5e1;"));
	infoLay->addWidget(sizeLabel_);
	infoLay->addStretch();
	root->addWidget(infoGroup);

	// ── Material / thickness / qty ──
	auto *optGroup = new QGroupBox(QStringLiteral("Order Details (for your reference)"));
	auto *optLay = new QHBoxLayout(optGroup);

	optLay->addWidget(new QLabel(QStringLiteral("Material:")));
	materialCombo_ = new QComboBox;
	materialCombo_->addItems({QStringLiteral("Acrylic"), QStringLiteral("Mild Steel"),
							  QStringLiteral("Stainless Steel"), QStringLiteral("Aluminum"),
							  QStringLiteral("Brass"), QStringLiteral("Copper"),
							  QStringLiteral("Wood / MDF"), QStringLiteral("Plywood"),
							  QStringLiteral("Leather"), QStringLiteral("Cardboard"),
							  QStringLiteral("Other")});
	optLay->addWidget(materialCombo_);

	optLay->addSpacing(12);
	optLay->addWidget(new QLabel(QStringLiteral("Thickness:")));
	thicknessCombo_ = new QComboBox;
	thicknessCombo_->addItems({QStringLiteral("1 mm"), QStringLiteral("1.5 mm"),
							   QStringLiteral("2 mm"), QStringLiteral("3 mm"),
							   QStringLiteral("4 mm"), QStringLiteral("5 mm"),
							   QStringLiteral("6 mm"), QStringLiteral("8 mm"),
							   QStringLiteral("10 mm"), QStringLiteral("12 mm")});
	optLay->addWidget(thicknessCombo_);

	optLay->addSpacing(12);
	optLay->addWidget(new QLabel(QStringLiteral("Qty:")));
	quantitySpin_ = new QSpinBox;
	quantitySpin_->setRange(1, 9999);
	quantitySpin_->setValue(1);
	optLay->addWidget(quantitySpin_);

	optLay->addStretch();
	root->addWidget(optGroup);

	// ── Buttons ──
	auto *btnRow = new QHBoxLayout;

	auto *visitBtn = new QPushButton(QStringLiteral("Visit Website"));
	visitBtn->setStyleSheet(QStringLiteral(
		"QPushButton { background: transparent; color: #38bdf8; border: 1px solid #38bdf8; "
		"border-radius: 6px; padding: 8px 20px; font-weight: 600; }"
		"QPushButton:hover { background: rgba(56,189,248,0.12); }"));
	connect(visitBtn, &QPushButton::clicked, this, [this] {
		int row = serviceList_->currentRow();
		if (row >= 0 && row < kServices.size())
			QDesktopServices::openUrl(QUrl(kServices[row].websiteUrl));
	});

	exportBtn_ = new QPushButton(QStringLiteral("Export SVG && Open Upload Page"));
	exportBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, "
		"stop:0 #0ea5e9, stop:1 #8b5cf6); color: white; border: none; "
		"border-radius: 6px; padding: 10px 28px; font-weight: 700; font-size: 13px; }"
		"QPushButton:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, "
		"stop:0 #38bdf8, stop:1 #a78bfa); }"));
	connect(exportBtn_, &QPushButton::clicked, this, &OrderCuttingDialog::exportAndOpen);

	auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"));
	cancelBtn->setStyleSheet(QStringLiteral(
		"QPushButton { background: #1e293b; color: #94a3b8; border: 1px solid #334155; "
		"border-radius: 6px; padding: 8px 20px; }"
		"QPushButton:hover { background: #334155; color: #e2e8f0; }"));
	connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

	btnRow->addWidget(visitBtn);
	btnRow->addStretch();
	btnRow->addWidget(cancelBtn);
	btnRow->addWidget(exportBtn_);
	root->addLayout(btnRow);

	// ── Disclaimer ──
	auto *disclaimer = new QLabel(
		QStringLiteral("<small style='color:#64748b;'>"
					   "AxisGlam is not affiliated with any listed service. "
					   "Links are provided as a convenience. Always verify pricing, "
					   "material availability, and lead times on the service's website.</small>"));
	disclaimer->setWordWrap(true);
	root->addWidget(disclaimer);
}

void OrderCuttingDialog::exportAndOpen()
{
	if (!doc_) {
		QMessageBox::warning(this, QStringLiteral("No Design"),
							 QStringLiteral("Open or create a design first."));
		return;
	}

	const int row = serviceList_->currentRow();
	if (row < 0 || row >= kServices.size()) return;

	const auto &svc = kServices[row];
	const QString suggested = QStringLiteral("design_for_%1.svg")
								  .arg(svc.name.toLower().replace(' ', '_'));

	const QString path = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Export SVG for %1").arg(svc.name),
		suggested,
		QStringLiteral("SVG Files (*.svg);;All Files (*.*)"));

	if (path.isEmpty()) return;

	// Write SVG
	const QByteArray bytes = laserapp::documentToSvg(*doc_).toUtf8();
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		QMessageBox::critical(this, QStringLiteral("Export Failed"),
							  QStringLiteral("Could not write to:\n%1").arg(path));
		return;
	}
	file.write(bytes);
	if (!file.commit()) {
		QMessageBox::critical(this, QStringLiteral("Export Failed"),
							  QStringLiteral("File write error."));
		return;
	}

	// Open the upload page in the default browser
	QDesktopServices::openUrl(QUrl(svc.uploadUrl));

	accept();
}

void OrderCuttingDialog::updateEstimate()
{
	// Placeholder for future affiliate API integration
	// Could call service APIs for instant pricing
}
