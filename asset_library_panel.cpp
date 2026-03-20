#include "pch.h"
#include "asset_library_panel.h"
#include "cloud_library_client.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDesktopServices>
#include <QDrag>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QSet>
#include <QSettings>
#include <QTabWidget>
#include <QTimer>
#include <QListView>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// ── Card metric constants ────────────────────────────────────────────────────
static constexpr int kCardInnerW = 210;
static constexpr int kCardInnerH = 196;
static constexpr int kCardMargin =   5;
static constexpr int kThumbH    = 116;
static constexpr int kBodyPad   =   9;

// ── Design palette ───────────────────────────────────────────────────────────
struct Pal {
	static QColor bg()        { return QColor(0x11, 0x18, 0x27); }
	static QColor bgThumb()   { return QColor(0x1a, 0x22, 0x35); }
	static QColor border()    { return QColor(0x1e, 0x29, 0x3b); }
	static QColor borderHov() { return QColor(0x7b, 0x6e, 0xf6,  90); }
	static QColor borderSel() { return QColor(0x7b, 0x6e, 0xf6); }
	static QColor text()      { return QColor(0xe0, 0xe6, 0xf0); }
	static QColor subtext()   { return QColor(0x64, 0x74, 0x8b); }
	static QColor purple()    { return QColor(0x7b, 0x6e, 0xf6); }
	static QColor green()     { return QColor(0x22, 0xc5, 0x5e); }
	static QColor amber()     { return QColor(0xf5, 0x9e, 0x0b); }
	static QColor badgeBg()   { return QColor(0x1e, 0x29, 0x3b); }
	static QColor skeleton()  { return QColor(0x16, 0x1f, 0x30); }
};

class AssetCatalogListWidget final : public QListWidget {
public:
	explicit AssetCatalogListWidget(QWidget *parent = nullptr)
		: QListWidget(parent) {}

protected:
	void startDrag(Qt::DropActions supportedActions) override {
		Q_UNUSED(supportedActions)
		QListWidgetItem *item = currentItem();
		if (!item) return;
		const QJsonObject catalog = item->data(Qt::UserRole).toJsonObject();
		if (catalog.isEmpty()) return;
		const QJsonObject asset = catalog.contains(QStringLiteral("asset"))
			? catalog.value(QStringLiteral("asset")).toObject()
			: catalog;
		const QString secureUrl = asset.value(QStringLiteral("secure_url")).toString().trimmed();
		auto *mime = new QMimeData();
		mime->setData(QStringLiteral("application/x-axisglam-catalog-item"),
			QJsonDocument(catalog).toJson(QJsonDocument::Compact));
		if (!secureUrl.isEmpty()) {
			mime->setText(secureUrl);
			mime->setUrls({QUrl(secureUrl)});
		}
		auto *drag = new QDrag(this);
		drag->setMimeData(mime);
		drag->exec(Qt::CopyAction);
	}
};

// ── Beautiful card delegate ──────────────────────────────────────────────────
class AssetCardDelegate final : public QStyledItemDelegate {
public:
	explicit AssetCardDelegate(QObject *parent = nullptr)
		: QStyledItemDelegate(parent) {}

	QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
		return QSize(kCardInnerW + 2 * kCardMargin, kCardInnerH + 2 * kCardMargin);
	}

	void paint(QPainter *painter, const QStyleOptionViewItem &opt, const QModelIndex &index) const override {
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

		const QRect r = opt.rect.adjusted(kCardMargin, kCardMargin, -kCardMargin, -kCardMargin);
		const bool selected = opt.state & QStyle::State_Selected;
		const bool hovered  = opt.state & QStyle::State_MouseOver;

		const QJsonObject data = index.data(Qt::UserRole).toJsonObject();
		const bool isLoading   = data.isEmpty();

		// Card surface
		QPainterPath cardPath;
		cardPath.addRoundedRect(r, 10, 10);
		painter->fillPath(cardPath, Pal::bg());
		painter->setPen(QPen(
			selected ? Pal::borderSel() : hovered ? Pal::borderHov() : Pal::border(),
			selected ? 2.0 : 1.5));
		painter->drawPath(cardPath);

		// Thumbnail zone (rounded top, square bottom)
		const QRect thumbRect(r.x(), r.y(), r.width(), kThumbH);
		{
			QPainterPath thumbClip;
			thumbClip.addRoundedRect(QRectF(r.x(), r.y(), r.width(), kThumbH + 10), 10, 10);
			painter->fillPath(thumbClip, Pal::bgThumb());
			if (!isLoading) {
				const QIcon  icon = index.data(Qt::DecorationRole).value<QIcon>();
				const QPixmap px  = icon.pixmap(thumbRect.size());
				if (!px.isNull()) {
					painter->save();
					painter->setClipPath(thumbClip);
					const double sx = (double)thumbRect.width()  / px.width();
					const double sy = (double)kThumbH             / px.height();
					const double s  = qMax(sx, sy);
					const int    sw = qRound((double)thumbRect.width()  / s);
					const int    sh = qRound((double)kThumbH             / s);
					const QRect  src((px.width() - sw) / 2, (px.height() - sh) / 2, sw, sh);
					painter->drawPixmap(thumbRect, px, src);
					painter->restore();
				}
			} else {
				painter->fillRect(thumbRect.adjusted(1, 1, -1, 0), Pal::skeleton());
			}
		}

		// Skeleton mode — grey bars then exit
		if (isLoading) {
			const int ty = r.y() + kThumbH + kBodyPad;
			painter->setPen(Qt::NoPen);
			painter->setBrush(Pal::skeleton());
			painter->drawRoundedRect(QRect(r.x() + kBodyPad, ty,
			                               r.width() - 2*kBodyPad, 11), 3, 3);
			painter->drawRoundedRect(QRect(r.x() + kBodyPad, ty + 18,
			                               (r.width() - 2*kBodyPad) * 2/3, 9), 3, 3);
			painter->restore();
			return;
		}

		// Parse item
		const QJsonObject listing  = data.value(QStringLiteral("listing")).toObject();
		const QJsonObject assetObj = data.contains(QStringLiteral("asset"))
		                            ? data.value(QStringLiteral("asset")).toObject() : data;
		const QString title       = listing.value(QStringLiteral("title")).toString().trimmed();
		const QString creatorName = listing.value(QStringLiteral("creator_name")).toString().trimmed();
		const QString format      = assetObj.value(QStringLiteral("format")).toString().trimmed().toUpper();
		const bool    isPaid      = listing.value(QStringLiteral("is_paid")).toBool(false);
		const int     priceCents  = listing.value(QStringLiteral("price_cents")).toInt(0);
		const double  ratingAvg   = listing.value(QStringLiteral("rating_avg")).toDouble(0.0);
		const bool    entitled    = data.value(QStringLiteral("is_entitled")).toBool(!isPaid);

		int cy = r.y() + kThumbH + kBodyPad;

		// Title
		{
			QFont f = painter->font();
			f.setPixelSize(13); f.setWeight(QFont::DemiBold);
			painter->setFont(f);
			painter->setPen(Pal::text());
			painter->drawText(
				QRect(r.x() + kBodyPad, cy, r.width() - 2*kBodyPad, 17),
				Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
				title.isEmpty() ? QStringLiteral("(untitled)") : title);
			cy += 20;
		}

		// Creator
		{
			QFont f = painter->font();
			f.setPixelSize(11); f.setWeight(QFont::Normal);
			painter->setFont(f);
			painter->setPen(Pal::subtext());
			painter->drawText(
				QRect(r.x() + kBodyPad, cy, r.width() - 2*kBodyPad, 14),
				Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
				creatorName.isEmpty() ? QStringLiteral("Creator") : creatorName);
		}

		// Bottom row
		const int bottomY = r.bottom() - 20;

		// Format badge
		if (!format.isEmpty()) {
			QFont f = painter->font();
			f.setPixelSize(9); f.setWeight(QFont::Bold);
			painter->setFont(f);
			const int tw = QFontMetrics(f).horizontalAdvance(format);
			const QRect br(r.x() + kBodyPad, bottomY + 2, tw + 10, 14);
			painter->setPen(Qt::NoPen);
			painter->setBrush(Pal::badgeBg());
			painter->drawRoundedRect(br, 4, 4);
			painter->setPen(Pal::subtext());
			painter->drawText(br, Qt::AlignCenter, format);
		}

		// Star rating
		if (ratingAvg > 0.05) {
			QFont f = painter->font();
			f.setPixelSize(10); f.setWeight(QFont::Normal);
			painter->setFont(f);
			painter->setPen(Pal::amber());
			painter->drawText(
				QRect(r.x() + kBodyPad + 52, bottomY + 1, 48, 16),
				Qt::AlignLeft | Qt::AlignVCenter,
				QStringLiteral("\u2605 %1").arg(QString::number(ratingAvg, 'f', 1)));
		}

		// Price
		{
			const bool isFree = !isPaid || priceCents == 0;
			const QString ps  = isFree
			    ? QStringLiteral("Free")
			    : QStringLiteral("$%1.%2")
			        .arg(priceCents / 100)
			        .arg(QString::number(priceCents % 100).rightJustified(2, QLatin1Char('0')));
			QFont f = painter->font();
			f.setPixelSize(13); f.setWeight(QFont::Bold);
			painter->setFont(f);
			painter->setPen(isFree ? Pal::green() : Pal::purple());
			painter->drawText(
				QRect(r.x(), bottomY, r.width() - kBodyPad, 18),
				Qt::AlignRight | Qt::AlignVCenter, ps);
		}

		// "OWNED" overlay badge (top-right of thumbnail) for paid entitled items
		if (entitled && isPaid) {
			QFont f = painter->font();
			f.setPixelSize(9); f.setWeight(QFont::Bold);
			painter->setFont(f);
			const QRect br(r.right() - 51, r.top() + 8, 43, 15);
			painter->setPen(Qt::NoPen);
			painter->setBrush(Pal::purple());
			painter->drawRoundedRect(br, 4, 4);
			painter->setPen(Qt::white);
			painter->drawText(br, Qt::AlignCenter, QStringLiteral("OWNED"));
		}

		painter->restore();
	}
};

