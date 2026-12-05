// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../services/TVShowCatalog.hpp"

void drawTVShows(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);

    const auto& shows = KiddosServices::tvShows();
    const int pageStart = ui.mediaBrowser->tvShows.scrollOffset;
    const int slide = artworkPageOffset(ui);
    drawCollectionHeader(ui, "TV SEASONS", pageStart,
                         static_cast<int>(shows.size()));
    KiddosUI::drawArtworkGrid(r, ui.tvImages, nullptr, pageStart,
        static_cast<int>(shows.size()),
        ui.mediaBrowser->tvShows.selectedRow, ui.homeSelectionFrame, slide);
    KiddosUI::drawArtworkGridCategoryIcons(r, ui.homeIcons[3], pageStart,
        static_cast<int>(shows.size()), slide);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
