// Copyright 2014-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#pragma once

#include <memory>
#include <optional>
#include <string>
#include "common/settings.h"

class INIReader;

class Config {
private:
    std::unique_ptr<INIReader> android_config;
    std::string android_config_loc;
    std::unique_ptr<INIReader> per_game_config;
    u64 title_id{};

    void LoadPerGameConfig();

    bool LoadINI(const std::string& default_contents = "", bool retry = true);
    void ReadValues();

public:
    explicit Config(u64 title_id = 0);
    ~Config();

    void Reload();
    static void RestoreGlobalOverrides();

private:
    /**
     * Applies a value read from the android_config to a Setting.
     *
     * @param group The name of the INI group
     * @param setting The yuzu setting to modify
     */
    template <typename Type, bool ranged>
    void ReadSetting(const std::string& group, Settings::Setting<Type, ranged>& setting);

    template <typename Type>
    std::optional<Type> ReadOverride(const std::string& group, const std::string& key,
                                     Type min, Type max) const;

    // Only explicitly selected SwitchableSettings can use a per-title value.
    template <typename Type, bool ranged>
    void ReadGameSetting(const std::string& group,
                         Settings::SwitchableSetting<Type, ranged>& setting,
                         Type min, Type max);

    void ReadFrameLimit();
};
