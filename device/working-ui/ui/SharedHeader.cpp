// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "UI.hpp"
#include "ArtworkGrid.hpp"
#include "HomeHeaderLayout.hpp"

#include <ctime>
#include <string>

namespace {

using KiddosUI::HeaderHint;
using KiddosUI::HeaderHintIcon;
using KiddosUI::HomeHeaderLayout::ClockText;

void drawWifiIcon(SDL_Renderer* renderer, int x, int y, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    const SDL_Point outer[] = {
        {x, y + 6}, {x + 5, y + 2}, {x + 11, y},
        {x + 17, y + 2}, {x + 22, y + 6}
    };
    const SDL_Point middle[] = {
        {x + 5, y + 11}, {x + 9, y + 8},
        {x + 13, y + 8}, {x + 17, y + 11}
    };
    const SDL_Point inner[] = {
        {x + 9, y + 16}, {x + 11, y + 14}, {x + 13, y + 16}
    };
    SDL_RenderDrawLines(renderer, outer, 5);
    SDL_RenderDrawLines(renderer, middle, 4);
    SDL_RenderDrawLines(renderer, inner, 3);
    const SDL_Rect dot{x + 10, y + 19, 3, 3};
    SDL_RenderFillRect(renderer, &dot);
}

void drawBatteryIcon(SDL_Renderer* renderer, int x, int y, int percent,
                     SDL_Color outline, SDL_Color fill,
                     bool externalPower, SDL_Color warning) {
    SDL_SetRenderDrawColor(renderer, outline.r, outline.g,
                           outline.b, outline.a);
    const SDL_Rect body{x, y + 2, 25, 15};
    const SDL_Rect cap{x + 25, y + 6, 3, 7};
    SDL_RenderDrawRect(renderer, &body);
    SDL_RenderFillRect(renderer, &cap);
    if (percent >= 0) {
        const int fillWidth = percent * 19 / 100;
        if (fillWidth > 0) {
            SDL_SetRenderDrawColor(renderer, fill.r, fill.g,
                                   fill.b, fill.a);
            const SDL_Rect level{x + 3, y + 5, fillWidth, 9};
            SDL_RenderFillRect(renderer, &level);
        }
    }
    if (externalPower) {
        SDL_SetRenderDrawColor(renderer, warning.r, warning.g,
                               warning.b, warning.a);
        SDL_RenderDrawLine(renderer, x + 16, y + 3, x + 11, y + 9);
        SDL_RenderDrawLine(renderer, x + 11, y + 9, x + 15, y + 9);
        SDL_RenderDrawLine(renderer, x + 15, y + 9, x + 11, y + 16);
    }
}

void drawDivider(SDL_Renderer* renderer, int x, SDL_Color accent) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, accent.r, accent.g, accent.b, 92);
    SDL_RenderDrawLine(renderer, x,
        KiddosUI::HomeHeaderLayout::separatorTop, x,
        KiddosUI::HomeHeaderLayout::separatorBottom);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

void drawPocketHintIcon(SDL_Renderer* renderer, int x, int y,
                        SDL_Color accent) {
    // Tabler-like outline of a compact top-mounted slider and its thumb.
    SDL_SetRenderDrawColor(renderer, accent.r, accent.g,
                           accent.b, accent.a);
    SDL_RenderDrawLine(renderer, x + 9, y + 7, x + 21, y + 7);
    SDL_RenderDrawLine(renderer, x + 6, y + 10, x + 24, y + 10);
    SDL_RenderDrawLine(renderer, x + 4, y + 13, x + 4, y + 17);
    SDL_RenderDrawLine(renderer, x + 6, y + 20, x + 24, y + 20);
    SDL_RenderDrawLine(renderer, x + 9, y + 23, x + 21, y + 23);
    SDL_RenderDrawLine(renderer, x + 6, y + 10, x + 4, y + 13);
    SDL_RenderDrawLine(renderer, x + 24, y + 10, x + 26, y + 13);
    SDL_RenderDrawLine(renderer, x + 4, y + 17, x + 6, y + 20);
    SDL_RenderDrawLine(renderer, x + 26, y + 17, x + 24, y + 20);
    SDL_RenderDrawLine(renderer, x + 26, y + 13, x + 26, y + 17);
    const SDL_Rect thumb{x + 16, y + 12, 8, 8};
    SDL_RenderDrawRect(renderer, &thumb);
}

