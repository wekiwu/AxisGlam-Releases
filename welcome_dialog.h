// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtWidgets/QDialog>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QCheckBox>

/**
 * @brief Welcome/Getting Started dialog for first-time users.
 * 
 * Shows on first launch with quick-start options and links to documentation.
 */
class WelcomeDialog : public QDialog {
	Q_OBJECT
public:
	enum class UserChoice {
		None,
		CreateNew,
		ImportFile,
		ConfigureMachine,
		ViewGuide
	};

	explicit WelcomeDialog(QWidget *parent = nullptr);
	
	UserChoice choice() const { return choice_; }
	bool shouldShowAgain() const;

private:
	void setupUi();
	void onChoiceMade(UserChoice choice);

	UserChoice choice_ = UserChoice::None;
	QCheckBox *dontShowAgainCheck_ = nullptr;
};
