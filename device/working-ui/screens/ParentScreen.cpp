// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../app/ParentCenter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static void drawParentRoundedRect(SDL_Renderer* r, const SDL_Rect& rect,
                                  int radius) {
    radius = std::max(0, std::min(radius,
        std::min(rect.w, rect.h) / 2));

    for (int row = 0; row < rect.h; ++row) {
        const int edge = std::min(row, rect.h - 1 - row);
        int inset = 0;
        if (edge < radius) {
            const int dy = radius - edge;
            inset = radius - static_cast<int>(
                std::floor(std::sqrt(radius * radius - dy * dy)));
        }
        SDL_RenderDrawLine(r, rect.x + inset, rect.y + row,
                           rect.x + rect.w - 1 - inset, rect.y + row);
    }
}


void drawParentCenter(UI& ui, int selected) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawText(r, ui.parentHeading, 360, 112);

    const char* labels[7] = {
        "GAMES", "MOVIES", "MUSIC PLAYLISTS", "TV SHOWS",
        "WI-FI SETTINGS", "AUDIO SETTINGS", "CHANGE PARENT PIN"
    };
    for (int i = 0; i < 7; ++i) {
        const int y = 180 + i * 68;
        SDL_Rect row{32, y - 9, 656, 56};
        if (i == selected) {
            SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
            drawParentRoundedRect(r, row, 12);
        }

        if (ui.parentMenuIcons[i]) {
            SDL_Rect icon{52, y - 1, 42, 42};
            SDL_RenderCopy(r, ui.parentMenuIcons[i], nullptr, &icon);
        }

        drawTextAt(r, ui.parentLibraryFont, labels[i], 116, y + 8,
                     {245,248,255,255});
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentAudio(UI& ui, int maximum) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "PARENT AUDIO SETTINGS", 92, 112,
               {245,248,255,255});
    drawTextAt(r, ui.parentLibraryFont, "MAXIMUM PLAYBACK VOLUME", 102, 244,
               {190,195,210,255});

    SDL_Rect valueBox{214, 318, 292, 112};
    SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
    drawParentRoundedRect(r, valueBox, 14);
    char value[32];
    std::snprintf(value, sizeof(value), "%d%%", maximum);
    int width = 0;
    TTF_SizeUTF8(ui.headingFont, value, &width, nullptr);
    drawTextAt(r, ui.headingFont, value,
               (720 - width) / 2, 350, {245,248,255,255});

    drawTextAt(r, ui.footerFont,
        "UP/DOWN CHANGE   B BACK", 238, 660,
        {190,195,210,255});
    drawTextAt(r, ui.footerFont,
        "A software setting is not a hearing-safety guarantee.",
        160, 602, {155,177,215,255});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawParentSlots(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "FEATURED SLOTS", 65, 112,
               {245,248,255,255});

    if (!parentCenter.ready()) {
        drawTextAt(r, ui.labelFont, "SLOT FILE UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, {255,115,115,255});
    } else {
        const auto& slots =
            parentCenter.slots()[static_cast<std::size_t>(parentCenter.category())];
        const auto& items = parentCenter.items();

        for (int i = 0; i < 4; ++i) {
            const int x = (i % 2) ? 368 : 32;
            const int y = (i / 2) ? 395 : 155;
            const SDL_Rect card{x, y, 320, 220};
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
            drawParentRoundedRect(r, card, 16);

            if (selected) {
                SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
                drawParentRoundedRect(r, card, 16);
            }

            char slotLabel[24];
            std::snprintf(slotLabel, sizeof(slotLabel), "SLOT %d", i + 1);
            drawTextAt(r, ui.footerFont, slotLabel,
                         x + 14, y + 12, {155,190,230,255});

            const SDL_Rect artworkBox{x + 104, y + 42, 112, 112};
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
                        112.0f / imageWidth, 112.0f / imageHeight);
                    const int width = static_cast<int>(imageWidth * scale);
                    const int height = static_cast<int>(imageHeight * scale);
                    SDL_Rect destination{
                        artworkBox.x + (112 - width) / 2,
                        artworkBox.y + (112 - height) / 2,
                        width, height
                    };
                    SDL_RenderCopy(r, artwork, nullptr, &destination);
                }
            } else if (item) {
                drawTextAt(r, ui.footerFont, "NO ART",
                             x + 137, y + 105, {155,177,215,255});
            } else {
                // Simple plus-shaped placeholder for an empty slot.
                SDL_SetRenderDrawColor(r, 80, 120, 165, 255);
                SDL_RenderDrawLine(r, x + 160, y + 77,
                                   x + 160, y + 119);
                SDL_RenderDrawLine(r, x + 139, y + 98,
                                   x + 181, y + 98);
            }

            std::string title = item ? item->title
                                     : (ref.empty() ? "EMPTY" : "ITEM NOT FOUND");

            auto titleWidth = [&](const std::string& value) {
                int width = 0;
                TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(),
                             &width, nullptr);
                return width;
            };

            if (titleWidth(title) > 288) {
                while (!title.empty() && titleWidth(title + "...") > 288) {
                    std::size_t cut = title.size() - 1;
                    while (cut > 0 &&
                           (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80)
                        --cut;
                    title.resize(cut);
                }
                title += "...";
            }

            int textWidth = titleWidth(title);
            const int textX = x + (320 - textWidth) / 2;
            drawTextAt(r, ui.parentLibraryFont, title, textX, y + 174,
                         item ? SDL_Color{245,248,255,255}
                              : SDL_Color{155,177,215,255});
        }

    }

    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentLibrary(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    const std::string category = parentCenter.categoryName();
    const std::string instruction = "CHOOSE ONE FEATURED ITEM";
    int instructionWidth = 0;
    TTF_SizeUTF8(ui.footerFont, instruction.c_str(), &instructionWidth, nullptr);
    drawTextAt(r, ui.parentLibraryFont, category, 32, 96,
               {245,248,255,255});
    drawTextAt(r, ui.footerFont, instruction, 688 - instructionWidth, 104,
               {190,195,210,255});

    if (!parentCenter.ready()) {
        drawTextAt(r, ui.labelFont, "SLOT FILE UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, {255,115,115,255});
    } else {
        SDL_Rect clearRow{32, 142, 656, 54};
        if (parentCenter.librarySelection() == 0) {
            SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
            drawParentRoundedRect(r, clearRow, 10);
        } else {
            SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
            drawParentRoundedRect(r, clearRow, 10);
        }
        drawTextAt(r, ui.labelFont, "CLEAR FEATURED ITEM",
                     52, 159, {255,190,110,255});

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
            const int y = 208 + row * 112;
            SDL_Rect line{32, y, 656, 108};
            if (selection == parentCenter.librarySelection()) {
                SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
                drawParentRoundedRect(r, line, 12);
            } else {
                SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
                drawParentRoundedRect(r, line, 12);
            }

            SDL_Rect thumbnail{48, y + 6, 96, 96};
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
                        96.0f / imageWidth, 96.0f / imageHeight);
                    SDL_Rect destination{
                        thumbnail.x + (96 - static_cast<int>(imageWidth * scale)) / 2,
                        thumbnail.y + (96 - static_cast<int>(imageHeight * scale)) / 2,
                        static_cast<int>(imageWidth * scale),
                        static_cast<int>(imageHeight * scale)
                    };
                    SDL_RenderCopy(r, artwork, nullptr, &destination);
                }
            } else {
                drawTextAt(r, ui.footerFont, "NO ART",
                             48, y + 42, {155,177,215,255});
            }

            std::string title = item->title;
            auto titleWidth = [&](const std::string& value) {
                int width = 0;
                TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(), &width, nullptr);
                return width;
            };

            if (titleWidth(title) > 520) {
                while (!title.empty() && titleWidth(title + "...") > 520) {
                    std::size_t cut = title.size() - 1;
                    while (cut > 0 &&
                           (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80)
                        --cut;
                    title.resize(cut);
                }
                title += "...";
            }

            drawTextAt(r, ui.parentLibraryFont, title, 164, y + 39,
                         {245,248,255,255});
        }

        char count[64];
        std::snprintf(count, sizeof(count), "%zu ITEMS",
                      items.size());
        drawTextAt(r, ui.parentLibraryFont, count, 32, 670,
                     {190,195,210,255});
    }

    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
