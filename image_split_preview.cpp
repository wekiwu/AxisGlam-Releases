// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "image_split_preview.h"
#include <QListWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QDialogButtonBox>
#include <QPixmap>

ImageSplitPreviewDialog::ImageSplitPreviewDialog(const QVector<laserapp::SplitComponent> &components, QWidget *parent)
	: QDialog(parent), m_components(components)
{
	setWindowTitle(tr("Auto-split image: Preview"));
	resize(600, 400);
	QVBoxLayout *l = new QVBoxLayout(this);
	m_list = new QListWidget(this);
	m_list->setViewMode(QListView::IconMode);
	m_list->setIconSize(QSize(120,120));
	m_list->setResizeMode(QListView::Adjust);
	m_list->setSelectionMode(QAbstractItemView::NoSelection);

	for (int i=0;i<m_components.size();++i) {
		const laserapp::SplitComponent &c = m_components[i];
		QPixmap pm = QPixmap::fromImage(c.thumb);
		QListWidgetItem *it = new QListWidgetItem(QIcon(pm), QString("Component %1").arg(i+1));
		it->setCheckState(Qt::Checked);
		it->setData(Qt::UserRole, i);
		m_list->addItem(it);
	}

	l->addWidget(m_list);

	QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
	l->addWidget(bb);
}

QVector<int> ImageSplitPreviewDialog::selectedIndices() const
{
	QVector<int> out;
	for (int i=0;i<m_list->count();++i) {
		QListWidgetItem *it = m_list->item(i);
		if (it->checkState() == Qt::Checked) {
			out.append(it->data(Qt::UserRole).toInt());
		}
	}
	return out;
}

void ImageSplitPreviewDialog::onCurrentChanged(int row)
{
	Q_UNUSED(row);
}
