// This TU holds the extracted MainWindow implementation assembled from
// the `main_parts/*.inl` fragments. It includes the same project headers
// that `main.cpp` used so the inl fragments compile standalone.

#include "pch.h"

// Project headers (subset required by MainWindow fragments)
#include <QMainWindow>
#include <QTemporaryDir>
#include <QProcess>
#include <QMessageBox>
#include <QColorDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QBuffer>
#include <QDir>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QPointer>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

#include <QtGui/QPainter>
#include <QtGui/QWheelEvent>
#include <QtGui/QMouseEvent>
#include <QPainterPath>

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>

// Bring in headers the inl fragments expect to be present
#include "gcode_preview_view.h"
#include "svg_view.h"
#include "svg_structured.h"
#include "apply_futuristic_theme.h"
#include "data_uri_utils.h"
#include "load_image_from_href.h"
#include "image_to_png_data_url.h"
#include "main_window.h"

// Include the prepared MainWindow fragments in order. These were split up
// inside the repository to make the large class easier to move incrementally.
#include "main_parts/mainwindow_01.inl"
#include "main_parts/mainwindow_03.inl"
#include "main_parts/mainwindow_05.inl"

// QUndoCommand method bodies that call into MainWindow.
#include "commands_impl.h"

// Force rebuild of all inl fragments (2026-02-06: cleanup tool palette dock)
static constexpr int REBUILD_KEY = 3;



// Factory implementation: constructs the program's `MainWindow` instance.
// Provide the definition in this TU so callers can keep only the header.
// REBUILD MARKER: mainwindow_05.inl layersDock no longer added to left dock
QMainWindow *createMainWindow() {
    return new MainWindow();
}
