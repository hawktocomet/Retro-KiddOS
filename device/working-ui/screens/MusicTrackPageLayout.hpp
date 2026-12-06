// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

namespace KiddosUI {

constexpr bool musicTrackVisibleInPage(int trackIndex, int pageStart,
                                       int pageSize = 4) {
    return trackIndex >= pageStart && trackIndex < pageStart + pageSize;
}

} // namespace KiddosUI
