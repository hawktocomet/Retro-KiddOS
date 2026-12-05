// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>

namespace KiddosUI {

class CollectionGrid {
public:
    static constexpr int kPageSize = 4;

    static int pageStart(int selected) {
        return std::max(0, selected / kPageSize) * kPageSize;
    }

    static int pageCell(int selected) {
        return std::max(0, selected) % kPageSize;
    }

    static bool normalize(int& selected, int count) {
        const int previous = selected;
        selected = count <= 0 ? 0 : std::clamp(selected, 0, count - 1);
        return selected != previous;
    }

    // D-pad movement stays within a page except when Left/Right reaches the
    // outer edge. Page changes preserve the row when it exists.
    static bool move(int& selected, int count, int direction) {
        normalize(selected, count);
        if (count <= 0) return false;

        const int original = selected;
        const int start = pageStart(selected);
        const int end = std::min(start + kPageSize, count);
        const int cell = pageCell(selected);
        const int row = cell / 2;
        const int column = cell % 2;

        if (direction == -2 || direction == 2) {
            const int target = selected + direction;
            if (target >= start && target < end) selected = target;
        } else if (direction == 1) {
            if (column == 0 && selected + 1 < end) {
                selected += 1;
            } else if (end < count) {
                const int nextStart = start + kPageSize;
                const int sameRow = nextStart + row * 2;
                selected = sameRow < count ? sameRow : count - 1;
            }
        } else if (direction == -1) {
            if (column == 1 && selected - 1 >= start) {
                selected -= 1;
            } else if (start > 0) {
                const int previousStart = start - kPageSize;
                const int sameRowRight = previousStart + row * 2 + 1;
                selected = sameRowRight < start ? sameRowRight : start - 1;
            }
        }
        return selected != original;
    }

    static bool page(int& selected, int count, int direction) {
        normalize(selected, count);
        if (count <= 0 || (direction != -1 && direction != 1)) return false;

        const int original = selected;
        const int page = pageStart(selected);
        const int nextStart = page + direction * kPageSize;
        if (nextStart < 0 || nextStart >= count) return false;

        const int cell = pageCell(selected);
        const int target = nextStart + cell;
        selected = target < count ? target : count - 1;
        return selected != original;
    }
};

} // namespace KiddosUI
