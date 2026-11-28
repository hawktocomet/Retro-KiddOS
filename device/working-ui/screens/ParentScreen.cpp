// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../app/ParentCenter.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

void drawParentCenter(UI& ui, int selected) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 92);
    drawText(r, ui.parentHeading, 360, 155);

    const char* labels[6] = {
        "GAMES", "MOVIES", "MUSIC PLAYLISTS", "TV SHOWS",
        "WI-FI SETTINGS", "CHANGE PARENT PIN"
    };
    for (int i = 0; i < 6; ++i) {
        const int y = 205 + i * 57;
        SDL_Rect row{90, y - 7, 540, 45};
        if (i == selected) {
            SDL_SetRenderDrawColor(r, 28, 65, 105, 255);
            SDL_RenderFillRect(r, &row);
            SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
            SDL_RenderDrawRect(r, &row);
        }
        drawWifiLine(r, ui.labelFont, labels[i], 120, y, {245,248,255,255});
    }
    drawBattery(ui);
    drawText(r, ui.parentFooter, 360, 625);
    SDL_RenderPresent(r);
}


void drawParentSlots(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 90);
    drawWifiLine(r, ui.headingFont, parentCenter.categoryName(), 75, 145,
                 {245,248,255,255});

    if (!parentCenter.ready()) {
        drawWifiLine(r, ui.labelFont, "SLOT FILE UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, {255,115,115,255});
    } else {
        for (int i = 0; i < 4; ++i) {
            const int x = (i % 2) ? 375 : 75;
            const int y = (i / 2) ? 375 : 220;
            SDL_Rect tile{x,y,270,125};
            SDL_SetRenderDrawColor(r,28,38,68,255);
            SDL_RenderFillRect(r,&tile);

            if (i == parentCenter.slotSelection()) {
                SDL_SetRenderDrawColor(r,80,190,255,255);
                SDL_Rect outline{x-3,y-3,276,131};
                SDL_RenderDrawRect(r,&outline);
            }

            const auto& ref =
                parentCenter.slots()[static_cast<std::size_t>(parentCenter.category())]
                                    [static_cast<std::size_t>(i)];

            std::string label = "SLOT " + std::to_string(i+1) + " - EMPTY";
            if (!ref.empty()) {
                auto found = std::find_if(
                    parentCenter.items().begin(), parentCenter.items().end(),
                    [&](const KiddosLibrary::Item& item) {
                        return parentCenter.itemReference(item) == ref;
                    });

                label = found == parentCenter.items().end()
                    ? "SLOT " + std::to_string(i+1) + " - ITEM NOT FOUND"
                    : "SLOT " + std::to_string(i+1) + " - " + found->title;
            }

            drawWifiLine(r,ui.labelFont,label,x+12,y+48,{245,248,255,255});
        }

        drawWifiLine(r,ui.footerFont,"A CHOOSE / REPLACE     B BACK",
                     145,625,{190,195,210,255});
    }

    drawBattery(ui);
    SDL_RenderPresent(r);
}

void drawParentLibrary(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 90);
    drawWifiLine(r, ui.headingFont, parentCenter.categoryName(), 75, 145,
                 {245,248,255,255});

    if (!parentCenter.ready()) {
        drawWifiLine(r, ui.labelFont, "SLOT FILE UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, {255,115,115,255});
    } else {
        drawWifiLine(r,ui.footerFont,"0: CLEAR THIS SLOT",
                     75,190,{255,190,110,255});

        const int total = static_cast<int>(parentCenter.items().size()) + 1;
        for (int row = 0; row < 8; ++row) {
            const int index = parentCenter.libraryScroll() + row;
            if (index >= total) break;

            const int y = 225 + row * 45;
            SDL_Rect line{65,y-5,590,38};

            if (index == parentCenter.librarySelection()) {
                SDL_SetRenderDrawColor(r,28,65,105,255);
                SDL_RenderFillRect(r,&line);
                SDL_SetRenderDrawColor(r,80,190,255,255);
                SDL_RenderDrawRect(r,&line);
            }

            const std::string label = index == 0
                ? "CLEAR SLOT ASSIGNMENT"
                : parentCenter.items()[static_cast<std::size_t>(index-1)].title;

            drawWifiLine(r,ui.labelFont,label,82,y,
                index == 0 ? SDL_Color{255,190,110,255}
                           : SDL_Color{245,248,255,255});
        }

        char count[64];
        std::snprintf(count,sizeof(count),"%zu ARTWORK-BACKED ITEMS",
                      parentCenter.items().size());
        drawWifiLine(r,ui.footerFont,count,75,590,{190,195,210,255});
        drawWifiLine(r,ui.footerFont,"A SELECT     B BACK",
                     440,625,{190,195,210,255});
    }

    drawBattery(ui);
    SDL_RenderPresent(r);
}
