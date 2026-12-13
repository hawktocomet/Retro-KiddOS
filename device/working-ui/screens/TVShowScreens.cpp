// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../services/TVShowCatalog.hpp"

void drawTVShows(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);

    const auto& shows = KiddosServices::tvShows();
    const int pageStart = ui.mediaBrowser->tvShows.scrollOffset;
    const int slide = artworkPageOffset(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::TVShows);
    KiddosUI::drawArtworkGrid(r, ui.tvImages, nullptr, pageStart,
        static_cast<int>(shows.size()),
        ui.mediaBrowser->tvShows.selectedRow, ui.homeSelectionFrame, slide,
        ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    KiddosUI::drawArtworkGridCategoryIcons(r, ui.homeIcons[3], pageStart,
        static_cast<int>(shows.size()), slide,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 220});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
