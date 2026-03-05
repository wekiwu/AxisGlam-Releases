#include "menu_compartment.h"
#include "icons_helpers.h"
#include <QAction>
#include <QMenu>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSet>
#include <functional>

static void addMenuAction(QMenu *menu, QAction *action)
{
	if (!menu || !action) return;
	action->setShortcutVisibleInContextMenu(true);
	menu->addAction(action);
}

// ─── Styles ─────────────────────────────────────────────────

// Full-width menu row button
static const char *kRowStyle =
	"QToolButton {"
	"  background: transparent;"
	"  border: none;"
	"  border-radius: 5px;"
	"  padding: 4px 8px;"
	"  color: rgba(220, 225, 235, 0.92);"
	"  font-size: 12px;"
	"  text-align: left;"
	"}"
	"QToolButton:hover {"
	"  background: rgba(64, 180, 255, 0.10);"
	"}"
	"QToolButton:pressed {"
	"  background: rgba(64, 180, 255, 0.20);"
	"}"
	"QToolButton:checked {"
	"  background: rgba(64, 180, 255, 0.14);"
	"  color: rgba(100, 200, 255, 1.0);"
	"}"
	"QToolButton::menu-indicator { image: none; width: 0; height: 0; }";

// Category row button (slightly larger, bolder)
static const char *kCategoryStyle =
	"QToolButton {"
	"  background: transparent;"
	"  border: none;"
	"  border-radius: 5px;"
	"  padding: 5px 8px;"
	"  color: rgba(220, 225, 235, 0.92);"
	"  font-size: 12px;"
	"  font-weight: 500;"
	"  text-align: left;"
	"}"
	"QToolButton:hover {"
	"  background: rgba(64, 180, 255, 0.10);"
	"}"
	"QToolButton:pressed {"
	"  background: rgba(64, 180, 255, 0.20);"
	"}"
	"QToolButton::menu-indicator { image: none; width: 0; height: 0; }";

// Quick-action button (top bar, icon + label under)
static const char *kQuickStyle =
	"QToolButton {"
	"  background: rgba(64, 180, 255, 0.04);"
	"  border: 1px solid rgba(64, 180, 255, 0.10);"
	"  border-radius: 8px;"
	"  padding: 4px 2px 3px 2px;"
	"  color: rgba(200, 210, 225, 0.85);"
	"  font-size: 9px;"
	"}"
	"QToolButton:hover {"
	"  background: rgba(64, 180, 255, 0.12);"
	"  border: 1px solid rgba(64, 180, 255, 0.30);"
	"  color: rgba(220, 235, 255, 1.0);"
	"}"
	"QToolButton:pressed {"
	"  background: rgba(64, 180, 255, 0.22);"
	"}";

// Accent button for Process Job
static const char *kAccentRowStyle =
	"QToolButton {"
	"  background: rgba(40, 170, 80, 0.12);"
	"  border: 1px solid rgba(40, 200, 90, 0.25);"
	"  border-radius: 5px;"
	"  padding: 5px 8px;"
	"  color: rgba(100, 240, 140, 0.95);"
	"  font-size: 12px;"
	"  font-weight: 600;"
	"  text-align: left;"
	"}"
	"QToolButton:hover {"
	"  background: rgba(40, 200, 90, 0.18);"
	"  border: 1px solid rgba(40, 220, 100, 0.45);"
	"  color: rgba(140, 255, 170, 1.0);"
	"}"
	"QToolButton:pressed {"
	"  background: rgba(40, 200, 90, 0.28);"
	"}"
	"QToolButton::menu-indicator { image: none; width: 0; height: 0; }";

// Shortcut hint label
static const char *kShortcutStyle =
	"QLabel {"
	"  color: rgba(64, 180, 255, 0.35);"
	"  font-size: 10px;"
	"  font-weight: 400;"
	"  background: transparent;"
	"  border: none;"
	"  padding: 0;"
	"}";

// Submenu arrow label
static const char *kArrowStyle =
	"QLabel {"
	"  color: rgba(64, 180, 255, 0.40);"
	"  font-size: 12px;"
	"  background: transparent;"
	"  border: none;"
	"  padding: 0;"
	"}";