SDL_Surface* createThemedBadge(const UI& ui) {
    if (!ui.homeBrandingBadgeSource) return nullptr;
    SDL_Surface* result = SDL_ConvertSurfaceFormat(
        ui.homeBrandingBadgeSource, SDL_PIXELFORMAT_RGBA32, 0);
    if (!result) return nullptr;
    if (SDL_MUSTLOCK(result) && SDL_LockSurface(result) != 0) {
        SDL_FreeSurface(result);
        return nullptr;
    }
    auto* pixels = static_cast<Uint8*>(result->pixels);
    for (int y = 0; y < result->h; ++y) {
        auto* row = reinterpret_cast<Uint32*>(pixels + y * result->pitch);
        for (int x = 0; x < result->w; ++x) {
            Uint8 red = 0, green = 0, blue = 0, alpha = 0;
            SDL_GetRGBA(row[x], result->format,
                        &red, &green, &blue, &alpha);
            const auto adapted = KiddosUI::adaptBadgePixel(
                {red, green, blue, alpha}, ui.palette);
            row[x] = SDL_MapRGBA(result->format, adapted.r, adapted.g,
                                 adapted.b, adapted.a);
        }
    }
    if (SDL_MUSTLOCK(result)) SDL_UnlockSurface(result);
    return result;
}

void refreshHeaderTexts(UI& ui) {
    using namespace KiddosUI::HomeHeaderLayout;
    destroyText(ui.headerClockText);
    destroyText(ui.headerClockPeriod);
    destroyText(ui.headerWifiStateText);
    destroyText(ui.headerBatteryPercentText);
    destroyText(ui.headerHintLabels[0]);
    destroyText(ui.headerHintLabels[1]);
    destroyText(ui.headerHintSecondLines[0]);
    destroyText(ui.headerHintSecondLines[1]);
    destroyText(ui.headerHintButtons[0]);
    destroyText(ui.headerHintButtons[1]);
    ui.headerClockValue.clear();
    ui.headerClockPeriodValue.clear();
    ui.headerWifiStateValue.clear();
    ui.headerBatteryPercentValue.clear();
    ui.headerHintValues[0].clear();
    ui.headerHintValues[1].clear();
    ui.sharedHeaderContext = -1;
    ui.headerBatteryColorState = -2;

    if (ui.controllerMoveIcon)
        SDL_SetTextureColorMod(ui.controllerMoveIcon,
            ui.palette.accent.r, ui.palette.accent.g,
            ui.palette.accent.b);
    if (ui.controllerSelectIcon)
        SDL_SetTextureColorMod(ui.controllerSelectIcon,
            ui.palette.accent.r, ui.palette.accent.g,
            ui.palette.accent.b);

    if (ui.homeBrandingBadgeSource && ui.renderer) {
        SDL_Surface* themedSurface = createThemedBadge(ui);
        SDL_Texture* themedTexture = themedSurface
            ? SDL_CreateTextureFromSurface(ui.renderer, themedSurface)
            : nullptr;
        if (themedSurface) SDL_FreeSurface(themedSurface);
        if (themedTexture) {
            SDL_SetTextureBlendMode(themedTexture, SDL_BLENDMODE_BLEND);
            if (ui.homeBrandingBadge)
                SDL_DestroyTexture(ui.homeBrandingBadge);
            ui.homeBrandingBadge = themedTexture;
        }
    }
    ui.sharedHeaderTheme = ui.themeIndex;
}

