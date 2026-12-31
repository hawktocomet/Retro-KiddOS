// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../services/WifiService.hpp"
#include "../ui/WifiPasswordKeyboard.hpp"
#include "../ui/WifiScreenLayout.hpp"

static void drawWifiRoundedRect(SDL_Renderer* r, const SDL_Rect& rect,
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

void drawWifiSettings(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::WifiSettings);
    drawText(r, ui.wifiHeading, 360, 112);
    if (ui.wifi.session.retryArmed) {
        const std::string status = ui.wifi.session.detail(
            KiddosServices::WifiSessionModel::Clock::now());
        int statusWidth = 0;
        TTF_SizeUTF8(ui.labelFont, status.c_str(), &statusWidth, nullptr);
        drawTextAt(r, ui.labelFont, status,
                   (720 - statusWidth) / 2, 165, ui.palette.muted);
    } else {
        drawText(r, ui.wifiConnectionLabel, 360, 165);
    }

    const SDL_Color normal = ui.palette.text;
    const SDL_Color muted = ui.palette.muted;
    for (int visible = 0; visible < KiddosUI::kWifiListVisibleRows; ++visible) {
        const int index = ui.wifi.scrollOffset + visible;
        const int itemCount = 2 + static_cast<int>(ui.wifi.networks.size());
        if (index >= itemCount) break;

        SDL_Rect row = {KiddosUI::kWifiListPanelX,
            KiddosUI::kWifiListPanelY + visible * KiddosUI::kWifiListRowPitch,
            KiddosUI::kWifiListPanelWidth, KiddosUI::kWifiListPanelHeight};

        if (index == ui.wifi.selectedRow)
            SDL_SetRenderDrawColor(r, ui.palette.selection.r, ui.palette.selection.g, ui.palette.selection.b, 255);
        else
            SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g, ui.palette.panel.b, 255);
        drawWifiRoundedRect(r, row, 9);

        if (index == 0) {
            const std::string radioState =
                ui.wifi.session.actualPowerKnown
                    ? ui.wifi.session.actualEnabled ? "ON" : "OFF"
                : ui.wifi.session.services ==
                    KiddosServices::WifiPagePhase::Initializing
                    ? "INITIALIZING" : "UNAVAILABLE";
            const std::string label = "WI-FI POWER: " + radioState;
            int textWidth = 0;
            TTF_SizeUTF8(ui.parentLibraryFont, label.c_str(), &textWidth,
                         nullptr);
            drawTextAt(r, ui.parentLibraryFont, label,
                (720 - textWidth) / 2, row.y + (row.h - 24) / 2,
                index == ui.wifi.selectedRow ? normal : muted);
        } else if (index == 1) {
            const std::string label = KiddosUI::wifiScanActionLabel(
                ui.wifi.networkTaskKind ==
                    KiddosServices::WifiTaskKind::Scan,
                ui.wifi.networkScanRetryAvailable);
            int textWidth = 0;
            TTF_SizeUTF8(ui.parentLibraryFont, label.c_str(), &textWidth,
                         nullptr);
            drawTextAt(r, ui.parentLibraryFont, label,
                (720 - textWidth) / 2, row.y + (row.h - 24) / 2,
                index == ui.wifi.selectedRow ? normal : muted);
        } else {
            const WifiNetwork& network = ui.wifi.networks[index - 2];
            const auto measureName = [&](const std::string& value) {
                int width = 0;
                return TTF_SizeUTF8(ui.parentLibraryFont, value.c_str(),
                                    &width, nullptr) == 0
                    ? width : KiddosUI::kWifiListTextWidth + 1;
            };
            const std::string name = KiddosUI::fitUtf8Text(
                network.name.empty() ? "Hidden network" : network.name,
                KiddosUI::kWifiListTextWidth, measureName);

            std::string detail = std::to_string(network.strength) +
                "%   " + (network.security == "open" ? "OPEN" : "SECURED") +
                (network.saved ? "   SAVED" :
                    network.security == "open" ? "   OPEN NETWORK" :
                                                   "   PASSWORD REQUIRED");
            if (network.path == ui.wifi.session.servicePath &&
                ui.wifi.session.connection ==
                    KiddosServices::WifiConnectionPhase::Connecting)
                detail += "   CONNECTING";
            else if (network.path == ui.wifi.session.servicePath &&
                     ui.wifi.session.connection ==
                        KiddosServices::WifiConnectionPhase::RetryWaiting)
                detail += "   RETRYING";
            else if (network.path == ui.wifi.session.servicePath &&
                     ui.wifi.session.connection ==
                        KiddosServices::WifiConnectionPhase::Failed)
                detail += "   FAILED - PRESS A TO RETRY";
            else if (network.state == "online")
                detail += "   CONNECTED";
            else if (network.state == "ready")
                detail += "   CONNECTED";
            if (network.saved && network.autoConnect)
                detail += "   AUTO CONNECT";

            const auto measureDetail = [&](const std::string& value) {
                int width = 0;
                return TTF_SizeUTF8(ui.footerFont, value.c_str(), &width,
                                    nullptr) == 0
                    ? width : KiddosUI::kWifiListTextWidth + 1;
            };
            detail = KiddosUI::fitUtf8Text(
                detail, KiddosUI::kWifiListTextWidth, measureDetail);
            const SDL_Color color =
                index == ui.wifi.selectedRow ? normal : muted;
            drawTextAt(r, ui.parentLibraryFont, name,
                row.x + KiddosUI::kWifiListTextInset,
                row.y + KiddosUI::kWifiListNameOffsetY, color);
            drawTextAt(r, ui.footerFont, detail,
                row.x + KiddosUI::kWifiListTextInset,
                row.y + KiddosUI::kWifiListDetailOffsetY, color);
        }
    }

    std::string interfaceLine = "IP: " +
        (ui.wifi.ipAddress.empty() ? "UNAVAILABLE" : ui.wifi.ipAddress) +
        "     MAC: " +
        (ui.wifi.macAddress.empty() ? "UNAVAILABLE" : ui.wifi.macAddress);
    int interfaceWidth = 0;
    TTF_SizeUTF8(ui.footerFont, interfaceLine.c_str(), &interfaceWidth, nullptr);
    drawTextAt(r, ui.footerFont, interfaceLine,
        (720 - interfaceWidth) / 2, 186, muted);

    if (!ui.wifi.listMessage.empty()) {
        int messageWidth = 0;
        const std::string message = KiddosUI::fitUtf8Text(
            ui.wifi.listMessage, 656,
            [&](const std::string& value) {
                return TTF_SizeUTF8(ui.footerFont, value.c_str(),
                                    &messageWidth, nullptr) == 0
                    ? messageWidth : 657;
            });
        TTF_SizeUTF8(ui.footerFont, message.c_str(), &messageWidth, nullptr);
        drawTextAt(r, ui.footerFont, message,
                   (720 - messageWidth) / 2,
                   KiddosUI::kWifiListMessageY, muted);
    }
    const int selectedNetwork = ui.wifi.selectedRow - 2;
    const bool retrySelectedNetwork = selectedNetwork >= 0 &&
        selectedNetwork < static_cast<int>(ui.wifi.networks.size()) &&
        ui.wifi.networks[static_cast<std::size_t>(selectedNetwork)].path ==
            ui.wifi.session.servicePath &&
        ui.wifi.session.connection ==
            KiddosServices::WifiConnectionPhase::Failed;
    drawTextAt(r, ui.footerFont,
        KiddosUI::wifiNetworkActionLabel(retrySelectedNetwork),
        72, KiddosUI::kWifiListFooterY, muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

static std::vector<std::vector<std::string>> wifiKeyboardRows(const UI& ui) {
    return KiddosUI::wifiPasswordKeyboardRows(ui.wifi.keyboardSymbols,
                                               ui.wifi.keyboardShift);
}

void moveWifiKeyboard(UI& ui, int dx, int dy) {
    KiddosUI::moveWifiPasswordKeyboard(ui.wifi.keyboardRow,
        ui.wifi.keyboardCol, dx, dy, ui.wifi.keyboardSymbols,
        ui.wifi.keyboardShift);
}

bool activateWifiKeyboardKey(UI& ui) {
    const auto rows = wifiKeyboardRows(ui);
    const auto& key = rows[static_cast<size_t>(ui.wifi.keyboardRow)]
                           [static_cast<size_t>(ui.wifi.keyboardCol)];

    if (ui.wifi.keyboardRow == KiddosUI::kWifiPasswordActionRow) {
        if (key == "SHIFT") {
            ui.wifi.keyboardShift = !ui.wifi.keyboardShift;
        } else if (key == "123" || key == "ABC") {
            KiddosUI::toggleWifiPasswordKeyboardMode(
                ui.wifi.keyboardSymbols, ui.wifi.keyboardRow,
                ui.wifi.keyboardCol);
        } else if (key == "SPACE") {
            if (ui.wifi.password.size() < 63) ui.wifi.password.push_back(' ');
        } else if (key == "CLEAR") {
            std::fill(ui.wifi.password.begin(), ui.wifi.password.end(), '\0');
            ui.wifi.password.clear();
        } else if (key == "CONNECT") {
            if (!ui.wifi.password.empty() && ui.wifi.selectedRow >= 2 &&
                ui.wifi.selectedRow - 2 < static_cast<int>(ui.wifi.networks.size())) {
                const auto& network =
                    ui.wifi.networks[static_cast<size_t>(ui.wifi.selectedRow - 2)];
                startWifiConnection(ui, network, ui.wifi.password);
                std::fill(ui.wifi.password.begin(), ui.wifi.password.end(), '\0');
                ui.wifi.password.clear();
                ui.wifi.passwordCursor = 0;
                return true;
            }
        }
    } else if (ui.wifi.password.size() < 63 && !key.empty()) {
        ui.wifi.password.push_back(key[0]);
        if (ui.wifi.keyboardShift && !ui.wifi.keyboardSymbols)
            ui.wifi.keyboardShift = false;
    }

    ui.wifi.passwordCursor = static_cast<int>(ui.wifi.password.size());
    return false;
}

void drawWifiPassword(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::WifiPassword);

    auto centered = [&](TTF_Font* font, const std::string& value,
                        int y, SDL_Color color) {
        int w = 0, h = 0;
        if (TTF_SizeUTF8(font, value.c_str(), &w, &h) == 0)
            drawTextAt(r, font, value, (720 - w) / 2, y, color);
    };

    const SDL_Color white = ui.palette.text;
    const SDL_Color muted = ui.palette.muted;
    const SDL_Color blue = ui.palette.accent;
    const SDL_Color selected = ui.palette.selection;
    const SDL_Color fill = ui.palette.panel;

    centered(ui.headingFont, "WI-FI PASSWORD", 98, white);
    std::string masked(ui.wifi.password.size(), '*');
    centered(ui.headingFont,
             masked.empty() ? "(ENTER PASSWORD)" : masked, 148, white);

    const auto rows = wifiKeyboardRows(ui);
    for (size_t row = 0; row < rows.size(); ++row) {
        const bool actions = row ==
            static_cast<size_t>(KiddosUI::kWifiPasswordActionRow);
        const int kw = actions ? KiddosUI::kWifiPasswordActionKeyWidth
                               : KiddosUI::kWifiPasswordCharacterKeyWidth;
        const int kh = actions ? KiddosUI::kWifiPasswordActionKeyHeight
                               : KiddosUI::kWifiPasswordCharacterKeyHeight;
        const int gap = actions ? KiddosUI::kWifiPasswordActionKeyGap
                                : KiddosUI::kWifiPasswordCharacterKeyGap;
        const int x0 = actions
            ? KiddosUI::wifiPasswordActionRowX(
                static_cast<int>(rows[row].size()))
            : KiddosUI::wifiPasswordKeyRowX(
                static_cast<int>(rows[row].size()));
        const int y = actions ? KiddosUI::kWifiPasswordActionRowY
            : KiddosUI::kWifiPasswordCharacterRowY +
                static_cast<int>(row) *
                    KiddosUI::kWifiPasswordCharacterRowPitch;

        for (size_t col = 0; col < rows[row].size(); ++col) {
            SDL_Rect rect{x0 + static_cast<int>(col) * (kw + gap), y, kw, kh};
            const bool active =
                static_cast<int>(row) == ui.wifi.keyboardRow &&
                static_cast<int>(col) == ui.wifi.keyboardCol;

            SDL_SetRenderDrawColor(r,
                active ? selected.r : fill.r,
                active ? selected.g : fill.g,
                active ? selected.b : fill.b, 255);
            SDL_RenderFillRect(r, &rect);
            SDL_SetRenderDrawColor(r, blue.r, blue.g, blue.b,
                                   active ? 255 : 100);
            SDL_RenderDrawRect(r, &rect);

            const auto& label = rows[row][col];
            TTF_Font* font = actions ? ui.footerFont : ui.headingFont;
            int tw = 0, th = 0;
            if (TTF_SizeUTF8(font, label.c_str(), &tw, &th) == 0)
                drawTextAt(r, font, label,
                    rect.x + (rect.w - tw) / 2,
                    rect.y + (rect.h - th) / 2, white);
        }
    }

    centered(ui.footerFont,
        "D-PAD MOVE   A SELECT   B BACKSPACE/BACK   START CONNECT",
        555, muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawWifiForgetConfirm(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::ForgetWifi);
    const int index = ui.wifi.selectedRow - 2;
    const bool valid = index >= 0 &&
        index < static_cast<int>(ui.wifi.networks.size());
    const std::string name = valid
        ? ui.wifi.networks[static_cast<size_t>(index)].name
        : "Selected network";
    drawTextAt(r, ui.headingFont, "FORGET SAVED WI-FI NETWORK?",
               44, 150, ui.palette.warning);
    drawTextAt(r, ui.parentLibraryFont, name, 48, 235,
               ui.palette.text);
    drawTextAt(r, ui.labelFont,
        "THIS REMOVES ITS SAVED CONNECTION CREDENTIALS.",
        48, 315, ui.palette.text);
    drawTextAt(r, ui.footerFont, "A FORGET NETWORK   B CANCEL",
               220, 660, ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
