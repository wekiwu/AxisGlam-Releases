// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "zint_bridge.h"

#include <QByteArray>

extern "C" {
#include "zint.h"
}

static bool zintIsSuccessOrWarning(const int ret) {
	return ret == 0
		|| ret == ZINT_WARN_HRT_TRUNCATED
		|| ret == ZINT_WARN_INVALID_OPTION
		|| ret == ZINT_WARN_USES_ECI
		|| ret == ZINT_WARN_NONCOMPLIANT;
}

bool zintEncodeToVectorRects(int symbology, const QString &data, bool showHrt, ZintVectorResult &out, QString &outErr) {
	out = ZintVectorResult{};
	outErr.clear();

	const QString trimmed = data.trimmed();
	if (trimmed.isEmpty()) {
		outErr = QStringLiteral("Barcode: content is empty.");
		return false;
	}

	zint_symbol *symbol = ZBarcode_Create();
	if (!symbol) {
		outErr = QStringLiteral("Barcode: failed to initialize encoder.");
		return false;
	}

	symbol->symbology = symbology;
	symbol->input_mode = UNICODE_MODE;
	symbol->show_hrt = showHrt ? 1 : 0;

	// We want the raw symbol (modules/bars only). LaserApp adds quiet zones itself.
	symbol->output_options |= BARCODE_NO_QUIET_ZONES;
	symbol->whitespace_width = 0;
	symbol->whitespace_height = 0;
	symbol->border_width = 0;

	const QByteArray utf8 = trimmed.toUtf8();
	const int ret = ZBarcode_Encode_and_Buffer_Vector(
		symbol,
		reinterpret_cast<const unsigned char *>(utf8.constData()),
		utf8.size(),
		0);

	if (!zintIsSuccessOrWarning(ret) || symbol->vector == nullptr) {
		outErr = QString::fromUtf8(symbol->errtxt).trimmed();
		if (outErr.isEmpty()) {
			outErr = QStringLiteral("Barcode: encoder failed.");
		}
		ZBarcode_Delete(symbol);
		return false;
	}

	out.logicalSize = QSizeF(symbol->vector->width, symbol->vector->height);
	out.humanReadable = QString::fromUtf8(reinterpret_cast<const char *>(symbol->text)).trimmed();

	for (zint_vector_rect *r = symbol->vector->rectangles; r != nullptr; r = r->next) {
		// Foreground is -1. (Some vector backends may emit color indices; we only keep foreground.)
		if (r->colour != -1 && r->colour != 0) {
			continue;
		}
		out.rects.push_back(QRectF(r->x, r->y, r->width, r->height));
	}

	ZBarcode_Delete(symbol);

	if (out.logicalSize.width() <= 0.0 || out.logicalSize.height() <= 0.0 || out.rects.isEmpty()) {
		outErr = QStringLiteral("Barcode: encoder produced no geometry.");
		return false;
	}

	return true;
}
