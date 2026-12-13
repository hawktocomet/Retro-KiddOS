// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../services/MovieCatalog.hpp"

void drawMovies(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);

    const auto& movieList = KiddosServices::movies();
    const int pageStart = ui.mediaBrowser->movies.scrollOffset;
    const int slide = artworkPageOffset(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::Movies);
    KiddosUI::drawArtworkGrid(r, ui.movieImages, nullptr, pageStart,
        static_cast<int>(movieList.size()),
        ui.mediaBrowser->movies.selectedRow, ui.homeSelectionFrame, slide,
        ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    KiddosUI::drawArtworkGridCategoryIcons(r, ui.homeIcons[1], pageStart,
        static_cast<int>(movieList.size()), slide,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 220});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
