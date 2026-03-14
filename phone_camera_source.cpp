// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "phone_camera_source.h"

#include <QHostAddress>
#if !defined(LASERAPP_WASM_BUILD)
#include <QNetworkInterface>
#endif
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>

namespace laserapp {

namespace {

bool isPrivateIpv4(const QHostAddress &addr) {
	if (addr.protocol() != QAbstractSocket::IPv4Protocol) {
		return false;
	}
	const quint32 ip = addr.toIPv4Address();
	return ((ip & 0xFF000000u) == 0x0A000000u) ||
			   ((ip & 0xFFF00000u) == 0xAC100000u) ||
			   ((ip & 0xFFFF0000u) == 0xC0A80000u);
}

QByteArray statusTextForCode(int status) {
	switch (status) {
	case 200: return QByteArrayLiteral("OK");
	case 400: return QByteArrayLiteral("Bad Request");
	case 404: return QByteArrayLiteral("Not Found");
	case 405: return QByteArrayLiteral("Method Not Allowed");
	default: return QByteArrayLiteral("Error");
	}
}

} // namespace

PhoneCameraSource::PhoneCameraSource(QObject *parent)
	: CameraSource(parent) {
	server_ = new QTcpServer(this);
	connect(server_, &QTcpServer::newConnection,
			this, &PhoneCameraSource::onNewConnection);
}

PhoneCameraSource::~PhoneCameraSource() {
	stop();
}

bool PhoneCameraSource::start() {
	if (state_ == State::Connected || state_ == State::Connecting) {
		return true;
	}

	if (!info_.connectionString.trimmed().isEmpty()) {
		bool ok = false;
		const int parsedPort = info_.connectionString.trimmed().toInt(&ok);
		if (ok && parsedPort > 0 && parsedPort <= 65535) {
			listenPort_ = parsedPort;
		}
	}

	if (!server_->listen(QHostAddress::AnyIPv4, static_cast<quint16>(listenPort_))) {
		state_ = State::Error;
		emit stateChanged(state_);
		emit errorOccurred(tr("Phone camera server failed to start on port %1: %2")
							.arg(listenPort_)
							.arg(server_->errorString()));
		return false;
	}

	const QString ip = bestLanAddress();
	const quint16 boundPort = server_->serverPort();
	sessionToken_ = makeSessionToken();
	if (!ip.isEmpty()) {
		pairingUrl_ = QStringLiteral("http://%1:%2/?t=%3")
					 .arg(ip)
					 .arg(boundPort)
					 .arg(QString::fromLatin1(sessionToken_));
	} else {
		pairingUrl_ = QStringLiteral("http://<this-pc-ip>:%1/?t=%2")
					 .arg(boundPort)
					 .arg(QString::fromLatin1(sessionToken_));
	}

	state_ = State::Connecting;
	emit stateChanged(state_);
	emit errorOccurred(tr("Open this URL on your phone browser (same Wi-Fi): %1")
						.arg(pairingUrl_));
	return true;
}

void PhoneCameraSource::stop() {
	for (auto it = clients_.begin(); it != clients_.end(); ++it) {
		if (it.key()) {
			it.key()->disconnect(this);
			it.key()->disconnectFromHost();
			it.key()->deleteLater();
		}
	}
	clients_.clear();

	if (server_->isListening()) {
		server_->close();
	}
	sessionToken_.clear();

	state_ = State::Disconnected;
	emit stateChanged(state_);
}

void PhoneCameraSource::onNewConnection() {
	if (clients_.size() >= kMaxClients) {
		while (server_->hasPendingConnections()) {
			QTcpSocket *socket = server_->nextPendingConnection();
			if (!socket) {
				continue;
			}
			respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Too many clients"));
		}
		return;
	}

	while (server_->hasPendingConnections()) {
		QTcpSocket *socket = server_->nextPendingConnection();
		clients_.insert(socket, RequestState{});
		connect(socket, &QTcpSocket::readyRead,
				this, &PhoneCameraSource::onSocketReadyRead);
		connect(socket, &QTcpSocket::disconnected,
				this, &PhoneCameraSource::onSocketDisconnected);
	}
}

void PhoneCameraSource::onSocketReadyRead() {
	QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
	if (!socket || !clients_.contains(socket)) {
		return;
	}

	RequestState &st = clients_[socket];
	st.buffer.append(socket->readAll());
	if (st.buffer.size() > (kMaxHeaderBytes + kMaxJpegBytes)) {
		respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Request too large"));
		return;
	}
	processClientBuffer(socket);
}

void PhoneCameraSource::onSocketDisconnected() {
	QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
	if (!socket) {
		return;
	}
	clients_.remove(socket);
	socket->deleteLater();
}

void PhoneCameraSource::processClientBuffer(QTcpSocket *socket) {
	if (!socket || !clients_.contains(socket)) {
		return;
	}

	RequestState &st = clients_[socket];

	if (!st.headerParsed) {
		const int headerEnd = st.buffer.indexOf("\r\n\r\n");
		if (headerEnd < 0) {
			if (st.buffer.size() > kMaxHeaderBytes) {
				respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Header too large"));
			}
			return;
		}

		if (headerEnd > kMaxHeaderBytes) {
			respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Header too large"));
			return;
		}

		const QByteArray headerBlock = st.buffer.left(headerEnd);
		st.buffer.remove(0, headerEnd + 4);
		st.headerParsed = true;

		const QList<QByteArray> lines = headerBlock.split('\n');
		if (lines.isEmpty()) {
			respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Invalid request"));
			return;
		}

		const QList<QByteArray> requestLineParts = lines.first().trimmed().split(' ');
		if (requestLineParts.size() < 2) {
			respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Invalid request line"));
			return;
		}

		st.method = requestLineParts.at(0).trimmed().toUpper();
		st.path = requestLineParts.at(1).trimmed();
		st.token = queryTokenFromPath(st.path);

		for (int i = 1; i < lines.size(); ++i) {
			const QByteArray line = lines.at(i).trimmed();
			if (line.isEmpty()) {
				continue;
			}
			const int colon = line.indexOf(':');
			if (colon <= 0) {
				continue;
			}
			const QByteArray key = line.left(colon).trimmed().toLower();
			const QByteArray val = line.mid(colon + 1).trimmed();
			if (key == "content-length") {
				bool ok = false;
				const qint64 parsed = val.toLongLong(&ok);
				if (ok && parsed >= 0 && parsed <= kMaxJpegBytes) {
					st.contentLength = parsed;
				} else {
					respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Invalid content length"));
					return;
				}
			} else if (key == "x-phone-token") {
				st.headerToken = val;
			}
		}
	}

	const int qIdx = st.path.indexOf('?');
	const QByteArray pathOnly = (qIdx >= 0) ? st.path.left(qIdx) : st.path;

	if (st.method == QByteArrayLiteral("GET")) {
		if (pathOnly == QByteArrayLiteral("/") || pathOnly == QByteArrayLiteral("/index.html")) {
			if (!hasValidToken(st)) {
				respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Missing or invalid token"));
				return;
			}
			respond(socket, 200, QByteArrayLiteral("text/html; charset=utf-8"), buildPhonePage());
		} else if (pathOnly == QByteArrayLiteral("/status")) {
			if (!hasValidToken(st)) {
				respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Missing or invalid token"));
				return;
			}
			const QByteArray body = QByteArrayLiteral("{\"ok\":true,\"mode\":\"phone-camera\"}");
			respond(socket, 200, QByteArrayLiteral("application/json"), body);
		} else {
			respond(socket, 404, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Not found"));
		}
		return;
	}

	if (st.method == QByteArrayLiteral("POST") && pathOnly == QByteArrayLiteral("/frame")) {
		if (!hasValidToken(st)) {
			respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Missing or invalid token"));
			return;
		}
		if (st.buffer.size() < st.contentLength) {
			return;
		}

		const QByteArray body = st.buffer.left(static_cast<int>(st.contentLength));
		st.buffer.remove(0, static_cast<int>(st.contentLength));

		if (!decodeFrame(body)) {
			respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Invalid JPEG"));
			return;
		}

		if (state_ != State::Connected) {
			state_ = State::Connected;
			emit stateChanged(state_);
		}

		respond(socket, 200, QByteArrayLiteral("application/json"), QByteArrayLiteral("{\"ok\":true}"));
		return;
	}

	if (st.method == QByteArrayLiteral("OPTIONS")) {
		respond(socket, 200, QByteArrayLiteral("text/plain"), QByteArray());
		return;
	}

	respond(socket, 405, QByteArrayLiteral("text/plain"), QByteArrayLiteral("Method not allowed"));
}

void PhoneCameraSource::respond(QTcpSocket *socket,
							int status,
							const QByteArray &contentType,
							const QByteArray &body) {
	if (!socket) {
		return;
	}

	QByteArray out;
	out += "HTTP/1.1 ";
	out += QByteArray::number(status);
	out += ' ';
	out += statusTextForCode(status);
	out += "\r\n";
	out += "Connection: close\r\n";
	out += "Access-Control-Allow-Methods: GET,POST,OPTIONS\r\n";
	out += "Access-Control-Allow-Headers: Content-Type,X-Phone-Token\r\n";
	out += "Content-Type: ";
	out += contentType;
	out += "\r\n";
	out += "Content-Length: ";
	out += QByteArray::number(body.size());
	out += "\r\n\r\n";
	out += body;

	socket->write(out);
	socket->disconnectFromHost();
}

bool PhoneCameraSource::decodeFrame(const QByteArray &jpegData) {
	if (jpegData.size() > kMaxJpegBytes) {
		return false;
	}
	QImage img;
	if (!img.loadFromData(jpegData, "JPEG")) {
		return false;
	}
	lastFrame_ = std::move(img);
	emit frameReady(lastFrame_);
	return true;
}

QByteArray PhoneCameraSource::makeSessionToken() const {
	const quint64 hi = QRandomGenerator::global()->generate64();
	const quint64 lo = QRandomGenerator::global()->generate64();
	return QByteArray::number(hi, 16) + QByteArray::number(lo, 16);
}

QByteArray PhoneCameraSource::queryTokenFromPath(const QByteArray &path) const {
	const int qIdx = path.indexOf('?');
	if (qIdx < 0 || qIdx + 1 >= path.size()) {
		return QByteArray();
	}
	const QList<QByteArray> parts = path.mid(qIdx + 1).split('&');
	for (const QByteArray &part : parts) {
		const int eq = part.indexOf('=');
		if (eq <= 0) {
			continue;
		}
		if (part.left(eq) == "t") {
			return part.mid(eq + 1);
		}
	}
	return QByteArray();
}

bool PhoneCameraSource::hasValidToken(const RequestState &st) const {
	if (sessionToken_.isEmpty()) {
		return false;
	}
	if (st.token == sessionToken_ || st.headerToken == sessionToken_) {
		return true;
	}
	return false;
}

QString PhoneCameraSource::bestLanAddress() const {
#ifdef LASERAPP_WASM_BUILD
	return QString();
#else
	const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
	for (const QNetworkInterface &iface : interfaces) {
		if (!(iface.flags() & QNetworkInterface::IsUp) ||
			!(iface.flags() & QNetworkInterface::IsRunning) ||
			(iface.flags() & QNetworkInterface::IsLoopBack)) {
			continue;
		}
		const QList<QNetworkAddressEntry> entries = iface.addressEntries();
		for (const QNetworkAddressEntry &entry : entries) {
			const QHostAddress addr = entry.ip();
			if (isPrivateIpv4(addr)) {
				return addr.toString();
			}
		}
	}
	return QString();
#endif // !LASERAPP_WASM_BUILD
}

QByteArray PhoneCameraSource::buildPhonePage() const {
	const QString html = QString::fromLatin1(R"HTML(
<!doctype html>
<html>
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <title>AxisGlam Phone Camera</title>
  <style>
    :root { --bg:#0b0f16; --card:#141b26; --text:#e6edf8; --muted:#9fb0c8; --accent:#2dd4bf; }
    body { margin:0; font-family:Segoe UI, sans-serif; background:radial-gradient(circle at top,#1a2333,#0b0f16); color:var(--text); }
    .wrap { max-width:760px; margin:0 auto; padding:16px; }
    .card { background:var(--card); border:1px solid #263247; border-radius:14px; padding:14px; }
    h1 { margin:0 0 8px 0; font-size:20px; }
    p { margin:0 0 12px 0; color:var(--muted); }
    video { width:100%; border-radius:12px; background:#000; }
    .row { display:flex; gap:10px; margin-top:12px; }
    button { flex:1; border:none; border-radius:10px; padding:12px; font-weight:600; }
    .start { background:var(--accent); color:#04201b; }
    .stop { background:#334155; color:#e2e8f0; }
    .meta { margin-top:10px; font-size:13px; color:var(--muted); }
  </style>
</head>
<body>
  <div class="wrap">
    <div class="card">
      <h1>AxisGlam Phone Capture</h1>
      <p>Keep this page open while the desktop app captures frames over Wi-Fi.</p>
      <video id="v" autoplay playsinline muted></video>
      <canvas id="c" style="display:none"></canvas>
      <div class="row">
        <button id="start" class="start">Start Streaming</button>
        <button id="stop" class="stop">Stop</button>
      </div>
      <div class="meta" id="meta">Idle</div>
    </div>
  </div>
  <script>
    const video = document.getElementById('v');
    const canvas = document.getElementById('c');
    const ctx = canvas.getContext('2d');
    const meta = document.getElementById('meta');
	const token = '%1';
    let timer = null;
    let stream = null;
    let frameCount = 0;
    let t0 = performance.now();

    async function bootCamera() {
      if (stream) return;
      stream = await navigator.mediaDevices.getUserMedia({
        video: { facingMode: { ideal: 'environment' }, width: { ideal: 1280 }, height: { ideal: 720 } },
        audio: false
      });
      video.srcObject = stream;
      await video.play();
    }

    async function postFrame() {
      if (!video.videoWidth || !video.videoHeight) return;
      canvas.width = video.videoWidth;
      canvas.height = video.videoHeight;
      ctx.drawImage(video, 0, 0, canvas.width, canvas.height);
      const blob = await new Promise(r => canvas.toBlob(r, 'image/jpeg', 0.75));
      if (!blob) return;
			await fetch('/frame?t=' + encodeURIComponent(token), {
				method: 'POST',
				headers: { 'Content-Type': 'image/jpeg', 'X-Phone-Token': token },
				body: blob,
				cache: 'no-store'
			});
      frameCount++;
      const dt = (performance.now() - t0) / 1000;
      if (dt > 0.6) {
        meta.textContent = `Streaming ${Math.round(frameCount / dt)} fps @ ${canvas.width}x${canvas.height}`;
      }
    }

    document.getElementById('start').onclick = async () => {
      try {
        await bootCamera();
        if (timer) clearInterval(timer);
        frameCount = 0;
        t0 = performance.now();
        timer = setInterval(() => { postFrame().catch(() => {}); }, 120);
        meta.textContent = 'Streaming...';
      } catch (e) {
        meta.textContent = 'Camera access failed: ' + e;
      }
    };

    document.getElementById('stop').onclick = () => {
      if (timer) { clearInterval(timer); timer = null; }
      meta.textContent = 'Stopped';
    };
  </script>
</body>
</html>
)HTML");
	return html.arg(QString::fromLatin1(sessionToken_)).toUtf8();
}

} // namespace laserapp