QPixmap makePlaceholderThumb() {
	QPixmap px(kCardInnerW, kThumbH);
	px.fill(QColor(0x1a, 0x22, 0x35));
	QPainter p(&px);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0x2d, 0x3f, 0x56));
	p.drawRoundedRect(QRectF(60, 8, 90, 90), 8, 8);
	p.setBrush(QColor(0x1a, 0x22, 0x35));
	p.drawRoundedRect(QRectF(67, 15, 76, 76), 5, 5);
	p.setBrush(QColor(0x2d, 0x3f, 0x56));
	const QPointF leftMtn[]  = {QPointF(69, 84), QPointF(93, 47), QPointF(117, 84)};
	const QPointF rightMtn[] = {QPointF(92, 84), QPointF(112, 56), QPointF(140, 84)};
	p.drawConvexPolygon(leftMtn,  3);
	p.drawConvexPolygon(rightMtn, 3);
	p.setBrush(QColor(0x3d, 0x52, 0x70));
	p.drawEllipse(QPointF(128, 35), 9, 9);
	p.end();
	return px;
}

QString jsonStringFallback(const QJsonObject &obj, const QString &primaryKey, const QString &fallbackKey = QString()) {
	QString value = obj.value(primaryKey).toString().trimmed();
	if (value.isEmpty() && !fallbackKey.isEmpty()) {
		value = obj.value(fallbackKey).toString().trimmed();
	}
	return value;
}

} // namespace

