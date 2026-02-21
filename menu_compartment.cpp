#include "menu_compartment.h"
#include "icons_helpers.h"
#include <QAction>
#include <QMenu>
#include <QFrame>
#include <QStyle>

static const char *kBtnStyle =
	"QToolButton {"
	"  background: transparent;"
	"  border: none;"
	"  border-radius: 6px;"
	"  padding: 2px;"
	"}"
	"QToolButton:hover {"
	"  background: rgba(64, 180, 255, 0.08);"
	"}"
	"QToolButton:checked {"
	"  background: rgba(64, 180, 255, 0.15);"
	"  border: 1px solid rgba(64, 180, 255, 0.5);"
	"}"
	"QToolButton:pressed {"
	"  background: rgba(64, 180, 255, 0.22);"
	"}"
	"QToolButton::menu-indicator {"
	"  width: 5px; height: 5px;"
	"  subcontrol-position: bottom right;"
	"  subcontrol-origin: padding;"
	"}";

static const char *kSectionLabelStyle =
	"QLabel {"
	"  color: rgba(64, 180, 255, 0.7);"
	"  font-size: 8px;"
	"  font-weight: 700;"
	"  letter-spacing: 1.5px;"
	"  background: transparent;"
	"  border: none;"
	"  padding: 2px 4px 0px 4px;"
	"}";

// ─────────────────────────────────────────────────────────────

MenuCompartment::MenuCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("MENU"), QColor(64, 180, 255), 430, 600);
	createContent();
}

void MenuCompartment::createContent()
{
	scrollArea_ = new QScrollArea(getContentWidget());
	scrollArea_->setWidgetResizable(true);
	scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scrollArea_->setStyleSheet(
		"QScrollArea { background: transparent; border: none; }"
		"QScrollBar:vertical { width: 4px; background: transparent; }"
		"QScrollBar::handle:vertical { background: rgba(64,180,255,0.3); border-radius: 2px; }"
		"QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"
		"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }");

	scrollContent_ = new QWidget(scrollArea_);
	scrollContent_->setAttribute(Qt::WA_StyledBackground, true);
	scrollContent_->setStyleSheet(QStringLiteral("background: transparent;"));
	sectionsLayout_ = new QVBoxLayout(scrollContent_);
	sectionsLayout_->setContentsMargins(4, 2, 4, 4);
	sectionsLayout_->setSpacing(2);

	scrollArea_->setWidget(scrollContent_);
	contentLayout()->addWidget(scrollArea_);
}

// ─── Section / button helpers ───────────────────────────────

QGridLayout* MenuCompartment::createSection(const QString &title)
{
	auto *label = new QLabel(title, scrollContent_);
	label->setStyleSheet(kSectionLabelStyle);
	sectionsLayout_->addWidget(label);

	auto *grid = new QGridLayout();
	grid->setContentsMargins(2, 0, 2, 2);
	grid->setSpacing(2);
	sectionsLayout_->addLayout(grid);

	return grid;
}

void MenuCompartment::advance(int &row, int &col) const
{
	col++;
	if (col >= kMaxCols) { col = 0; row++; }
}

QToolButton* MenuCompartment::addActionButton(QGridLayout *grid, int &row, int &col, QAction *action)
{
	if (!action) return nullptr;
	auto *btn = new QToolButton(scrollContent_);
	btn->setDefaultAction(action);
	btn->setIconSize(QSize(18, 18));
	btn->setFixedSize(kBtnSize, kBtnSize);
	btn->setAutoRaise(true);
	btn->setCursor(Qt::PointingHandCursor);
	btn->setStyleSheet(kBtnStyle);
	grid->addWidget(btn, row, col);
	advance(row, col);
	return btn;
}

QToolButton* MenuCompartment::addPopupButton(QGridLayout *grid, int &row, int &col,
											  const QString &tooltip, const QIcon &icon,
											  const QList<QAction*> &actions)
{
	auto *btn = new QToolButton(scrollContent_);
	btn->setIcon(icon);
	btn->setToolTip(tooltip);
	btn->setIconSize(QSize(18, 18));
	btn->setFixedSize(kBtnSize, kBtnSize);
	btn->setAutoRaise(true);
	btn->setPopupMode(QToolButton::InstantPopup);
	btn->setCursor(Qt::PointingHandCursor);
	btn->setStyleSheet(kBtnStyle);

	auto *menu = new QMenu(btn);
	for (auto *act : actions) {
		if (act) menu->addAction(act);
	}
	btn->setMenu(menu);

	grid->addWidget(btn, row, col);
	advance(row, col);
	return btn;
}

