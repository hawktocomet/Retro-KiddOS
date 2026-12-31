// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <string>

#include "../screens/ScreenState.hpp"
#include "../services/WifiMediaLaunchHandoff.hpp"
#include "ThemePalette.hpp"
#include "SystemControlOverlay.hpp"
#include "SharedHeader.hpp"
#include "../screens/MusicTrackListLayout.hpp"

struct Text {
    SDL_Texture* texture = nullptr;
    int w = 0;
    int h = 0;
};

// Owns SDL resources and the screen-specific state required by the renderer.
struct UI {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Joystick* joystick = nullptr;
    SDL_Texture* images[4] = {};
    SDL_Texture* homeArtwork[4] = {};
    SDL_Texture* homeIcons[4] = {};
    SDL_Texture* platformIcons = nullptr;
    SDL_Texture* homeBrandingBadge = nullptr;
    SDL_Surface* homeBrandingBadgeSource = nullptr;
    SDL_Texture* homeSelectionFrame = nullptr;
    SDL_Texture* controllerMoveIcon = nullptr;
    SDL_Texture* controllerSelectIcon = nullptr;
    SDL_Texture* parentMenuIcons[9] = {};
    SDL_Texture* movieImages[4] = {};
    SDL_Texture* tvImages[4] = {};
    SDL_Texture* musicImages[4] = {};
    Text movieLabels[4], tvLabels[4], musicLabels[4];
    Text headerClockText, headerClockPeriod;
    Text headerHintLabels[2], headerHintSecondLines[2], headerHintButtons[2];
    Text headerWifiStateText, headerBatteryPercentText;
    std::string headerClockValue, headerClockPeriodValue;
    std::string headerWifiStateValue, headerBatteryPercentValue;
    std::string headerHintValues[2];
    bool selectHoldOverlayActive = false;
    unsigned selectHoldOverlayPercent = 0;
    bool musicPocketed = false;
    int sharedHeaderTheme = -1;
    int sharedHeaderContext = -1;
    int headerBatteryColorState = -2;
    std::uint32_t artworkTransitionStarted = 0;
    int artworkTransitionDirection = 0;
    bool homeChooseMode[4] = {};
    bool homeAvailable[4] = {true, true, true, true};
    int themeIndex = 0;
    int themeSelection = 0;
    KiddosThemePalette palette = kiddosThemePalette(0);
    Text slotLabels[4];
    Text homeLabels[4];
    Text homeComingSoon[2];
    Text homeSubtitle, movieSubtitle, movieFooter;
    Text tvSubtitle, tvFooter;
    Text musicSubtitle, musicFooter;
    Text musicNowPlayingTitle, musicNowPlayingArtist;
    Text musicNowPlayingElapsed, musicNowPlayingDuration;
    Text musicNowPlayingCount;
    Text musicNowPlayingSection;
    Text musicTrackPlayingBadge;
    Text musicTrackSelectedBadge;
    Text musicTrackListTitles[KiddosUI::MusicTrackListLayout::cacheRows];
    Text musicTrackListArtists[KiddosUI::MusicTrackListLayout::cacheRows];
    Text musicTrackListNoArtwork[KiddosUI::MusicTrackListLayout::cacheRows];
    SDL_Texture* musicTrackListImages[KiddosUI::MusicTrackListLayout::cacheRows] = {};
    std::string musicTrackListArtworkPaths[KiddosUI::MusicTrackListLayout::cacheRows];
    std::string musicTrackListMetadataPaths[KiddosUI::MusicTrackListLayout::cacheRows];
    int musicTrackListIndices[KiddosUI::MusicTrackListLayout::cacheRows] = {-1,-1,-1,-1,-1,-1};
    int musicTrackCacheStart = -1;
    int musicTrackCachePlaylist = -1;
    KiddosUI::MusicTrackListScroll musicTrackScroll;
    Text musicButtonGlyphs[6];
    SDL_Texture* musicArtwork = nullptr;
    double musicProgress = 0.0;
    bool musicProgressKnown = false;
    int themedMusicResources = -1;
    bool musicShuffleEnabled = false;
    bool musicStoryMode = false;
    int musicCurrentTrackIndex = -1;
    SDL_Texture* parentLibraryImages[5] = {};
    std::string parentLibraryArtworkPaths[5];
    SDL_Texture* parentSlotImages[4] = {};
    std::string parentSlotArtworkPaths[4];
    TTF_Font* headingFont = nullptr;
    TTF_Font* musicTitleFont = nullptr;
    TTF_Font* labelFont = nullptr;
    TTF_Font* parentLibraryFont = nullptr;
    TTF_Font* footerFont = nullptr;