namespace laserapp {

AssetLibraryPanel::AssetLibraryPanel(QWidget *parent)
	: QWidget(parent),
	  entitlementPollTimer_(new QTimer(this)),
	  catalogRefreshTimer_(new QTimer(this)),
	  catalogLoadingPulseTimer_(new QTimer(this)),
	  thumbnailManager_(new QNetworkAccessManager(this)) {
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(8);

	auto *idsRow = new QWidget(this);
	auto *idsLayout = new QHBoxLayout(idsRow);
	idsLayout->setContentsMargins(0, 0, 0, 0);
	idsLayout->setSpacing(6);

	libraryIdEdit_ = new QLineEdit(idsRow);
	libraryIdEdit_->setPlaceholderText(QStringLiteral("Library ID"));
	libraryIdEdit_->setClearButtonEnabled(true);
	libraryIdEdit_->setMinimumWidth(180);

	creatorIdEdit_ = new QLineEdit(idsRow);
	creatorIdEdit_->setPlaceholderText(QStringLiteral("Creator ID"));
	creatorIdEdit_->setClearButtonEnabled(true);
	creatorIdEdit_->setMinimumWidth(140);

	consumerEmailEdit_ = new QLineEdit(idsRow);
	consumerEmailEdit_->setPlaceholderText(QStringLiteral("Your email (for purchases)"));
	consumerEmailEdit_->setClearButtonEnabled(true);
	consumerEmailEdit_->setMinimumWidth(200);

	idsLayout->addWidget(libraryIdEdit_, 2);
	idsLayout->addWidget(creatorIdEdit_, 1);
	idsLayout->addWidget(consumerEmailEdit_, 2);
	root->addWidget(idsRow);
	idsRow->setVisible(false); // collapsed: library/creator IDs are server-side defaults now

	auto *actionRow = new QWidget(this);
	auto *actionLayout = new QHBoxLayout(actionRow);
	actionLayout->setContentsMargins(0, 0, 0, 0);
	actionLayout->setSpacing(6);

	searchEdit_ = new QLineEdit(actionRow);
	searchEdit_->setPlaceholderText(QStringLiteral("Search assets..."));
	searchEdit_->setClearButtonEnabled(true);

	accessFilterCombo_ = new QComboBox(actionRow);
	accessFilterCombo_->addItem(QStringLiteral("All"), QStringLiteral("all"));
	accessFilterCombo_->addItem(QStringLiteral("Free"), QStringLiteral("free"));
	accessFilterCombo_->addItem(QStringLiteral("Paid"), QStringLiteral("paid"));
	accessFilterCombo_->setToolTip(QStringLiteral("Filter catalog by free/paid"));

	sortCombo_ = new QComboBox(actionRow);
	sortCombo_->addItem(QStringLiteral("Newest"), QStringLiteral("newest"));
	sortCombo_->addItem(QStringLiteral("Popular"), QStringLiteral("popular"));
	sortCombo_->addItem(QStringLiteral("Top Rated"), QStringLiteral("rating"));
	sortCombo_->addItem(QStringLiteral("Trending"), QStringLiteral("trending"));
	sortCombo_->addItem(QStringLiteral("Price ↑"), QStringLiteral("price_asc"));
	sortCombo_->addItem(QStringLiteral("Price ↓"), QStringLiteral("price_desc"));
	sortCombo_->setToolTip(QStringLiteral("Sort catalog"));

	refreshButton_ = new QToolButton(actionRow);
	refreshButton_->setText(QStringLiteral("Refresh"));
	refreshButton_->setToolTip(QStringLiteral("Load searchable catalog from cloud library"));

	uploadButton_ = new QToolButton(actionRow);
	uploadButton_->setText(QStringLiteral("Upload"));
	uploadButton_->setToolTip(QStringLiteral("Upload image/SVG into this cloud library"));

	primaryActionButton_ = new QToolButton(actionRow);
	primaryActionButton_->setText(QStringLiteral("Install"));
	primaryActionButton_->setToolTip(QStringLiteral("One-click install or buy for selected asset"));
	primaryActionButton_->setObjectName(QStringLiteral("primaryActionBtn"));
	primaryActionButton_->setEnabled(false);

	loadMoreButton_ = new QToolButton(actionRow);
	loadMoreButton_->setText(QStringLiteral("More"));
	loadMoreButton_->setToolTip(QStringLiteral("Load more marketplace results"));
	loadMoreButton_->setEnabled(false);

	actionLayout->addWidget(searchEdit_, 1);
	actionLayout->addWidget(accessFilterCombo_);
	actionLayout->addWidget(sortCombo_);
	actionLayout->addWidget(refreshButton_);
	actionLayout->addWidget(uploadButton_);
	actionLayout->addWidget(primaryActionButton_);
	actionLayout->addWidget(loadMoreButton_);
	root->addWidget(actionRow);

	catalogCountLabel_ = new QLabel(this);
	catalogCountLabel_->setText(QStringLiteral("Catalog: 0 available"));
	catalogCountLabel_->setStyleSheet(QStringLiteral("QLabel { color: #64748b; font-size: 12px; font-weight: 500; padding: 2px 0; }"));
	root->addWidget(catalogCountLabel_);

	assetsList_ = new AssetCatalogListWidget(this);
	assetsList_->setSelectionMode(QAbstractItemView::SingleSelection);
	assetsList_->setUniformItemSizes(true);
	assetsList_->setAlternatingRowColors(false);
	assetsList_->setDragEnabled(true);
	assetsList_->setDragDropMode(QAbstractItemView::DragOnly);
	assetsList_->setDefaultDropAction(Qt::CopyAction);
	assetsList_->setViewMode(QListView::IconMode);
	assetsList_->setResizeMode(QListView::Adjust);
	assetsList_->setGridSize(QSize(kCardInnerW + 2*kCardMargin, kCardInnerH + 2*kCardMargin));
	assetsList_->setIconSize(QSize(kCardInnerW, kThumbH));
	assetsList_->setSpacing(0);
	assetsList_->setMouseTracking(true);
	assetsList_->viewport()->setMouseTracking(true);
	assetsList_->viewport()->setAttribute(Qt::WA_Hover, true);
	assetsList_->setItemDelegate(new AssetCardDelegate(assetsList_));
	root->addWidget(assetsList_, 1);

	detailsTabs_ = new QTabWidget(this);
	detailsTabs_->setTabPosition(QTabWidget::North);

	auto *commentsTab = new QWidget(detailsTabs_);
	auto *commentsLayout = new QVBoxLayout(commentsTab);
	commentsLayout->setContentsMargins(0, 0, 0, 0);
	commentsLayout->setSpacing(6);
	commentsList_ = new QListWidget(commentsTab);
	commentsList_->setSelectionMode(QAbstractItemView::NoSelection);
	commentsList_->setUniformItemSizes(false);
	commentsLayout->addWidget(commentsList_, 1);
	auto *commentRow = new QWidget(commentsTab);
	auto *commentRowLayout = new QHBoxLayout(commentRow);
	commentRowLayout->setContentsMargins(0, 0, 0, 0);
	commentRowLayout->setSpacing(6);
	commentAuthorEdit_ = new QLineEdit(commentRow);
	commentAuthorEdit_->setPlaceholderText(QStringLiteral("Author email"));
	commentTextEdit_ = new QLineEdit(commentRow);
	commentTextEdit_->setPlaceholderText(QStringLiteral("Write a comment"));
	commentPostButton_ = new QToolButton(commentRow);
	commentPostButton_->setText(QStringLiteral("Post"));
	commentRowLayout->addWidget(commentAuthorEdit_, 2);
	commentRowLayout->addWidget(commentTextEdit_, 3);
	commentRowLayout->addWidget(commentPostButton_);
	commentsLayout->addWidget(commentRow);
	detailsTabs_->addTab(commentsTab, QStringLiteral("Comments"));

	auto *versionsTab = new QWidget(detailsTabs_);
	auto *versionsLayout = new QVBoxLayout(versionsTab);
	versionsLayout->setContentsMargins(0, 0, 0, 0);
	versionsLayout->setSpacing(6);
	versionsList_ = new QListWidget(versionsTab);
	versionsList_->setSelectionMode(QAbstractItemView::NoSelection);
	versionsList_->setUniformItemSizes(false);
	versionsLayout->addWidget(versionsList_, 1);
	auto *versionRow = new QWidget(versionsTab);
	auto *versionRowLayout = new QHBoxLayout(versionRow);
	versionRowLayout->setContentsMargins(0, 0, 0, 0);
	versionRowLayout->setSpacing(6);
	versionLabelEdit_ = new QLineEdit(versionRow);
	versionLabelEdit_->setPlaceholderText(QStringLiteral("Version (e.g. 1.2.0)"));
	versionChangelogEdit_ = new QLineEdit(versionRow);
	versionChangelogEdit_->setPlaceholderText(QStringLiteral("Changelog"));
	versionCreatedByEdit_ = new QLineEdit(versionRow);
	versionCreatedByEdit_->setPlaceholderText(QStringLiteral("Created by"));
	versionAddButton_ = new QToolButton(versionRow);
	versionAddButton_->setText(QStringLiteral("Add"));
	versionRowLayout->addWidget(versionLabelEdit_, 2);
	versionRowLayout->addWidget(versionChangelogEdit_, 3);
	versionRowLayout->addWidget(versionCreatedByEdit_, 2);
	versionRowLayout->addWidget(versionAddButton_);
	versionsLayout->addWidget(versionRow);
	detailsTabs_->addTab(versionsTab, QStringLiteral("Timeline"));

	auto *membersTab = new QWidget(detailsTabs_);
	auto *membersLayout = new QVBoxLayout(membersTab);
	membersLayout->setContentsMargins(0, 0, 0, 0);
	membersLayout->setSpacing(6);
	membersList_ = new QListWidget(membersTab);
	membersList_->setSelectionMode(QAbstractItemView::NoSelection);
	membersList_->setUniformItemSizes(false);
	membersLayout->addWidget(membersList_, 1);
	auto *memberRow = new QWidget(membersTab);
	auto *memberRowLayout = new QHBoxLayout(memberRow);
	memberRowLayout->setContentsMargins(0, 0, 0, 0);
	memberRowLayout->setSpacing(6);
	memberEmailEdit_ = new QLineEdit(memberRow);
	memberEmailEdit_->setPlaceholderText(QStringLiteral("Member email"));
	memberRoleCombo_ = new QComboBox(memberRow);
	memberRoleCombo_->addItem(QStringLiteral("Viewer"), QStringLiteral("viewer"));
	memberRoleCombo_->addItem(QStringLiteral("Editor"), QStringLiteral("editor"));
	memberRoleCombo_->addItem(QStringLiteral("Admin"), QStringLiteral("admin"));
	memberAddedByEdit_ = new QLineEdit(memberRow);
	memberAddedByEdit_->setPlaceholderText(QStringLiteral("Added by"));
	memberSaveButton_ = new QToolButton(memberRow);
	memberSaveButton_->setText(QStringLiteral("Save"));
	memberRowLayout->addWidget(memberEmailEdit_, 3);
	memberRowLayout->addWidget(memberRoleCombo_, 1);
	memberRowLayout->addWidget(memberAddedByEdit_, 2);
	memberRowLayout->addWidget(memberSaveButton_);
	membersLayout->addWidget(memberRow);
	detailsTabs_->addTab(membersTab, QStringLiteral("Members"));

	auto *reportTab = new QWidget(detailsTabs_);
	auto *reportLayout = new QVBoxLayout(reportTab);
	reportLayout->setContentsMargins(0, 0, 0, 0);
	reportLayout->setSpacing(6);
	auto *reportHint = new QLabel(QStringLiteral("Submit trust/copyright reports for the selected catalog item."), reportTab);
	reportHint->setWordWrap(true);
	reportLayout->addWidget(reportHint);
	auto *reportRow = new QWidget(reportTab);
	auto *reportRowLayout = new QHBoxLayout(reportRow);
	reportRowLayout->setContentsMargins(0, 0, 0, 0);
	reportRowLayout->setSpacing(6);
	reportEmailEdit_ = new QLineEdit(reportRow);
	reportEmailEdit_->setPlaceholderText(QStringLiteral("Reporter email"));
	reportReasonEdit_ = new QLineEdit(reportRow);
	reportReasonEdit_->setPlaceholderText(QStringLiteral("Reason"));
	reportDetailsEdit_ = new QLineEdit(reportRow);
	reportDetailsEdit_->setPlaceholderText(QStringLiteral("Details"));
	reportSubmitButton_ = new QToolButton(reportRow);
	reportSubmitButton_->setText(QStringLiteral("Report"));
	reportRowLayout->addWidget(reportEmailEdit_, 2);
	reportRowLayout->addWidget(reportReasonEdit_, 2);
	reportRowLayout->addWidget(reportDetailsEdit_, 3);
	reportRowLayout->addWidget(reportSubmitButton_);
	reportLayout->addWidget(reportRow);
	detailsTabs_->addTab(reportTab, QStringLiteral("Report"));
	detailsTabs_->setMaximumHeight(175);

	root->addWidget(detailsTabs_);

	statusLabel_ = new QLabel(this);
	statusLabel_->setText(QStringLiteral("Cloud library ready."));
	statusLabel_->setWordWrap(true);
	root->addWidget(statusLabel_);

	setMinimumWidth(340);
	setStyleSheet(QStringLiteral(
		"QWidget { background: #0d1117; }"
		"QLineEdit {"
		"  background: #1e293b; border: 1px solid #2d3f56; border-radius: 8px;"
		"  padding: 7px 12px; color: #e0e6f0; font-size: 13px;"
		"  selection-background-color: #7b6ef6; }"
		"QLineEdit:focus { border-color: #7b6ef6; }"
		"QLineEdit:hover { border-color: #334d6e; }"
		"QComboBox {"
		"  background: #1e293b; border: 1px solid #2d3f56; border-radius: 8px;"
		"  padding: 6px 10px; color: #94a3b8; font-size: 13px; font-weight: 500; }"
		"QComboBox:hover { border-color: #334d6e; color: #e0e6f0; }"
		"QComboBox:focus { border-color: #7b6ef6; color: #e0e6f0; }"
		"QComboBox::drop-down { border: none; width: 20px; }"
		"QComboBox QAbstractItemView {"
		"  background: #1e293b; border: 1px solid #334d6e; color: #e0e6f0;"
		"  selection-background-color: #7b6ef6; selection-color: #fff; padding: 4px; }"
		"QToolButton {"
		"  background: #1e293b; border: 1px solid #2d3f56; border-radius: 8px;"
		"  padding: 6px 14px; color: #e0e6f0; font-size: 13px; font-weight: 600; }"
		"QToolButton:hover { background: #253049; border-color: #7b6ef6; color: #fff; }"
		"QToolButton:pressed { background: #5b4fd4; border-color: #5b4fd4; }"
		"QToolButton:disabled { color: #475569; background: #111827; border-color: #1e293b; }"
		"QToolButton#primaryActionBtn {"
		"  background: #7b6ef6; border-color: #7b6ef6; color: #fff; }"
		"QToolButton#primaryActionBtn:hover { background: #6a5de3; border-color: #6a5de3; }"
		"QToolButton#primaryActionBtn:disabled {"
		"  background: #2d3656; border-color: #2d3656; color: #64748b; }"
		"QListWidget {"
		"  background: #0d1117; border: none; outline: none; }"
		"QListWidget::item { background: transparent; border: none; }"
		"QListWidget::item:selected { background: transparent; }"
		"QListWidget::item:hover { background: transparent; }"
		"QTabWidget::pane {"
		"  background: #0d1117; border: 1px solid #1e293b; border-radius: 8px;"
		"  margin-top: -1px; }"
		"QTabBar::tab {"
		"  background: transparent; color: #64748b; padding: 7px 14px;"
		"  font-size: 12px; border-bottom: 2px solid transparent; font-weight: 500; }"
		"QTabBar::tab:selected { color: #7b6ef6; border-bottom: 2px solid #7b6ef6; }"
		"QTabBar::tab:hover { color: #94a3b8; }"
		"QLabel { color: #64748b; font-size: 12px; background: transparent; }"
		"QScrollBar:vertical { background: #0d1117; width: 8px; border-radius: 4px; }"
		"QScrollBar::handle:vertical {"
		"  background: #1e293b; border-radius: 4px; min-height: 30px; }"
		"QScrollBar::handle:vertical:hover { background: #334d6e; }"
		"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
		"QScrollBar:horizontal { background: #0d1117; height: 8px; border-radius: 4px; }"
		"QScrollBar::handle:horizontal {"
		"  background: #1e293b; border-radius: 4px; min-width: 30px; }"
		"QScrollBar::handle:horizontal:hover { background: #334d6e; }"
		"QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }"
	));

	QSettings settings;
	QString savedLibraryId = settings.value(
		QStringLiteral("CloudLibrary/defaultLibraryId"),
		QStringLiteral("retro_pack_01")).toString().trimmed();
	if (savedLibraryId.isEmpty()) {
		savedLibraryId = QStringLiteral("retro_pack_01");
	}
	libraryIdEdit_->setText(savedLibraryId);
	creatorIdEdit_->setText(settings.value(QStringLiteral("CloudLibrary/defaultCreatorId"), QStringLiteral("anonymous")).toString());
	consumerEmailEdit_->setText(settings.value(QStringLiteral("CloudLibrary/consumerEmail"), QString()).toString());
	const QString accessFilter = settings.value(QStringLiteral("CloudLibrary/accessFilter"), QStringLiteral("all")).toString();
	const int filterIndex = accessFilterCombo_->findData(accessFilter);
	if (filterIndex >= 0) {
		accessFilterCombo_->setCurrentIndex(filterIndex);
	}
	const QString sortKey = settings.value(QStringLiteral("CloudLibrary/sort"), QStringLiteral("newest")).toString();
	const int sortIdx = sortCombo_->findData(sortKey);
	if (sortIdx >= 0) {
		sortCombo_->setCurrentIndex(sortIdx);
	}

	connect(refreshButton_, &QToolButton::clicked, this, &AssetLibraryPanel::refreshAssets);
	connect(searchEdit_, &QLineEdit::textChanged, this, [this]() { scheduleRefresh(260); });
	connect(searchEdit_, &QLineEdit::returnPressed, this, [this]() { refreshAssets(); });
	connect(loadMoreButton_, &QToolButton::clicked, this, [this]() { requestCatalogPage(false); });
	connect(accessFilterCombo_, &QComboBox::currentIndexChanged, this, [this]() {
		QSettings settings;
		settings.setValue(QStringLiteral("CloudLibrary/accessFilter"), currentAccessFilter());
		scheduleRefresh(140);
	});
	connect(sortCombo_, &QComboBox::currentIndexChanged, this, [this]() {
		QSettings settings;
		settings.setValue(QStringLiteral("CloudLibrary/sort"), currentSortKey());
		scheduleRefresh(140);
	});
	connect(libraryIdEdit_, &QLineEdit::editingFinished, this, [this]() {
		QSettings settings;
		settings.setValue(QStringLiteral("CloudLibrary/defaultLibraryId"), libraryIdEdit_->text().trimmed());
		scheduleRefresh(120);
	});
	connect(creatorIdEdit_, &QLineEdit::editingFinished, this, [this]() {
		QSettings settings;
		settings.setValue(QStringLiteral("CloudLibrary/defaultCreatorId"), creatorIdEdit_->text().trimmed());
		scheduleRefresh(120);
	});
	connect(consumerEmailEdit_, &QLineEdit::editingFinished, this, [this]() {
		QSettings settings;
		settings.setValue(QStringLiteral("CloudLibrary/consumerEmail"), consumerEmailEdit_->text().trimmed());
		if (commentAuthorEdit_ && commentAuthorEdit_->text().trimmed().isEmpty()) {
			commentAuthorEdit_->setText(consumerEmailEdit_->text().trimmed());
		}
		if (reportEmailEdit_ && reportEmailEdit_->text().trimmed().isEmpty()) {
			reportEmailEdit_->setText(consumerEmailEdit_->text().trimmed());
		}
		scheduleRefresh(120);
	});
	connect(assetsList_, &QListWidget::itemSelectionChanged, this, [this]() {
		updatePrimaryActionButton();
		loadCollabDataForSelection();
	});
	connect(assetsList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) { handlePrimaryAction(); });
	connect(primaryActionButton_, &QToolButton::clicked, this, [this]() { handlePrimaryAction(); });
	connect(commentPostButton_, &QToolButton::clicked, this, [this]() { submitComment(); });
	connect(commentTextEdit_, &QLineEdit::returnPressed, this, [this]() { submitComment(); });
	connect(versionAddButton_, &QToolButton::clicked, this, [this]() { submitVersion(); });
	connect(memberSaveButton_, &QToolButton::clicked, this, [this]() { submitMember(); });
	connect(reportSubmitButton_, &QToolButton::clicked, this, [this]() { submitReport(); });

