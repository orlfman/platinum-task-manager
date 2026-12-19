// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/aboutwindow.h"
#include "network/netpage.h"

#include <QTimer>
#include <cmath>

namespace About::Mockup
{
constexpr qint64 NetworkEndMs = 240000;

struct NetworkPreview
{
    static NetworkPage *open(AboutWindow &window)
    {
        window.m_makeNetworkCollector = [] { return std::unique_ptr<NetworkCollector>{}; };
        window.m_makeNetworkWatcher = [] { return std::unique_ptr<NetworkWatcher>{}; };
        window.selectPage(AboutWindow::Page::Network);
        window.m_timer->stop();
        return window.m_networkPage;
    }

    static void populate(NetworkPage &page, bool wifi)
    {
        using namespace Qt::StringLiterals;
        using namespace std::chrono_literals;

        NetworkAdapter ethernet;
        ethernet.ifindex = 1;
        ethernet.registration = 1;
        ethernet.labelNumber = 1;
        ethernet.model = u"Example Multi-Gigabit Ethernet Controller"_s;
        ethernet.fullModel = u"Example Networks Multi-Gigabit Ethernet Controller"_s;
        ethernet.connected = true;
        ethernet.adminDown = false;
        ethernet.speedMbps = 2500;
        ethernet.addresses = {{u"10.0.0.24"_s, NetworkAddressKind::IPv4, false, false},
                              {u"10.0.0.25"_s, NetworkAddressKind::IPv4, false, false},
                              {u"fd00:db8:1::24"_s, NetworkAddressKind::IPv6UniqueLocal, false, false}};

        NetworkAdapter spare;
        spare.ifindex = 2;
        spare.registration = 2;
        spare.labelNumber = 2;
        spare.model = spare.fullModel = u"Example USB Ethernet"_s;

        NetworkAdapter wireless;
        wireless.ifindex = 3;
        wireless.registration = 3;
        wireless.kind = NetworkKind::Wifi;
        wireless.connected = true;
        wireless.adminDown = false;
        wireless.model = u"Example Tri-Band Wi-Fi 7 Adapter"_s;
        wireless.fullModel = u"Example Networks Tri-Band Wi-Fi 7 Adapter"_s;
        wireless.addresses = {{u"192.168.0.31"_s, NetworkAddressKind::IPv4, false, false},
                              {u"fe80::24"_s, NetworkAddressKind::IPv6LinkLocal, false, false}};

        NetworkInventory inventory;
        inventory.adapters = {ethernet, spare, wireless};
        inventory.defaultIfindex = ethernet.ifindex;
        page.setInventory(inventory);
        page.selectAdapter(wifi ? wireless.ifindex : ethernet.ifindex);

        WifiDetails details;
        details.generation = WifiGeneration::Wifi7;
        details.receiveKbps = 5200000;
        details.transmitKbps = 1200000;
        details.band = WifiBand::GHz6;
        details.widthMHz = 320;
        details.signalBars = 3;
        details.signalDbm = -62;
        page.applyWifi(wireless.ifindex, details, u"Example Observatory");

        NetworkCounters wired{1, 1, 42000000000ULL, 5100000000ULL, {}};
        NetworkCounters radio{3, 3, 18500000000ULL, 3100000000ULL, {}};
        // 241 points fit just inside the visible span. Both series use the same
        // time-base and counter-to-rate path as the live page.
        for (int i = -1; i <= 240; ++i) {
            const qint64 t = NetworkEndMs - (240 - i) * 499;
            wired.sampledAt = radio.sampledAt = std::chrono::milliseconds(t);
            const double wave = std::abs(std::sin(i * 0.095));
            const double burst = std::pow(wave, 9) * (1. + std::sin(i * 0.034)) / 2.;
            wired.receiveBytes += quint64(7000 + 14500000 * burst);
            wired.transmitBytes += quint64(200000 + 2100000 * std::abs(std::sin(i * 0.064)));
            radio.receiveBytes += quint64(30000 + 3400000 * burst);
            radio.transmitBytes += quint64(65000 + 1200000 * std::abs(std::sin(i * 0.064)));
            const std::array<std::optional<NetworkCounters>, 3> readings{wired, {}, radio};
            page.applySample(readings, 500ms, i < 0, false, t);
        }
    }
};
}
