#pragma once

class MainWindow;

#include <functional>

namespace dialogs_chunk1 {
    extern std::function<void(MainWindow *)> traceSelectedImageImpl;
    extern std::function<void(MainWindow *)> offsetSelectionImpl;

    inline void traceSelectedImage(MainWindow *mw) {
        if (traceSelectedImageImpl) traceSelectedImageImpl(mw);
    }

    inline void offsetSelection(MainWindow *mw) {
        if (offsetSelectionImpl) offsetSelectionImpl(mw);
    }
}