	entitlementPollTimer_->setInterval(8000);
	entitlementPollTimer_->setSingleShot(false);
	connect(entitlementPollTimer_, &QTimer::timeout, this, [this]() { refreshEntitlementPolling(); });

	catalogRefreshTimer_->setSingleShot(true);
	connect(catalogRefreshTimer_, &QTimer::timeout, this, [this]() { refreshAssets(); });

	catalogLoadingPulseTimer_->setInterval(140);
	catalogLoadingPulseTimer_->setSingleShot(false);
	connect(catalogLoadingPulseTimer_, &QTimer::timeout, this, [this]() { updateCatalogLoadingPulse(); });

	if (commentAuthorEdit_) {
		commentAuthorEdit_->setText(consumerEmailEdit_->text().trimmed());
	}
	if (reportEmailEdit_) {
		reportEmailEdit_->setText(consumerEmailEdit_->text().trimmed());
	}
	updateCollabControls();

	connect(uploadButton_, &QToolButton::clicked, this, [this]() {
		if (!client_) {
			updateStatus(QStringLiteral("Cloud client not configured."));
			return;
		}
		const QStringList paths = QFileDialog::getOpenFileNames(
			this,
			QStringLiteral("Upload %1 Assets").arg(currentModeLabel()),
			QString(),
			uploadDialogFilter());
		if (paths.isEmpty()) return;

		QStringList allowedPaths;
		for (const QString &path : paths) {
			if (isPathAllowedInCurrentMode(path)) {
				allowedPaths.push_back(path);
			}
		}

		if (allowedPaths.isEmpty()) {
			updateStatus(QStringLiteral("No files matched current mode (%1).")
				.arg(currentModeLabel()));
			return;
		}

		updateStatus(QStringLiteral("Uploading %1 file(s) for %2 mode...")
			.arg(allowedPaths.size())
			.arg(currentModeLabel()));
		for (const QString &path : paths) {
			if (!isPathAllowedInCurrentMode(path)) {
				continue;
			}
			client_->uploadAsset(path, libraryId(), creatorId());
		}
	});
}

void AssetLibraryPanel::setDesignMode(DesignMode mode) {
	if (designMode_ == mode) {
		return;
	}
	designMode_ = mode;
	refreshAssets();
	updateStatus(QStringLiteral("Asset Library is in %1 mode.").arg(currentModeLabel()));
}

