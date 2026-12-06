// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../app/ParentCenter.hpp"
#include "../services/GamePlatform.hpp"

#include <algorithm>
#include <array>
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
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawText(r, ui.parentHeading, 360, 112);

    drawTextAt(r, ui.footerFont, "CONTENT", 34, 137, ui.palette.accent);
    drawTextAt(r, ui.footerFont, "DEVICE", 34, 354, ui.palette.accent);
    drawTextAt(r, ui.footerFont, "SECURITY & INFORMATION", 34, 527,
               ui.palette.accent);

    const char* labels[9] = {
        "Games", "Movies", "Music Playlists", "TV Shows",
        "Wi-Fi", "Sound & Display", "Appearance",
        "Change PIN", "Device Information"
    };
    const int positions[9] = {168, 216, 264, 312, 385, 433, 481, 554, 602};
    for (int i = 0; i < 9; ++i) {
        const int y = positions[i];
        SDL_Rect row{28, y - 5, 664, 42};
        if (i == selected) {
            SDL_SetRenderDrawColor(r, ui.palette.selection.r,
                ui.palette.selection.g, ui.palette.selection.b, 255);
            drawParentRoundedRect(r, row, 12);
        }

        if (ui.parentMenuIcons[i]) {
            SDL_Rect icon{45, y + 1, 30, 30};
            SDL_RenderCopy(r, ui.parentMenuIcons[i], nullptr, &icon);
        }

        drawTextAt(r, ui.parentLibraryFont, labels[i], 96, y + 6,
                   ui.palette.text);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentAudio(UI& ui, int volumeMaximum, int brightnessMaximum,
                     int selectedSetting) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "SOUND & DISPLAY", 92, 112,
               ui.palette.text);
    const char* labels[] = {"MAXIMUM VOLUME", "MAXIMUM BRIGHTNESS"};
    const int values[] = {volumeMaximum, brightnessMaximum};
    for (int row = 0; row < 2; ++row) {
        const int y = 228 + row * 142;
        const SDL_Rect box{58, y, 604, 104};
        const SDL_Color fill = row == selectedSetting
            ? ui.palette.selection : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, box, 14);
        drawTextAt(r, ui.parentLibraryFont, labels[row], 82, y + 18,
                   ui.palette.text);
        const std::string value = std::to_string(values[row]) + "%";
        int width = 0;
        TTF_SizeUTF8(ui.headingFont, value.c_str(), &width, nullptr);
        drawTextAt(r, ui.headingFont, value, 638 - width, y + 20,
                   ui.palette.accent);
    }
    drawTextAt(r, ui.footerFont,
        "UP/DOWN ADJUST   LEFT/RIGHT SELECT SETTING   B BACK",
        92, 650, ui.palette.muted);
    drawTextAt(r, ui.footerFont,
        "Volume percentage is not a sound pressure measurement.",
        120, 610, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawParentSlots(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "FEATURED SLOTS", 65, 112,
               ui.palette.text);

    if (!parentCenter.ready()) {
        drawTextAt(r, ui.labelFont, "SLOT FILE UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, ui.palette.error);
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

            SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g, ui.palette.panel.b, 255);
            drawParentRoundedRect(r, card, 16);

            if (selected) {
                SDL_SetRenderDrawColor(r, ui.palette.selection.r, ui.palette.selection.g, ui.palette.selection.b, 255);
                drawParentRoundedRect(r, card, 16);
            }

            char slotLabel[24];
            std::snprintf(slotLabel, sizeof(slotLabel), "SLOT %d", i + 1);
            drawTextAt(r, ui.footerFont, slotLabel,
                         x + 14, y + 12, ui.palette.accent);

            const SDL_Rect artworkBox{x + 104, y + 42, 112, 112};
            SDL_SetRenderDrawColor(r, ui.palette.background.r, ui.palette.background.g, ui.palette.background.b, 255);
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
                             x + 137, y + 105, ui.palette.muted);
            } else {
                // Simple plus-shaped placeholder for an empty slot.
                SDL_SetRenderDrawColor(r, ui.palette.accent.r,
                    ui.palette.accent.g, ui.palette.accent.b, 255);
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
                         item ? ui.palette.text : ui.palette.muted);
        }

    }

    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentLibrary(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    const std::string category = parentCenter.categoryName();
    const bool chooseMode = parentCenter.playMode() ==
        KiddosLibrary::PlayMode::Choose;
    drawTextAt(r, ui.parentLibraryFont, category, 32, 96, ui.palette.text);
    drawTextAt(r, ui.footerFont,
        chooseMode ? "CHILDREN SEE APPROVED ITEMS" : "A ASSIGNS DIRECT PLAY",
        362, 104, ui.palette.muted);

    if (!parentCenter.ready()) {
        drawTextAt(r, ui.labelFont, "SETTINGS UNAVAILABLE - NO CHANGES SAVED",
                     75, 240, ui.palette.error);
    } else {
        const std::array<std::string, 5> controlLabels = {
            chooseMode ? "MODE: CHOOSE & PLAY" : "MODE: DIRECT PLAY",
            chooseMode ? "CLEAR APPROVED COLLECTION" :
                         "CLEAR DIRECT PLAY ASSIGNMENT",
            "SHOW: " + parentCenter.approvalFilterName() + "     PLATFORM: " +
             parentCenter.platformFilterName(),
            parentCenter.itemOrder() == KiddosLibrary::ItemOrder::Manual
                ? "ORDER: MANUAL     A CHANGE  X EDIT ORDER"
                : "ORDER: ALPHABETICAL     A CHANGE  X EDIT ORDER",
            std::string("BULK ") +
             (parentCenter.bulkActionApproves() ? "APPROVE " : "HIDE ") +
             "FILTERED (" +
             std::to_string(parentCenter.visibleItemCount()) + ")"
        };
        for (int row = 0; row < 5; ++row) {
            const int y = 132 + row * 48;
            const SDL_Rect control{32, y, 656, 42};
            const auto color = parentCenter.librarySelection() == row
                ? ui.palette.selection : ui.palette.panel;
            SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
            drawParentRoundedRect(r, control, 10);
            const SDL_Color labelColor = row == 1
                ? ui.palette.warning : ui.palette.text;
            drawTextAt(r, ui.labelFont, controlLabels[static_cast<std::size_t>(row)], 50, y + 8,
                       labelColor);
        }

        constexpr int firstItemY = 380;
        constexpr int rowStep = 86;
        constexpr int rowHeight = 80;
        const auto& items = parentCenter.items();
        const int scroll = parentCenter.libraryScroll();
        constexpr int visibleRows = 3;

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
                SDL_SetRenderDrawColor(r, ui.palette.selection.r, ui.palette.selection.g, ui.palette.selection.b, 255);
                drawParentRoundedRect(r, line, 12);
            } else {
                SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g, ui.palette.panel.b, 255);
                drawParentRoundedRect(r, line, 12);
            }

            constexpr int thumbnailSize = 70;
            SDL_Rect thumbnail{48, y + 5, thumbnailSize, thumbnailSize};
            SDL_SetRenderDrawColor(r, ui.palette.background.r,
                ui.palette.background.g, ui.palette.background.b, 255);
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
                             48, y + 35, ui.palette.muted);
            }

            std::string title = item->title;
            auto titleWidth = [&](const std::string& value) {
                int width = 0;
                TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(), &width, nullptr);
                return width;
            };

            if (titleWidth(title) > 500) {
                while (!title.empty() && titleWidth(title + "...") > 500) {
                    std::size_t cut = title.size() - 1;
                    while (cut > 0 &&
                           (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80)
                        --cut;
                    title.resize(cut);
                }
                title += "...";
            }

            drawTextAt(r, ui.parentLibraryFont, title, 136, y + 14,
                       ui.palette.text);
            std::string status;
            const int order = parentCenter.approvedOrder(*item);
            status = parentCenter.itemApproved(*item)
                ? (order > 0 ? "APPROVED  #" + std::to_string(order)
                             : "APPROVED")
                : "HIDDEN FROM CHILDREN";
            if (!chooseMode) {
                const auto& direct = parentCenter.slots()[
                    static_cast<std::size_t>(parentCenter.category())][0];
                if (parentCenter.itemReference(*item) == direct)
                    status = "DIRECT PLAY ASSIGNMENT  •  APPROVED";
            }
            if (!item->platform.empty() && !item->requiredCore.empty()) {
                const auto* system =
                    KiddosGames::platformForDirectory(item->platform);
                status += "   ";
                status += system ? system->title : item->platform;
            }
            drawTextAt(r, ui.footerFont, status, 136, y + 48,
                       ui.palette.muted);
        }
        drawTextAt(r, ui.footerFont,
            "UP/DOWN MOVE  A SELECT  L/R FILTER OR PAGE  LEFT/RIGHT PLATFORM/BULK",
            35, 662, ui.palette.muted);
        drawTextAt(r, ui.footerFont,
            "BULK AFFECTS FILTERED CONTENT ONLY",
            35, 686, ui.palette.muted);
        if (parentCenter.category() == KiddosLibrary::Category::Games)
            drawTextAt(r, ui.footerFont, "X GAME SETTINGS", 372, 686,
                       ui.palette.accent);
        drawTextAt(r, ui.footerFont, "B BACK", 598, 686, ui.palette.muted);
    }

    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentContentOrder(UI& ui,
                            const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "COLLECTION ORDER", 42, 102,
               ui.palette.text);
    drawTextAt(r, ui.footerFont, parentCenter.categoryName(), 42, 144,
               ui.palette.accent);
    drawTextAt(r, ui.footerFont,
        parentCenter.orderMovePending()
            ? "MOVING: UP/DOWN PLACE IT   A SAVE POSITION   B CANCEL MOVE"
            : "A PICK AN ITEM TO MOVE   UP/DOWN SELECT   B BACK",
        42, 176, ui.palette.muted);

    const auto& items = parentCenter.orderItems();
    if (items.empty()) {
        drawTextAt(r, ui.parentLibraryFont,
            "NO APPROVED ITEMS TO ORDER", 92, 320, ui.palette.muted);
    } else {
        const int scroll = parentCenter.orderScroll();
        for (int row = 0; row < 5; ++row) {
            const int index = scroll + row;
            if (index >= static_cast<int>(items.size())) break;
            const int y = 224 + row * 76;
            const SDL_Rect box{32, y, 656, 66};
            const auto color = index == parentCenter.orderSelection()
                ? ui.palette.selection : ui.palette.panel;
            SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
            drawParentRoundedRect(r, box, 12);
            drawTextAt(r, ui.labelFont,
                std::to_string(index + 1) + ".", 48, y + 20,
                ui.palette.accent);
            drawTextAt(r, ui.parentLibraryFont, items[index].title,
                100, y + 16, ui.palette.text);
            if (index == parentCenter.orderSelection() &&
                parentCenter.orderMovePending())
                drawTextAt(r, ui.footerFont, "PICKED", 596, y + 22,
                           ui.palette.warning);
        }
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentAppearance(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "APPEARANCE", 42, 104, ui.palette.text);
    for (int index = 0; index < 8; ++index) {
        const int y = 158 + index * 58;
        const SDL_Rect box{42, y, 636, 48};
        const bool selected = index == ui.themeSelection;
        const auto palette = kiddosThemePalette(index);
        const auto& fill = selected ? palette.selection : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, box, 10);
        SDL_Rect swatch{60, y + 10, 56, 28};
        SDL_SetRenderDrawColor(r, palette.accent.r, palette.accent.g,
            palette.accent.b, 255);
        SDL_RenderFillRect(r, &swatch);
        drawTextAt(r, ui.parentLibraryFont, kKiddosThemeNames[index],
            140, y + 8, ui.palette.text);
        if (index == ui.themeIndex)
            drawTextAt(r, ui.footerFont, "CURRENT", 558, y + 16,
                       palette.accent);
    }
    drawTextAt(r, ui.footerFont, "UP/DOWN CHOOSE   A APPLY   B BACK",
        178, 638, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentDeviceInfo(UI& ui, const std::vector<std::string>& lines) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "DEVICE INFORMATION", 42, 104,
               ui.palette.text);
    int y = 166;
    for (const auto& line : lines) {
        drawTextAt(r, ui.labelFont, line, 54, y, ui.palette.muted);
        y += 54;
    }
    drawTextAt(r, ui.footerFont, "READ ONLY   B BACK", 250, 654,
               ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameProgress(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "GAME SETTINGS", 50, 112,
               ui.palette.text);
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 50, 166,
               ui.palette.accent);

    const char* labels[] = {
        "RESUME AUTOMATIC PROGRESS",
        "FRESH START",
        "RESET RESUME POINT",
        parentCenter.easyMode() ? "EASY MODE: ON" : "EASY MODE: OFF",
        "CONFIGURE GAME ASSISTANCE",
        parentCenter.selectedGameVisualStyle() ==
                KiddosGames::VisualStyle::UseSystemDefault
            ? "VISUAL STYLE: USE SYSTEM DEFAULT (ORIGINAL)"
            : "VISUAL STYLE: ORIGINAL OVERRIDE"
    };
    for (int row = 0; row < 6; ++row) {
        const int y = 196 + row * 60;
        SDL_Rect box{42, y, 636, 52};
        const auto fill = row == parentCenter.gameProgressSelection()
            ? ui.palette.selection : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, box, 12);
        std::string label = labels[row];
        if (row == 0 && parentCenter.selectedGameProgressMode() ==
                            KiddosGames::ProgressMode::Resume)
            label += "  [ON]";
        if (row == 1 && parentCenter.selectedGameProgressMode() ==
                            KiddosGames::ProgressMode::FreshStart)
            label += "  [ON]";
        drawTextAt(r, ui.labelFont, label, 66, y + 13,
            row == 2 ? ui.palette.warning : ui.palette.text);
    }
    drawTextAt(r, ui.footerFont,
        "Easy Mode off suppresses selected cheats; selections are retained.",
        72, 572, ui.palette.muted);
    drawTextAt(r, ui.footerFont,
        "All systems use Original until device effects pass validation.",
        72, 596, ui.palette.muted);
    drawTextAt(r, ui.footerFont, "A SELECT   B BACK", 270, 660,
               ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameAssistance(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "GAME ASSISTANCE", 42, 98,
               ui.palette.text);
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 42, 144,
               ui.palette.accent);

    const char* filters[] = {"RECOMMENDED", "ALL CHEATS", "ENABLED"};
    const int filter = static_cast<int>(parentCenter.assistanceFilter());
    drawTextAt(r, ui.footerFont,
        std::string("FILTER: ") + filters[std::clamp(filter, 0, 2)] +
            "    L/R CHANGE",
        42, 186, ui.palette.muted);

    if (!parentCenter.assistanceAvailable()) {
        drawTextAt(r, ui.labelFont,
            "NO VERIFIED CHEATS FOR THIS ROM REVISION",
            44, 302, ui.palette.warning);
        drawTextAt(r, ui.footerFont,
            "OTHER SYSTEMS AND UNMATCHED ROMS STAY DISABLED",
            44, 346, ui.palette.muted);
    } else if (parentCenter.assistanceCheats().empty()) {
        const char* message = filter == 2
            ? "NO CHEATS ENABLED" : "NO CHEATS IN THIS FILTER";
        drawTextAt(r, ui.labelFont, message, 44, 302,
                   ui.palette.muted);
    } else {
        const auto& cheats = parentCenter.assistanceCheats();
        const int scroll = parentCenter.assistanceScroll();
        const int end = std::min(static_cast<int>(cheats.size()), scroll + 6);
        for (int row = scroll; row < end; ++row) {
            const int y = 214 + (row - scroll) * 62;
            SDL_Rect box{32, y, 656, 54};
            const auto fill = row == parentCenter.assistanceSelection()
                ? ui.palette.selection : ui.palette.panel;
            SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
            drawParentRoundedRect(r, box, 10);
            const auto& cheat = cheats[static_cast<std::size_t>(row)];
            drawTextAt(r, ui.labelFont,
                cheat.enabled ? "[X]" : "[ ]", 48, y + 15,
                cheat.enabled ? ui.palette.success : ui.palette.muted);
            drawTextAt(r, ui.footerFont, cheat.description, 108, y + 18,
                ui.palette.text);
        }
    }
    drawTextAt(r, ui.footerFont,
        "UP/DOWN MOVE   A TOGGLE   L/R FILTER   X/Y PAGE   B BACK",
        94, 660, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameProgressResetConfirm(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui);
    drawTextAt(r, ui.headingFont, "RESET RESUME POINT?", 52, 128,
               ui.palette.warning);
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 52, 208,
               ui.palette.text);
    drawTextAt(r, ui.labelFont,
               "ONLY THIS GAME'S AUTOMATIC RESUME STATE WILL BE REMOVED.",
               52, 302, ui.palette.text);
    drawTextAt(r, ui.labelFont,
               "IN-GAME NATIVE SAVES WILL BE KEPT.",
               52, 350, ui.palette.accent);
    drawTextAt(r, ui.footerFont, "A CONFIRM RESET   B CANCEL", 234, 660,
               ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
