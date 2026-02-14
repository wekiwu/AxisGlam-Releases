#include <QtCore/QCoreApplication>
#include <QtCore/QTimer>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QDebug>

#include "grbl_controller.h"

using namespace laserapp;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        qCritical() << "Failed to start test server";
        return 2;
    }
    const quint16 port = server.serverPort();
    qDebug() << "Test TCP server listening on" << port;

    GrblController controller;
    controller.setLogFilePath("build/grbl_test.log");
    controller.setMaxSendRetries(3);

    controller.onConnectionChanged = [&](bool ok){
        qDebug() << "controller connection changed:" << ok;
    };
    controller.onLogLine = [&](const QString &l){ qDebug() << "LOG:" << l; };
    controller.onSendProgress = [&](int sent, int total){
        qDebug() << "progress" << sent << "/" << total;
        if (sent == total && total > 0) {
            QTimer::singleShot(100, &app, &QCoreApplication::quit);
        }
    };

    // Server behavior: first time it sees a line, reply "ERROR" once; next time reply "ok".
    QObject::connect(&server, &QTcpServer::newConnection, [&]() {
        QTcpSocket *sock = server.nextPendingConnection();
        qDebug() << "Server accepted connection";
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        struct State { bool errorSent = false; QByteArray buf; } *st = new State();

        QObject::connect(sock, &QTcpSocket::readyRead, [sock, st]() {
            st->buf.append(sock->readAll());
            // split lines
            while (true) {
                int idx = st->buf.indexOf('\n');
                if (idx < 0) break;
                QByteArray line = st->buf.left(idx);
                if (!line.isEmpty() && (line.endsWith('\r'))) line.chop(1);
                st->buf.remove(0, idx+1);
                QString s = QString::fromUtf8(line).trimmed();
                qDebug() << "Server got:" << s;
                if (!st->errorSent) {
                    st->errorSent = true;
                    sock->write("ERROR: transient\r\n");
                    sock->flush();
                    qDebug() << "Server sent ERROR";
                } else {
                    sock->write("ok\r\n");
                    sock->flush();
                    qDebug() << "Server sent ok";
                }
            }
        });

        QObject::connect(sock, &QTcpSocket::disconnected, [sock, st]() {
            sock->deleteLater();
            delete st;
        });
    });

    // Connect controller to server
    QString error;
    if (!controller.connectToTcp(QStringLiteral("127.0.0.1"), port, &error)) {
        qCritical() << "Controller failed to connect:" << error;
        return 3;
    }

    // Send a short program with two lines
    const QString program = "G0 X10\nG0 X20\n";
    controller.startSendProgram(program);

    // Timeout safety
    QTimer::singleShot(20000, &app, [&](){
        qCritical() << "Test timeout";
        app.quit();
    });

    return app.exec();
}
