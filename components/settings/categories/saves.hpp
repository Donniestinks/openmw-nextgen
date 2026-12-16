#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <osg/Math>
#include <osg/Vec2f>
#include <osg/Vec3f>

#include <components/settings/sanitizerimpl.hpp>
#include <components/settings/settingvalue.hpp>

namespace Settings
{
    struct SavesCategory : WithIndex
    {
        using WithIndex::WithIndex;

        SettingValue<std::string> mCharacter{ mIndex, "Saves", "character" };
        SettingValue<bool> mAutosave{ mIndex, "Saves", "autosave" };
        SettingValue<std::int32_t> mMaxQuicksaves{ mIndex, "Saves", "max quicksaves", makeMaxSanitizerInt(1) };
        SettingValue<bool> mQuicksaveHistory{ mIndex, "Saves", "quicksave history" };
        SettingValue<bool> mTimedAutosave{ mIndex, "Saves", "timed autosave" };
        SettingValue<std::int32_t> mAutosaveInterval{ mIndex, "Saves", "autosave interval", makeMaxSanitizerInt(0) };
        SettingValue<bool> mLoadNewestSave{ mIndex, "Saves", "load newest save" };
        SettingValue<std::string> mOpenMWSavesFolder{ mIndex, "Saves", "openmw saves folder" };
        SettingValue<std::string> mCloudAddress{ mIndex, "Saves", "cloud address" };
        SettingValue<std::string> mCloudPhrase{ mIndex, "Saves", "cloud phrase" };
    };
}