void AssetLibraryPanel::setCloudClient(CloudLibraryClient *client) {
	if (client_ == client) return;
	if (client_) {
		disconnect(client_, nullptr, this, nullptr);
	}
	client_ = client;
	if (!client_) return;

	connect(client_, &CloudLibraryClient::assetsListed, this, [this](const QString &libraryId, const QJsonArray &assets) {
		if (libraryId != this->libraryId()) return;
		allAssets_.clear();
		for (const QJsonValue &value : assets) {
			if (value.isObject()) allAssets_.append(value.toObject());
		}
		rebuildFilteredList();
		updateStatus(QStringLiteral("Loaded %1 assets.").arg(allAssets_.size()));
	});
	connect(client_, &CloudLibraryClient::catalogListed, this, [this](const QJsonArray &items, int total) {
		catalogLoading_ = false;
		loadingMore_ = false;
		catalogTotal_ = qMax(0, total);
		updateLoadingPulseState();
		if (refreshButton_) {
			refreshButton_->setText(QStringLiteral("Refresh"));
			refreshButton_->setEnabled(true);
		}
		if (catalogOffset_ <= 0) {
			allAssets_.clear();
		}
		for (const QJsonValue &value : items) {
			if (!value.isObject()) {
				continue;
			}
			const QJsonObject obj = value.toObject();
			if (catalogOffset_ > 0) {
				const QJsonObject listing = obj.value(QStringLiteral("listing")).toObject();
				QString publicId = listing.value(QStringLiteral("public_id")).toString().trimmed();
				if (publicId.isEmpty()) {
					const QJsonObject assetPayload = obj.contains(QStringLiteral("asset"))
						? obj.value(QStringLiteral("asset")).toObject()
						: obj;
					publicId = assetPayload.value(QStringLiteral("public_id")).toString().trimmed();
				}
				bool duplicate = false;
				if (!publicId.isEmpty()) {
					for (const QJsonObject &existing : allAssets_) {
						const QJsonObject exListing = existing.value(QStringLiteral("listing")).toObject();
						QString exId = exListing.value(QStringLiteral("public_id")).toString().trimmed();
						if (exId.isEmpty()) {
							const QJsonObject exAsset = existing.contains(QStringLiteral("asset"))
								? existing.value(QStringLiteral("asset")).toObject()
								: existing;
							exId = exAsset.value(QStringLiteral("public_id")).toString().trimmed();
						}
						if (exId == publicId) {
							duplicate = true;
							break;
						}
					}
				}
				if (duplicate) {
					continue;
				}
			}
			allAssets_.append(obj);
		}
		rebuildFilteredList();
		updatePrimaryActionButton();
		if (catalogCountLabel_) {
			catalogCountLabel_->setText(QStringLiteral("Catalog: %1 available  •  %2 shown")
				.arg(QString::number(total), QString::number(assetsList_ ? assetsList_->count() : allAssets_.size())));
		}
		if (loadMoreButton_) {
			const bool hasMore = allAssets_.size() < catalogTotal_;
			loadMoreButton_->setEnabled(hasMore && !catalogLoading_ && !loadingMore_);
			loadMoreButton_->setText(hasMore
				? QStringLiteral("More (%1 left)").arg(QString::number(catalogTotal_ - allAssets_.size()))
				: QStringLiteral("All loaded"));
		}

		if (!pendingCheckoutPublicId_.isEmpty()) {
			for (const QJsonObject &it : allAssets_) {
				const QJsonObject listing = it.value(QStringLiteral("listing")).toObject();
				const QString pid = listing.value(QStringLiteral("public_id")).toString();
				const bool entitled = it.value(QStringLiteral("is_entitled")).toBool(false);
				if (pid == pendingCheckoutPublicId_ && entitled) {
					pendingCheckoutPublicId_.clear();
					entitlementPollRemaining_ = 0;
					entitlementPollTimer_->stop();
					emit installRequested(it);
					updateStatus(QStringLiteral("Purchase confirmed. Installing asset..."));
					break;
				}
			}
		}
		updateStatus(QStringLiteral("Loaded %1 catalog item(s) (%2 total).")
			.arg(QString::number(assetsList_ ? assetsList_->count() : allAssets_.size()))
			.arg(QString::number(total)));
		loadCollabDataForSelection();
	});
	connect(client_, &CloudLibraryClient::checkoutReady, this,
		[this](const QString &publicId, const QString &checkoutUrl, bool checkoutRequired, const QString &secureUrl) {
			if (!checkoutRequired) {
				QJsonObject installItem = selectedCatalogItem();
				QJsonObject asset = installItem.contains(QStringLiteral("asset"))
					? installItem.value(QStringLiteral("asset")).toObject()
					: installItem;
				if (!publicId.isEmpty() && installItem.value(QStringLiteral("listing")).toObject().value(QStringLiteral("public_id")).toString().isEmpty()) {
					QJsonObject listing = installItem.value(QStringLiteral("listing")).toObject();
					listing.insert(QStringLiteral("public_id"), publicId);
					installItem.insert(QStringLiteral("listing"), listing);
				}
				if (!secureUrl.isEmpty()) {
					asset.insert(QStringLiteral("secure_url"), secureUrl);
					if (installItem.contains(QStringLiteral("asset"))) {
						installItem.insert(QStringLiteral("asset"), asset);
					} else {
						installItem = asset;
					}
				}
				emit installRequested(installItem);
				updateStatus(QStringLiteral("Installing asset..."));
				refreshAssets();
				return;
			}

			if (checkoutUrl.isEmpty()) {
				updateStatus(QStringLiteral("Checkout URL missing from server response."));
				return;
			}
			QDesktopServices::openUrl(QUrl(checkoutUrl));
			pendingCheckoutPublicId_ = publicId;
			entitlementPollRemaining_ = 15;
			entitlementPollTimer_->start();
			updateStatus(QStringLiteral("Checkout opened. Waiting for entitlement confirmation..."));
			refreshAssets();
		});
	connect(client_, &CloudLibraryClient::assetUploaded, this, [this](const QJsonObject &) {
		refreshAssets();
	});
	connect(client_, &CloudLibraryClient::operationFailed, this, [this](const QString &message) {
		catalogLoading_ = false;
		loadingMore_ = false;
		commentsLoading_ = false;
		versionsLoading_ = false;
		membersLoading_ = false;
		updateLoadingPulseState();
		updateCollabTabTitles();
		if (refreshButton_) {
			refreshButton_->setText(QStringLiteral("Refresh"));
			refreshButton_->setEnabled(true);
		}
		if (loadMoreButton_) {
			const bool hasMore = allAssets_.size() < catalogTotal_;
			loadMoreButton_->setEnabled(hasMore);
			loadMoreButton_->setText(hasMore
				? QStringLiteral("More (%1 left)").arg(QString::number(catalogTotal_ - allAssets_.size()))
				: QStringLiteral("All loaded"));
		}
		commentPostInFlight_ = false;
		versionAddInFlight_ = false;
		memberSaveInFlight_ = false;
		reportSubmitInFlight_ = false;
		if (catalogRefreshTimer_) {
			catalogRefreshTimer_->stop();
		}
		updateCollabControls();
		updateStatus(message);
	});
	connect(client_, &CloudLibraryClient::statusMessage, this, [this](const QString &message) {
		updateStatus(message);
	});
	connect(client_, &CloudLibraryClient::commentsListed, this, [this](const QString &publicId, const QJsonArray &comments) {
		if (publicId != selectedPublicId()) {
			return;
		}
		commentsLoading_ = false;
		commentsCount_ = comments.size();
		updateLoadingPulseState();
		if (!commentsList_) {
			updateCollabTabTitles();
			return;
		}
		commentsList_->clear();
		for (const QJsonValue &value : comments) {
			if (!value.isObject()) {
				continue;
			}
			const QJsonObject c = value.toObject();
			const QString author = jsonStringFallback(c, QStringLiteral("author_email"), QStringLiteral("author"));
			const QString text = jsonStringFallback(c, QStringLiteral("comment"), QStringLiteral("text"));
			const QString createdAt = jsonStringFallback(c, QStringLiteral("created_at"));
			const QString label = QStringLiteral("%1  •  %2\n%3")
				.arg(author.isEmpty() ? QStringLiteral("Anonymous") : author,
					 createdAt.isEmpty() ? QStringLiteral("now") : createdAt,
					 text);
			commentsList_->addItem(label);
		}
		if (commentsList_->count() == 0) {
			commentsList_->addItem(QStringLiteral("No comments yet \u2014 be the first to leave feedback."));
		}
		updateCollabTabTitles();
	});
	connect(client_, &CloudLibraryClient::versionsListed, this, [this](const QString &publicId, const QJsonArray &versions) {
		if (publicId != selectedPublicId()) {
			return;
		}
		versionsLoading_ = false;
		versionsCount_ = versions.size();
		updateLoadingPulseState();
		if (!versionsList_) {
			updateCollabTabTitles();
			return;
		}
		versionsList_->clear();
		for (const QJsonValue &value : versions) {
			if (!value.isObject()) {
				continue;
			}
			const QJsonObject v = value.toObject();
			const QString label = jsonStringFallback(v, QStringLiteral("version_label"), QStringLiteral("version"));
			const QString changelog = jsonStringFallback(v, QStringLiteral("changelog"));
			const QString by = jsonStringFallback(v, QStringLiteral("created_by"));
			const QString createdAt = jsonStringFallback(v, QStringLiteral("created_at"));
			versionsList_->addItem(QStringLiteral("%1  •  %2  •  %3\n%4")
				.arg(label.isEmpty() ? QStringLiteral("(version)") : label,
					 by.isEmpty() ? QStringLiteral("unknown") : by,
					 createdAt.isEmpty() ? QStringLiteral("now") : createdAt,
					 changelog));
		}
		if (versionsList_->count() == 0) {
			versionsList_->addItem(QStringLiteral("No timeline entries yet \u2014 add the first version note."));
		}
		updateCollabTabTitles();
	});
	connect(client_, &CloudLibraryClient::membersListed, this, [this](const QString &libraryId, const QJsonArray &members) {
		if (libraryId != this->libraryId()) {
			return;
		}
		membersLoading_ = false;
		membersCount_ = members.size();
		updateLoadingPulseState();
		if (!membersList_) {
			updateCollabTabTitles();
			return;
		}
		membersList_->clear();
		for (const QJsonValue &value : members) {
			if (!value.isObject()) {
				continue;
			}
			const QJsonObject m = value.toObject();
			const QString email = jsonStringFallback(m, QStringLiteral("user_email"), QStringLiteral("email"));
			const QString role = jsonStringFallback(m, QStringLiteral("role"));
			const QString by = jsonStringFallback(m, QStringLiteral("added_by"));
			membersList_->addItem(QStringLiteral("%1  •  %2  •  by %3")
				.arg(email, role.isEmpty() ? QStringLiteral("viewer") : role, by.isEmpty() ? QStringLiteral("system") : by));
		}
		if (membersList_->count() == 0) {
			membersList_->addItem(QStringLiteral("No shared members yet \u2014 invite teammates by email below."));
		}
		updateCollabTabTitles();
	});
	connect(client_, &CloudLibraryClient::commentPosted, this, [this](const QJsonObject &) {
		commentPostInFlight_ = false;
		updateCollabControls();
		if (commentTextEdit_) {
			commentTextEdit_->clear();
		}
	});
	connect(client_, &CloudLibraryClient::versionAdded, this, [this](const QJsonObject &) {
		versionAddInFlight_ = false;
		updateCollabControls();
		if (versionLabelEdit_) {
			versionLabelEdit_->clear();
		}
		if (versionChangelogEdit_) {
			versionChangelogEdit_->clear();
		}
	});
	connect(client_, &CloudLibraryClient::memberUpserted, this, [this](const QJsonObject &) {
		memberSaveInFlight_ = false;
		updateCollabControls();
		if (memberEmailEdit_) {
			memberEmailEdit_->clear();
		}
	});
	connect(client_, &CloudLibraryClient::assetReported, this, [this](const QJsonObject &) {
		reportSubmitInFlight_ = false;
		updateCollabControls();
		if (reportReasonEdit_) {
			reportReasonEdit_->clear();
		}
		if (reportDetailsEdit_) {
			reportDetailsEdit_->clear();
		}
	});
}