// Dark-themed popup QMenu
static const char *kMenuStyle =
	"QMenu {"
	"  background: rgba(16, 20, 30, 0.97);"
	"  border: 1px solid rgba(64, 180, 255, 0.18);"
	"  border-radius: 8px;"
	"  padding: 4px 0px;"
	"}"
	"QMenu::item {"
	"  padding: 6px 24px 6px 12px;"
	"  color: rgba(210, 218, 230, 0.90);"
	"  font-size: 12px;"
	"}"
	"QMenu::item:selected {"
	"  background: rgba(64, 180, 255, 0.12);"
	"  color: rgba(220, 235, 255, 1.0);"
	"}"
	"QMenu::item:disabled {"
	"  color: rgba(150, 160, 175, 0.45);"
	"}"
	"QMenu::separator {"
	"  height: 1px;"
	"  background: rgba(64, 180, 255, 0.12);"
	"  margin: 3px 8px;"
	"}"
	"QMenu::icon {"
	"  padding-left: 8px;"
	"}"
	"QMenu::right-arrow {"
	"  width: 12px;"
	"  height: 12px;"
	"}";

// ─────────────────────────────────────────────────────────────

MenuCompartment::MenuCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral(""), QColor(64, 180, 255), 260, 440);
	createContent();
}

void MenuCompartment::createContent()
{
	searchEdit_ = new QLineEdit(getContentWidget());
	searchEdit_->setPlaceholderText(QStringLiteral("Search menu…"));
	searchEdit_->setClearButtonEnabled(true);
	searchEdit_->setStyleSheet(QStringLiteral(
		"QLineEdit {"
		"  background: rgba(12, 18, 28, 0.55);"
		"  border: 1px solid rgba(64, 180, 255, 0.20);"
		"  border-radius: 6px;"
		"  color: rgba(220, 230, 245, 0.95);"
		"  padding: 5px 8px;"
		"  margin: 2px 6px 4px 6px;"
		"}"
		"QLineEdit:focus {"
		"  border: 1px solid rgba(64, 180, 255, 0.45);"
		"}"));
	connect(searchEdit_, &QLineEdit::textChanged, this, [this](const QString &text) {
		applyFilterText(text);
	});
	contentLayout()->addWidget(searchEdit_);

	searchResultLabel_ = new QLabel(getContentWidget());
	searchResultLabel_->setStyleSheet(QStringLiteral(
		"QLabel {"
		"  color: rgba(160, 185, 210, 0.80);"
		"  font-size: 10px;"
		"  padding: 0px 8px 3px 8px;"
		"}"));
	searchResultLabel_->setVisible(false);
	contentLayout()->addWidget(searchResultLabel_);

	scrollContent_ = new QWidget(getContentWidget());
	scrollContent_->setAttribute(Qt::WA_StyledBackground, true);
	scrollContent_->setStyleSheet(QStringLiteral("background: transparent;"));
	sectionsLayout_ = new QVBoxLayout(scrollContent_);
	sectionsLayout_->setContentsMargins(6, 4, 6, 6);
	sectionsLayout_->setSpacing(1);

	contentLayout()->addWidget(scrollContent_);
}

void MenuCompartment::applyFilterText(const QString &text)
{
	if (!sectionsLayout_) return;

	const QString query = text.trimmed();
	const bool filtering = !query.isEmpty();
	int visibleCount = 0;

	for (int i = 0; i < sectionsLayout_->count(); ++i) {
		QLayoutItem *item = sectionsLayout_->itemAt(i);
		if (!item) continue;
		QWidget *w = item->widget();
		if (!w) continue;

		if (qobject_cast<QFrame*>(w)) {
			w->setVisible(!filtering);
			continue;
		}

		if (!filtering) {
			w->setVisible(true);
			if (!qobject_cast<QFrame*>(w)) {
				for (QToolButton *btn : w->findChildren<QToolButton*>()) {
					if (btn && btn->defaultAction()) ++visibleCount;
				}
			}
			continue;
		}

		bool matched = false;
		int rowMatches = 0;
		auto buttons = w->findChildren<QToolButton*>();
		for (QToolButton *btn : buttons) {
			if (!btn) continue;
			QSet<const QAction*> matchedActions;
			auto matchAction = [&](QAction *act) {
				if (!act || act->isSeparator()) return;
				const QString txt = act->text() + QStringLiteral(" ") + act->toolTip();
				if (txt.contains(query, Qt::CaseInsensitive)) {
					matched = true;
					matchedActions.insert(act);
				}
			};
			std::function<void(QMenu*)> scanMenu = [&](QMenu *menu) {
				if (!menu) return;
				for (QAction *a : menu->actions()) {
					if (!a) continue;
					if (a->menu()) {
						scanMenu(a->menu());
						matchAction(a);
					} else {
						matchAction(a);
					}
				}
			};

			if (btn->defaultAction()) {
				matchAction(btn->defaultAction());
			} else {
				const QString bt = btn->text() + QStringLiteral(" ") + btn->toolTip();
				if (bt.contains(query, Qt::CaseInsensitive)) {
					matched = true;
					rowMatches = qMax(rowMatches, 1);
				}
			}
			if (btn->menu()) {
				scanMenu(btn->menu());
			}

			rowMatches += matchedActions.size();
		}

		w->setVisible(matched);
		if (matched) {
			visibleCount += qMax(1, rowMatches);
		}
	}

	if (searchResultLabel_) {
		searchResultLabel_->setVisible(filtering);
		searchResultLabel_->setText(QStringLiteral("%1 result%2")
			.arg(visibleCount)
			.arg(visibleCount == 1 ? QStringLiteral("") : QStringLiteral("s")));
	}
}

