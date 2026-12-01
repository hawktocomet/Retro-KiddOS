// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../services/MultiplayerSession.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static void drawSystemRoundedRect(SDL_Renderer* r, const SDL_Rect& rect,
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

void drawSystemMenu(UI& ui, int selected) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawText(r, ui.menuHeading, 360, 175);

    for (int i = 0; i < 2; ++i) {
        const SDL_Rect item = {32, 270 + i * 112, 656, 88};

        if (i == selected) {
            SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
        } else {
            SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
        }

        drawSystemRoundedRect(r, item, 14);
        drawText(r, ui.menuItems[i], 360,
                 item.y + (item.h - ui.menuItems[i].h) / 2);
    }

    SDL_RenderPresent(r);
}

void drawMultiplayer(
    UI& ui, const KiddosMultiplayer::SessionStatus& status) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);

    const SDL_Color white = {245, 248, 255, 255};
    const SDL_Color blue = {80, 190, 255, 255};
    const SDL_Color muted = {155, 177, 215, 255};
    const SDL_Color warning = {255, 190, 120, 255};

    drawTextAt(r, ui.headingFont, "PLAY TOGETHER", 206, 190, blue);

    SDL_Color messageColor = muted;
    if (status.state == KiddosMultiplayer::SessionState::Hosting ||
        status.state == KiddosMultiplayer::SessionState::Connected)
        messageColor = white;
    else if (status.state == KiddosMultiplayer::SessionState::Failed)
        messageColor = warning;

    drawTextAt(r, ui.labelFont, status.message, 80, 310, messageColor);

    if (status.state == KiddosMultiplayer::SessionState::Hosting) {
        const std::string players =
            std::to_string(status.connectedPlayers) +
            (status.connectedPlayers == 1 ? " PLAYER" : " PLAYERS");
        drawTextAt(r, ui.footerFont, players, 300, 380, muted);
    } else if (status.state == KiddosMultiplayer::SessionState::Connected) {
        drawTextAt(r, ui.footerFont, "WAITING FOR THE HOST", 230, 380, muted);
    } else if (status.state == KiddosMultiplayer::SessionState::Searching ||
               status.state == KiddosMultiplayer::SessionState::Joining) {
        drawTextAt(r, ui.footerFont, "KEEP THE OTHER DEVICE NEARBY",
                   205, 380, muted);
    }

    drawTextAt(r, ui.footerFont, "L  HOME     B  BACK",
               250, 620, muted);
    SDL_RenderPresent(r);
}

void drawShutdownConfirm(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawText(r, ui.confirmHeading, 360, 205);
    drawText(r, ui.confirmBody, 360, 295);

    const SDL_Rect yes = {72, 420, 272, 104};
    const SDL_Rect cancel = {376, 420, 272, 104};

    SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
    drawSystemRoundedRect(r, yes, 14);
    SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
    drawSystemRoundedRect(r, cancel, 14);

    const SDL_Color white = {245, 248, 255, 255};
    drawTextAt(r, ui.parentLibraryFont, "A  YES",
               yes.x + 82, yes.y + 36, white);
    drawTextAt(r, ui.parentLibraryFont, "B  CANCEL",
               cancel.x + 58, cancel.y + 36, white);
    SDL_RenderPresent(r);
}

void drawPinEntry(UI& ui, const char* digits, int position, bool error) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui);
    drawText(r, ui.pinPrompt, 360, 205);

    for (int i = 0; i < 4; ++i) {
        const SDL_Rect box = {136 + i * 112, 310, 88, 112};

        if (i == position) {
            SDL_SetRenderDrawColor(r, 42, 58, 88, 255);
        } else {
            SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
        }

        drawSystemRoundedRect(r, box, 14);

        char digitText[2] = {digits[i], '\0'};
        SDL_Color digitColor = {245, 248, 255, 255};
        SDL_Surface* digitSurface =
            TTF_RenderUTF8_Blended(ui.headingFont, digitText, digitColor);

        if (digitSurface) {
            SDL_Texture* digitTexture =
                SDL_CreateTextureFromSurface(r, digitSurface);

            if (digitTexture) {
                SDL_Rect digitRect = {
                    box.x + (box.w - digitSurface->w) / 2,
                    box.y + (box.h - digitSurface->h) / 2,
                    digitSurface->w,
                    digitSurface->h
                };

                SDL_RenderCopy(r, digitTexture, nullptr, &digitRect);
                SDL_DestroyTexture(digitTexture);
            }

            SDL_FreeSurface(digitSurface);
        }
    }

    if (error) drawText(r, ui.pinError, 360, 485);
    SDL_RenderPresent(r);
}