void AssetLibraryPanel::setDefaultLibraryId(const QString &libraryId) {
	libraryIdEdit_->setText(libraryId.trimmed());
}

void AssetLibraryPanel::setDefaultCreatorId(const QString &creatorId) {
	creatorIdEdit_->setText(creatorId.trimmed());
}

QString AssetLibraryPanel::libraryId() const {
	return libraryIdEdit_ ? libraryIdEdit_->text().trimmed() : QString();
}

QString AssetLibraryPanel::creatorId() const {
	return creatorIdEdit_ ? creatorIdEdit_->text().trimmed() : QString();
}

void AssetLibraryPanel::refreshAssets() {
	requestCatalogPage(true);
}

void AssetLibraryPanel::requestCatalogPage(bool reset) {
	if (!client_) {
		if (refreshButton_) {
			refreshButton_->setText(QStringLiteral("Refresh"));
			refreshButton_->setEnabled(true);
		}
		updateStatus(QStringLiteral("Cloud client not configured."));
		return;
	}
	if (reset) {
		catalogOffset_ = 0;
		showCatalogLoadingState();
		updateStatus(libraryId().isEmpty()
			? QStringLiteral("Refreshing catalog from all libraries...")
			: QStringLiteral("Refreshing catalog..."));
		loadingMore_ = false;
	} else {
		catalogOffset_ = allAssets_.size();
		loadingMore_ = true;
		if (loadMoreButton_) {
			loadMoreButton_->setEnabled(false);
			loadMoreButton_->setText(QStringLiteral("Loading..."));
		}
		updateStatus(QStringLiteral("Loading more marketplace assets..."));
	}
	client_->searchCatalog(
		libraryId(),
		searchEdit_ ? searchEdit_->text() : QString(),
		currentAccessFilter(),
		consumerEmailEdit_ ? consumerEmailEdit_->text().trimmed() : QString(),
		currentAssetTypeFilter(),
		currentSortKey(),
		catalogPageSize_,
		catalogOffset_);
}

void AssetLibraryPanel::scheduleRefresh(int delayMs) {
	if (!catalogRefreshTimer_) {
		refreshAssets();
		return;
	}
	catalogRefreshTimer_->start(qMax(60, delayMs));
}

void AssetLibraryPanel::showCatalogLoadingState() {
	if (!assetsList_) {
		return;
	}
	if (refreshButton_) {
		refreshButton_->setText(QStringLiteral("Refreshing..."));
		refreshButton_->setEnabled(false);
	}
	catalogLoadingPulseStep_ = 0;
	catalogLoading_ = true;
	updateLoadingPulseState();
	assetsList_->clear();
	for (int i = 0; i < 9; ++i) {
		auto *row = new QListWidgetItem(QString(), assetsList_);
		row->setFlags(Qt::NoItemFlags);
	}
	if (catalogCountLabel_) {
		catalogCountLabel_->setText(QStringLiteral("Catalog: loading..."));
	}
	if (primaryActionButton_) {
		primaryActionButton_->setEnabled(false);
	}
}

void AssetLibraryPanel::updateCatalogLoadingPulse() {
	const int dots = (catalogLoadingPulseStep_ % 3) + 1;
	const QString suffix = QStringLiteral(".").repeated(dots);
	if (catalogLoading_ && assetsList_ && assetsList_->count() > 0) {
		for (int i = 0; i < assetsList_->count(); ++i) {
			QListWidgetItem *row = assetsList_->item(i);
			if (!row) {
				continue;
			}
			if (!(row->flags() & Qt::ItemIsEnabled)) {
				row->setText(QStringLiteral("Loading marketplace assets%1").arg(suffix));
			}
		}
	}
	updateCollabTabTitles();
	++catalogLoadingPulseStep_;
}

void AssetLibraryPanel::updateLoadingPulseState() {
	const bool needsPulse = catalogLoading_ || commentsLoading_ || versionsLoading_ || membersLoading_;
	if (!catalogLoadingPulseTimer_) {
		return;
	}
	if (needsPulse && !catalogLoadingPulseTimer_->isActive()) {
		catalogLoadingPulseTimer_->start();
	} else if (!needsPulse && catalogLoadingPulseTimer_->isActive()) {
		catalogLoadingPulseTimer_->stop();
	}
}

void AssetLibraryPanel::updateCollabTabTitles() {
	if (!detailsTabs_) {
		return;
	}
	const QString dots = QStringLiteral(".").repeated((catalogLoadingPulseStep_ % 3) + 1);
	if (commentsLoading_) {
		detailsTabs_->setTabText(0, QStringLiteral("Comments (%1)").arg(dots));
	} else {
		detailsTabs_->setTabText(0, commentsCount_ > 0
			? QStringLiteral("Comments (%1)").arg(QString::number(commentsCount_))
			: QStringLiteral("Comments"));
	}
	if (versionsLoading_) {
		detailsTabs_->setTabText(1, QStringLiteral("Timeline (%1)").arg(dots));
	} else {
		detailsTabs_->setTabText(1, versionsCount_ > 0
			? QStringLiteral("Timeline (%1)").arg(QString::number(versionsCount_))
			: QStringLiteral("Timeline"));
	}
	if (membersLoading_) {
		detailsTabs_->setTabText(2, QStringLiteral("Members (%1)").arg(dots));
	} else {
		detailsTabs_->setTabText(2, membersCount_ > 0
			? QStringLiteral("Members (%1)").arg(QString::number(membersCount_))
			: QStringLiteral("Members"));
	}
}

void AssetLibraryPanel::appendAssetItem(const QJsonObject &asset) {
	const QJsonObject listing = asset.contains(QStringLiteral("listing"))
		? asset.value(QStringLiteral("listing")).toObject()
		: QJsonObject();
	const QJsonObject assetPayload = asset.contains(QStringLiteral("asset"))
		? asset.value(QStringLiteral("asset")).toObject()
		: asset;
	const QString name = listing.value(QStringLiteral("title")).toString().trimmed().isEmpty()
		? assetPayload.value(QStringLiteral("original_filename")).toString()
		: listing.value(QStringLiteral("title")).toString();
	const QString publicId = listing.value(QStringLiteral("public_id")).toString().isEmpty()
		? assetPayload.value(QStringLiteral("public_id")).toString()
		: listing.value(QStringLiteral("public_id")).toString();
	const QString format = assetPayload.value(QStringLiteral("format")).toString();
	const int bytes = assetPayload.value(QStringLiteral("bytes")).toInt();
	const bool isPaid = listing.value(QStringLiteral("is_paid")).toBool(false);
	const int priceCents = listing.value(QStringLiteral("price_cents")).toInt(0);
	const QString currency = listing.value(QStringLiteral("currency")).toString(QStringLiteral("usd")).toUpper();
	const double ratingAvg = listing.value(QStringLiteral("rating_avg")).toDouble(0.0);
	const int downloadCount = listing.value(QStringLiteral("download_count")).toInt(0);
	const bool verifiedCreator = listing.value(QStringLiteral("creator_verified")).toBool(false);
	const bool entitled = asset.value(QStringLiteral("is_entitled")).toBool(!isPaid);
	const QString primary = name.isEmpty() ? publicId : name;
	const QString priceLabel = isPaid
		? QStringLiteral("%1 %2.%3")
			.arg(currency,
				 QString::number(priceCents / 100),
				 QStringLiteral("%1").arg(priceCents % 100, 2, 10, QLatin1Char('0')))
		: QStringLiteral("Free");
	const QString actionLabel = entitled ? QStringLiteral("Install") : QStringLiteral("Buy");
	const QString creatorBadge = verifiedCreator
		? QStringLiteral("Verified")
		: QStringLiteral("Creator");
	const QString statsLabel = QStringLiteral("%1 stars  |  %2 downloads")
		.arg(QString::number(ratingAvg, 'f', 1))
		.arg(QString::number(downloadCount));
	const QString summary = QStringLiteral("%1  •  %2  •  %3  •  %4  •  %5  •  %6  •  %7 bytes")
		.arg(primary,
			 format.isEmpty() ? QStringLiteral("asset") : format,
			 priceLabel,
			 actionLabel,
			 creatorBadge,
			 statsLabel,
			 QString::number(bytes));

	auto *item = new QListWidgetItem(summary, assetsList_);
	item->setData(Qt::UserRole, asset);
	item->setToolTip(assetPayload.value(QStringLiteral("secure_url")).toString());
	applyThumbnailIfReady(item, publicId);
	ensureThumbnailFetch(asset);
}