// ─── Helpers ────────────────────────────────────────────────

QMenu* MenuCompartment::createStyledMenu(QWidget *parent)
{
	auto *menu = new QMenu(parent);
	menu->setStyleSheet(kMenuStyle);
	return menu;
}

void MenuCompartment::addSubmenu(QMenu *parent, const QString &title,
								const QIcon &icon,
								const QList<QAction*> &actions)
{
	if (actions.isEmpty()) return;
	auto *sub = createStyledMenu(parent);
	sub->setTitle(title);
	sub->setIcon(icon);
	for (auto *act : actions) {
		addMenuAction(sub, act);
	}
	parent->addMenu(sub);
}

void MenuCompartment::addSeparator()
{
	auto *line = new QFrame(scrollContent_);
	line->setFixedHeight(1);
	line->setStyleSheet(
		QStringLiteral("background: rgba(64, 180, 255, 0.10);"
					   "border: none; margin: 2px 10px;"));
	sectionsLayout_->addWidget(line);
}

QToolButton* MenuCompartment::addRow(QAction *action, const QString &label,
									  const QString &shortcut)
{
	if (!action) return nullptr;

	auto *row = new QWidget(scrollContent_);
	row->setAttribute(Qt::WA_StyledBackground, true);
	row->setStyleSheet(QStringLiteral("background: transparent;"));

	auto *hbox = new QHBoxLayout(row);
	hbox->setContentsMargins(0, 0, 0, 0);
	hbox->setSpacing(0);

	auto *btn = new QToolButton(row);
	btn->setDefaultAction(action);
	btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	btn->setIconSize(QSize(16, 16));
	btn->setAutoRaise(true);
	btn->setCursor(Qt::PointingHandCursor);
	btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	btn->setFixedHeight(30);
	btn->setStyleSheet(kRowStyle);

	if (!label.isEmpty()) {
		btn->setText(label);
	}

	hbox->addWidget(btn, 1);

	if (!shortcut.isEmpty()) {
		auto *sc = new QLabel(shortcut, row);
		sc->setStyleSheet(kShortcutStyle);
		sc->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		sc->setFixedHeight(30);
		sc->setAttribute(Qt::WA_TransparentForMouseEvents, true);
		hbox->addWidget(sc);
		hbox->addSpacing(6);
	}

	sectionsLayout_->addWidget(row);
	return btn;
}

