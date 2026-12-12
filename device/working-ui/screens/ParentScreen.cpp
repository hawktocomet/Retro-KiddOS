// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../app/ParentCenter.hpp"
#include "../services/GamePlatform.hpp"
#include "../services/GameDisplayProfileStore.hpp"
#include "../services/GameplayViewportResolver.hpp"
#include "../services/DeviceInfoService.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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
    drawSharedHeader(ui, KiddosUI::HeaderContext::Navigation);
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
    drawSharedHeader(ui, KiddosUI::HeaderContext::Adjust);
    drawTextAt(r, ui.headingFont, "SOUND & DISPLAY", 92, 112,
               ui.palette.text);
    const char* labels[] = {"MAXIMUM VOLUME", "MAXIMUM BRIGHTNESS"};
    const int values[] = {volumeMaximum, brightnessMaximum};
    for (int row = 0; row < 2; ++row) {
        const int y = 202 + row * 174;
        const SDL_Rect box{42, y, 636, 142};
        const SDL_Color fill = row == selectedSetting
            ? ui.palette.selection : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, box, 14);
        drawTextAt(r, ui.parentLibraryFont, labels[row], 82, y + 18,
                   ui.palette.text);
        const std::string value = std::to_string(values[row]) + "%";
        int width = 0;
        TTF_SizeUTF8(ui.headingFont, value.c_str(), &width, nullptr);
        drawTextAt(r, ui.headingFont, value, 638 - width, y + 16,
                   ui.palette.accent);
        const SDL_Rect track{82, y + 82, 548, 18};
        SDL_SetRenderDrawColor(r, ui.palette.background.r,
            ui.palette.background.g, ui.palette.background.b, 255);
        SDL_RenderFillRect(r, &track);
        SDL_Rect amount = track;
        amount.w = std::clamp(track.w * values[row] / 100, 0, track.w);
        SDL_SetRenderDrawColor(r, ui.palette.accent.r, ui.palette.accent.g,
            ui.palette.accent.b, 255);
        SDL_RenderFillRect(r, &amount);
        SDL_SetRenderDrawColor(r, ui.palette.text.r, ui.palette.text.g,
            ui.palette.text.b, 255);
        SDL_RenderDrawRect(r, &track);
    }
    drawTextAt(r, ui.footerFont,
        "UP/DOWN SELECT   LEFT/RIGHT ADJUST   B BACK",
        130, 630, ui.palette.muted);
    drawTextAt(r, ui.footerFont,
        "Volume percentage is not a sound pressure measurement.",
        120, 656, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawParentSlots(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ParentSlots);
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
    drawSharedHeader(ui, KiddosUI::HeaderContext::Navigation);
    drawTextAt(r, ui.headingFont, parentCenter.categoryName(), 42, 104,
               ui.palette.text);

    const bool choose = parentCenter.playMode() ==
        KiddosLibrary::PlayMode::Choose;
    std::vector<std::string> labels;
    labels.push_back(choose ? "HOME MODE: CHOOSE & PLAY"
                            : "HOME MODE: DIRECT PLAY");
    labels.push_back(choose
        ? "ARRANGE " + std::string(parentCenter.categoryName())
        : "SELECT " + std::string(parentCenter.categoryName()) + ": " +
            parentCenter.directAssignmentName());
    if (parentCenter.category() == KiddosLibrary::Category::Games) {
        labels.emplace_back("GAME SETTINGS");
        labels.emplace_back(std::string("MASTER EASY MODE: ") +
            (parentCenter.easyMode() ? "ON" : "OFF"));
        labels.emplace_back("GAME VISUAL SETTINGS");
    } else if (parentCenter.category() == KiddosLibrary::Category::Movies ||
               parentCenter.category() == KiddosLibrary::Category::TVShows) {
        labels.emplace_back("PLAYBACK SCALING");
    }

    int y = 170;
    for (int row = 0; row < static_cast<int>(labels.size()); ++row) {
        const SDL_Rect box{32, y, 656, 74};
        const SDL_Color fill = row == parentCenter.librarySelection()
            ? ui.palette.selection : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, box, 12);
        drawTextAt(r, ui.parentLibraryFont, labels[static_cast<std::size_t>(row)],
                   58, y + 24, ui.palette.text);
        y += 90;
    }
    if (!parentCenter.ready())
        drawTextAt(r, ui.footerFont, "CONTENT SETTINGS UNAVAILABLE",
                   196, 624, ui.palette.error);
    drawTextAt(r, ui.footerFont,
        "UP/DOWN CHOOSE   A OPEN OR CHANGE   B BACK", 111, 666,
        ui.palette.muted);

    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