void drawHeaderHint(UI& ui, const HeaderHint& hint, int row,
                    int rowY, bool homeContext) {
    using namespace KiddosUI::HomeHeaderLayout;
    SDL_Renderer* renderer = ui.renderer;
    if (!hint.label || !*hint.label) return;
    if (ui.headerHintValues[row] != hint.label ||
        !ui.headerHintLabels[row].texture) {
        destroyText(ui.headerHintLabels[row]);
        destroyText(ui.headerHintSecondLines[row]);
        TTF_Font* font = homeContext ? ui.labelFont : ui.footerFont;
        int labelWidth = 0;
        int labelHeight = 0;
        const int availableWidth = secondSeparatorX - hintTextX - 8;
        if (font && TTF_SizeUTF8(font, hint.label,
                                 &labelWidth, &labelHeight) == 0 &&
            labelWidth > availableWidth) {
            const std::string fullLabel(hint.label);
            const auto split = fullLabel.find_last_of(' ');
            if (split != std::string::npos && split > 0 &&
                split + 1 < fullLabel.size()) {
                const std::string firstLine = fullLabel.substr(0, split);
                const std::string secondLine = fullLabel.substr(split + 1);
                ui.headerHintLabels[row] = makeText(renderer, font,
                    firstLine.c_str(), ui.palette.text);
                ui.headerHintSecondLines[row] = makeText(renderer, font,
                    secondLine.c_str(), ui.palette.text);
            }
        }
        if (!ui.headerHintLabels[row].texture)
            ui.headerHintLabels[row] = makeText(renderer, font, hint.label,
                ui.palette.text);
        ui.headerHintValues[row] = hint.label;
    }

    if (hint.icon == HeaderHintIcon::Move && ui.controllerMoveIcon) {
        const SDL_Rect icon{moveIconX, rowY, hintIconSize, hintIconSize};
        SDL_RenderCopy(renderer, ui.controllerMoveIcon, nullptr, &icon);
    } else if (hint.icon == HeaderHintIcon::A &&
               ui.controllerSelectIcon) {
        const SDL_Rect icon{moveIconX, rowY, hintIconSize, hintIconSize};
        SDL_RenderCopy(renderer, ui.controllerSelectIcon, nullptr, &icon);
    } else if (hint.icon == HeaderHintIcon::SelectHold) {
        if (ui.headerHintValues[row] != hint.label ||
            !ui.headerHintButtons[row].texture) {
            destroyText(ui.headerHintButtons[row]);
            ui.headerHintButtons[row] = makeText(renderer, ui.footerFont,
                "SEL", ui.palette.background);
        }
        const SDL_Rect button{moveIconX, rowY + 2, 30, 26};
        KiddosUI::drawArtworkRoundedFill(renderer, button,
                                          ui.palette.accent, 7);
        drawText(renderer, ui.headerHintButtons[row],
                 button.x + button.w / 2,
                 button.y + (button.h - ui.headerHintButtons[row].h) / 2);
    } else if (hint.icon == HeaderHintIcon::Pocket) {
        drawPocketHintIcon(renderer, moveIconX, rowY, ui.palette.accent);
    } else if (hint.icon == HeaderHintIcon::LR) {
        if (ui.headerHintValues[row] != hint.label ||
            !ui.headerHintButtons[row].texture) {
            destroyText(ui.headerHintButtons[row]);
            ui.headerHintButtons[row] = makeText(renderer, ui.footerFont,
                "L/R", ui.palette.background);
        }
        const SDL_Rect button{moveIconX - 1, rowY + 2, 31, 26};
        KiddosUI::drawArtworkRoundedFill(renderer, button,
                                          ui.palette.accent, 7);
        drawText(renderer, ui.headerHintButtons[row],
                 button.x + button.w / 2,
                 button.y + (button.h - ui.headerHintButtons[row].h) / 2);
    } else if (hint.icon != HeaderHintIcon::None) {
        const char* letter = hint.icon == HeaderHintIcon::B ? "B" :
            hint.icon == HeaderHintIcon::X ? "X" : "A";
        if (ui.headerHintValues[row] != hint.label ||
            !ui.headerHintButtons[row].texture) {
            destroyText(ui.headerHintButtons[row]);
            ui.headerHintButtons[row] = makeText(renderer, ui.footerFont,
                letter, ui.palette.background);
        }
        const SDL_Rect button{moveIconX + 1, rowY + 2, 26, 26};
        KiddosUI::drawArtworkRoundedFill(renderer, button,
                                          ui.palette.accent, 8);
        drawText(renderer, ui.headerHintButtons[row],
                 button.x + button.w / 2,
                 button.y + (button.h - ui.headerHintButtons[row].h) / 2);
    }

    const Text& label = ui.headerHintLabels[row];
    if (label.texture) {
        const Text& secondLine = ui.headerHintSecondLines[row];
        const int totalHeight = label.h +
            (secondLine.texture ? secondLine.h : 0);
        const int top = rowY + (hintIconSize - totalHeight) / 2;
        const SDL_Rect destination{hintTextX, top, label.w, label.h};
        SDL_RenderCopy(renderer, label.texture, nullptr, &destination);
        if (secondLine.texture) {
            const SDL_Rect secondDestination{hintTextX,
                top + label.h, secondLine.w, secondLine.h};
            SDL_RenderCopy(renderer, secondLine.texture, nullptr,
                           &secondDestination);
        }
    }
}

} // namespace

void refreshSharedHeaderTheme(UI& ui) {
    if (!ui.renderer) return;
    refreshHeaderTexts(ui);
}