QToolButton* MenuCompartment::addMenuButton(QGridLayout *grid, int &row, int &col,
											 const QString &tooltip, const QIcon &icon,
											 QMenu *menu)
{
	if (!menu) return nullptr;
	auto *btn = new QToolButton(scrollContent_);
	btn->setIcon(icon);
	btn->setToolTip(tooltip);
	btn->setIconSize(QSize(18, 18));
	btn->setFixedSize(kBtnSize, kBtnSize);
	btn->setAutoRaise(true);
	btn->setPopupMode(QToolButton::InstantPopup);
	btn->setCursor(Qt::PointingHandCursor);
	btn->setStyleSheet(kBtnStyle);
	btn->setMenu(menu);

	grid->addWidget(btn, row, col);
	advance(row, col);
	return btn;
}

void MenuCompartment::addDivider()
{
	auto *line = new QFrame(scrollContent_);
	line->setFixedHeight(1);
	line->setStyleSheet(
		QStringLiteral("background: rgba(64, 180, 255, 0.18); border: none; margin: 3px 6px;"));
	sectionsLayout_->addWidget(line);
}

// ─── Populate sections ──────────────────────────────────────

void MenuCompartment::populateFileSection(
	QAction *newAct, QAction *openAct, QAction *openGcodeAct,
	QMenu *recentMenu,
	QAction *saveAct, QAction *saveAsAct,
	const QList<QAction*> &importActions,
	const QList<QAction*> &exportActions,
	QAction *printAct, QAction *printPreviewAct,
	QAction *exitAct)
{
	auto *grid = createSection(QStringLiteral("FILE"));
	int row = 0, col = 0;

	const QColor a(64, 180, 255), s(255, 255, 255);

	addActionButton(grid, row, col, newAct);
	addActionButton(grid, row, col, openAct);
	addActionButton(grid, row, col, openGcodeAct);
	addMenuButton(grid, row, col, QStringLiteral("Open Recent"),
				  makeOpenFileIcon(a, s), recentMenu);
	addActionButton(grid, row, col, saveAct);
	addActionButton(grid, row, col, saveAsAct);
	addPopupButton(grid, row, col, QStringLiteral("Import"),
				   makeImportIcon(a, s), importActions);
	addPopupButton(grid, row, col, QStringLiteral("Export"),
				   makeExportIcon(a, s), exportActions);
	addActionButton(grid, row, col, printAct);
	addActionButton(grid, row, col, printPreviewAct);
	addActionButton(grid, row, col, exitAct);

	addDivider();
}

void MenuCompartment::populateEditSection(
	QAction *undoAct, QAction *redoAct, QAction *undoHistoryAct,
	QAction *copyAct, QAction *pasteAct, QAction *deleteAct,
	QAction *groupAct, QAction *ungroupAct,
	QAction *preferencesAct)
{
	auto *grid = createSection(QStringLiteral("EDIT"));
	int row = 0, col = 0;

	addActionButton(grid, row, col, undoAct);
	addActionButton(grid, row, col, redoAct);
	addActionButton(grid, row, col, undoHistoryAct);
	addActionButton(grid, row, col, copyAct);
	addActionButton(grid, row, col, pasteAct);
	addActionButton(grid, row, col, deleteAct);
	addActionButton(grid, row, col, groupAct);
	addActionButton(grid, row, col, ungroupAct);
	addActionButton(grid, row, col, preferencesAct);

	addDivider();
}

