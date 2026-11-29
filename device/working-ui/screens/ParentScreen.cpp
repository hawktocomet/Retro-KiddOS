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
        const int y = 230 + i * 60;
        SDL_Rect row{90, y - 9, 540, 48};
        if (i == selected) {
            SDL_SetRenderDrawColor(r, 28, 65, 105, 255);
            SDL_RenderFillRect(r, &row);
            SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
            SDL_RenderDrawRect(r, &row);
        }

        if (ui.parentMenuIcons[i]) {
            SDL_Rect icon{112, y - 3, 36, 36};
            SDL_RenderCopy(r, ui.parentMenuIcons[i], nullptr, &icon);
        }

        drawWifiLine(r, ui.labelFont, labels[i], 170, y + 5,
                     {245,248,255,255});
    }
    drawBattery(ui);
    drawText(r, ui.parentFooter, 360, 625);
    SDL_RenderPresent(r);
}


void drawParentSlots(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 90);

    if (!parentCenter.ready()) {
        drawWifiLine(r, ui.labelFont, "SLOT FILE UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, {255,115,115,255});
    } else {
        const auto& slots =
            parentCenter.slots()[static_cast<std::size_t>(parentCenter.category())];
        const auto& items = parentCenter.items();

        for (int i = 0; i < 4; ++i) {
            const int x = (i % 2) ? 370 : 65;
            const int y = (i / 2) ? 380 : 155;
            const SDL_Rect card{x, y, 285, 200};
            const bool selected = i == parentCenter.slotSelection();

            const auto& ref = slots[static_cast<std::size_t>(i)];
            const auto found = std::find_if(
                items.begin(), items.end(),
                [&](const KiddosLibrary::Item& item) {
                    return !ref.empty() &&
                           parentCenter.itemReference(item) == ref;
                });

            const KiddosLibrary::Item* item =
                found == items.end() ? nullptr : &*found;
            const std::string artworkPath =
                item ? item->artwork : std::string();

            if (ui.parentSlotArtworkPaths[i] != artworkPath) {
                if (ui.parentSlotImages[i]) {
                    SDL_DestroyTexture(ui.parentSlotImages[i]);
                    ui.parentSlotImages[i] = nullptr;
                }

                ui.parentSlotArtworkPaths[i] = artworkPath;
                if (!artworkPath.empty()) {
                    ui.parentSlotImages[i] =
                        IMG_LoadTexture(r, artworkPath.c_str());
                    if (!ui.parentSlotImages[i]) {
                        std::fprintf(stderr,
                            "KiddOS: Parent slot artwork unavailable: %s: %s\n",
                            artworkPath.c_str(), IMG_GetError());
                    }
                }
            }

            SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
            SDL_RenderFillRect(r, &card);

            if (selected) {
                SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
                SDL_Rect outline{x - 3, y - 3, 291, 206};
                SDL_RenderDrawRect(r, &outline);
                SDL_RenderDrawRect(r, &card);
            }

            char slotLabel[24];
            std::snprintf(slotLabel, sizeof(slotLabel), "SLOT %d", i + 1);
            drawWifiLine(r, ui.footerFont, slotLabel,
                         x + 14, y + 12, {155,190,230,255});

            const SDL_Rect artworkBox{x + 82, y + 38, 120, 120};
            SDL_SetRenderDrawColor(r, 12, 18, 42, 255);
            SDL_RenderFillRect(r, &artworkBox);

            SDL_Texture* artwork = ui.parentSlotImages[i];
            if (artwork) {
                int imageWidth = 0;
                int imageHeight = 0;
                if (SDL_QueryTexture(artwork, nullptr, nullptr,
                                     &imageWidth, &imageHeight) == 0 &&
                    imageWidth > 0 && imageHeight > 0) {
                    const float scale = std::min(
                        120.0f / imageWidth, 120.0f / imageHeight);
                    const int width = static_cast<int>(imageWidth * scale);
                    const int height = static_cast<int>(imageHeight * scale);
                    SDL_Rect destination{
                        artworkBox.x + (120 - width) / 2,
                        artworkBox.y + (120 - height) / 2,
                        width, height
                    };
                    SDL_RenderCopy(r, artwork, nullptr, &destination);
                }
            } else if (item) {
                drawWifiLine(r, ui.footerFont, "NO ART",
                             x + 119, y + 98, {155,177,215,255});
            } else {
                // Simple plus-shaped placeholder for an empty slot.
                SDL_SetRenderDrawColor(r, 80, 120, 165, 255);
                SDL_RenderDrawLine(r, x + 142, y + 80,
                                   x + 142, y + 116);
                SDL_RenderDrawLine(r, x + 124, y + 98,
                                   x + 160, y + 98);
            }

            std::string title = item ? item->title
                                     : (ref.empty() ? "EMPTY" : "ITEM NOT FOUND");

            auto titleWidth = [&](const std::string& value) {
                int width = 0;
                TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(),
                             &width, nullptr);
                return width;
            };

            if (titleWidth(title) > 255) {
                while (!title.empty() && titleWidth(title + "...") > 255) {
                    std::size_t cut = title.size() - 1;
                    while (cut > 0 &&
                           (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80)
                        --cut;
                    title.resize(cut);
                }
                title += "...";
            }

            int textWidth = titleWidth(title);
            const int textX = x + (285 - textWidth) / 2;
            drawWifiLine(r, ui.parentLibraryFont, title, textX, y + 165,
                         item ? SDL_Color{245,248,255,255}
                              : SDL_Color{155,177,215,255});
        }

        const std::string hint = "D-PAD MOVE   A CHOOSE / REPLACE   B BACK";
        int hintWidth = 0;
        TTF_SizeUTF8(ui.footerFont, hint.c_str(), &hintWidth, nullptr);
        drawWifiLine(r, ui.footerFont, hint,
                     (720 - hintWidth) / 2, 625, {155,177,215,255});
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
        const char* instruction = "CHOOSE AN ITEM FOR THIS SLOT";
        int instructionWidth = 0;
        TTF_SizeUTF8(ui.footerFont, instruction, &instructionWidth, nullptr);
        drawWifiLine(r, ui.footerFont, instruction,
                     645 - instructionWidth, 160, {190,195,210,255});

        SDL_Rect clearRow{65, 190, 590, 44};
        if (parentCenter.librarySelection() == 0) {
            SDL_SetRenderDrawColor(r, 28, 65, 105, 255);
            SDL_RenderFillRect(r, &clearRow);
            SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
            SDL_RenderDrawRect(r, &clearRow);
        } else {
            SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
            SDL_RenderFillRect(r, &clearRow);
        }
        drawWifiLine(r, ui.labelFont, "CLEAR SLOT ASSIGNMENT",
                     84, 205, {255,190,110,255});

        const auto& items = parentCenter.items();
        const int scroll = parentCenter.libraryScroll();

        for (int row = 0; row < 4; ++row) {
            const int itemIndex = scroll + row;
            const bool visible = itemIndex < static_cast<int>(items.size());
            const KiddosLibrary::Item* item =
                visible ? &items[static_cast<std::size_t>(itemIndex)] : nullptr;
            const std::string artworkPath =
                item ? item->artwork : std::string();

            if (ui.parentLibraryArtworkPaths[row] != artworkPath) {
                if (ui.parentLibraryImages[row]) {
                    SDL_DestroyTexture(ui.parentLibraryImages[row]);
                    ui.parentLibraryImages[row] = nullptr;
                }
                ui.parentLibraryArtworkPaths[row] = artworkPath;
                if (!artworkPath.empty()) {
                    ui.parentLibraryImages[row] =
                        IMG_LoadTexture(r, artworkPath.c_str());
                    if (!ui.parentLibraryImages[row]) {
                        std::fprintf(stderr,
                            "KiddOS: Parent Center artwork unavailable: %s: %s\n",
                            artworkPath.c_str(), IMG_GetError());
                    }
                }
            }

            if (!visible) continue;

            const int selection = itemIndex + 1;
            const int y = 244 + row * 84;
            SDL_Rect line{65, y, 590, 78};
            if (selection == parentCenter.librarySelection()) {
                SDL_SetRenderDrawColor(r, 28, 65, 105, 255);
                SDL_RenderFillRect(r, &line);
                SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
                SDL_RenderDrawRect(r, &line);
            } else {
                SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
                SDL_RenderFillRect(r, &line);
            }

            SDL_Rect thumbnail{76, y + 3, 72, 72};
            SDL_SetRenderDrawColor(r, 12, 18, 42, 255);
            SDL_RenderFillRect(r, &thumbnail);

            SDL_Texture* artwork = ui.parentLibraryImages[row];
            if (artwork) {
                int imageWidth = 0;
                int imageHeight = 0;
                if (SDL_QueryTexture(artwork, nullptr, nullptr,
                                     &imageWidth, &imageHeight) == 0 &&
                    imageWidth > 0 && imageHeight > 0) {
                    const float scale = std::min(
                        72.0f / imageWidth, 72.0f / imageHeight);
                    SDL_Rect destination{
                        thumbnail.x + (72 - static_cast<int>(imageWidth * scale)) / 2,
                        thumbnail.y + (72 - static_cast<int>(imageHeight * scale)) / 2,
                        static_cast<int>(imageWidth * scale),
                        static_cast<int>(imageHeight * scale)
                    };
                    SDL_RenderCopy(r, artwork, nullptr, &destination);
                }
            } else {
                drawWifiLine(r, ui.footerFont, "NO ART",
                             82, y + 18, {155,177,215,255});
            }

            std::string title = item->title;
            auto titleWidth = [&](const std::string& value) {
                int width = 0;
                TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(), &width, nullptr);
                return width;
            };

            if (titleWidth(title) > 470) {
                while (!title.empty() && titleWidth(title + "...") > 470) {
                    std::size_t cut = title.size() - 1;
                    while (cut > 0 &&
                           (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80)
                        --cut;
                    title.resize(cut);
                }
                title += "...";
            }

            drawWifiLine(r, ui.parentLibraryFont, title, 160, y + 27,
                         {245,248,255,255});
        }

        char count[64];
        std::snprintf(count, sizeof(count), "%zu ARTWORK-BACKED ITEMS",
                      items.size());
        drawWifiLine(r, ui.footerFont, count, 75, 598,
                     {190,195,210,255});
        const std::string hint = "D-PAD MOVE   A SELECT   B BACK";
        int hintWidth = 0;
        TTF_SizeUTF8(ui.footerFont, hint.c_str(), &hintWidth, nullptr);
        drawWifiLine(r, ui.footerFont, hint,
                     (720 - hintWidth) / 2, 625, {155,177,215,255});
    }

    drawBattery(ui);
    SDL_RenderPresent(r);
}