QToolButton* MenuCompartment::addCategoryRow(const QString &label,
											  const QIcon &icon,
											  QMenu *menu)
{
	if (!menu) return nullptr;

	auto *row = new QWidget(scrollContent_);
	row->setAttribute(Qt::WA_StyledBackground, true);
	row->setStyleSheet(QStringLiteral("background: transparent;"));

	auto *hbox = new QHBoxLayout(row);
	hbox->setContentsMargins(0, 0, 0, 0);
	hbox->setSpacing(0);

	auto *btn = new QToolButton(row);
	btn->setIcon(icon);
	btn->setText(label);
	btn->setToolTip(label);
	btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	btn->setIconSize(QSize(16, 16));
	btn->setAutoRaise(true);
	btn->setPopupMode(QToolButton::InstantPopup);
	btn->setCursor(Qt::PointingHandCursor);
	btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	btn->setFixedHeight(32);
	btn->setStyleSheet(kCategoryStyle);
	btn->setMenu(menu);

	hbox->addWidget(btn, 1);

	auto *arrow = new QLabel(QStringLiteral("\u203A"), row);
	arrow->setStyleSheet(kArrowStyle);
	arrow->setFixedSize(16, 32);
	arrow->setAlignment(Qt::AlignCenter);
	arrow->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	hbox->addWidget(arrow);

	sectionsLayout_->addWidget(row);
	return btn;
}

QToolButton* MenuCompartment::addQuickAction(QHBoxLayout *rowLayout,
											  QAction *action,
											  const QString &label)
{
	if (!action) return nullptr;

	auto *btn = new QToolButton(scrollContent_);
	btn->setDefaultAction(action);
	btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
	btn->setIconSize(QSize(20, 20));
	btn->setAutoRaise(true);
	btn->setCursor(Qt::PointingHandCursor);
	btn->setFixedSize(50, 46);
	btn->setStyleSheet(kQuickStyle);
	btn->setText(label);

	rowLayout->addWidget(btn);
	return btn;
}

// ─── Populate sections ──────────────────────────────────────

void MenuCompartment::populateFileSection(
	QAction *quickStartAct, QAction *startScreenAct, QAction *selectMachineAct,
	QAction *newAct, QAction *openAct, QAction *openGcodeAct,
	QMenu *recentMenu,
	QAction *saveAct, QAction *saveAsAct,
	const QList<QAction*> &importActions,
	const QList<QAction*> &exportActions,
	QAction *printAct, QAction *printPreviewAct)
{
	const QColor a(64, 180, 255), s(255, 255, 255);

	// ── Quick Actions bar ──
	auto *quickRow = new QWidget(scrollContent_);
	quickRow->setAttribute(Qt::WA_StyledBackground, true);
	quickRow->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *quickLayout = new QHBoxLayout(quickRow);
	quickLayout->setContentsMargins(4, 2, 4, 2);
	quickLayout->setSpacing(4);

	addQuickAction(quickLayout, newAct, QStringLiteral("New"));
	addQuickAction(quickLayout, openAct, QStringLiteral("Open"));
	addQuickAction(quickLayout, saveAct, QStringLiteral("Save"));
	if (quickStartAct) addQuickAction(quickLayout, quickStartAct, QStringLiteral("Start"));
	quickLayout->addStretch(1);

	sectionsLayout_->addWidget(quickRow);
	addSeparator();

	// ── File category popup ──
	auto *fileMenu = createStyledMenu(scrollContent_);
	if (quickStartAct || startScreenAct || selectMachineAct) {
		auto *startHereSub = createStyledMenu(fileMenu);
		startHereSub->setTitle(QStringLiteral("Start Here"));
		startHereSub->setIcon(makeComputerIcon(a, s));
		addMenuAction(startHereSub, quickStartAct);
		addMenuAction(startHereSub, startScreenAct);
		addMenuAction(startHereSub, selectMachineAct);
		fileMenu->addMenu(startHereSub);
		fileMenu->addSeparator();
	}
	addMenuAction(fileMenu, openGcodeAct);
	if (recentMenu)   fileMenu->addMenu(recentMenu);
	addMenuAction(fileMenu, saveAsAct);
	fileMenu->addSeparator();

	if (!importActions.isEmpty()) {
		auto *importSub = createStyledMenu(fileMenu);
		importSub->setTitle(QStringLiteral("Import"));
		importSub->setIcon(makeImportIcon(a, s));
		for (auto *act : importActions) { addMenuAction(importSub, act); }
		fileMenu->addMenu(importSub);
	}
	if (!exportActions.isEmpty()) {
		auto *exportSub = createStyledMenu(fileMenu);
		exportSub->setTitle(QStringLiteral("Export"));
		exportSub->setIcon(makeExportIcon(a, s));
		for (auto *act : exportActions) { addMenuAction(exportSub, act); }
		fileMenu->addMenu(exportSub);
	}
	fileMenu->addSeparator();

	addMenuAction(fileMenu, printAct);
	addMenuAction(fileMenu, printPreviewAct);

	addCategoryRow(QStringLiteral("File"), makeOpenFileIcon(a, s), fileMenu);
}

