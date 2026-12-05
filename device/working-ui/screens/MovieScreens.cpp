// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../services/MovieCatalog.hpp"

void drawMovies(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);

    const auto& movieList = KiddosServices::movies();
    const int pageStart = ui.mediaBrowser->movies.scrollOffset;
    const int slide = artworkPageOffset(ui);
    drawCollectionHeader(ui, "MOVIES", pageStart,
                         static_cast<int>(movieList.size()));
    KiddosUI::drawArtworkGrid(r, ui.movieImages, nullptr, pageStart,
        static_cast<int>(movieList.size()),
        ui.mediaBrowser->movies.selectedRow, ui.homeSelectionFrame, slide);
    KiddosUI::drawArtworkGridCategoryIcons(r, ui.homeIcons[1], pageStart,
        static_cast<int>(movieList.size()), slide);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
