#include <QtCore/QString>
#include <QtCore/QDebug>
#include "gcode_parser.h"

static bool expect(bool v, const QString &msg) {
    if (!v) {
        qCritical() << "FAIL:" << msg;
        return false;
    }
    qDebug() << "PASS:" << msg;
    return true;
}

int main() {
    bool ok = true;

    // stripParenComments
    {
        const QString in = "G1 X1 (move) Y2 ; tail";
        const QString out = stripGcodeComments(in);
        ok &= expect(out.contains("(move)") == false, "stripGcodeComments removes parentheses content");
    }

    // parseGcodeWords basic
    {
        const QString s = "G1 X10.5 Y-2.0 F1500";
        const GcodeWords w = parseGcodeWords(s);
        ok &= expect(w.g.size() == 1 && std::abs(w.g[0] - 1.0) < 1e-9, "parseGcodeWords finds G1");
        ok &= expect(w.p.contains('X') && std::abs(w.p.value('X') - 10.5) < 1e-9, "parseGcodeWords parses X");
        ok &= expect(w.p.contains('Y') && std::abs(w.p.value('Y') + 2.0) < 1e-9, "parseGcodeWords parses Y negative");
        ok &= expect(w.p.contains('F') && std::abs(w.p.value('F') - 1500.0) < 1e-9, "parseGcodeWords parses F");
    }

    // parseGcodeForPreview basic
    {
        const QString g = "G21\nG90\nG1 X10 Y0 F1000\n; this is a comment\nG1 X10 Y10 (diag)\n";
        const auto segs = parseGcodeForPreview(g);
        ok &= expect(segs.size() >= 2, "parseGcodeForPreview returns multiple segments");
        if (!segs.empty()) {
            ok &= expect(segs[0].a != segs[0].b, "first segment non-zero length");
        }
    }

    qDebug() << (ok ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
    return ok ? 0 : 2;
}