void drawSharedHeader(UI& ui, KiddosUI::HeaderContext context) {
    using namespace KiddosUI::HomeHeaderLayout;
    if (!ui.renderer) return;
    if (ui.sharedHeaderTheme != ui.themeIndex)
        refreshHeaderTexts(ui);

    const int contextId = static_cast<int>(context) * 2 +
        (ui.musicPocketed ? 1 : 0);
    if (ui.sharedHeaderContext != contextId) {
        const auto hints = KiddosUI::headerHints(context, ui.musicPocketed);
        ui.headerHintValues[0].clear();
        ui.headerHintValues[1].clear();
        destroyText(ui.headerHintLabels[0]);
        destroyText(ui.headerHintLabels[1]);
        destroyText(ui.headerHintSecondLines[0]);
        destroyText(ui.headerHintSecondLines[1]);
        destroyText(ui.headerHintButtons[0]);
        destroyText(ui.headerHintButtons[1]);
        ui.sharedHeaderContext = contextId;
        drawHeaderHint(ui, hints.first, 0, moveRowY,
                       context == KiddosUI::HeaderContext::Home);
        drawHeaderHint(ui, hints.second, 1, selectRowY,
                       context == KiddosUI::HeaderContext::Home);
    }

    const ClockText clock = formatLocalClock(std::time(nullptr));
    if (clock.time != ui.headerClockValue) {
        destroyText(ui.headerClockText);
        ui.headerClockText = makeText(ui.renderer, ui.headingFont,
            clock.time.c_str(), ui.palette.text);
        ui.headerClockValue = clock.time;
    }
    if (clock.period != ui.headerClockPeriodValue) {
        destroyText(ui.headerClockPeriod);
        ui.headerClockPeriod = makeText(ui.renderer, ui.footerFont,
            clock.period.c_str(), ui.palette.muted);
        ui.headerClockPeriodValue = clock.period;
    }

    const std::string wifiValue = KiddosServices::wifiPowerDisplayLabel(
        ui.wifi.pagePhase, ui.wifi.powerKnown, ui.wifi.powered);
    if (wifiValue != ui.headerWifiStateValue) {
        destroyText(ui.headerWifiStateText);
        const SDL_Color color = ui.wifi.pagePhase ==
                KiddosServices::WifiPagePhase::Failed ||
                (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready &&
                 !ui.wifi.powerKnown)
            ? ui.palette.error :
        ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready &&
                ui.wifi.powerKnown && ui.wifi.powered
            ? ui.palette.success : ui.palette.muted;
        ui.headerWifiStateText = makeText(ui.renderer, ui.labelFont,
            wifiValue.c_str(), color);
        ui.headerWifiStateValue = wifiValue;
    }

    const std::string batteryValue = ui.status.batteryPercent >= 0
        ? std::to_string(ui.status.batteryPercent) + "%" : "--%";
    const int batteryColorState = ui.status.batteryPercent < 0 ? -1 :
        ui.status.batteryPercent <= 15 ? 1 : 0;
    if (batteryValue != ui.headerBatteryPercentValue ||
        batteryColorState != ui.headerBatteryColorState) {
        destroyText(ui.headerBatteryPercentText);
        const SDL_Color color = batteryColorState == 1
            ? ui.palette.error : ui.palette.text;
        ui.headerBatteryPercentText = makeText(ui.renderer, ui.labelFont,
            batteryValue.c_str(), color);
        ui.headerBatteryPercentValue = batteryValue;
        ui.headerBatteryColorState = batteryColorState;
    }

    if (ui.homeBrandingBadge) {
        const SDL_Rect badge{badgeX, badgeY, badgeWidth, badgeHeight};
        SDL_RenderCopy(ui.renderer, ui.homeBrandingBadge, nullptr, &badge);
    }
    drawDivider(ui.renderer, firstSeparatorX, ui.palette.accent);
    drawDivider(ui.renderer, secondSeparatorX, ui.palette.accent);
    drawText(ui.renderer, ui.headerClockText, clockCenterX, clockY);
    drawText(ui.renderer, ui.headerClockPeriod, clockCenterX, clockPeriodY);

    const auto hints = KiddosUI::headerHints(context, ui.musicPocketed);
    drawHeaderHint(ui, hints.first, 0, moveRowY,
                   context == KiddosUI::HeaderContext::Home);
    drawHeaderHint(ui, hints.second, 1, selectRowY,
                   context == KiddosUI::HeaderContext::Home);

    const SDL_Color wifiColor = ui.wifi.powerKnown && ui.wifi.powered
        ? ui.palette.success : ui.palette.muted;
    drawWifiIcon(ui.renderer, wifiIconX, wifiIconY, wifiColor);
    drawText(ui.renderer, ui.headerWifiStateText,
             statusTextCenterX, wifiTextY);
    const SDL_Color batteryColor = batteryColorState == 1
        ? ui.palette.error : ui.palette.muted;
    drawBatteryIcon(ui.renderer, batteryIconX, batteryIconY,
        ui.status.batteryPercent, batteryColor,
        ui.status.batteryPercent <= 15 && ui.status.batteryPercent >= 0
            ? ui.palette.error : ui.palette.accent,
        ui.status.externalPower, ui.palette.warning);
    drawText(ui.renderer, ui.headerBatteryPercentText,
             statusTextCenterX, batteryTextY);
}
