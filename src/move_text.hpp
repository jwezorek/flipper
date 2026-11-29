#pragma once

#include "level_solver.hpp"
#include <QString>

namespace jw {
    inline QString stamp_label(std::size_t index) {
        return QStringLiteral("Stamp %1").arg(index + 1);
    }

    inline QString axial_text(hex_coords cell) {
        return QStringLiteral("q = %1, r = %2").arg(cell.q).arg(cell.r)
            .replace('-', QChar(0x2212));
    }

    inline QString move_text(std::size_t step, const solution_move& move) {
        auto text = QStringLiteral("%1. %2 at (%3)").arg(step + 1)
            .arg(stamp_label(move.stamp), axial_text(move.center));
        if (move.clipped) text += QStringLiteral(" (clipped)");
        return text;
    }
}