static void drawParentArtworkRows(UI& ui,
    const ParentCenterController& parentCenter,
    const std::vector<KiddosLibrary::Item>& items, int selected, int scroll,
    const std::string& directReference, bool moving,
    bool showPosition = false) {
    SDL_Renderer* r = ui.renderer;
    constexpr int visibleRows = 5;
    constexpr int rowHeight = 78;
    constexpr int rowStep = 86;
    constexpr int thumbSize = 66;
    for (int row = 0; row < visibleRows; ++row) {
        const int itemIndex = scroll + row;
        const bool visible = itemIndex < static_cast<int>(items.size());
        const auto* item = visible ? &items[static_cast<std::size_t>(itemIndex)]
                                   : nullptr;
        const std::string artworkPath = item ? item->artwork : std::string();
        if (ui.parentLibraryArtworkPaths[row] != artworkPath) {
            if (ui.parentLibraryImages[row])
                SDL_DestroyTexture(ui.parentLibraryImages[row]);
            ui.parentLibraryImages[row] = nullptr;
            ui.parentLibraryArtworkPaths[row] = artworkPath;
            if (!artworkPath.empty()) {
                ui.parentLibraryImages[row] = IMG_LoadTexture(
                    r, artworkPath.c_str());
                if (!ui.parentLibraryImages[row])
                    std::fprintf(stderr,
                        "KiddOS: Parent Center artwork unavailable: %s: %s\n",
                        artworkPath.c_str(), IMG_GetError());
            }
        }
        if (!visible) continue;

        const int y = 204 + row * rowStep;
        SDL_Rect box{32, y, 656, rowHeight};
        const bool isSelected = itemIndex == selected;
        const SDL_Color fill = isSelected ? ui.palette.selection
                                          : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, box, 12);
        if (isSelected && moving) {
            SDL_SetRenderDrawColor(r, ui.palette.warning.r,
                ui.palette.warning.g, ui.palette.warning.b, 255);
            SDL_RenderDrawRect(r, &box);
        }

        SDL_Rect thumbnail{46, y + 6, thumbSize, thumbSize};
        SDL_SetRenderDrawColor(r, ui.palette.background.r,
            ui.palette.background.g, ui.palette.background.b, 255);
        SDL_RenderFillRect(r, &thumbnail);
        SDL_Texture* artwork = ui.parentLibraryImages[row];
        if (artwork) {
            int width = 0, height = 0;
            if (SDL_QueryTexture(artwork, nullptr, nullptr,
                                 &width, &height) == 0 && width > 0 && height > 0) {
                const float scale = std::min(
                    static_cast<float>(thumbSize) / width,
                    static_cast<float>(thumbSize) / height);
                const int scaledWidth = static_cast<int>(width * scale);
                const int scaledHeight = static_cast<int>(height * scale);
                SDL_Rect destination{thumbnail.x + (thumbSize - scaledWidth) / 2,
                    thumbnail.y + (thumbSize - scaledHeight) / 2,
                    scaledWidth, scaledHeight};
                SDL_RenderCopy(r, artwork, nullptr, &destination);
            }
        } else {
            drawTextAt(r, ui.footerFont, "NO ART", thumbnail.x + 5,
                       thumbnail.y + 25, ui.palette.muted);
        }

        std::string title = item->title;
        auto textWidth = [&](const std::string& value) {
            int width = 0;
            TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(), &width, nullptr);
            return width;
        };
        while (!title.empty() && textWidth(title + "...") > 430) {
            std::size_t cut = title.size() - 1;
            while (cut > 0 &&
                   (static_cast<unsigned char>(title[cut]) & 0xC0) == 0x80)
                --cut;
            title.resize(cut);
        }
        if (title != item->title) title += "...";
        drawTextAt(r, ui.parentLibraryFont, title, 128, y + 13,
                   ui.palette.text);

        std::string detail;
        if (!item->platform.empty()) {
            const auto* platform =
                KiddosGames::platformForDirectory(item->platform);
            detail = platform ? platform->title : item->platform;
        }
        if (showPosition)
            detail = "POSITION #" + std::to_string(itemIndex + 1) +
                (detail.empty() ? "" : "  •  " + detail);
        if (isSelected && moving) detail = "MOVING  •  " + detail;
        if (!directReference.empty() &&
            parentCenter.itemReference(*item) == directReference)
            detail = detail.empty() ? "CURRENT DIRECT PLAY"
                                    : "CURRENT DIRECT PLAY  •  " + detail;
        if (detail.empty()) detail = "INSTALLED";
        drawTextAt(r, ui.footerFont, detail, 128, y + 47,
                   isSelected && moving ? ui.palette.warning : ui.palette.muted);
        if (isSelected && !moving)
            drawTextAt(r, ui.footerFont, "SELECTED", 584, y + 28,
                       ui.palette.accent);
    }
}