void AssetLibraryPanel::rebuildFilteredList() {
	if (!assetsList_) return;
	assetsList_->clear();
	for (const QJsonObject &asset : allAssets_) {
		const QJsonObject assetPayload = asset.contains(QStringLiteral("asset"))
			? asset.value(QStringLiteral("asset")).toObject()
			: asset;
		if (!isAssetAllowedInCurrentMode(assetPayload)) {
			continue;
		}
		appendAssetItem(asset);
	}
	updatePrimaryActionButton();
}

bool AssetLibraryPanel::isAssetAllowedInCurrentMode(const QJsonObject &asset) const {
	const QString format = asset.value(QStringLiteral("format")).toString().trimmed().toLower();
	QString extension = format;

	if (extension.isEmpty()) {
		const QString filename = asset.value(QStringLiteral("original_filename")).toString();
		extension = QFileInfo(filename).suffix().toLower();
	}
	if (extension.isEmpty()) {
		const QString publicId = asset.value(QStringLiteral("public_id")).toString();
		extension = QFileInfo(publicId).suffix().toLower();
	}

	static const QSet<QString> k2dExt = {
		QStringLiteral("svg"), QStringLiteral("png"), QStringLiteral("jpg"),
		QStringLiteral("jpeg"), QStringLiteral("webp"), QStringLiteral("bmp"),
		QStringLiteral("gif"), QStringLiteral("tif"), QStringLiteral("tiff"),
		QStringLiteral("axisglam"), QStringLiteral("laserapp")
	};
	static const QSet<QString> k3dExt = {
		QStringLiteral("stl"), QStringLiteral("obj"), QStringLiteral("3mf"),
		QStringLiteral("ply"), QStringLiteral("glb"), QStringLiteral("gltf"),
		QStringLiteral("fbx"), QStringLiteral("step"), QStringLiteral("stp"),
		QStringLiteral("iges"), QStringLiteral("igs"), QStringLiteral("dae"),
		QStringLiteral("axisglam"), QStringLiteral("laserapp")
	};

	if (extension.isEmpty()) {
		return true;
	}

	if (designMode_ == DesignMode::Mode3D) {
		return k3dExt.contains(extension);
	}
	return k2dExt.contains(extension);
}

bool AssetLibraryPanel::isPathAllowedInCurrentMode(const QString &filePath) const {
	const QString extension = QFileInfo(filePath).suffix().toLower();
	QJsonObject probe;
	probe.insert(QStringLiteral("format"), extension);
	probe.insert(QStringLiteral("original_filename"), QFileInfo(filePath).fileName());
	return isAssetAllowedInCurrentMode(probe);
}

QString AssetLibraryPanel::uploadDialogFilter() const {
	if (designMode_ == DesignMode::Mode3D) {
		return QStringLiteral("3D Assets (*.stl *.obj *.3mf *.ply *.glb *.gltf *.fbx *.step *.stp *.iges *.igs *.dae);;All Files (*.*)");
	}
	return QStringLiteral("2D Assets (*.svg *.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff);;All Files (*.*)");
}

QString AssetLibraryPanel::currentModeLabel() const {
	return designMode_ == DesignMode::Mode3D
		? QStringLiteral("3D Design")
		: QStringLiteral("2D Design");
}

QString AssetLibraryPanel::currentAssetTypeFilter() const {
	return designMode_ == DesignMode::Mode3D ? QStringLiteral("3d") : QStringLiteral("2d");
}

QString AssetLibraryPanel::currentAccessFilter() const {
	if (!accessFilterCombo_) {
		return QStringLiteral("all");
	}
	return accessFilterCombo_->currentData().toString().trimmed().toLower();
}

QString AssetLibraryPanel::currentSortKey() const {
	if (!sortCombo_) {
		return QStringLiteral("newest");
	}
	return sortCombo_->currentData().toString().trimmed().toLower();
}

QJsonObject AssetLibraryPanel::selectedCatalogItem() const {
	if (!assetsList_) {
		return QJsonObject();
	}
	QListWidgetItem *item = assetsList_->currentItem();
	if (!item) {
		return QJsonObject();
	}
	return item->data(Qt::UserRole).toJsonObject();
}

QString AssetLibraryPanel::selectedPublicId() const {
	const QJsonObject item = selectedCatalogItem();
	if (item.isEmpty()) {
		return QString();
	}
	const QJsonObject listing = item.value(QStringLiteral("listing")).toObject();
	QString publicId = listing.value(QStringLiteral("public_id")).toString().trimmed();
	if (!publicId.isEmpty()) {
		return publicId;
	}
	const QJsonObject asset = item.contains(QStringLiteral("asset"))
		? item.value(QStringLiteral("asset")).toObject()
		: item;
	return asset.value(QStringLiteral("public_id")).toString().trimmed();
}

void AssetLibraryPanel::updatePrimaryActionButton() {
	if (!primaryActionButton_) {
		return;
	}
	const QJsonObject item = selectedCatalogItem();
	if (item.isEmpty()) {
		primaryActionButton_->setEnabled(false);
		primaryActionButton_->setText(QStringLiteral("Install"));
		return;
	}

	const QJsonObject listing = item.value(QStringLiteral("listing")).toObject();
	const QJsonObject asset = item.contains(QStringLiteral("asset"))
		? item.value(QStringLiteral("asset")).toObject()
		: item;
	const bool isPaid = listing.value(QStringLiteral("is_paid")).toBool(false);
	const bool entitled = item.value(QStringLiteral("is_entitled")).toBool(!isPaid);
	primaryActionButton_->setEnabled(client_ != nullptr);
	if (asset.value(QStringLiteral("secure_url")).toString().trimmed().isEmpty() && entitled) {
		primaryActionButton_->setEnabled(false);
	}
	primaryActionButton_->setText(entitled ? QStringLiteral("Install") : QStringLiteral("Buy"));
	if (!entitled && (consumerEmailEdit_ == nullptr || consumerEmailEdit_->text().trimmed().isEmpty())) {
		primaryActionButton_->setToolTip(QStringLiteral("Enter your email, then click Buy."));
	} else {
		primaryActionButton_->setToolTip(QStringLiteral("One-click %1 for selected asset.").arg(entitled ? QStringLiteral("Install") : QStringLiteral("Buy")));
	}
}

void AssetLibraryPanel::updateCollabControls() {
	const bool hasClient = client_ != nullptr;
	const bool hasSelection = !selectedPublicId().isEmpty();
	const bool hasLibrary = !libraryId().isEmpty();
	if (commentPostButton_) {
		commentPostButton_->setEnabled(hasClient && hasSelection && !commentPostInFlight_);
	}
	if (versionAddButton_) {
		versionAddButton_->setEnabled(hasClient && hasSelection && !versionAddInFlight_);
	}
	if (memberSaveButton_) {
		memberSaveButton_->setEnabled(hasClient && hasLibrary && !memberSaveInFlight_);
	}
	if (reportSubmitButton_) {
		reportSubmitButton_->setEnabled(hasClient && hasSelection && !reportSubmitInFlight_);
	}
}

void AssetLibraryPanel::loadCollabDataForSelection(bool force) {
	updateCollabControls();
	if (!client_) {
		return;
	}
	const QString pid = selectedPublicId();
	if (pid.isEmpty()) {
		activeCommentsPublicId_.clear();
		activeVersionsPublicId_.clear();
		commentsLoading_ = false;
		versionsLoading_ = false;
		commentsCount_ = 0;
		versionsCount_ = 0;
		updateLoadingPulseState();
		updateCollabTabTitles();
		if (commentsList_) {
			commentsList_->clear();
			commentsList_->addItem(QStringLiteral("Select an asset to view discussion."));
		}
		if (versionsList_) {
			versionsList_->clear();
			versionsList_->addItem(QStringLiteral("Select an asset to view version timeline."));
		}
	} else {
		if (force || activeCommentsPublicId_ != pid) {
			if (commentsList_) {
				commentsList_->clear();
				commentsList_->addItem(QStringLiteral("Loading comments..."));
			}
			commentsLoading_ = true;
			activeCommentsPublicId_ = pid;
			updateLoadingPulseState();
			updateCollabTabTitles();
			client_->listComments(pid);
		}
		if (force || activeVersionsPublicId_ != pid) {
			if (versionsList_) {
				versionsList_->clear();
				versionsList_->addItem(QStringLiteral("Loading timeline..."));
			}
			versionsLoading_ = true;
			activeVersionsPublicId_ = pid;
			updateLoadingPulseState();
			updateCollabTabTitles();
			client_->listVersions(pid);
		}
	}

	const QString lib = libraryId();
	if (!lib.isEmpty() && (force || lib != activeMembersLibraryId_)) {
		if (membersList_) {
			membersList_->clear();
			membersList_->addItem(QStringLiteral("Loading members..."));
		}
		membersLoading_ = true;
		activeMembersLibraryId_ = lib;
		updateLoadingPulseState();
		updateCollabTabTitles();
		client_->listMembers(lib);
	} else {
		membersLoading_ = false;
		membersCount_ = 0;
		updateLoadingPulseState();
		updateCollabTabTitles();
		if (membersList_ && membersList_->count() == 0) {
			membersList_->addItem(QStringLiteral("Enter a library ID to manage shared members."));
		}
	}
}

