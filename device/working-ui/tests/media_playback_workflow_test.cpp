// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MediaPlaybackWorkflow.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/MovieLauncher.hpp"
#include "../services/TVShowCatalog.hpp"
#include "../services/TVShowLauncher.hpp"

#include <cstdio>
#include <vector>

namespace {
std::vector<Movie> movieItems;
std::vector<TVShow> showItems;
int movieLaunches = 0;
int showLaunches = 0;
bool movieLaunchSucceeds = true;
bool showLaunchSucceeds = true;
int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

void setupCatalogs() {
    movieItems = {
        {"Movie 1", "/movies/1.mp4", ""},
        {"Movie 2", "/movies/2.mp4", ""},
        {"Movie 3", "/movies/3.mp4", ""},
        {"Movie 4", "/movies/4.mp4", ""},
        {"Movie 5", "/movies/5.mp4", ""}
    };

    showItems = {
        {"Show 1", "/shows/1", "", {}},
        {"Show 2", "/shows/2", "", {}},
        {"Show 3", "/shows/3", "", {}},
        {"Show 4", "/shows/4", "", {}},
        {"Show 5", "/shows/5", "", {}}
    };
}
}

namespace KiddosServices {
bool loadMovies() { return true; }
const std::vector<Movie>& movies() { return movieItems; }
bool launchMovie(const Movie&, KiddosControl::HardwareControlChannel&,
                 KiddosInput::SelectHoldMonitor&) {
    ++movieLaunches;
    return movieLaunchSucceeds;
}

bool loadTVShows() { return true; }
const std::vector<TVShow>& tvShows() { return showItems; }
bool launchTVShow(const TVShow&, KiddosControl::HardwareControlChannel&,
                  KiddosInput::SelectHoldMonitor&) {
    ++showLaunches;
    return showLaunchSucceeds;
}
}

int main() {
    using KiddosServices::MediaPlaybackWorkflow;

    setupCatalogs();
    MediaPlaybackWorkflow workflow;
    KiddosControl::HardwareControlChannel controls;
    KiddosInput::SelectHoldMonitor selectHold;

    check(workflow.moveMovieSelection(3, -2) == 1,
          "movie Up movement changes selection by two positions once");
    check(workflow.moveMovieSelection(0, -2) == 0,
          "movie selection clamps at first item");
    check(workflow.moveMovieSelection(1, 2) == 3,
          "movie Down movement changes selection by two positions");
    check(workflow.moveMovieSelection(3, 2) == 3,
          "movie selection clamps at fourth visible slot");

    check(workflow.moveTVSelection(3, -2) == 1,
          "TV Up movement changes selection by two positions");
    check(workflow.moveTVSelection(0, -2) == 0,
          "TV selection clamps at first item");
    check(workflow.moveTVSelection(1, 2) == 3,
          "TV Down movement changes selection by two positions");
    check(workflow.moveTVSelection(3, 2) == 3,
          "TV selection clamps at fourth visible slot");

    check(workflow.hasMovie(4),
          "movie validation accepts collection entries beyond the first page");
    check(!workflow.hasMovie(-1) && !workflow.hasMovie(5),
          "movie validation rejects out-of-range indexes");

    movieItems[1].path.clear();
    showItems[1].directory.clear();
    check(!workflow.hasMovie(1) && !workflow.hasTVShow(1),
          "empty movie and TV slots are not selectable");
    check(workflow.moveMovieSelection(0, 1) == 3 &&
          workflow.moveTVSelection(0, 1) == 3,
          "horizontal navigation reaches the nearest remaining occupied slot");
    check(workflow.moveMovieSelection(0, 2) == 2 &&
          workflow.moveTVSelection(0, 2) == 2,
          "vertical navigation can move past an empty slot");
    movieItems[1].path = "/movies/2.mp4";
    showItems[1].directory = "/shows/2";
    check(workflow.hasTVShow(3),
          "TV validation accepts the fourth collection entry");
    check(workflow.hasTVShow(4) && !workflow.hasTVShow(5) &&
          !workflow.hasTVShow(-1),
          "TV validation accepts later pages and rejects out-of-range entries");

    movieLaunches = 0;
    check(workflow.launchMovie(0, controls, selectHold) && movieLaunches == 1,
          "valid movie selection launches through existing launcher");
    check(workflow.launchMovie(4, controls, selectHold) && movieLaunches == 2,
          "movie launch accepts a valid item on a later page");
    check(!workflow.launchMovie(5, controls, selectHold) && movieLaunches == 2,
          "invalid movie selection does not launch");

    showLaunches = 0;
    check(workflow.launchTVShow(3, controls, selectHold) && showLaunches == 1,
          "valid TV selection launches through existing launcher");
    check(workflow.launchTVShow(4, controls, selectHold) && showLaunches == 2,
          "TV launch accepts a valid item on a later page");
    check(!workflow.launchTVShow(5, controls, selectHold) && showLaunches == 2,
          "TV selection outside the collection does not launch");

    movieLaunchSucceeds = false;
    showLaunchSucceeds = false;
    check(!workflow.launchMovie(0, controls, selectHold),
          "movie launcher failure is reported");
    check(!workflow.launchTVShow(0, controls, selectHold),
          "TV launcher failure is reported");

    movieItems.clear();
    showItems.clear();
    check(workflow.moveMovieSelection(2, -2) == 0 &&
          workflow.moveTVSelection(2, -2) == 0,
          "empty catalogs reset selection to zero");

    return failures == 0 ? 0 : 1;
}
