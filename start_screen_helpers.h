#pragma once

#include <QPushButton>
#include <QString>

// Helper functions for start screen UI cards.
QPushButton* makeGoalCard(const QString &iconType, const QString &title, const QString &desc, const QString &bgColor);
QPushButton* makeGenCard(const QString &iconType, const QString &title, const QString &desc, const QString &bgColor);
