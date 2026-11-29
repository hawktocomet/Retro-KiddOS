/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#pragma once

#include <algorithm>
#include <array>
#include <cstdlib>

namespace KiddosUI {

class LibraryGrid {
public:
    explicit LibraryGrid(int itemCount = 4) {
        setItemCount(itemCount);
    }

    int selected() const { return selected_; }
    int& selectedRef() { return selected_; }
    int itemCount() const { return itemCount_; }

    void setItemCount(int count) {
        itemCount_ = std::clamp(count, 0, 4);
        occupied_.fill(false);
        for (int i = 0; i < itemCount_; ++i)
            occupied_[static_cast<std::size_t>(i)] = true;
        normalizeSelection();
    }

    void setOccupied(const std::array<bool, 4>& occupied) {
        occupied_ = occupied;
        itemCount_ = 0;
        for (bool available : occupied_) {
            if (available)
                ++itemCount_;
        }
        normalizeSelection();
    }

    bool isOccupied(int index) const {
        return index >= 0 && index < 4 &&
               occupied_[static_cast<std::size_t>(index)];
    }

    void select(int index) {
        if (isOccupied(index)) {
            selected_ = index;
            return;
        }

        const int target = std::clamp(index, 0, 3);
        int bestIndex = -1;
        int bestDistance = 5;

        for (int i = 0; i < 4; ++i) {
            if (!isOccupied(i))
                continue;

            const int distance = std::abs(i - target);
            if (distance < bestDistance) {
                bestIndex = i;
                bestDistance = distance;
            }
        }

        selected_ = bestIndex >= 0 ? bestIndex : 0;
    }

    void moveUp()    { moveInDirection(-1, 0); }
    void moveDown()  { moveInDirection(1, 0); }
    void moveLeft()  { moveInDirection(0, -1); }
    void moveRight() { moveInDirection(0, 1); }

    static int movedSelection(
        const std::array<bool, 4>& occupied,
        int selectedIndex,
        int delta) {
        LibraryGrid grid;
        grid.setOccupied(occupied);
        grid.select(selectedIndex);

        switch (delta) {
            case -2: grid.moveUp(); break;
            case  2: grid.moveDown(); break;
            case -1: grid.moveLeft(); break;
            case  1: grid.moveRight(); break;
            default: break;
        }

        return grid.selected();
    }

private:
    void moveInDirection(int rowDelta, int columnDelta) {
        const int targetRow = selected_ / 2 + rowDelta;
        const int targetColumn = selected_ % 2 + columnDelta;

        if (targetRow < 0 || targetRow >= 2 ||
            targetColumn < 0 || targetColumn >= 2)
            return;

        const int adjacent = targetRow * 2 + targetColumn;
        if (isOccupied(adjacent)) {
            selected_ = adjacent;
            return;
        }

        int bestIndex = -1;
        int bestDistance = 5;
        int bestDirection = -5;

        for (int i = 0; i < 4; ++i) {
            if (!isOccupied(i) || i == selected_)
                continue;

            const int row = i / 2;
            const int column = i % 2;
            const int distance =
                std::abs(row - targetRow) +
                std::abs(column - targetColumn);
            const int direction =
                (row - selected_ / 2) * rowDelta +
                (column - selected_ % 2) * columnDelta;

            if (distance < bestDistance ||
                (distance == bestDistance && direction > bestDirection)) {
                bestIndex = i;
                bestDistance = distance;
                bestDirection = direction;
            }
        }

        if (bestIndex >= 0)
            selected_ = bestIndex;
    }

    void normalizeSelection() {
        if (isOccupied(selected_))
            return;

        for (int i = 0; i < 4; ++i) {
            if (isOccupied(i)) {
                selected_ = i;
                return;
            }
        }

        selected_ = 0;
    }

    std::array<bool, 4> occupied_{{true, true, true, true}};
    int itemCount_ = 4;
    int selected_ = 0;
};

} // namespace KiddosUI
