-- Hands the stats screen the progress toward the next level that a leveling mod keeps in place of Morrowind's
-- counter, which such a mod leaves alone. Without one, the screen shows Morrowind's.
--
-- Natural Character Growth (interface NCG) keeps its progress in its own state and says what a level takes in a
-- setting of its own.

local I = require('openmw.interfaces')
local storage = require('openmw.storage')
local ui = require('openmw.ui')

-- What was last handed over, so the engine hears of a change only.
local shownProgress = nil
local shownRequired = nil

local function naturalCharacterGrowth()
    local ncg = I.NCG
    if ncg == nil or type(ncg.levelProgress) ~= 'function' then
        return nil
    end
    local ok, progress = pcall(ncg.levelProgress)
    if not ok or type(progress) ~= 'number' then
        return nil
    end
    local required = storage.playerSection('SettingsMainNCG'):get('skillPointsRequiredToLevelUp')
    if type(required) ~= 'number' or required <= 0 then
        -- the mod's own default
        required = 10
    end
    return progress, required
end

local function onFrame()
    local progress, required = naturalCharacterGrowth()
    if progress == shownProgress and required == shownRequired then
        return
    end
    shownProgress, shownRequired = progress, required
    ui._setModLevelProgress(progress, required)
end

return {
    engineHandlers = {
        onFrame = onFrame,
    },
}
