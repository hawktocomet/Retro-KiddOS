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
    KiddosUI::ArtworkTileCaption captions[4]{};
    for (int i = 0; i < 4; ++i)
        captions[i] = {ui.tvLabels[i].texture,
                       ui.tvLabels[i].w, ui.tvLabels[i].h};
    drawCollectionHeader(ui, "TV SEASONS", pageStart,
                         static_cast<int>(shows.size()));
    KiddosUI::drawArtworkGrid(r, ui.tvImages, captions, pageStart,
        static_cast<int>(shows.size()),
        ui.mediaBrowser->tvShows.selectedRow, ui.homeSelectionFrame);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