void AssetLibraryPanel::submitComment() {
	if (!client_) {
		updateStatus(QStringLiteral("Cloud client not configured."));
		return;
	}
	const QString pid = selectedPublicId();
	if (pid.isEmpty()) {
		updateStatus(QStringLiteral("Select an asset before posting a comment."));
		return;
	}
	const QString author = commentAuthorEdit_ ? commentAuthorEdit_->text().trimmed() : QString();
	const QString text = commentTextEdit_ ? commentTextEdit_->text().trimmed() : QString();
	if (author.isEmpty() || text.isEmpty()) {
		updateStatus(QStringLiteral("Author email and comment text are required."));
		return;
	}
	if (commentsList_) {
		commentsList_->insertItem(0, QStringLiteral("%1  •  sending...\n%2").arg(author, text));
	}
	commentPostInFlight_ = true;
	updateCollabControls();
	updateStatus(QStringLiteral("Posting comment..."));
	client_->postComment(pid, author, text);
}

void AssetLibraryPanel::submitVersion() {
	if (!client_) {
		updateStatus(QStringLiteral("Cloud client not configured."));
		return;
	}
	const QString pid = selectedPublicId();
	if (pid.isEmpty()) {
		updateStatus(QStringLiteral("Select an asset before adding a version."));
		return;
	}
	const QString label = versionLabelEdit_ ? versionLabelEdit_->text().trimmed() : QString();
	const QString changelog = versionChangelogEdit_ ? versionChangelogEdit_->text().trimmed() : QString();
	const QString createdBy = versionCreatedByEdit_ ? versionCreatedByEdit_->text().trimmed() : QString();
	if (label.isEmpty()) {
		updateStatus(QStringLiteral("Version label is required."));
		return;
	}
	if (versionsList_) {
		versionsList_->insertItem(0, QStringLiteral("%1  •  pending...\n%2")
			.arg(label, changelog.isEmpty() ? QStringLiteral("Submitting version update") : changelog));
	}
	versionAddInFlight_ = true;
	updateCollabControls();
	updateStatus(QStringLiteral("Adding version entry..."));
	client_->addVersion(pid, label, changelog, createdBy);
}

void AssetLibraryPanel::submitMember() {
	if (!client_) {
		updateStatus(QStringLiteral("Cloud client not configured."));
		return;
	}
	const QString lib = libraryId();
	if (lib.isEmpty()) {
		updateStatus(QStringLiteral("Library ID is required to manage members."));
		return;
	}
	const QString email = memberEmailEdit_ ? memberEmailEdit_->text().trimmed() : QString();
	const QString role = memberRoleCombo_ ? memberRoleCombo_->currentData().toString().trimmed() : QStringLiteral("viewer");
	const QString addedBy = memberAddedByEdit_ ? memberAddedByEdit_->text().trimmed() : QString();
	if (email.isEmpty()) {
		updateStatus(QStringLiteral("Member email is required."));
		return;
	}
	if (membersList_) {
		membersList_->insertItem(0, QStringLiteral("%1  •  %2  •  pending...")
			.arg(email, role.isEmpty() ? QStringLiteral("viewer") : role));
	}
	memberSaveInFlight_ = true;
	updateCollabControls();
	updateStatus(QStringLiteral("Saving member access..."));
	client_->upsertMember(lib, email, role, addedBy);
}

void AssetLibraryPanel::submitReport() {
	if (!client_) {
		updateStatus(QStringLiteral("Cloud client not configured."));
		return;
	}
	const QString pid = selectedPublicId();
	if (pid.isEmpty()) {
		updateStatus(QStringLiteral("Select an asset before reporting."));
		return;
	}
	const QString reporter = reportEmailEdit_ ? reportEmailEdit_->text().trimmed() : QString();
	const QString reason = reportReasonEdit_ ? reportReasonEdit_->text().trimmed() : QString();
	const QString details = reportDetailsEdit_ ? reportDetailsEdit_->text().trimmed() : QString();
	if (reporter.isEmpty() || reason.isEmpty()) {
		updateStatus(QStringLiteral("Reporter email and reason are required."));
		return;
	}
	reportSubmitInFlight_ = true;
	updateCollabControls();
	updateStatus(QStringLiteral("Submitting report..."));
	client_->reportAsset(pid, reporter, reason, details);
}

void AssetLibraryPanel::handlePrimaryAction() {
	if (!client_) {
		updateStatus(QStringLiteral("Cloud client not configured."));
		return;
	}
	const QJsonObject item = selectedCatalogItem();
	if (item.isEmpty()) {
		updateStatus(QStringLiteral("Select an asset first."));
		return;
	}

	const QJsonObject listing = item.value(QStringLiteral("listing")).toObject();
	const QJsonObject asset = item.contains(QStringLiteral("asset"))
		? item.value(QStringLiteral("asset")).toObject()
		: item;
	const bool isPaid = listing.value(QStringLiteral("is_paid")).toBool(false);
	const bool entitled = item.value(QStringLiteral("is_entitled")).toBool(!isPaid);

	if (entitled) {
		emit installRequested(item);
		updateStatus(QStringLiteral("Installing asset..."));
		return;
	}

	const QString email = consumerEmailEdit_ ? consumerEmailEdit_->text().trimmed() : QString();
	if (email.isEmpty()) {
		updateStatus(QStringLiteral("Enter your email before buying paid assets."));
		return;
	}

	QString publicId = listing.value(QStringLiteral("public_id")).toString();
	if (publicId.isEmpty()) {
		publicId = asset.value(QStringLiteral("public_id")).toString();
	}
	if (publicId.isEmpty()) {
		updateStatus(QStringLiteral("Selected item is missing public ID."));
		return;
	}
	updateStatus(QStringLiteral("Opening checkout..."));
	client_->createCatalogCheckout(publicId, email);
}

void AssetLibraryPanel::updateStatus(const QString &message) {
	if (statusLabel_) {
		statusLabel_->setText(message);
	}
}

void AssetLibraryPanel::refreshEntitlementPolling() {
	if (pendingCheckoutPublicId_.isEmpty()) {
		entitlementPollTimer_->stop();
		return;
	}
	if (entitlementPollRemaining_ <= 0) {
		entitlementPollTimer_->stop();
		pendingCheckoutPublicId_.clear();
		updateStatus(QStringLiteral("Checkout polling timed out. You can click Refresh anytime."));
		return;
	}
	--entitlementPollRemaining_;
	refreshAssets();
}

void AssetLibraryPanel::applyThumbnailIfReady(QListWidgetItem *item, const QString &publicId) {
	if (!item) return;
	if (thumbnailCache_.contains(publicId)) {
		item->setIcon(QIcon(thumbnailCache_.value(publicId)));
		return;
	}
	item->setIcon(QIcon(makePlaceholderThumb()));
}

QString AssetLibraryPanel::thumbnailUrlForItem(const QJsonObject &item) const {
	const QJsonObject listing = item.value(QStringLiteral("listing")).toObject();
	const QString explicitThumb = listing.value(QStringLiteral("thumbnail_url")).toString().trimmed();
	if (!explicitThumb.isEmpty()) {
		return explicitThumb;
	}
	const QJsonObject asset = item.contains(QStringLiteral("asset"))
		? item.value(QStringLiteral("asset")).toObject()
		: item;
	return asset.value(QStringLiteral("secure_url")).toString().trimmed();
}

void AssetLibraryPanel::ensureThumbnailFetch(const QJsonObject &item) {
	const QJsonObject listing = item.value(QStringLiteral("listing")).toObject();
	const QString publicId = listing.value(QStringLiteral("public_id")).toString().trimmed().isEmpty()
		? item.value(QStringLiteral("public_id")).toString().trimmed()
		: listing.value(QStringLiteral("public_id")).toString().trimmed();
	if (publicId.isEmpty() || thumbnailCache_.contains(publicId)) {
		return;
	}

	const QString thumbUrl = thumbnailUrlForItem(item);
	if (thumbUrl.isEmpty()) {
		return;
	}
	if (thumbnailInFlight_.value(publicId, false)) {
		return;
	}
	thumbnailInFlight_.insert(publicId, true);

	QNetworkRequest req{QUrl(thumbUrl)};
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	QNetworkReply *reply = thumbnailManager_->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply, publicId]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		thumbnailInFlight_.remove(publicId);
		if (reply->error() != QNetworkReply::NoError) {
			return;
		}
		QPixmap px;
		if (!px.loadFromData(reply->readAll())) {
			return;
		}
		if (px.isNull()) {
			return;
		}
		thumbnailCache_.insert(publicId, px.scaled(kCardInnerW, kThumbH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
		rebuildFilteredList();
	});
}

} // namespace laserapp
