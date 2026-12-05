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
    KiddosUI::ArtworkTileCaption captions[4]{};
    for (int i = 0; i < 4; ++i)
        captions[i] = {ui.movieLabels[i].texture,
                       ui.movieLabels[i].w, ui.movieLabels[i].h};
    drawCollectionHeader(ui, "MOVIES", pageStart,
                         static_cast<int>(movieList.size()));
    KiddosUI::drawArtworkGrid(r, ui.movieImages, captions, pageStart,
        static_cast<int>(movieList.size()),
        ui.mediaBrowser->movies.selectedRow, ui.homeSelectionFrame);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
