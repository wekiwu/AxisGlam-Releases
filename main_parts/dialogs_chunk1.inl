
// Full chunk extracted from main.cpp: traceSelectedImage and offsetSelection
void traceSelectedImage() {
	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Trace requires structured edit (simple SVG).", 2500);
		return;
	}
	const QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.size() != 1) {
		statusBar()->showMessage("Select exactly one image to trace.", 2500);
		return;
	}
	const int idx = selected[0];
	if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
		return;
	}
	const laserapp::SvgShape &shape = structuredDoc_->shapes[idx];
	if (shape.type != laserapp::SvgShapeType::Image) {
		statusBar()->showMessage("Selected shape is not an image.", 2500);
		return;
	}

	QDialog dlg(this);
	dlg.setWindowTitle("Trace Image");
	auto *form = new QFormLayout(&dlg);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto *modeCombo = new QComboBox(&dlg);
	modeCombo->addItem("Black / White", 0);
	modeCombo->addItem("Multi-color", 1);
	modeCombo->setCurrentIndex(0);
	form->addRow("Mode", modeCombo);

	auto *thrRow = new QWidget(&dlg);
	auto *thrLayout = new QHBoxLayout(thrRow);
	thrLayout->setContentsMargins(0, 0, 0, 0);
	auto *thresholdSlider = new QSlider(Qt::Horizontal, thrRow);
	thresholdSlider->setRange(0, 255);
	thresholdSlider->setValue(128);
	auto *thresholdSpin = new QSpinBox(thrRow);
	thresholdSpin->setRange(0, 255);
	thresholdSpin->setValue(128);
	thrLayout->addWidget(thresholdSlider, 1);
	thrLayout->addWidget(thresholdSpin);
	form->addRow("Threshold", thrRow);
	QObject::connect(thresholdSlider, &QSlider::valueChanged, thresholdSpin, &QSpinBox::setValue);
	QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), thresholdSlider, &QSlider::setValue);

	auto *invert = new QCheckBox("Invert", &dlg);
	invert->setChecked(false);
	form->addRow("", invert);

	auto *despeckleSpin = new QSpinBox(&dlg);
	despeckleSpin->setRange(0, 500000);
	despeckleSpin->setValue(25);
	despeckleSpin->setToolTip("Remove small islands. 0 disables. Value is minimum component area in pixels.");
	form->addRow("Despeckle (min px)", despeckleSpin);

	auto *mcRow = new QWidget(&dlg);
	auto *mcLayout = new QHBoxLayout(mcRow);
	mcLayout->setContentsMargins(0, 0, 0, 0);
	auto *colorsSpin = new QSpinBox(mcRow);
	colorsSpin->setRange(2, 12);
	colorsSpin->setValue(4);
	auto *ignoreBackground = new QCheckBox("Ignore near-white", mcRow);
	ignoreBackground->setChecked(true);
	ignoreBackground->setToolTip("Skips near-white pixels when choosing colors and tracing.");
	mcLayout->addWidget(colorsSpin);
	mcLayout->addWidget(ignoreBackground);
	mcLayout->addStretch(1);
	form->addRow("Colors", mcRow);

	auto *previewEnabled = new QCheckBox("Preview", &dlg);
	previewEnabled->setChecked(true);
	form->addRow("", previewEnabled);

	auto *simpRow = new QWidget(&dlg);
	auto *simpLayout = new QHBoxLayout(simpRow);
	simpLayout->setContentsMargins(0, 0, 0, 0);
	auto *simplifySlider = new QSlider(Qt::Horizontal, simpRow);
	// 0..1000 => 0.000..10.000mm
	simplifySlider->setRange(0, 1000);
	simplifySlider->setValue(25); // 0.25mm
	auto *simplifySpin = new QDoubleSpinBox(simpRow);
	simplifySpin->setRange(0.0, 10.0);
	simplifySpin->setDecimals(3);
	simplifySpin->setSingleStep(0.05);
	simplifySpin->setValue(0.25);
	simplifySpin->setSuffix(" mm");
	simpLayout->addWidget(simplifySlider, 1);
	simpLayout->addWidget(simplifySpin);
	form->addRow("Simplify", simpRow);
	QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, [simplifySpin](int v) {
		QSignalBlocker b(*simplifySpin);
		simplifySpin->setValue(double(v) / 100.0);
	});
	QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [simplifySlider](double v) {
		QSignalBlocker b(*simplifySlider);
		simplifySlider->setValue(int(std::lround(v * 100.0)));
	});

	auto *outerOnly = new QCheckBox("Outer shapes only", &dlg);
	outerOnly->setChecked(true);
	form->addRow("", outerOnly);

	auto *offsetAfter = new QCheckBox("Offset traced outline", &dlg);
	offsetAfter->setChecked(false);
	form->addRow("", offsetAfter);

	auto *offsetDistRow = new QWidget(&dlg);
	auto *offsetDistLayout = new QHBoxLayout(offsetDistRow);
	offsetDistLayout->setContentsMargins(0, 0, 0, 0);
	auto *offsetDistSlider = new QSlider(Qt::Horizontal, offsetDistRow);
	// -50.0..50.0 mm in 0.1mm steps
	offsetDistSlider->setRange(-500, 500);
	offsetDistSlider->setValue(0);
	auto *offsetDistSpin = new QDoubleSpinBox(offsetDistRow);
	offsetDistSpin->setDecimals(3);
	offsetDistSpin->setRange(-50.0, 50.0);
	offsetDistSpin->setSingleStep(0.1);
	offsetDistSpin->setValue(0.0);
	offsetDistSpin->setSuffix(" mm");
	offsetDistLayout->addWidget(offsetDistSlider, 1);
	offsetDistLayout->addWidget(offsetDistSpin);
	form->addRow("Offset", offsetDistRow);
	QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, [offsetDistSpin](int v) {
		QSignalBlocker b(*offsetDistSpin);
		offsetDistSpin->setValue(double(v) / 10.0);
	});
	QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [offsetDistSlider](double v) {
		QSignalBlocker b(*offsetDistSlider);
		offsetDistSlider->setValue(int(std::lround(v * 10.0)));
	});

	auto *cornerStyleCombo = new QComboBox(&dlg);
	cornerStyleCombo->addItems({"Miter", "Bevel", "Round"});
	form->addRow("Corners", cornerStyleCombo);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	QImage src = loadImageFromHref(shape.href);
	src = applyImageCropIfEnabled(std::move(src), shape);
	if (src.isNull()) {
		QMessageBox::warning(this, "Trace Image", "Failed to load image for tracing.");
		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
		return;
	}
	// Avoid pathological tracing times on large rasters.
	constexpr int kMaxTraceDim = 800;
	if (src.width() > kMaxTraceDim || src.height() > kMaxTraceDim) {
		src = src.scaled(kMaxTraceDim, kMaxTraceDim, Qt::KeepAspectRatio, Qt::FastTransformation);
	}
	const QImage img = src.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull() || img.width() <= 1 || img.height() <= 1) {
		QMessageBox::warning(this, "Trace Image", "Image is empty or too small to trace.");
		return;
	}

	const QRectF r = shape.rect.normalized();
	if (r.width() <= 0.0 || r.height() <= 0.0) {
		QMessageBox::warning(this, "Trace Image", "Image has non-positive SVG width/height.");
		return;
	}

	const int w = img.width();
	const int h = img.height();
	QVector<quint8> inside;
	inside.resize(w * h);
	// Live preview plumbing. This vector always represents the *output* paths.
	QVector<QPainterPath> previewPaths;
	QVector<QColor> previewPathColors;
	auto recomputeTracePreview = [&]() {
		previewPaths.clear();
		previewPathColors.clear();
		const bool doPreview = previewEnabled->isChecked();
		const int thr = thresholdSpin->value();
		const bool inv = invert->isChecked();
		const int despeckleMinPx = despeckleSpin->value();
		const double simpMm = simplifySpin->value();
		const bool outerOnlyEnabled = outerOnly->isChecked();
		const bool offsetEnabled = offsetAfter->isChecked();
		const double offsetMm = offsetDistSpin->value();
		const bool multiColor = (modeCombo->currentIndex() == 1);
		const int numColors = colorsSpin->value();
		const bool ignoreBg = ignoreBackground->isChecked();
		CornerStyle cornerStyle = CornerStyle::Miter;
		switch (cornerStyleCombo->currentIndex()) {
			case 1: cornerStyle = CornerStyle::Bevel; break;
			case 2: cornerStyle = CornerStyle::Round; break;
			default: cornerStyle = CornerStyle::Miter; break;
		}

		auto despeckleMask = [&](QVector<quint8> &mask, int minAreaPx) {
			if (minAreaPx <= 0) return;
			QVector<qint32> comp;
			comp.resize(w * h);
			std::fill(comp.begin(), comp.end(), -1);
			QVector<int> q;
			q.reserve(4096);
			int nextId = 0;
			QVector<int> area;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const int start = y * w + x;
					if (!mask[start] || comp[start] != -1) continue;
					q.clear();
					q.push_back(start);
					comp[start] = nextId;
					int a = 0;
					for (int qi = 0; qi < q.size(); ++qi) {
						const int p = q[qi];
						++a;
						const int px = p % w;
						const int py = p / w;
						for (int dy = -1; dy <= 1; ++dy) {
							for (int dx = -1; dx <= 1; ++dx) {
								if (dx == 0 && dy == 0) continue;
								const int nx = px + dx;
								const int ny = py + dy;
								if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
								const int ni = ny * w + nx;
								if (!mask[ni] || comp[ni] != -1) continue;
								comp[ni] = nextId;
								q.push_back(ni);
							}
						}
					}
					area.push_back(a);
					++nextId;
				}
			}
			if (area.isEmpty()) return;
			for (int i = 0; i < w * h; ++i) {
				const int cid = comp[i];
				if (cid < 0) continue;
				if (area[cid] < minAreaPx) mask[i] = 0;
			}
		};

		auto traceMaskToPaths = [&](QVector<quint8> mask, const QColor &pathColor) {
			despeckleMask(mask, despeckleMinPx);
			auto inAt = [&](int x, int y) -> bool {
				if (x < 0 || y < 0 || x >= w || y >= h) {
					return false;
				}
				return mask[y * w + x] != 0;
			};

			struct Seg { quint64 a; quint64 b; };
			QVector<Seg> segments;
			segments.reserve((w - 1) * (h - 1));
			auto keyOf = [](int x2, int y2) -> quint64 {
				return (quint64(quint32(x2)) << 32) | quint32(y2);
			};
			auto addSeg = [&](int ax2, int ay2, int bx2, int by2) {
				Seg s{keyOf(ax2, ay2), keyOf(bx2, by2)};
				segments.push_back(s);
			};

			for (int y = 0; y < h - 1; ++y) {
				for (int x = 0; x < w - 1; ++x) {
					const bool a = inAt(x, y);
					const bool b = inAt(x + 1, y);
					const bool c = inAt(x + 1, y + 1);
					const bool d = inAt(x, y + 1);
					const int idx4 = (a ? 1 : 0) | (b ? 2 : 0) | (c ? 4 : 0) | (d ? 8 : 0);
					if (idx4 == 0 || idx4 == 15) {
						continue;
					}
					const int x2 = x * 2;
					const int y2 = y * 2;
					const int topx = x2 + 1;
					const int topy = y2;
					const int rightx = x2 + 2;
					const int righty = y2 + 1;
					const int botx = x2 + 1;
					const int boty = y2 + 2;
					const int leftx = x2;
					const int lefty = y2 + 1;
					switch (idx4) {
						case 1:  addSeg(leftx, lefty, topx, topy); break;
						case 2:  addSeg(topx, topy, rightx, righty); break;
						case 3:  addSeg(leftx, lefty, rightx, righty); break;
						case 4:  addSeg(rightx, righty, botx, boty); break;
						case 5:
							// Ambiguous (checkerboard). Use a stable tie-breaker to reduce stitching artifacts.
							if (((x + y) & 1) == 0) {
								addSeg(leftx, lefty, topx, topy);
								addSeg(rightx, righty, botx, boty);
							} else {
								addSeg(topx, topy, rightx, righty);
								addSeg(leftx, lefty, botx, boty);
							}
							break;
						case 6:  addSeg(topx, topy, botx, boty); break;
						case 7:  addSeg(leftx, lefty, botx, boty); break;
						case 8:  addSeg(leftx, lefty, botx, boty); break;
						case 9:  addSeg(topx, topy, botx, boty); break;
						case 10:
							// Ambiguous (checkerboard). Use a stable tie-breaker to reduce stitching artifacts.
							if (((x + y) & 1) == 0) {
								addSeg(topx, topy, rightx, righty);
								addSeg(leftx, lefty, botx, boty);
							} else {
								addSeg(leftx, lefty, topx, topy);
								addSeg(rightx, righty, botx, boty);
							}
							break;
						case 11: addSeg(rightx, righty, botx, boty); break;
						case 12: addSeg(leftx, lefty, rightx, righty); break;
						case 13: addSeg(topx, topy, rightx, righty); break;
						case 14: addSeg(leftx, lefty, topx, topy); break;
						default: break;
					}
				}
			}
			if (segments.isEmpty()) {
				return;
			}

			QHash<quint64, QVector<quint64>> adj;
			adj.reserve(segments.size() * 2);
			QHash<quint64, QHash<quint64, int>> edgeCount;
			for (const Seg &s : segments) {
				adj[s.a].push_back(s.b);
				adj[s.b].push_back(s.a);
				edgeCount[s.a][s.b] += 1;
				edgeCount[s.b][s.a] += 1;
			}
			auto takeEdge = [&](quint64 u, quint64 v) -> bool {
				auto itU = edgeCount.find(u);
				if (itU == edgeCount.end()) {
					return false;
				}
				auto itUV = itU->find(v);
				if (itUV == itU->end() || itUV.value() <= 0) {
					return false;
				}
				itUV.value() -= 1;
				auto itV = edgeCount.find(v);
				if (itV != edgeCount.end()) {
					auto itVU = itV->find(u);
					if (itVU != itV->end()) {
						itVU.value() -= 1;
					}
				}
				return true;
			};
			auto hasUnusedFrom = [&](quint64 u) -> bool {
				auto itU = edgeCount.find(u);
				if (itU == edgeCount.end()) {
					return false;
				}
				for (auto it = itU->begin(); it != itU->end(); ++it) {
					if (it.value() > 0) {
						return true;
					}
				}
				return false;
			};

			QVector<QPolygonF> polygons;
			polygons.reserve(64);
			for (auto it = adj.begin(); it != adj.end(); ++it) {
				const quint64 start = it.key();
				while (hasUnusedFrom(start)) {
					quint64 next = 0;
					for (quint64 cand : adj[start]) {
						if (edgeCount[start].value(cand, 0) > 0) { next = cand; break; }
					}
					if (next == 0) break;
					QVector<quint64> chain;
					chain.reserve(256);
					chain.push_back(start);
					quint64 prev = start;
					quint64 cur = next;
					takeEdge(prev, cur);
					chain.push_back(cur);
					int guard = segments.size() + 10;
					while (guard-- > 0) {
						if (cur == start) break;
						quint64 chosen = 0;
						for (quint64 cand : adj[cur]) {
							if (cand == prev) continue;
							if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }
						}
						if (chosen == 0) {
							for (quint64 cand : adj[cur]) {
								if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }
							}
						}
						if (chosen == 0) break;
						prev = cur;
						cur = chosen;
						takeEdge(prev, cur);
						chain.push_back(cur);
					}
					// Only accept closed loops; force-closing open chains creates long stray lines.
					if (chain.size() < 4) continue;
					if (chain.last() != start) continue;

					QPolygonF poly;
					poly.reserve(chain.size());
					for (quint64 k : chain) {
						const int x2p = int((k >> 32) & 0xFFFFFFFFu);
						const int y2p = int(k & 0xFFFFFFFFu);
						const double xf = double(x2p) * 0.5;
						const double yf = double(y2p) * 0.5;
						const double lx = r.left() + (xf / double(w)) * r.width();
						const double ly = r.top() + (yf / double(h)) * r.height();
						poly.push_back(mapImageLocalToSvgScene(shape, QPointF(lx, ly)));
					}
					if (poly.first() != poly.last()) poly.push_back(poly.first());
					QPolygonF simp = rdpSimplify(poly, simpMm);
					if (simp.size() < 4) continue;
					polygons.push_back(simp);
				}
			}

			if (polygons.isEmpty()) {
				return;
			}
			if (outerOnlyEnabled) {
				polygons = keepOuterPolygonsOnly(polygons);
				if (polygons.isEmpty()) return;
			}

			for (const QPolygonF &simp : polygons) {
				if (simp.size() < 4) continue;
				if (!offsetEnabled) {
					QPainterPath p;
					p.moveTo(simp.first());
					for (int i = 1; i < simp.size(); ++i) p.lineTo(simp[i]);
					p.closeSubpath();
					previewPaths.push_back(p);
					previewPathColors.push_back(pathColor);
					continue;
				}
				if (qFuzzyIsNull(offsetMm)) {
					continue;
				}
				QPolygonF base = simp;
				if (!base.isEmpty() && base.first() == base.last()) {
					base.removeLast();
				}
				QPolygonF off = offsetClosedPolygon(base, offsetMm, cornerStyle);
				if (off.size() < 3) continue;
				off.push_back(off.first());
				QPolygonF simpOff = rdpSimplify(off, simpMm);
				if (simpOff.size() < 4) continue;
				QPainterPath p;
				p.moveTo(simpOff.first());
				for (int i = 1; i < simpOff.size(); ++i) p.lineTo(simpOff[i]);
				p.closeSubpath();
				previewPaths.push_back(p);
				previewPathColors.push_back(pathColor);
			}
		};

		if (!multiColor) {
			// Build inside mask (binary).
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const QRgb px = img.pixel(x, y);
					const int a = qAlpha(px);
					if (a <= 8) {
						inside[y * w + x] = 0;
						continue;
					}
					const int g = qGray(px);
					const bool in = inv ? (g > thr) : (g < thr);
					inside[y * w + x] = in ? 1 : 0;
				}
			}
			traceMaskToPaths(inside, offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220));
			if (!doPreview) {
				preview_->clearExternalPreview(&dlg, "trace");
				return;
			}
			QPainterPath combined;
			for (const QPainterPath &p : previewPaths) combined.addPath(p);
			preview_->setExternalPreview(&dlg, QStringLiteral("trace"), QVector<QPainterPath>{combined}, QVector<QColor>{ offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220) }, true);
			return;
		}

		// Multi-color tracing.
		QVector<QRgb> samples;
		samples.reserve(20000);
		const int stride = qMax(1, qMin(w, h) / 200);
		for (int y = 0; y < h; y += stride) {
			for (int x = 0; x < w; x += stride) {
				const QRgb px = img.pixel(x, y);
				if (qAlpha(px) <= 8) continue;
				const int g = qGray(px);
				if (ignoreBg && g >= 245) continue;
				samples.push_back(px);
				if (samples.size() >= 20000) break;
			}
			if (samples.size() >= 20000) break;
		}
		if (samples.size() < 4) {
			if (doPreview) preview_->clearExternalPreview(&dlg, "trace");
			return;
		}
		const int k = qBound(2, numColors, 12);
		struct Cent { double r; double g; double b; };
		QVector<Cent> cents;
		cents.resize(k);
		for (int i = 0; i < k; ++i) {
			const QRgb px = samples[(i * samples.size()) / k];
			cents[i] = Cent{double(qRed(px)), double(qGreen(px)), double(qBlue(px))};
		}
		auto dist2 = [](double r, double g, double b, const Cent &c) -> double {
			const double dr = r - c.r;
			const double dg = g - c.g;
			const double db = b - c.b;
			return dr * dr + dg * dg + db * db;
		};
		for (int iter = 0; iter < 8; ++iter) {
			QVector<double> sr(k, 0.0), sg(k, 0.0), sb(k, 0.0);
			QVector<int> cnt(k, 0);
			for (const QRgb px : samples) {
				const double r0 = double(qRed(px));
				const double g0 = double(qGreen(px));
				const double b0 = double(qBlue(px));
				int best = 0;
				double bestD = dist2(r0, g0, b0, cents[0]);
				for (int j = 1; j < k; ++j) {
					const double d = dist2(r0, g0, b0, cents[j]);
					if (d < bestD) { bestD = d; best = j; }
				}
				sr[best] += r0;
				sg[best] += g0;
				sb[best] += b0;
				cnt[best] += 1;
			}
			for (int j = 0; j < k; ++j) {
				if (cnt[j] <= 0) continue;
				cents[j].r = sr[j] / double(cnt[j]);
				cents[j].g = sg[j] / double(cnt[j]);
				cents[j].b = sb[j] / double(cnt[j]);
			}
		}

		QVector<quint8> labels;
		labels.resize(w * h);
		QVector<quint8> valid;
		valid.resize(w * h);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int i = y * w + x;
				const QRgb px = img.pixel(x, y);
				if (qAlpha(px) <= 8) { valid[i] = 0; labels[i] = 0; continue; }
				const int g = qGray(px);
				if (ignoreBg && g >= 245) { valid[i] = 0; labels[i] = 0; continue; }
				const double r0 = double(qRed(px));
				const double g0 = double(qGreen(px));
				const double b0 = double(qBlue(px));
				int best = 0;
				double bestD = dist2(r0, g0, b0, cents[0]);
				for (int j = 1; j < k; ++j) {
					const double d = dist2(r0, g0, b0, cents[j]);
					if (d < bestD) { bestD = d; best = j; }
				}
				valid[i] = 1;
				labels[i] = quint8(best);
			}
		}

		QVector<QPainterPath> byColor;
		QVector<QColor> byColorColors;
		byColor.resize(k);
		byColorColors.reserve(k);
		for (int j = 0; j < k; ++j) {
			const QColor c(int(std::lround(cents[j].r)), int(std::lround(cents[j].g)), int(std::lround(cents[j].b)));
			byColorColors.push_back(c);
		}
		for (int j = 0; j < k; ++j) {
			QVector<quint8> mask;
			mask.resize(w * h);
			for (int i = 0; i < w * h; ++i) {
				mask[i] = (valid[i] && labels[i] == j) ? 1 : 0;
			}
			const QColor c = byColorColors[j];
			traceMaskToPaths(mask, c);
		}
		if (!doPreview) {
			preview_->clearExternalPreview(&dlg, "trace");
			return;
		}
		// Build per-color combined paths for preview.
		QVector<QPainterPath> combinedByColor;
		combinedByColor.resize(k);
		for (int i = 0; i < previewPaths.size(); ++i) {
			const QColor c = (i < previewPathColors.size()) ? previewPathColors[i] : QColor(0, 200, 220);
			int best = 0;
			double bestD = dist2(c.red(), c.green(), c.blue(), cents[0]);
			for (int j = 1; j < k; ++j) {
				const double d = dist2(c.red(), c.green(), c.blue(), cents[j]);
				if (d < bestD) { bestD = d; best = j; }
			}
			combinedByColor[best].addPath(previewPaths[i]);
		}
		preview_->setExternalPreview(&dlg, QStringLiteral("trace"), combinedByColor, byColorColors, true);
	};

	auto schedulePreview = preview_helpers::makePreviewScheduler(&dlg, [&] {
		recomputeTracePreview();
	}, 150);
	QObject::connect(thresholdSlider, &QSlider::valueChanged, &dlg, schedulePreview);
	QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
	QObject::connect(invert, &QCheckBox::toggled, &dlg, schedulePreview);
	QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, schedulePreview);
	QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
	QObject::connect(despeckleSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
	QObject::connect(outerOnly, &QCheckBox::toggled, &dlg, schedulePreview);
	QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&] {
		const bool mc = (modeCombo->currentIndex() == 1);
		thrRow->setEnabled(!mc);
		invert->setEnabled(!mc);
		mcRow->setEnabled(mc);
		schedulePreview();
	});
	QObject::connect(colorsSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
	QObject::connect(ignoreBackground, &QCheckBox::toggled, &dlg, schedulePreview);
	QObject::connect(previewEnabled, &QCheckBox::toggled, &dlg, [&] {
		if (!previewEnabled->isChecked()) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
			return;
		}
		schedulePreview();
	});
	QObject::connect(offsetAfter, &QCheckBox::toggled, &dlg, [&] {
		const bool en = offsetAfter->isChecked();
		offsetDistRow->setEnabled(en);
		cornerStyleCombo->setEnabled(en);
		schedulePreview();
	});
	QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, schedulePreview);
	QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
	QObject::connect(cornerStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);
	QObject::connect(&dlg, &QDialog::finished, &dlg, [this, &dlg](int) {
		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
	});
	offsetDistRow->setEnabled(false);
	cornerStyleCombo->setEnabled(false);
	mcRow->setEnabled(false);

	// Initial preview.
	recomputeTracePreview();

	if (dlg.exec() != QDialog::Accepted) {
		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
		return;
	}

	if (previewPaths.isEmpty()) {
		recomputeTracePreview();
	}
	preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
	if (previewPaths.isEmpty()) {
		statusBar()->showMessage("Trace produced no contours (try adjusting threshold/invert).", 3500);
		return;
	}

	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;
	const int baseLayer = (shape.layerIndex >= 0) ? shape.layerIndex : activeLayerIndex_;
	if (after.layers.isEmpty()) {
		laserapp::SvgLayer l;
		l.name = "Layer 1";
		l.color = Qt::white;
		l.opType = laserapp::LayerOperationType::Cut;
		l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;
		l.powerS = lastGcodeSettings_.powerS;
		l.passes = 1;
		after.layers.push_back(l);
	}
	const int baseLayerClamped = (baseLayer >= 0 && baseLayer < after.layers.size()) ? baseLayer : 0;
	const QString baseName = after.layers[baseLayerClamped].name.trimmed().isEmpty()
		? QString("Layer %1").arg(baseLayerClamped + 1)
		: after.layers[baseLayerClamped].name.trimmed();

	QHash<QRgb, int> layerForColor;
	layerForColor.reserve(16);
	auto ensureLayerForColor = [&](const QColor &c) -> int {
		QColor rgb = c;
		if (!rgb.isValid()) {
			rgb = after.layers[baseLayerClamped].color;
		}
		rgb = rgb.toRgb();
		const QRgb key = rgb.rgb() & 0x00FFFFFF;
		auto it = layerForColor.find(key);
		if (it != layerForColor.end()) {
			return it.value();
		}
		const QString hex = rgb.name(QColor::HexRgb).toUpper();
		const QString traceName = QString("%1 (Trace %2)").arg(baseName, hex);
		const int li = ensureTraceLayerInDoc(after, baseLayerClamped, traceName, rgb);
		layerForColor.insert(key, li);
		return li;
	};
	auto ensureSingleTraceLayer = [&]() -> int {
		const QString traceName = QString("%1 (Trace)").arg(baseName);
		return ensureTraceLayerInDoc(after, baseLayerClamped, traceName, after.layers[baseLayerClamped].color);
	};

	const bool multiColor = (modeCombo->currentIndex() == 1);
	const int traceLayer = multiColor ? -1 : ensureSingleTraceLayer();

	int added = 0;
	for (int i = 0; i < previewPaths.size(); ++i) {
		const QPainterPath &p = previewPaths[i];
		if (p.isEmpty()) continue;
		laserapp::SvgShape outShape;
		outShape.type = laserapp::SvgShapeType::Path;
		outShape.style = shape.style;
		if (multiColor && i < previewPathColors.size()) {
			const QColor c = previewPathColors[i].toRgb();
			outShape.style.stroke = c;
			outShape.style.fill = Qt::transparent;
			outShape.style.fillNone = true;
			outShape.layerIndex = ensureLayerForColor(c);
		} else {
			outShape.layerIndex = traceLayer;
		}
		outShape.translate = QPointF(0, 0);
		outShape.transform = QTransform();
		outShape.path = p;
		after.shapes.push_back(outShape);
		added++;
	}

	if (added == 0) {
		statusBar()->showMessage("Trace produced no paths.", 2500);
		return;
	}

	undoStack_.push(new ReplaceDocumentCommand(this, "Trace Image", before, after));
	statusBar()->showMessage(QString("Traced image into %1 path(s).").arg(added), 3000);
	return;
	// (Old non-preview implementation removed)
}

