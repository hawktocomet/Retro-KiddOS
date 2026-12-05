// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../app/ParentCenter.hpp"
#include "../services/GamePlatform.hpp"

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
    const bool chooseMode = parentCenter.playMode() ==
        KiddosLibrary::PlayMode::Choose;
    const std::string instruction = chooseMode
        ? "APPROVE AND ORDER ITEMS"
        : "CHOOSE THE DIRECT PLAY ITEM";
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
        const bool musicCategory = parentCenter.category() ==
            KiddosLibrary::Category::Music;
        SDL_Rect modeRow{32, 138, 656, 48};
        if (parentCenter.librarySelection() == 0) {
            SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
            drawParentRoundedRect(r, modeRow, 10);
        } else {
            SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
            drawParentRoundedRect(r, modeRow, 10);
        }
        const std::string modeLabel = std::string("MODE: ") +
            (chooseMode ? "CHOOSE & PLAY" : "DIRECT PLAY") +
            "     A TO CHANGE";
        drawTextAt(r, ui.labelFont, modeLabel, 52, 151,
                   {245,248,255,255});

        SDL_Rect clearRow{32, 192, 656, 48};
        SDL_SetRenderDrawColor(r,
            parentCenter.librarySelection() == 1 ? 42 : 28,
            parentCenter.librarySelection() == 1 ? 58 : 38,
            parentCenter.librarySelection() == 1 ? 88 : 68, 255);
        drawParentRoundedRect(r, clearRow, 10);
        drawTextAt(r, ui.labelFont,
            chooseMode ? "CLEAR APPROVED COLLECTION" : "CLEAR DIRECT PLAY ITEM",
            52, 205, {255,190,110,255});

        const int firstItemY = musicCategory ? 354 : 248;
        const int rowStep = musicCategory ? 92 : 96;
        const int rowHeight = musicCategory ? 84 : 92;
        if (musicCategory) {
            for (int row = 0; row < 2; ++row) {
                const int selection = row + 2;
                const int y = 246 + row * 52;
                SDL_Rect settingRow{32, y, 656, 46};
                SDL_SetRenderDrawColor(r,
                    parentCenter.librarySelection() == selection ? 42 : 28,
                    parentCenter.librarySelection() == selection ? 58 : 38,
                    parentCenter.librarySelection() == selection ? 88 : 68,
                    255);
                drawParentRoundedRect(r, settingRow, 10);
                const std::string label = row == 0
                    ? std::string("SHUFFLE: ") +
                        (parentCenter.musicShuffle() ? "ON" : "OFF")
                    : std::string("REPEAT PLAYLIST: ") +
                        (parentCenter.musicRepeatPlaylist() ? "ON" : "OFF");
                drawTextAt(r, ui.labelFont, label + "     A TO CHANGE",
                           52, y + 11, {245,248,255,255});
            }
        }

        const auto& items = parentCenter.items();
        const int scroll = parentCenter.libraryScroll();
        const int visibleRows = musicCategory ? 3 : 4;

        for (int row = 0; row < visibleRows; ++row) {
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

            const int y = firstItemY + row * rowStep;
            SDL_Rect line{32, y, 656, rowHeight};
            const int selection = itemIndex + parentCenter.libraryItemOffset();
            if (selection == parentCenter.librarySelection()) {
                SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
                drawParentRoundedRect(r, line, 12);
            } else {
                SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
                drawParentRoundedRect(r, line, 12);
            }

            const int thumbnailSize = musicCategory ? 76 : 84;
            SDL_Rect thumbnail{48, y + 4, thumbnailSize, thumbnailSize};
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
                        static_cast<float>(thumbnailSize) / imageWidth,
                        static_cast<float>(thumbnailSize) / imageHeight);
                    SDL_Rect destination{
                        thumbnail.x + (thumbnailSize - static_cast<int>(imageWidth * scale)) / 2,
                        thumbnail.y + (thumbnailSize - static_cast<int>(imageHeight * scale)) / 2,
                        static_cast<int>(imageWidth * scale),
                        static_cast<int>(imageHeight * scale)
                    };
                    SDL_RenderCopy(r, artwork, nullptr, &destination);
                }
            } else {
                drawTextAt(r, ui.footerFont, "NO ART",
                             48, y + 38, {155,177,215,255});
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

            drawTextAt(r, ui.parentLibraryFont, title, 152, y + (musicCategory ? 16 : 25),
                         {245,248,255,255});
            std::string status;
            const int order = parentCenter.approvedOrder(*item);
            if (chooseMode)
                status = order > 0 ? "APPROVED #" + std::to_string(order)
                                   : "AVAILABLE";
            else {
                const auto& direct = parentCenter.slots()[
                    static_cast<std::size_t>(parentCenter.category())][0];
                status = parentCenter.itemReference(*item) == direct
                    ? "DIRECT PLAY ITEM" : "TAP A TO ASSIGN";
            }
            if (!item->platform.empty() && !item->requiredCore.empty()) {
                const auto* system =
                    KiddosGames::platformForDirectory(item->platform);
                status += "   SYSTEM: ";
                status +=
                    (system ? system->title : item->platform.c_str()) +
                    std::string("   CORE: ") + item->requiredCore;
            }
            drawTextAt(r, ui.footerFont, status, 152, y + (musicCategory ? 48 : 58),
                       {155,177,215,255});
        }

        char count[64];
        const int approvedCount = static_cast<int>(std::count_if(
            items.begin(), items.end(), [&](const KiddosLibrary::Item& item) {
                return parentCenter.approvedOrder(item) > 0;
            }));
        if (chooseMode)
            std::snprintf(count, sizeof(count), "%d APPROVED  /  %zu AVAILABLE",
                          approvedCount, items.size() - approvedCount);
        else
            std::snprintf(count, sizeof(count), "%zu GAMES AND MEDIA ITEMS",
                          items.size());
        drawTextAt(r, ui.parentLibraryFont, count, 32, 654,
                     {190,195,210,255});
        drawTextAt(r, ui.footerFont,
            "UP/DOWN BROWSE   A SELECT / TOGGLE   L/R ORDER   B BACK",
            72, 688, {155,177,215,255});
        if (parentCenter.category() == KiddosLibrary::Category::Games)
            drawTextAt(r, ui.footerFont, "X GAME PROGRESS SETTINGS",
                       430, 654, {155,190,230,255});
    }

    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameProgress(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "GAME SETTINGS", 50, 112,
               {245,248,255,255});
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 50, 166,
               {155,190,230,255});

    const char* labels[] = {
        "RESUME AUTOMATIC PROGRESS",
        "FRESH START",
        "RESET THIS GAME'S PROGRESS",
        parentCenter.easyMode() ? "EASY MODE: ON" : "EASY MODE: OFF",
        "CONFIGURE GAME ASSISTANCE"
    };
    for (int row = 0; row < 5; ++row) {
        const int y = 224 + row * 70;
        SDL_Rect box{42, y, 636, 56};
        SDL_SetRenderDrawColor(r,
            row == parentCenter.gameProgressSelection() ? 42 : 28,
            row == parentCenter.gameProgressSelection() ? 58 : 38,
            row == parentCenter.gameProgressSelection() ? 88 : 68, 255);
        drawParentRoundedRect(r, box, 12);
        std::string label = labels[row];
        if (row == 0 && parentCenter.selectedGameProgressMode() ==
                            KiddosGames::ProgressMode::Resume)
            label += "  [ON]";
        if (row == 1 && parentCenter.selectedGameProgressMode() ==
                            KiddosGames::ProgressMode::FreshStart)
            label += "  [ON]";
        drawTextAt(r, ui.labelFont, label, 66, y + 17,
                   row == 2 ? SDL_Color{255,190,110,255}
                            : SDL_Color{245,248,255,255});
    }
    drawTextAt(r, ui.footerFont, "A SELECT   B BACK", 270, 660,
               {190,195,210,255});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameAssistance(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "GAME ASSISTANCE", 42, 98,
               {245,248,255,255});
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 42, 144,
               {155,190,230,255});

    const char* filters[] = {"RECOMMENDED", "ALL CHEATS", "ENABLED"};
    const int filter = static_cast<int>(parentCenter.assistanceFilter());
    drawTextAt(r, ui.footerFont,
        std::string("FILTER: ") + filters[std::clamp(filter, 0, 2)] +
            "    L/R CHANGE",
        42, 186, {190,195,210,255});

    if (!parentCenter.assistanceAvailable()) {
        drawTextAt(r, ui.labelFont,
            "NO VERIFIED CHEATS FOR THIS ROM REVISION",
            44, 302, {255,190,110,255});
        drawTextAt(r, ui.footerFont,
            "OTHER SYSTEMS AND UNMATCHED ROMS STAY DISABLED",
            44, 346, {155,177,215,255});
    } else if (parentCenter.assistanceCheats().empty()) {
        const char* message = filter == 2
            ? "NO CHEATS ENABLED" : "NO CHEATS IN THIS FILTER";
        drawTextAt(r, ui.labelFont, message, 44, 302,
                   {190,195,210,255});
    } else {
        const auto& cheats = parentCenter.assistanceCheats();
        const int scroll = parentCenter.assistanceScroll();
        const int end = std::min(static_cast<int>(cheats.size()), scroll + 6);
        for (int row = scroll; row < end; ++row) {
            const int y = 214 + (row - scroll) * 62;
            SDL_Rect box{32, y, 656, 54};
            SDL_SetRenderDrawColor(r,
                row == parentCenter.assistanceSelection() ? 42 : 28,
                row == parentCenter.assistanceSelection() ? 58 : 38,
                row == parentCenter.assistanceSelection() ? 88 : 68, 255);
            drawParentRoundedRect(r, box, 10);
            const auto& cheat = cheats[static_cast<std::size_t>(row)];
            drawTextAt(r, ui.labelFont,
                cheat.enabled ? "[X]" : "[ ]", 48, y + 15,
                cheat.enabled ? SDL_Color{150,230,175,255}
                              : SDL_Color{155,177,215,255});
            drawTextAt(r, ui.footerFont, cheat.description, 108, y + 18,
                {245,248,255,255});
        }
    }
    drawTextAt(r, ui.footerFont,
        "UP/DOWN MOVE   A TOGGLE   L/R FILTER   B BACK",
        94, 660, {190,195,210,255});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameProgressResetConfirm(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "RESET GAME PROGRESS?", 52, 128,
               {255,190,110,255});
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 52, 208,
               {245,248,255,255});
    drawTextAt(r, ui.labelFont,
               "ONLY THIS GAME'S AUTOMATIC SAVE STATE WILL BE REMOVED.",
               52, 302, {245,248,255,255});
    drawTextAt(r, ui.labelFont,
               "IN-GAME NATIVE SAVES WILL BE KEPT.",
               52, 350, {155,190,230,255});
    drawTextAt(r, ui.footerFont, "A CONFIRM RESET   B CANCEL", 234, 660,
               {190,195,210,255});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