void drawParentItemList(UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::Navigation);
    const bool gameSettings = parentCenter.itemListPurpose() ==
        ParentCenterController::ItemListPurpose::GameSettings;
    drawTextAt(r, ui.headingFont,
        gameSettings ? "GAME SETTINGS" : "SELECT DIRECT PLAY ITEM",
        42, 102, ui.palette.text);
    drawTextAt(r, ui.footerFont, parentCenter.categoryName(), 42, 146,
               ui.palette.accent);

    std::string direct;
    if (!gameSettings)
        direct = parentCenter.slots()[
            static_cast<std::size_t>(parentCenter.category())][0];
    drawParentArtworkRows(ui, parentCenter, parentCenter.items(),
        parentCenter.itemListSelection(), parentCenter.itemListScroll(),
        direct, false);
    drawTextAt(r, ui.footerFont,
        gameSettings ? "UP/DOWN SELECT GAME   A OPEN SETTINGS   B BACK"
                     : "UP/DOWN SELECT   A ASSIGN DIRECT PLAY   B BACK",
        74, 666, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentContentOrder(UI& ui,
                            const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ParentContentOrder);
    drawTextAt(r, ui.headingFont, "ARRANGE COLLECTION", 42, 102,
               ui.palette.text);
    drawTextAt(r, ui.footerFont, parentCenter.categoryName(), 42, 144,
               ui.palette.accent);
    drawTextAt(r, ui.footerFont,
        parentCenter.orderMovePending()
            ? "UP/DOWN MOVE   A PLACE & SAVE   B CANCEL"
            : "UP/DOWN NAVIGATE   A PICK UP   B BACK",
        42, 176, ui.palette.muted);

    const auto& items = parentCenter.orderItems();
    if (items.empty()) {
        drawTextAt(r, ui.parentLibraryFont,
            "NO INSTALLED ITEMS TO ARRANGE", 92, 320, ui.palette.muted);
    } else {
        std::vector<KiddosLibrary::Item> numbered = items;
        const auto scroll = parentCenter.orderScroll();
        drawParentArtworkRows(ui, parentCenter, numbered, parentCenter.orderSelection(),
            scroll, {}, parentCenter.orderMovePending(), true);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentSystemVisualStyles(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ParentSystemVisualStyles);
    drawTextAt(r, ui.headingFont, "GAME VISUAL SETTINGS", 42, 104,
               ui.palette.text);

    if (!parentCenter.gameDisplayEditing()) {
        drawTextAt(r, ui.footerFont,
            "CHOOSE A PLATFORM TO CHANGE ITS SAVED PROFILE",
            42, 146, ui.palette.accent);
        const auto& platforms = KiddosGames::GameDisplayProfileStore::platforms();
        for (std::size_t index = 0; index < platforms.size(); ++index) {
            const int y = 168 + static_cast<int>(index) * 48;
            const SDL_Rect box{42, y, 636, 42};
            const auto fill = static_cast<int>(index) ==
                    parentCenter.gameDisplayPlatformSelection()
                ? ui.palette.selection : ui.palette.panel;
            SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
            drawParentRoundedRect(r, box, 10);
            drawTextAt(r, ui.labelFont, platforms[index].title,
                62, y + 11, ui.palette.text);
            if (KiddosGames::GameDisplayProfileStore::
                    supportsGameBoyPalette(platforms[index].id))
                drawTextAt(r, ui.footerFont, "GB COLOR",
                    568, y + 13, ui.palette.accent);
        }
        drawTextAt(r, ui.footerFont,
            "UP/DOWN CHOOSE   A OPEN   B BACK",
            186, 626, ui.palette.muted);
    } else {
        const auto* platform = parentCenter.selectedGameDisplayPlatform();
        if (!platform) {
            drawTextAt(r, ui.labelFont, "PLATFORM SETTINGS UNAVAILABLE",
                52, 260, ui.palette.error);
            drawHardwareNotice(ui);
            SDL_RenderPresent(r);
            return;
        }
        const auto& profile = parentCenter.gameDisplayProfile();
        drawTextAt(r, ui.parentLibraryFont, platform->title,
                   42, 144, ui.palette.accent);

        const char* effectLabels[] = {
            "Clean", "Soft", "LCD Grid", "Scanlines", "Light CRT"
        };
        const char* scalingLabels[] = {
            "Fit", "Stretch"
        };
        const char* paletteLabels[] = {
            "GBC Colorized", "Classic Green", "Grayscale"
        };
        std::array<std::string, 4> values = {
            profile.bezelEnabled ? "On" : "Off",
            effectLabels[static_cast<int>(profile.effect)],
            profile.bezelEnabled ? "Fixed by bezel"
                : scalingLabels[static_cast<int>(profile.screenScaling)],
            KiddosGames::GameDisplayProfileStore::supportsGameBoyPalette(
                platform->id)
                ? paletteLabels[static_cast<int>(profile.gameBoyPalette)]
                : ""
        };
        const bool supportsPalette =
            KiddosGames::GameDisplayProfileStore::supportsGameBoyPalette(
                platform->id);
        const int rowCount = supportsPalette ? 4 : 3;
        const char* labels[] = {
            "BEZEL", "SCREEN EFFECT", "SCREEN SCALING",
            "GAME BOY PALETTE"
        };
        for (int row = 0; row < rowCount; ++row) {
            const int y = 184 + row * 82;
            SDL_Rect box{32, y, 332, 68};
            const auto fill = row == parentCenter.gameDisplaySettingSelection()
                ? ui.palette.selection : ui.palette.panel;
            SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
            drawParentRoundedRect(r, box, 12);
            drawTextAt(r, ui.footerFont, labels[row], 52, y + 9,
                       ui.palette.muted);
            drawTextAt(r, ui.labelFont, values[static_cast<std::size_t>(row)],
                       52, y + 33, ui.palette.text);
            if (row == 2 && profile.bezelEnabled)
                drawTextAt(r, ui.footerFont,
                    std::string("Saved: ") +
                        scalingLabels[static_cast<int>(profile.screenScaling)],
                    52, y + 54, ui.palette.muted);
        }

        const SDL_Rect card{382, 168, 306, 322};
        SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g,
            ui.palette.panel.b, 255);
        drawParentRoundedRect(r, card, 14);
        drawTextAt(r, ui.footerFont, "SCREEN PREVIEW",
            476, 180, ui.palette.muted);

        const SDL_Rect displayArea{401, 208, 268, 268};
        SDL_SetRenderDrawColor(r, ui.palette.background.r,
            ui.palette.background.g, ui.palette.background.b, 255);
        drawParentRoundedRect(r, displayArea, 8);
        KiddosGames::GameplayViewportResolution previewResolution;
        const bool previewViewportValid =
            KiddosGames::resolveGameplayViewport(
                platform->id, profile, previewResolution,
                displayArea.w, displayArea.h, ui.palette.name);
        const SDL_Rect viewport = previewViewportValid
            ? SDL_Rect{displayArea.x + previewResolution.viewport.x,
                       displayArea.y + previewResolution.viewport.y,
                       previewResolution.viewport.width,
                       previewResolution.viewport.height}
            : SDL_Rect{displayArea.x, displayArea.y, 0, 0};
        if (!previewViewportValid)
            drawTextAt(r, ui.footerFont, "VIEWPORT UNAVAILABLE",
                430, 338, ui.palette.warning);
        SDL_Rect gameplayPreviewViewport = viewport;
        const bool portraitArcadeFit =
            platform->id == "arcade" && profile.bezelEnabled &&
            profile.screenScaling == KiddosDisplay::Scaling::Fit;
        if (portraitArcadeFit) {
            const auto portrait = KiddosDisplay::resolveScaling(
                KiddosDisplay::Scaling::Fit, 3.0 / 4.0,
                viewport.w, viewport.h);
            gameplayPreviewViewport = {
                viewport.x + portrait.x, viewport.y + portrait.y,
                portrait.width, portrait.height};
            SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
            SDL_RenderFillRect(r, &viewport);
        }
        SDL_Color sceneSky{22, 39, 54, 255};
        SDL_Color sceneSun{255, 202, 77, 255};
        SDL_Color sceneBack{73, 173, 116, 255};
        SDL_Color sceneFront{55, 129, 197, 255};
        if (KiddosGames::GameDisplayProfileStore::
                supportsGameBoyPalette(platform->id)) {
            if (profile.gameBoyPalette ==
                KiddosGames::GameBoyPalette::ClassicGreen) {
                sceneSky = SDL_Color{155, 188, 15, 255};
                sceneSun = SDL_Color{224, 248, 208, 255};
                sceneBack = SDL_Color{48, 98, 48, 255};
                sceneFront = SDL_Color{15, 56, 15, 255};
            } else if (profile.gameBoyPalette ==
                       KiddosGames::GameBoyPalette::Grayscale) {
                sceneSky = SDL_Color{174, 180, 184, 255};
                sceneSun = SDL_Color{242, 242, 242, 255};
                sceneBack = SDL_Color{105, 111, 115, 255};
                sceneFront = SDL_Color{54, 59, 63, 255};
            } else {
                sceneSky = SDL_Color{61, 139, 194, 255};
                sceneSun = SDL_Color{250, 212, 107, 255};
                sceneBack = SDL_Color{63, 145, 91, 255};
                sceneFront = SDL_Color{43, 91, 155, 255};
            }
        }
        SDL_SetRenderDrawColor(r, sceneSky.r, sceneSky.g, sceneSky.b, 255);
        SDL_RenderFillRect(r, &gameplayPreviewViewport);

        const SDL_Rect sun{gameplayPreviewViewport.x +
                gameplayPreviewViewport.w * 3 / 4,
            gameplayPreviewViewport.y + gameplayPreviewViewport.h / 7,
            std::max(5, gameplayPreviewViewport.w / 14),
            std::max(5, gameplayPreviewViewport.h / 12)};
        SDL_SetRenderDrawColor(r, sceneSun.r, sceneSun.g, sceneSun.b, 255);
        SDL_RenderFillRect(r, &sun);
        const SDL_Rect hillA{gameplayPreviewViewport.x +
                gameplayPreviewViewport.w / 10,
            gameplayPreviewViewport.y + gameplayPreviewViewport.h * 3 / 5,
            gameplayPreviewViewport.w * 4 / 5,
            gameplayPreviewViewport.h / 3};
        SDL_SetRenderDrawColor(r, sceneBack.r, sceneBack.g, sceneBack.b, 255);
        SDL_RenderFillRect(r, &hillA);
        const SDL_Rect hillB{gameplayPreviewViewport.x +
                gameplayPreviewViewport.w / 2,
            gameplayPreviewViewport.y + gameplayPreviewViewport.h * 2 / 3,
            gameplayPreviewViewport.w / 2,
            gameplayPreviewViewport.h / 4};
        SDL_SetRenderDrawColor(r, sceneFront.r, sceneFront.g, sceneFront.b, 255);
        SDL_RenderFillRect(r, &hillB);

        if (profile.effect == KiddosGames::GameScreenEffect::Soft) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, ui.palette.background.r,
                ui.palette.background.g, ui.palette.background.b, 46);
            SDL_RenderFillRect(r, &gameplayPreviewViewport);
        } else if (profile.effect == KiddosGames::GameScreenEffect::LcdGrid ||
                   profile.effect == KiddosGames::GameScreenEffect::Scanlines ||
                   profile.effect == KiddosGames::GameScreenEffect::LightweightCrt) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 0, 0, 0,
                profile.effect == KiddosGames::GameScreenEffect::LcdGrid
                    ? 48 : 58);
            const int step = profile.effect ==
                    KiddosGames::GameScreenEffect::LightweightCrt ? 4 : 5;
            for (int y = gameplayPreviewViewport.y + 2;
                 y < gameplayPreviewViewport.y + gameplayPreviewViewport.h;
                 y += step)
                SDL_RenderDrawLine(r, gameplayPreviewViewport.x, y,
                    gameplayPreviewViewport.x +
                        gameplayPreviewViewport.w - 1, y);
            if (profile.effect == KiddosGames::GameScreenEffect::LcdGrid) {
                for (int x = gameplayPreviewViewport.x + 2;
                     x < gameplayPreviewViewport.x +
                            gameplayPreviewViewport.w; x += 5)
                    SDL_RenderDrawLine(r, x, gameplayPreviewViewport.y,
                        x, gameplayPreviewViewport.y +
                            gameplayPreviewViewport.h - 1);
            }
        }
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);

        if (previewResolution.bezelApplied) {
            const char* previewRoot = std::getenv(
                "KIDDOS_BEZEL_PREVIEW_ROOT");
            const std::string path = previewRoot && *previewRoot
                ? (std::filesystem::path(previewRoot) /
                    previewResolution.bezelSourceAssetName).string()
                : "/storage/roms/.kiddos-ui-assets/" +
                    previewResolution.bezelAssetName;
            if (ui.gameDisplayBezelPreviewPath != path) {
                if (ui.gameDisplayBezelPreview)
                    SDL_DestroyTexture(ui.gameDisplayBezelPreview);
                ui.gameDisplayBezelPreview = nullptr;
                ui.gameDisplayBezelPreviewPath = path;
            }
            if (!ui.gameDisplayBezelPreview)
                ui.gameDisplayBezelPreview =
                    IMG_LoadTexture(r, path.c_str());
            if (ui.gameDisplayBezelPreview) {
                SDL_RenderCopy(r, ui.gameDisplayBezelPreview, nullptr,
                               &displayArea);
            } else {
                drawTextAt(r, ui.footerFont, "BEZEL ASSET UNAVAILABLE",
                    424, 500, ui.palette.warning);
            }
        }
        const std::string effectName = "Effect: " + values[1];
        drawTextAt(r, ui.footerFont, effectName, 408, 504,
                   ui.palette.accent);
        const char* bezelFitLabel = platform->id == "arcade"
            ? (profile.screenScaling == KiddosDisplay::Scaling::Fit
                ? "Fit; native shape centered in opening"
                : "Stretch; fills bezel opening")
            : "Manifest viewport";
        drawTextAt(r, ui.footerFont,
            previewResolution.bezelApplied ? bezelFitLabel
                : profile.screenScaling ==
                    KiddosDisplay::Scaling::Stretch
                    ? "Stretch; fills 720 x 720"
                    : "Fit; proportions kept",
            408, 528, ui.palette.muted);

        drawTextAt(r, ui.footerFont,
            "UP/DOWN SELECT   LEFT/RIGHT CHANGE   A NEXT   B BACK",
            42, 626, ui.palette.muted);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentMediaDisplay(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::Adjust);
    const bool movies = parentCenter.mediaDisplayCategory() ==
        KiddosLibrary::Category::Movies;
    drawTextAt(r, ui.headingFont,
        movies ? "MOVIE DISPLAY" : "TV DISPLAY",
        42, 104, ui.palette.text);
    drawTextAt(r, ui.footerFont,
        movies ? "SAVED FOR MOVIES" : "SAVED FOR TV SHOWS",
        42, 146, ui.palette.accent);

    const auto scaling = parentCenter.mediaDisplayScaling();
    const auto choice = [&](const SDL_Rect& rect, KiddosDisplay::Scaling mode,
                            const char* label, const char* detail) {
        const SDL_Color fill = scaling == mode
            ? ui.palette.selection : ui.palette.panel;
        SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
        drawParentRoundedRect(r, rect, 12);
        drawTextAt(r, ui.parentLibraryFont, label,
            rect.x + 20, rect.y + 15, ui.palette.text);
        drawTextAt(r, ui.footerFont, detail,
            rect.x + 20, rect.y + 46, ui.palette.muted);
    };
    choice({42, 208, 246, 78}, KiddosDisplay::Scaling::Fit,
           "FIT", "Keep shape; no cropping");
    choice({42, 304, 246, 78}, KiddosDisplay::Scaling::Stretch,
           "STRETCH", "Fill the square screen");

    const SDL_Rect previewCard{316, 168, 372, 328};
    SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g,
        ui.palette.panel.b, 255);
    drawParentRoundedRect(r, previewCard, 14);
    drawTextAt(r, ui.footerFont, "16:9 VIDEO PREVIEW",
        424, 180, ui.palette.muted);
    const SDL_Rect displayArea{340, 212, 324, 244};
    SDL_SetRenderDrawColor(r, ui.palette.background.r,
        ui.palette.background.g, ui.palette.background.b, 255);
    drawParentRoundedRect(r, displayArea, 8);
    const auto content = KiddosDisplay::resolveScaling(
        scaling, 16.0 / 9.0, displayArea.w, displayArea.h);
    const SDL_Rect video{displayArea.x + content.x,
        displayArea.y + content.y, content.width, content.height};
    SDL_SetRenderDrawColor(r, 36, 95, 145, 255);
    SDL_RenderFillRect(r, &video);
    SDL_SetRenderDrawColor(r, 247, 197, 74, 255);
    const SDL_Rect sun{video.x + video.w * 3 / 4,
        video.y + video.h / 7,
        std::max(4, video.w / 16), std::max(4, video.h / 12)};
    SDL_RenderFillRect(r, &sun);
    SDL_SetRenderDrawColor(r, 59, 149, 93, 255);
    const SDL_Rect horizon{video.x, video.y + video.h * 3 / 5,
        video.w, video.h * 2 / 5};
    SDL_RenderFillRect(r, &horizon);
    SDL_SetRenderDrawColor(r, 53, 112, 171, 255);
    const SDL_Rect foreground{video.x + video.w / 2,
        video.y + video.h * 2 / 3, video.w / 2, video.h / 3};
    SDL_RenderFillRect(r, &foreground);

    drawTextAt(r, ui.footerFont,
        scaling == KiddosDisplay::Scaling::Fit
            ? "Largest centered picture; proportions kept"
            : "Stretch fills 720 x 720; no content cropped",
        340, 468, ui.palette.muted);
    drawTextAt(r, ui.footerFont,
        "LEFT/RIGHT CHOOSE   A SAVE   B BACK",
        174, 626, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentAppearance(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ParentAppearance);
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

static std::string formatGiB(std::uint64_t bytes) {
    char value[48];
    std::snprintf(value, sizeof(value), "%.1f GiB",
        static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    return value;
}

static void drawUsageBar(UI& ui, int x, int y, int width,
                         std::uint64_t total, std::uint64_t free) {
    SDL_Rect track{x, y, width, 14};
    SDL_SetRenderDrawColor(ui.renderer, ui.palette.background.r,
        ui.palette.background.g, ui.palette.background.b, 255);
    SDL_RenderFillRect(ui.renderer, &track);
    if (total > 0) {
        const auto used = total > free ? total - free : 0;
        SDL_Rect amount = track;
        amount.w = static_cast<int>(
            (static_cast<long double>(used) / total) * width);
        SDL_SetRenderDrawColor(ui.renderer, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b, 255);
        SDL_RenderFillRect(ui.renderer, &amount);
    }
    SDL_SetRenderDrawColor(ui.renderer, ui.palette.text.r,
        ui.palette.text.g, ui.palette.text.b, 255);
    SDL_RenderDrawRect(ui.renderer, &track);
}

void drawParentDeviceInfo(
    UI& ui, const KiddosServices::DeviceInformation& info) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ParentDeviceInfo);
    drawTextAt(r, ui.headingFont, "DEVICE", 42, 104,
               ui.palette.text);

    const SDL_Rect identity{32, 142, 656, 62};
    SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g,
        ui.palette.panel.b, 255);
    drawParentRoundedRect(r, identity, 12);
    drawTextAt(r, ui.parentLibraryFont,
        info.deviceNameAvailable ? info.deviceName : "Device name unavailable",
        52, 151, ui.palette.text);
    drawTextAt(r, ui.footerFont,
        info.versionAvailable ? "KiddOS " + info.version
                              : "KiddOS version unavailable",
        52, 178, ui.palette.muted);

    const SDL_Rect battery{32, 218, 656, 80};
    SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g,
        ui.palette.panel.b, 255);
    drawParentRoundedRect(r, battery, 12);
    drawTextAt(r, ui.labelFont, "BATTERY", 52, 231, ui.palette.accent);
    if (info.batteryAvailable) {
        SDL_Rect shell{52, 257, 44, 20};
        SDL_Rect cap{97, 263, 5, 8};
        SDL_SetRenderDrawColor(r, ui.palette.text.r, ui.palette.text.g,
            ui.palette.text.b, 255);
        SDL_RenderDrawRect(r, &shell);
        SDL_RenderFillRect(r, &cap);
        SDL_Rect charge{55, 260, 38 * info.batteryPercent / 100, 14};
        SDL_SetRenderDrawColor(r, ui.palette.success.r, ui.palette.success.g,
            ui.palette.success.b, 255);
        SDL_RenderFillRect(r, &charge);
        std::string label = std::to_string(info.batteryPercent) + "%";
        if (info.charging) label += "  CHARGING";
        drawTextAt(r, ui.parentLibraryFont, label, 120, 250,
                   ui.palette.text);
    } else {
        drawTextAt(r, ui.labelFont, "Unavailable", 52, 261,
                   ui.palette.muted);
    }

    const SDL_Rect storage{32, 310, 656, 166};
    SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g,
        ui.palette.panel.b, 255);
    drawParentRoundedRect(r, storage, 12);
    drawTextAt(r, ui.labelFont, "STORAGE VOLUME  /storage", 52, 321,
               ui.palette.accent);
    if (info.storageAvailable) {
        drawTextAt(r, ui.footerFont,
            formatGiB(info.storageTotalBytes) + " total   " +
                formatGiB(info.storageFreeBytes) + " available",
            52, 348, ui.palette.text);
        drawUsageBar(ui, 52, 372, 604,
            info.storageTotalBytes, info.storageFreeBytes);
    } else {
        drawTextAt(r, ui.footerFont, "Unavailable", 52, 348,
                   ui.palette.muted);
    }
    drawTextAt(r, ui.labelFont, "MEDIA AREA  /storage/roms", 52, 395,
               ui.palette.accent);
    if (info.mediaAreaAvailable) {
        drawTextAt(r, ui.footerFont,
            formatGiB(info.mediaTotalBytes) + " total   " +
                formatGiB(info.mediaFreeBytes) + " available",
            52, 421, ui.palette.text);
        drawUsageBar(ui, 52, 445, 604,
            info.mediaTotalBytes, info.mediaFreeBytes);
    } else {
        drawTextAt(r, ui.footerFont, "Unavailable", 52, 421,
                   ui.palette.muted);
    }

    const char* labels[] = {"GAMES", "MOVIES", "PLAYLISTS", "TV SEASONS"};
    for (int index = 0; index < 4; ++index) {
        const int x = (index % 2) ? 370 : 32;
        const int y = (index / 2) ? 552 : 492;
        const SDL_Rect card{x, y, 318, 52};
        SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g,
            ui.palette.panel.b, 255);
        drawParentRoundedRect(r, card, 10);
        const std::string count = info.countsAvailable
            ? std::to_string(info.contentCounts[static_cast<std::size_t>(index)])
            : "Unavailable";
        drawTextAt(r, ui.footerFont, labels[index], x + 14, y + 8,
                   ui.palette.muted);
        drawTextAt(r, ui.parentLibraryFont, count, x + 14, y + 27,
                   ui.palette.text);
    }
    drawTextAt(r, ui.footerFont,
        "Filesystem capacity shown; physical SD card total unavailable   B BACK",
        52, 642,
               ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameProgress(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::Navigation);
    drawTextAt(r, ui.headingFont, "GAME SETTINGS", 50, 112,
               ui.palette.text);
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 50, 166,
               ui.palette.accent);

    const char* labels[] = {
        "RESUME AUTOMATIC PROGRESS",
        "FRESH START",
        "RESET RESUME POINT",
        "CONFIGURE GAME ASSISTANCE",
        parentCenter.selectedGameVisualStyle() ==
                KiddosGames::VisualStyle::UseSystemDefault
            ? "VISUAL STYLE: USE SYSTEM DEFAULT"
            : "VISUAL STYLE: ORIGINAL OVERRIDE"
    };
    for (int row = 0; row < 5; ++row) {
        const int y = 208 + row * 68;
        SDL_Rect box{42, y, 636, 58};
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
        drawTextAt(r, ui.labelFont, label, 66, y + 17,
            row == 2 ? ui.palette.warning : ui.palette.text);
    }
    drawTextAt(r, ui.footerFont,
        "Master Easy Mode is set in the Games menu; selections stay saved when off.",
        46, 574, ui.palette.muted);
    drawTextAt(r, ui.footerFont,
        "Changes apply on the next game launch.", 188, 600,
        ui.palette.muted);
    drawTextAt(r, ui.footerFont, "A SELECT   B BACK", 270, 656,
               ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameAssistance(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ParentGameAssistance);
    drawTextAt(r, ui.headingFont, "GAME ASSISTANCE", 42, 98,
               ui.palette.text);
    drawTextAt(r, ui.parentLibraryFont,
               parentCenter.selectedProgressGameName(), 42, 144,
               ui.palette.accent);

    const char* filters[] = {"RECOMMENDED", "ALL CHEATS", "ENABLED"};
    const int filter = static_cast<int>(parentCenter.assistanceFilter());
    drawTextAt(r, ui.footerFont,
        std::string("FILTER: ") + filters[std::clamp(filter, 0, 2)] +
            "    LEFT/RIGHT CHANGE",
        42, 186, ui.palette.muted);

    SDL_Rect gameToggle{32, 207, 656, 40};
    const bool gameToggleAvailable = parentCenter.assistanceAvailable();
    const auto gameFill = gameToggleAvailable &&
            parentCenter.assistanceSelection() == 0
        ? ui.palette.selection : ui.palette.panel;
    SDL_SetRenderDrawColor(r, gameFill.r, gameFill.g, gameFill.b, 255);
    drawParentRoundedRect(r, gameToggle, 10);
    drawTextAt(r, ui.footerFont,
        gameToggleAvailable
            ? std::string("GAME ASSISTANCE: ") +
                (parentCenter.assistanceGameEnabled() ? "ON" : "OFF")
            : "GAME ASSISTANCE: UNAVAILABLE",
        50, 218,
        gameToggleAvailable && parentCenter.assistanceGameEnabled()
            ? ui.palette.text : ui.palette.muted);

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
            const int y = 258 + (row - scroll) * 55;
            SDL_Rect box{32, y, 656, 49};
            const auto fill = row + 1 == parentCenter.assistanceSelection()
                ? ui.palette.selection : ui.palette.panel;
            SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
            drawParentRoundedRect(r, box, 9);
            const auto& cheat = cheats[static_cast<std::size_t>(row)];
            drawTextAt(r, ui.labelFont,
                cheat.enabled ? "[X]" : "[ ]", 48, y + 13,
                cheat.enabled ? ui.palette.success : ui.palette.muted);
            drawTextAt(r, ui.footerFont, cheat.description, 108, y + 16,
                ui.palette.text);
        }
    }
    drawTextAt(r, ui.footerFont,
        "UP/DOWN SELECT   A TOGGLE   LEFT/RIGHT FILTER   L/R PAGE   B BACK",
        28, 660, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawParentGameProgressResetConfirm(
    UI& ui, const ParentCenterController& parentCenter) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ConfirmReset);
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