void offsetSelection() {
	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Offset requires structured edit (simple SVG).", 2500);
		return;
	}
	const QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more closed shapes first.", 2500);
		return;
	}

	QSettings offsetSettings;
	const double lastDistMm = offsetSettings.value(QStringLiteral("Offset/distanceMm"), 1.0).toDouble();
	const double lastSimplifyMm = offsetSettings.value(QStringLiteral("Offset/simplifyMm"), 0.0).toDouble();
	const int lastCornerMode = offsetSettings.value(QStringLiteral("Offset/cornerMode"), 0).toInt();
	const double lastMiterLimit = offsetSettings.value(QStringLiteral("Offset/miterLimit"), 2.0).toDouble();
	const bool lastOuterOnly = offsetSettings.value(QStringLiteral("Offset/outerOnly"), false).toBool();
	const bool lastReplace = offsetSettings.value(QStringLiteral("Offset/replaceOriginals"), false).toBool();
	const bool lastAutoInsideOutside = offsetSettings.value(QStringLiteral("Offset/autoInsideOutside"), false).toBool();

	QDialog dlg(this);
	dlg.setWindowTitle("Offset");
	auto *form = new QFormLayout(&dlg);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto *distRow = new QWidget(&dlg);
	auto *distLayout = new QHBoxLayout(distRow);
	distLayout->setContentsMargins(0, 0, 0, 0);
	auto *distSlider = new QSlider(Qt::Horizontal, distRow);
	// -50.0..50.0 mm in 0.1mm steps
	distSlider->setRange(-500, 500);
	distSlider->setValue(int(std::lround(std::clamp(lastDistMm, -50.0, 50.0) * 10.0)));
	auto *distSpin = new QDoubleSpinBox(distRow);
	distSpin->setDecimals(3);
	distSpin->setRange(-50.0, 50.0);
	distSpin->setSingleStep(0.1);
	distSpin->setValue(std::clamp(lastDistMm, -50.0, 50.0));
	distSpin->setSuffix(" mm");
	const double kerfMm = std::max(0.0, lastGcodeSettings_.kerfWidthMm);
	auto *kerfInsideBtn = new QToolButton(distRow);
	kerfInsideBtn->setText("Inside");
	kerfInsideBtn->setToolTip("Set Distance to -kerf/2 using the machine kerf width.");
	auto *kerfOutsideBtn = new QToolButton(distRow);
	kerfOutsideBtn->setText("Outside");
	kerfOutsideBtn->setToolTip("Set Distance to +kerf/2 using the machine kerf width.");
	auto *kerfAutoBtn = new QToolButton(distRow);
	kerfAutoBtn->setText("Auto");
	kerfAutoBtn->setToolTip("Auto inside/outside: outers go outwards, holes go inwards (uses per-shape nesting).\nAlso sets Distance magnitude to kerf/2.");
	if (kerfMm <= 0.0) {
		kerfInsideBtn->setEnabled(false);
		kerfOutsideBtn->setEnabled(false);
		kerfAutoBtn->setEnabled(false);
		kerfInsideBtn->setToolTip("Set a non-zero machine kerf width first.");
		kerfOutsideBtn->setToolTip("Set a non-zero machine kerf width first.");
		kerfAutoBtn->setToolTip("Set a non-zero machine kerf width first.");
	}
	distLayout->addWidget(distSlider, 1);
	distLayout->addWidget(distSpin);
	distLayout->addWidget(kerfInsideBtn);
	distLayout->addWidget(kerfOutsideBtn);
	distLayout->addWidget(kerfAutoBtn);
	form->addRow("Distance", distRow);
	QObject::connect(distSlider, &QSlider::valueChanged, &dlg, [distSpin](int v) {
		QSignalBlocker b(*distSpin);
		distSpin->setValue(double(v) / 10.0);
	});
	QObject::connect(distSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [distSlider](double v) {
		QSignalBlocker b(*distSlider);
		distSlider->setValue(int(std::lround(v * 10.0)));
	});
	QObject::connect(kerfInsideBtn, &QToolButton::clicked, &dlg, [distSpin, kerfMm] {
		distSpin->setValue(-0.5 * kerfMm);
	});
	QObject::connect(kerfOutsideBtn, &QToolButton::clicked, &dlg, [distSpin, kerfMm] {
		distSpin->setValue(0.5 * kerfMm);
	});
							case 6:  addSeg(topx, topy, botx, boty); break;
							case 7:  addSeg(leftx, lefty, botx, boty); break;
							case 8:  addSeg(leftx, lefty, botx, boty); break;
							case 9:  addSeg(topx, topy, botx, boty); break;
							case 10:
								// Ambiguous (checkerboard). Use a stable tie-breaker to reduce stitching artifacts.
								if (((x + y) & 1) == 0) {
									addSeg(topx, topy, rightx, righty);
									addSeg(leftx, lefty, botx, boty);
								} else {
									addSeg(leftx, lefty, topx, topy);
									addSeg(rightx, righty, botx, boty);
								}
								break;
							case 11: addSeg(rightx, righty, botx, boty); break;
							case 12: addSeg(leftx, lefty, rightx, righty); break;
							case 13: addSeg(topx, topy, rightx, righty); break;
							case 14: addSeg(leftx, lefty, topx, topy); break;
							default: break;
						}
					}
				}
				if (segments.isEmpty()) {
					return;
				}

				QHash<quint64, QVector<quint64>> adj;
				adj.reserve(segments.size() * 2);
				QHash<quint64, QHash<quint64, int>> edgeCount;
				for (const Seg &s : segments) {
					adj[s.a].push_back(s.b);
					adj[s.b].push_back(s.a);
					edgeCount[s.a][s.b] += 1;
					edgeCount[s.b][s.a] += 1;
				}
				auto takeEdge = [&](quint64 u, quint64 v) -> bool {
					auto itU = edgeCount.find(u);
					if (itU == edgeCount.end()) {
						return false;
					}
					auto itUV = itU->find(v);
					if (itUV == itU->end() || itUV.value() <= 0) {
						return false;
					}
					itUV.value() -= 1;
					auto itV = edgeCount.find(v);
					if (itV != edgeCount.end()) {
						auto itVU = itV->find(u);
						if (itVU != itV->end()) {
							itVU.value() -= 1;
						}
					}
					return true;
				};
				auto hasUnusedFrom = [&](quint64 u) -> bool {
					auto itU = edgeCount.find(u);
					if (itU == edgeCount.end()) {
						return false;
					}
					for (auto it = itU->begin(); it != itU->end(); ++it) {
						if (it.value() > 0) {
							return true;
						}
					}
					return false;
				};

				QVector<QPolygonF> polygons;
				polygons.reserve(64);
				for (auto it = adj.begin(); it != adj.end(); ++it) {
					const quint64 start = it.key();
					while (hasUnusedFrom(start)) {
						quint64 next = 0;
						for (quint64 cand : adj[start]) {
							if (edgeCount[start].value(cand, 0) > 0) { next = cand; break; }
						}
						if (next == 0) break;
						QVector<quint64> chain;
						chain.reserve(256);
						chain.push_back(start);
						quint64 prev = start;
						quint64 cur = next;
						takeEdge(prev, cur);
						chain.push_back(cur);
						int guard = segments.size() + 10;
						while (guard-- > 0) {
							if (cur == start) break;
							quint64 chosen = 0;
							for (quint64 cand : adj[cur]) {
								if (cand == prev) continue;
								if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }
							}
							if (chosen == 0) {
								for (quint64 cand : adj[cur]) {
									if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }
								}
							}
							if (chosen == 0) break;
							prev = cur;
							cur = chosen;
							takeEdge(prev, cur);
							chain.push_back(cur);
						}
						// Only accept closed loops; force-closing open chains creates long stray lines.
						if (chain.size() < 4) continue;
						if (chain.last() != start) continue;

						QPolygonF poly;
						poly.reserve(chain.size());
						for (quint64 k : chain) {
							const int x2p = int((k >> 32) & 0xFFFFFFFFu);
							const int y2p = int(k & 0xFFFFFFFFu);
							const double xf = double(x2p) * 0.5;
							const double yf = double(y2p) * 0.5;
							const double lx = r.left() + (xf / double(w)) * r.width();
							const double ly = r.top() + (yf / double(h)) * r.height();
							poly.push_back(mapImageLocalToSvgScene(shape, QPointF(lx, ly)));
						}
						if (poly.first() != poly.last()) poly.push_back(poly.first());
						QPolygonF simp = rdpSimplify(poly, simpMm);
						if (simp.size() < 4) continue;
						polygons.push_back(simp);
					}
				}

				if (polygons.isEmpty()) {
					return;
				}
				if (outerOnlyEnabled) {
					polygons = keepOuterPolygonsOnly(polygons);
					if (polygons.isEmpty()) return;
				}

				for (const QPolygonF &simp : polygons) {
					if (simp.size() < 4) continue;
					if (!offsetEnabled) {
						QPainterPath p;
						p.moveTo(simp.first());
						for (int i = 1; i < simp.size(); ++i) p.lineTo(simp[i]);
						p.closeSubpath();
						previewPaths.push_back(p);
						previewPathColors.push_back(pathColor);
						continue;
					}
					if (qFuzzyIsNull(offsetMm)) {
						continue;
					}
					QPolygonF base = simp;
					if (!base.isEmpty() && base.first() == base.last()) {
						base.removeLast();
					}
					QPolygonF off = offsetClosedPolygon(base, offsetMm, cornerStyle);
					if (off.size() < 3) continue;
					off.push_back(off.first());
					QPolygonF simpOff = rdpSimplify(off, simpMm);
					if (simpOff.size() < 4) continue;
					QPainterPath p;
					p.moveTo(simpOff.first());
					for (int i = 1; i < simpOff.size(); ++i) p.lineTo(simpOff[i]);
					p.closeSubpath();
					previewPaths.push_back(p);
					previewPathColors.push_back(pathColor);
				}
			};

			if (!multiColor) {
				// Build inside mask (binary).
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						const QRgb px = img.pixel(x, y);
						const int a = qAlpha(px);
						if (a <= 8) {
							inside[y * w + x] = 0;
							continue;
						}
						const int g = qGray(px);
						const bool in = inv ? (g > thr) : (g < thr);
						inside[y * w + x] = in ? 1 : 0;
					}
				}
				traceMaskToPaths(inside, offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220));
				if (!doPreview) {
						    preview_->clearExternalPreview(&dlg, "trace");
						return;
				}
				QPainterPath combined;
				for (const QPainterPath &p : previewPaths) combined.addPath(p);
				preview_->setExternalPreview(&dlg, QStringLiteral("trace"), QVector<QPainterPath>{combined}, QVector<QColor>{ offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220) }, true);
				return;
			}

			// Multi-color tracing.
			QVector<QRgb> samples;
			samples.reserve(20000);
			const int stride = qMax(1, qMin(w, h) / 200);
			for (int y = 0; y < h; y += stride) {
				for (int x = 0; x < w; x += stride) {
					const QRgb px = img.pixel(x, y);
					if (qAlpha(px) <= 8) continue;
					const int g = qGray(px);
					if (ignoreBg && g >= 245) continue;
					samples.push_back(px);
					if (samples.size() >= 20000) break;
				}
				if (samples.size() >= 20000) break;
			}
				if (samples.size() < 4) {
				if (doPreview) preview_->clearExternalPreview(&dlg, "trace");
				return;
			}
			const int k = qBound(2, numColors, 12);
			struct Cent { double r; double g; double b; };
			QVector<Cent> cents;
			cents.resize(k);
			for (int i = 0; i < k; ++i) {
				const QRgb px = samples[(i * samples.size()) / k];
				cents[i] = Cent{double(qRed(px)), double(qGreen(px)), double(qBlue(px))};
			}
			auto dist2 = [](double r, double g, double b, const Cent &c) -> double {
				const double dr = r - c.r;
				const double dg = g - c.g;
				const double db = b - c.b;
				return dr * dr + dg * dg + db * db;
			};
			for (int iter = 0; iter < 8; ++iter) {
				QVector<double> sr(k, 0.0), sg(k, 0.0), sb(k, 0.0);
				QVector<int> cnt(k, 0);
				for (const QRgb px : samples) {
					const double r0 = double(qRed(px));
					const double g0 = double(qGreen(px));
					const double b0 = double(qBlue(px));
					int best = 0;
					double bestD = dist2(r0, g0, b0, cents[0]);
					for (int j = 1; j < k; ++j) {
						const double d = dist2(r0, g0, b0, cents[j]);
						if (d < bestD) { bestD = d; best = j; }
					}
					sr[best] += r0;
					sg[best] += g0;
					sb[best] += b0;
					cnt[best] += 1;
				}
				for (int j = 0; j < k; ++j) {
					if (cnt[j] <= 0) continue;
					cents[j].r = sr[j] / double(cnt[j]);
					cents[j].g = sg[j] / double(cnt[j]);
					cents[j].b = sb[j] / double(cnt[j]);
				}
			}

			QVector<quint8> labels;
			labels.resize(w * h);
			QVector<quint8> valid;
			valid.resize(w * h);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const int i = y * w + x;
					const QRgb px = img.pixel(x, y);
					if (qAlpha(px) <= 8) { valid[i] = 0; labels[i] = 0; continue; }
					const int g = qGray(px);
					if (ignoreBg && g >= 245) { valid[i] = 0; labels[i] = 0; continue; }
					const double r0 = double(qRed(px));
					const double g0 = double(qGreen(px));
					const double b0 = double(qBlue(px));
					int best = 0;
					double bestD = dist2(r0, g0, b0, cents[0]);
					for (int j = 1; j < k; ++j) {
						const double d = dist2(r0, g0, b0, cents[j]);
						if (d < bestD) { bestD = d; best = j; }
					}
					valid[i] = 1;
					labels[i] = quint8(best);
				}
			}

			QVector<QPainterPath> byColor;
			QVector<QColor> byColorColors;
			byColor.resize(k);
			byColorColors.reserve(k);
			for (int j = 0; j < k; ++j) {
				const QColor c(int(std::lround(cents[j].r)), int(std::lround(cents[j].g)), int(std::lround(cents[j].b)));
				byColorColors.push_back(c);
			}
			for (int j = 0; j < k; ++j) {
				QVector<quint8> mask;
				mask.resize(w * h);
				for (int i = 0; i < w * h; ++i) {
					mask[i] = (valid[i] && labels[i] == j) ? 1 : 0;
				}
				const QColor c = byColorColors[j];
				traceMaskToPaths(mask, c);
			}
			if (!doPreview) {
				preview_->clearExternalPreview(&dlg, "trace");
				return;
			}
			// Build per-color combined paths for preview.
			QVector<QPainterPath> combinedByColor;
			combinedByColor.resize(k);
			for (int i = 0; i < previewPaths.size(); ++i) {
				const QColor c = (i < previewPathColors.size()) ? previewPathColors[i] : QColor(0, 200, 220);
				int best = 0;
				double bestD = dist2(c.red(), c.green(), c.blue(), cents[0]);
				for (int j = 1; j < k; ++j) {
					const double d = dist2(c.red(), c.green(), c.blue(), cents[j]);
					if (d < bestD) { bestD = d; best = j; }
				}
				combinedByColor[best].addPath(previewPaths[i]);
			}
			preview_->setExternalPreview(&dlg, QStringLiteral("trace"), combinedByColor, byColorColors, true);
		};

		auto schedulePreview = preview_helpers::makePreviewScheduler(&dlg, [&] {
			recomputeTracePreview();
		}, 150);
		QObject::connect(thresholdSlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(invert, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(despeckleSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(outerOnly, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&] {
			const bool mc = (modeCombo->currentIndex() == 1);
			thrRow->setEnabled(!mc);
			invert->setEnabled(!mc);
			mcRow->setEnabled(mc);
			schedulePreview();
		});
		QObject::connect(colorsSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(ignoreBackground, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(previewEnabled, &QCheckBox::toggled, &dlg, [&] {
			if (!previewEnabled->isChecked()) {
				preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
				return;
			}
			schedulePreview();
		});
		QObject::connect(offsetAfter, &QCheckBox::toggled, &dlg, [&] {
			const bool en = offsetAfter->isChecked();
			offsetDistRow->setEnabled(en);
			cornerStyleCombo->setEnabled(en);
			schedulePreview();
		});
		QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(cornerStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);
		QObject::connect(&dlg, &QDialog::finished, &dlg, [this, &dlg](int) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
		});
		offsetDistRow->setEnabled(false);
		cornerStyleCombo->setEnabled(false);
		mcRow->setEnabled(false);

		// Initial preview.
		recomputeTracePreview();

		if (dlg.exec() != QDialog::Accepted) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
			return;
		}

		if (previewPaths.isEmpty()) {
			recomputeTracePreview();
		}
		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
		if (previewPaths.isEmpty()) {
			statusBar()->showMessage("Trace produced no contours (try adjusting threshold/invert).", 3500);
			return;
		}

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		const int baseLayer = (shape.layerIndex >= 0) ? shape.layerIndex : activeLayerIndex_;
		if (after.layers.isEmpty()) {
			laserapp::SvgLayer l;
			l.name = "Layer 1";
			l.color = Qt::white;
			l.opType = laserapp::LayerOperationType::Cut;
			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;
			l.powerS = lastGcodeSettings_.powerS;
			l.passes = 1;
			after.layers.push_back(l);
		}
		const int baseLayerClamped = (baseLayer >= 0 && baseLayer < after.layers.size()) ? baseLayer : 0;
		const QString baseName = after.layers[baseLayerClamped].name.trimmed().isEmpty()
			? QString("Layer %1").arg(baseLayerClamped + 1)
			: after.layers[baseLayerClamped].name.trimmed();

		QHash<QRgb, int> layerForColor;
		layerForColor.reserve(16);
		auto ensureLayerForColor = [&](const QColor &c) -> int {
			QColor rgb = c;
			if (!rgb.isValid()) {
				rgb = after.layers[baseLayerClamped].color;
			}
			rgb = rgb.toRgb();
			const QRgb key = rgb.rgb() & 0x00FFFFFF;
			auto it = layerForColor.find(key);
			if (it != layerForColor.end()) {
				return it.value();
			}
			const QString hex = rgb.name(QColor::HexRgb).toUpper();
			const QString traceName = QString("%1 (Trace %2)").arg(baseName, hex);
			const int li = ensureTraceLayerInDoc(after, baseLayerClamped, traceName, rgb);
			layerForColor.insert(key, li);
			return li;
		};
		auto ensureSingleTraceLayer = [&]() -> int {
			const QString traceName = QString("%1 (Trace)").arg(baseName);
			return ensureTraceLayerInDoc(after, baseLayerClamped, traceName, after.layers[baseLayerClamped].color);
		};

		const bool multiColor = (modeCombo->currentIndex() == 1);
		const int traceLayer = multiColor ? -1 : ensureSingleTraceLayer();

		int added = 0;
		for (int i = 0; i < previewPaths.size(); ++i) {
			const QPainterPath &p = previewPaths[i];
			if (p.isEmpty()) continue;
			laserapp::SvgShape outShape;
			outShape.type = laserapp::SvgShapeType::Path;
			outShape.style = shape.style;
			if (multiColor && i < previewPathColors.size()) {
				const QColor c = previewPathColors[i].toRgb();
				outShape.style.stroke = c;
				outShape.style.fill = Qt::transparent;
				outShape.style.fillNone = true;
				outShape.layerIndex = ensureLayerForColor(c);
			} else {
				outShape.layerIndex = traceLayer;
			}
			outShape.translate = QPointF(0, 0);
			outShape.transform = QTransform();
			outShape.path = p;
			after.shapes.push_back(outShape);
			added++;
		}

		if (added == 0) {
			statusBar()->showMessage("Trace produced no paths.", 2500);
			return;
		}

		undoStack_.push(new ReplaceDocumentCommand(this, "Trace Image", before, after));
		statusBar()->showMessage(QString("Traced image into %1 path(s).").arg(added), 3000);
		return;
		// (Old non-preview implementation removed)
	}

	void offsetSelection() {
		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
			statusBar()->showMessage("Offset requires structured edit (simple SVG).", 2500);
			return;
		}
		const QVector<int> selected = preview_->selectedShapeIndices();
		if (selected.isEmpty()) {
			statusBar()->showMessage("Select one or more closed shapes first.", 2500);
			return;
		}

		QSettings offsetSettings;
		const double lastDistMm = offsetSettings.value(QStringLiteral("Offset/distanceMm"), 1.0).toDouble();
		const double lastSimplifyMm = offsetSettings.value(QStringLiteral("Offset/simplifyMm"), 0.0).toDouble();
		const int lastCornerMode = offsetSettings.value(QStringLiteral("Offset/cornerMode"), 0).toInt();
		const double lastMiterLimit = offsetSettings.value(QStringLiteral("Offset/miterLimit"), 2.0).toDouble();
		const bool lastOuterOnly = offsetSettings.value(QStringLiteral("Offset/outerOnly"), false).toBool();
		const bool lastReplace = offsetSettings.value(QStringLiteral("Offset/replaceOriginals"), false).toBool();
		const bool lastAutoInsideOutside = offsetSettings.value(QStringLiteral("Offset/autoInsideOutside"), false).toBool();

		QDialog dlg(this);
		dlg.setWindowTitle("Offset");
		auto *form = new QFormLayout(&dlg);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *distRow = new QWidget(&dlg);
		auto *distLayout = new QHBoxLayout(distRow);
		distLayout->setContentsMargins(0, 0, 0, 0);
		auto *distSlider = new QSlider(Qt::Horizontal, distRow);
		// -50.0..50.0 mm in 0.1mm steps
		distSlider->setRange(-500, 500);
		distSlider->setValue(int(std::lround(std::clamp(lastDistMm, -50.0, 50.0) * 10.0)));
		auto *distSpin = new QDoubleSpinBox(distRow);
		distSpin->setDecimals(3);
		distSpin->setRange(-50.0, 50.0);
		distSpin->setSingleStep(0.1);
		distSpin->setValue(std::clamp(lastDistMm, -50.0, 50.0));
		distSpin->setSuffix(" mm");
		const double kerfMm = std::max(0.0, lastGcodeSettings_.kerfWidthMm);
		auto *kerfInsideBtn = new QToolButton(distRow);
		kerfInsideBtn->setText("Inside");
		kerfInsideBtn->setToolTip("Set Distance to -kerf/2 using the machine kerf width.");
		auto *kerfOutsideBtn = new QToolButton(distRow);
		kerfOutsideBtn->setText("Outside");
		kerfOutsideBtn->setToolTip("Set Distance to +kerf/2 using the machine kerf width.");
		auto *kerfAutoBtn = new QToolButton(distRow);
		kerfAutoBtn->setText("Auto");
		kerfAutoBtn->setToolTip("Auto inside/outside: outers go outwards, holes go inwards (uses per-shape nesting).\nAlso sets Distance magnitude to kerf/2.");
		if (kerfMm <= 0.0) {
			kerfInsideBtn->setEnabled(false);
			kerfOutsideBtn->setEnabled(false);
			kerfAutoBtn->setEnabled(false);
			kerfInsideBtn->setToolTip("Set a non-zero machine kerf width first.");
			kerfOutsideBtn->setToolTip("Set a non-zero machine kerf width first.");
			kerfAutoBtn->setToolTip("Set a non-zero machine kerf width first.");
		}
		distLayout->addWidget(distSlider, 1);
		distLayout->addWidget(distSpin);
		distLayout->addWidget(kerfInsideBtn);
		distLayout->addWidget(kerfOutsideBtn);
		distLayout->addWidget(kerfAutoBtn);
		form->addRow("Distance", distRow);
		QObject::connect(distSlider, &QSlider::valueChanged, &dlg, [distSpin](int v) {
			QSignalBlocker b(*distSpin);
			distSpin->setValue(double(v) / 10.0);
		});
		QObject::connect(distSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [distSlider](double v) {
			QSignalBlocker b(*distSlider);
			distSlider->setValue(int(std::lround(v * 10.0)));
		});
		QObject::connect(kerfInsideBtn, &QToolButton::clicked, &dlg, [distSpin, kerfMm] {
			distSpin->setValue(-0.5 * kerfMm);
		});
		QObject::connect(kerfOutsideBtn, &QToolButton::clicked, &dlg, [distSpin, kerfMm] {
			distSpin->setValue(0.5 * kerfMm);
		});

*** End of file