void MenuCompartment::populateDesignSection(
	const QList<QAction*> &shapeActions,
	const QList<QAction*> &generatorActions,
	const QList<QAction*> &transformActions,
	const QList<QAction*> &alignActions,
	const QList<QAction*> &arrangeActions,
	const QList<QAction*> &pathActions,
	const QList<QAction*> &imageActions,
	const QList<QAction*> &textActions,
	QAction *resizeDocAct)
{
	auto *grid = createSection(QStringLiteral("DESIGN"));
	int row = 0, col = 0;

	const QColor a(64, 180, 255), s(255, 255, 255);

	addPopupButton(grid, row, col, QStringLiteral("Create Shape"),
				   makeNewFileIcon(a, s), shapeActions);
	addPopupButton(grid, row, col, QStringLiteral("Generators"),
				   makePlayIcon(a, s), generatorActions);
	addPopupButton(grid, row, col, QStringLiteral("Transform"),
				   makeFlipIcon(true, a, s), transformActions);
	addPopupButton(grid, row, col, QStringLiteral("Align"),
				   makeAlignIcon(0, a, s), alignActions);
	addPopupButton(grid, row, col, QStringLiteral("Arrange"),
				   makeArrangeIcon(0, a, s), arrangeActions);
	addPopupButton(grid, row, col, QStringLiteral("Path"),
				   makeArrowRightIcon(a, s), pathActions);
	addPopupButton(grid, row, col, QStringLiteral("Image"),
				   makeImageIcon(a, s), imageActions);
	addPopupButton(grid, row, col, QStringLiteral("Text"),
				   makeDetailsIcon(a, s), textActions);
	addActionButton(grid, row, col, resizeDocAct);

	addDivider();
}

void MenuCompartment::populateViewSection(
	QAction *zoomInAct, QAction *zoomOutAct,
	QAction *zoomResetAct, QAction *zoomFitAct,
	QAction *toggle3dAct,
	const QList<QAction*> &gridSnapActions,
	const QList<QAction*> &rulersGuidesActions,
	QAction *kerfPreviewAct, QAction *pathOrderAct,
	QAction *lighterCanvasAct,
	const QList<QAction*> &unitsActions,
	const QList<QAction*> &panelsActions,
	QAction *heightMapAct,
	QAction *resetCompartmentsAct)
{
	auto *grid = createSection(QStringLiteral("VIEW"));
	int row = 0, col = 0;

	const QColor a(64, 180, 255), s(255, 255, 255);

	addActionButton(grid, row, col, zoomInAct);
	addActionButton(grid, row, col, zoomOutAct);
	addActionButton(grid, row, col, zoomResetAct);
	addActionButton(grid, row, col, zoomFitAct);
	addActionButton(grid, row, col, toggle3dAct);
	addPopupButton(grid, row, col, QStringLiteral("Grid & Snap"),
				   makeSnapGridIcon(a, s), gridSnapActions);
	addPopupButton(grid, row, col, QStringLiteral("Rulers & Guides"),
				   makeDetailsIcon(a, s), rulersGuidesActions);
	addActionButton(grid, row, col, kerfPreviewAct);
	addActionButton(grid, row, col, pathOrderAct);
	addActionButton(grid, row, col, lighterCanvasAct);
	addPopupButton(grid, row, col, QStringLiteral("Units"),
				   makeDetailsIcon(a, s), unitsActions);
	addPopupButton(grid, row, col, QStringLiteral("Panels"),
				   makePanelsIcon(a, s), panelsActions);
	addActionButton(grid, row, col, heightMapAct);
	addActionButton(grid, row, col, resetCompartmentsAct);

	addDivider();
}

void MenuCompartment::populateLaserSection(
	QAction *selectMachineAct, QAction *manageMachinesAct,
	QAction *rotaryAct, QAction *firmwareAct,
	QAction *processJobAct, QAction *exportGcodeAct,
	const QList<QAction*> &frameActions,
	QAction *grblSettingsAct, QAction *ruidaAct)
{
	auto *grid = createSection(QStringLiteral("LASER"));
	int row = 0, col = 0;

	const QColor a(64, 180, 255), s(255, 255, 255);

	addActionButton(grid, row, col, selectMachineAct);
	addActionButton(grid, row, col, manageMachinesAct);
	addActionButton(grid, row, col, rotaryAct);
	addActionButton(grid, row, col, firmwareAct);
	addActionButton(grid, row, col, processJobAct);
	addActionButton(grid, row, col, exportGcodeAct);
	addPopupButton(grid, row, col, QStringLiteral("Frame"),
				   makeComputerIcon(a, s), frameActions);
	addActionButton(grid, row, col, grblSettingsAct);
	addActionButton(grid, row, col, ruidaAct);

	addDivider();
}

void MenuCompartment::populateHelpSection(QAction *keyboardShortcutsAct)
{
	auto *grid = createSection(QStringLiteral("HELP"));
	int row = 0, col = 0;

	addActionButton(grid, row, col, keyboardShortcutsAct);
}
