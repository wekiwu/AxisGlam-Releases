#pragma once

#if !defined(__ANDROID__)

#include <QWidget>

class QLabel;

namespace laserapp {

class Scene3dDocument;

class Design3dManufactureWidget : public QWidget {
    Q_OBJECT
public:
    explicit Design3dManufactureWidget(QWidget *parent = nullptr);

    void setScene(Scene3dDocument *scene);

signals:
    void exportStlRequested();
    void sendToPrinterRequested();

private:
    void buildUi();

    Scene3dDocument *scene_ = nullptr;
    QLabel *infoLabel_ = nullptr;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