    Text subtitle, footer, selectedFooter;
    Text selectedTitle, selectedPlatform, actionLabels[2], infoBody;
    Text menuHeading, menuItems[2], menuFooter;
    Text confirmHeading, confirmBody, confirmFooter;
    Text pinPrompt, pinFooter, pinError;
    Text parentHeading, parentFooter;
    Text wifiHeading, wifiPowerLabel, wifiConnectionLabel;
    Text wifiActionLabel, wifiFooter;

    KiddosScreens::MediaBrowserState* mediaBrowser = nullptr;
    KiddosScreens::WifiState wifi;
    KiddosScreens::StatusBarState status;
    KiddosUI::SystemControlOverlay systemControlOverlay;
    std::string hardwareNotice;
    std::uint32_t hardwareNoticeUntil = 0;
};

Text makeText(SDL_Renderer* renderer, TTF_Font* font,
              const char* value, SDL_Color color);
Text makeArtworkCaption(UI& ui, const std::string& value);
void destroyText(Text& text);
void drawText(SDL_Renderer* renderer, const Text& text, int centerX, int y);
void drawTextAt(SDL_Renderer* renderer, TTF_Font* font,
                  const std::string& value, int x, int y, SDL_Color color);
void drawHardwareNotice(UI& ui);
void drawSharedHeader(UI& ui, KiddosUI::HeaderContext context);
void refreshSharedHeaderTheme(UI& ui);
void beginArtworkPageTransition(UI& ui, int direction);
int artworkPageOffset(const UI& ui);
void drawSimplePanel(UI& ui);

bool openUI(UI& ui, bool initializeLibraryArtwork = true,
            bool logStartupPhases = false);
bool ensureParentCenterIcons(UI& ui);
void closeUI(UI& ui);

void updateWifiStatus(UI& ui);
bool loadWifiNetworks(UI& ui, bool scan);
void startWifiConnection(UI& ui, const WifiNetwork& network,
                         const std::string& password,
                         KiddosServices::WifiConnectionSource source =
                             KiddosServices::WifiConnectionSource::Manual);
void pollWifiConnection(UI& ui);
void cancelWifiConnection(UI& ui);
void openWifiSettings(UI& ui);
void pollWifiServices(UI& ui);
void cancelWifiServices(UI& ui);
void resumeWifiAfterMediaLaunch(UI& ui,
    const KiddosServices::WifiMediaLaunchHandoff& handoff);
void moveWifiSelection(UI& ui, int direction);
void refreshWifiMenuText(UI& ui);
void refreshWifiSettings(UI& ui);
void toggleWifiPower(UI& ui);
void moveWifiKeyboard(UI& ui, int dx, int dy);
bool activateWifiKeyboardKey(UI& ui);

void updateBattery(UI& ui);
void updateSelectedGameText(UI& ui, int selected);
void refreshHomeArtwork(UI& ui);
void refreshGameArtwork(UI& ui);
void refreshMediaArtwork(UI& ui);
void refreshMusicTrackArtwork(UI& ui, int playlistIndex,
                              int firstIndex, int playingTrack);
void refreshMusicTrackList(UI& ui, int playlistIndex,
                           int firstIndex, int playingTrack);

void drawHome(UI& ui, int selected);
void drawUI(UI& ui, int selected);
void drawMovies(UI& ui);
void drawTVShows(UI& ui);
void drawMusic(UI& ui);
void drawMusicPlaylist(UI& ui);
void drawNowPlaying(UI& ui);
bool loadMusicArtwork(UI& ui, const std::string& path);
void drawSelectedGame(UI& ui, int selected, int action);
void drawGameInfo(UI& ui);
void drawSystemMenu(UI& ui, int selected);
void drawShutdownConfirm(UI& ui);
void drawPinEntry(UI& ui, const char* digits, int position, bool error);
class ParentCenterController;
namespace KiddosServices { struct DeviceInformation; }

void drawParentCenter(UI& ui, int selected);
void drawParentAudio(UI& ui, int volumeMaximum, int brightnessMaximum,
                     int selectedSetting);
void drawParentAppearance(UI& ui);
void drawParentDeviceInfo(
    UI& ui, const KiddosServices::DeviceInformation& information);
void drawParentItemList(UI& ui, const ParentCenterController& parentCenter);
void drawParentSystemVisualStyles(
    UI& ui, const ParentCenterController& parentCenter);
void drawParentMediaDisplay(
    UI& ui, const ParentCenterController& parentCenter);
void drawParentContentOrder(UI& ui,
                            const ParentCenterController& parentCenter);
void applyUITheme(UI& ui, int themeIndex);
void drawParentSlots(UI& ui, const ParentCenterController& parentCenter);
void drawParentLibrary(UI& ui, const ParentCenterController& parentCenter);
void drawParentGameProgress(UI& ui,
                            const ParentCenterController& parentCenter);
void drawParentGameProgressResetConfirm(
    UI& ui, const ParentCenterController& parentCenter);
void drawWifiSettings(UI& ui);
void drawWifiPassword(UI& ui);
void drawWifiForgetConfirm(UI& ui);
