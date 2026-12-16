#pragma once

#include <cstdint>
#include <string>

#include <components/esm/refid.hpp>

namespace ESM
{
    class ESMReader;
    class ESMWriter;

    // format 0, saved games only

    struct QuestState
    {
        ESM::RefId mTopic; // lower case id
        std::int32_t mState{};
        std::uint8_t mFinished{};
        // Whether the player pinned the quest to the top of the journal. Only saves at format 43 have it here. Newer
        // saves keep it in ESM::UiState.
        bool mPinned = false;

        void load(ESMReader& esm);
        void save(ESMWriter& esm) const;
    };
}
