// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/WifiService.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>

int main() {
    char temporary[] = "/tmp/kiddos-wifi-service-XXXXXX";
    char* directory = mkdtemp(temporary);
    if (!directory) return 1;
    const std::filesystem::path root(directory);
    const auto helper = root / "wifi_helper.py";
    {
        std::ofstream script(helper);
        script << "#!/usr/bin/python3\n"
               << "print('/net/connman/service/wifi_family\\tFamily Network\\t"
                  "74\\tsecured\\tonline\\t1')\n";
    }

    const auto result = KiddosServices::loadWifiNetworks(helper.string(), false);
    if (!result.success() || result.networks.size() != 1) return 2;
    const auto& network = result.networks.front();
    if (network.name != "Family Network" || network.strength != 74 ||
        network.security != "secured" || network.state != "online" ||
        !network.saved) return 3;
    if (KiddosServices::forgetWifiNetwork(
            helper.string(), "/net/connman/service/ethernet_bad")) return 4;

    (void)KiddosServices::readWifiInterfaceInfo();
    std::filesystem::remove_all(root);
    std::cout << "PASS: Wi-Fi saved-network metadata and interface information\n";
    return 0;
}