void MenuCompartment::populateEditSection(
	QAction *undoAct, QAction *redoAct, QAction *undoHistoryAct,
	QAction *copyAct, QAction *pasteAct, QAction *deleteAct,
	QAction *groupAct, QAction *ungroupAct,
	QAction *preferencesAct)
{
	const QColor a(64, 180, 255), s(255, 255, 255);

	auto *editMenu = createStyledMenu(scrollContent_);
	addMenuAction(editMenu, undoAct);
	addMenuAction(editMenu, redoAct);
	addMenuAction(editMenu, undoHistoryAct);
	editMenu->addSeparator();
	addMenuAction(editMenu, copyAct);
	addMenuAction(editMenu, pasteAct);
	addMenuAction(editMenu, deleteAct);
	editMenu->addSeparator();
	addMenuAction(editMenu, groupAct);
	addMenuAction(editMenu, ungroupAct);
	editMenu->addSeparator();
	addMenuAction(editMenu, preferencesAct);

	addCategoryRow(QStringLiteral("Edit"), makeDetailsIcon(a, s), editMenu);
}

void MenuCompartment::populateDesignSection(
	const QList<QAction*> &shapeActions,
	const QList<QAction*> &transformActions,
	const QList<QAction*> &alignActions,
	const QList<QAction*> &arrangeActions,
	const QList<QAction*> &pathActions,
	const QList<QAction*> &imageActions,
	const QList<QAction*> &textActions,
	QAction *resizeDocAct)
{
	const QColor a(64, 180, 255), s(255, 255, 255);

	auto *designMenu = createStyledMenu(scrollContent_);
	addSubmenu(designMenu, QStringLiteral("Draw"),
			   makeNewFileIcon(a, s), shapeActions);
	designMenu->addSeparator();
	addSubmenu(designMenu, QStringLiteral("Transform"),
			   makeFlipIcon(true, a, s), transformActions);
	addSubmenu(designMenu, QStringLiteral("Align"),
			   makeAlignIcon(0, a, s), alignActions);
	addSubmenu(designMenu, QStringLiteral("Arrange"),
			   makeArrangeIcon(0, a, s), arrangeActions);
	designMenu->addSeparator();
	addSubmenu(designMenu, QStringLiteral("Path"),
			   makeArrowRightIcon(a, s), pathActions);
	addSubmenu(designMenu, QStringLiteral("Image"),
			   makeImageIcon(a, s), imageActions);
	addSubmenu(designMenu, QStringLiteral("Text"),
			   makeDetailsIcon(a, s), textActions);
	designMenu->addSeparator();
	addMenuAction(designMenu, resizeDocAct);

	addCategoryRow(QStringLiteral("Design"), makeNewFileIcon(a, s), designMenu);
}

void MenuCompartment::populateGenerateSection(
	const QList<QPair<QString, QList<QAction*>>> &generatorCategories)
{
	const QColor a(64, 180, 255), s(255, 255, 255);

	if (generatorCategories.isEmpty()) return;

	auto *genMenu = createStyledMenu(scrollContent_);
	for (const auto &cat : generatorCategories) {
		if (cat.second.isEmpty()) continue;
		auto *catMenu = createStyledMenu(genMenu);
		catMenu->setTitle(cat.first);
		for (auto *act : cat.second) {
			addMenuAction(catMenu, act);
		}
		genMenu->addMenu(catMenu);
	}

	addCategoryRow(QStringLiteral("Generate"), makePlayIcon(a, s), genMenu);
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
	const QColor a(64, 180, 255), s(255, 255, 255);

	auto *viewMenu = createStyledMenu(scrollContent_);
	addMenuAction(viewMenu, zoomInAct);
	addMenuAction(viewMenu, zoomOutAct);
	addMenuAction(viewMenu, zoomResetAct);
	addMenuAction(viewMenu, zoomFitAct);
	addMenuAction(viewMenu, toggle3dAct);
	viewMenu->addSeparator();
	addSubmenu(viewMenu, QStringLiteral("Grid && Snap"),
			   makeSnapGridIcon(a, s), gridSnapActions);
	addSubmenu(viewMenu, QStringLiteral("Rulers && Guides"),
			   makeDetailsIcon(a, s), rulersGuidesActions);
	addSubmenu(viewMenu, QStringLiteral("Units"),
			   makeDetailsIcon(a, s), unitsActions);
	viewMenu->addSeparator();
	addMenuAction(viewMenu, kerfPreviewAct);
	addMenuAction(viewMenu, pathOrderAct);
	addMenuAction(viewMenu, lighterCanvasAct);
	addMenuAction(viewMenu, heightMapAct);
	viewMenu->addSeparator();
	addSubmenu(viewMenu, QStringLiteral("Panels"),
			   makePanelsIcon(a, s), panelsActions);
	addMenuAction(viewMenu, resetCompartmentsAct);

	addCategoryRow(QStringLiteral("View"), makeSnapGridIcon(a, s), viewMenu);
}

void MenuCompartment::populateLaserSection(
	QAction *selectMachineAct, QAction *manageMachinesAct,
	QAction *rotaryAct, QAction *firmwareAct,
	QAction *processJobAct, QAction *exportGcodeAct,
	const QList<QAction*> &frameActions,
	QAction *grblSettingsAct, QAction *ruidaAct,
	QAction *print3dAct, QAction *design3dAct)
{
	const QColor a(64, 180, 255), s(255, 255, 255);

	addSeparator();

	// Process Job — primary action, stays as direct accent row
	if (processJobAct) {
		auto *row = new QWidget(scrollContent_);
		row->setAttribute(Qt::WA_StyledBackground, true);
		row->setStyleSheet(QStringLiteral("background: transparent;"));
		auto *hbox = new QHBoxLayout(row);
		hbox->setContentsMargins(0, 0, 0, 0);
		hbox->setSpacing(0);

		auto *btn = new QToolButton(row);
		btn->setDefaultAction(processJobAct);
		btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		btn->setIconSize(QSize(16, 16));
		btn->setAutoRaise(true);
		btn->setCursor(Qt::PointingHandCursor);
		btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		btn->setFixedHeight(32);
		btn->setStyleSheet(kAccentRowStyle);
		btn->setText(QStringLiteral("Process Job…"));
		hbox->addWidget(btn, 1);
		sectionsLayout_->addWidget(row);
	}

	// Export G-code — stays as direct row
	addRow(exportGcodeAct, QStringLiteral("Export G-code…"));

	addSeparator();

	// Machine category popup — everything else
	auto *machineMenu = createStyledMenu(scrollContent_);
	addMenuAction(machineMenu, selectMachineAct);
	addMenuAction(machineMenu, manageMachinesAct);
	machineMenu->addSeparator();

	if (!frameActions.isEmpty()) {
		auto *frameSub = createStyledMenu(machineMenu);
		frameSub->setTitle(QStringLiteral("Frame"));
		frameSub->setIcon(makeComputerIcon(a, s));
		for (auto *act : frameActions) { addMenuAction(frameSub, act); }
		machineMenu->addMenu(frameSub);
	}
	machineMenu->addSeparator();

	addMenuAction(machineMenu, rotaryAct);
	addMenuAction(machineMenu, firmwareAct);
	machineMenu->addSeparator();
	addMenuAction(machineMenu, grblSettingsAct);
	addMenuAction(machineMenu, ruidaAct);
	if (print3dAct) {
		machineMenu->addSeparator();
		addMenuAction(machineMenu, print3dAct);
	}
	if (design3dAct) {
		if (!print3dAct) machineMenu->addSeparator();
		addMenuAction(machineMenu, design3dAct);
	}

	addCategoryRow(QStringLiteral("Machine"), makeComputerIcon(a, s), machineMenu);
}

void MenuCompartment::populateHelpSection(QAction *keyboardShortcutsAct, QAction *examplesAct, QAction *licenseAct, QAction *exitAct)
{
	addSeparator();
	addRow(keyboardShortcutsAct, QStringLiteral("Keyboard Shortcuts"), QStringLiteral("?"));
	if (examplesAct)
		addRow(examplesAct, QStringLiteral("Open Examples Folder"), QString());
	if (exitAct)
		addRow(exitAct, QStringLiteral("Exit"), QString());
	if (licenseAct)
		addRow(licenseAct, QStringLiteral("License Activation"), QString());
}
