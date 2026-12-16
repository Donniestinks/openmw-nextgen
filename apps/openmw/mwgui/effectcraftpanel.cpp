#include "effectcraftpanel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>

#include <MyGUI_Button.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_InputManager.h>
#include <MyGUI_ScrollBar.h>

#include <apps/openmw/mwbase/environment.hpp>
#include <apps/openmw/mwbase/inputmanager.hpp>
#include <apps/openmw/mwbase/windowmanager.hpp>
#include <apps/openmw/mwmechanics/actorutil.hpp>
#include <apps/openmw/mwmechanics/magiceffects.hpp>
#include <apps/openmw/mwworld/class.hpp>
#include <apps/openmw/mwworld/containerstore.hpp>
#include <apps/openmw/mwworld/esmstore.hpp>
#include <components/esm/attr.hpp>
#include <components/esm3/loadcrea.hpp>
#include <components/esm3/loadench.hpp>
#include <components/esm3/loadgmst.hpp>
#include <components/esm3/loadmgef.hpp>
#include <components/esm3/loadskil.hpp>
#include <components/settings/values.hpp>

#include "enchantingdialog.hpp"
#include "inventoryitemmodel.hpp"
#include "sortfilteritemmodel.hpp"
#include "spellcreationdialog.hpp"
#include "textinput.hpp"
#include "widgets.hpp"

namespace MWGui
{
    namespace
    {
        using namespace ControllerUi;

        constexpr std::int32_t sHeaderHeight = 30;
        constexpr std::int32_t sEntryHeight = 52;
        constexpr std::int32_t sLineHeight = 44;
        constexpr std::int32_t sEffectLineHeight = 32;
        constexpr std::int32_t sSettingHeight = 54;
        constexpr std::size_t sMaxEffects = 8;

        const MWWorld::ESMStore& store()
        {
            return *MWBase::Environment::get().getESMStore();
        }

        MWBase::WindowManager& windowManager()
        {
            return *MWBase::Environment::get().getWindowManager();
        }

        void playSound(std::string_view sound)
        {
            windowManager().playSound(ESM::RefId::stringRefId(sound));
        }

        std::string rangeKey(std::int32_t range)
        {
            if (range == ESM::RT_Touch)
                return "#{sRangeTouch}";
            if (range == ESM::RT_Target)
                return "#{sRangeTarget}";
            return "#{sRangeSelf}";
        }

        std::string castStyleKey(std::int32_t style)
        {
            switch (style)
            {
                case ESM::Enchantment::CastOnce:
                    return "#{sItemCastOnce}";
                case ESM::Enchantment::WhenStrikes:
                    return "#{sItemCastWhenStrikes}";
                case ESM::Enchantment::WhenUsed:
                    return "#{sItemCastWhenUsed}";
                default:
                    return "#{sItemCastConstant}";
            }
        }

        // An effect of the enchantment written out, such as "Fire Damage 5 to 10 pts for 3 secs on Target".
        std::string describeEffect(const ESM::ENAMstruct& effect, bool constant)
        {
            Widgets::SpellEffectParams params;
            params.mEffectID = effect.mEffectID;
            params.mSkill = effect.mSkill;
            params.mAttribute = effect.mAttribute;
            params.mDuration = effect.mDuration;
            params.mMagnMin = effect.mMagnMin;
            params.mMagnMax = effect.mMagnMax;
            params.mRange = effect.mRange;
            params.mArea = effect.mArea;
            params.mIsConstant = constant;
            return localised(Widgets::describeSpellEffect(params));
        }

        // The ranges an effect can have, such as "Self, Touch".
        std::string allowedRanges(const ESM::MagicEffect& effect, bool constant)
        {
            if (constant)
                return localised("#{sRangeSelf}");
            std::string text;
            const auto add = [&](std::int32_t flag, const std::string& key) {
                if (effect.mData.mFlags & flag)
                    text += (text.empty() ? "" : ", ") + localised(key);
            };
            add(ESM::MagicEffect::CastSelf, "#{sRangeSelf}");
            add(ESM::MagicEffect::CastTouch, "#{sRangeTouch}");
            add(ESM::MagicEffect::CastTarget, "#{sRangeTarget}");
            return text;
        }

        std::int32_t playerGold()
        {
            const MWWorld::Ptr player = MWMechanics::getPlayer();
            return player.getClass().getContainerStore(player).count(MWWorld::ContainerStore::sGoldId);
        }

        std::vector<MWWorld::Ptr> inventoryItems(std::int32_t filter)
        {
            SortFilterItemModel model(std::make_unique<InventoryItemModel>(MWMechanics::getPlayer()));
            model.setFilter(filter);
            model.update();
            std::vector<MWWorld::Ptr> items;
            for (std::size_t i = 0; i < model.getItemCount(); ++i)
                items.push_back(model.getItem(static_cast<ItemModel::ModelIndex>(i)).mBase);
            return items;
        }
    }

    EffectCraftPanel::EffectCraftPanel(EnchantingDialog& window)
        : mWindow(window)
        , mEditor(window)
        , mEnchant(&window)
    {
    }

    EffectCraftPanel::EffectCraftPanel(SpellCreationDialog& window)
        : mWindow(window)
        , mEditor(window)
        , mSpell(&window)
    {
    }

    MWWorld::Ptr EffectCraftPanel::merchant() const
    {
        return mEnchant != nullptr ? mEnchant->mPtr : mSpell->mPtr;
    }

    MyGUI::EditBox* EffectCraftPanel::nameEdit() const
    {
        return mEnchant != nullptr ? mEnchant->mName : mSpell->mNameEdit;
    }

    void EffectCraftPanel::nameAfterFirstEffect()
    {
        // A new spell is named after its first effect, such as "Fortify Strength", so the player doesn't have to
        // type a name. Enchantments are named after their item already.
        if (mSpell == nullptr || !nameEdit()->getCaption().empty() || mEditor.mEffects.empty())
            return;
        const ESM::ENAMstruct& effect = mEditor.mEffects.front();
        const ESM::MagicEffect* magicEffect = store().get<ESM::MagicEffect>().find(effect.mEffectID);
        const std::string name = MWMechanics::getMagicEffectString(*magicEffect,
            store().get<ESM::Attribute>().search(effect.mAttribute), store().get<ESM::Skill>().search(effect.mSkill));
        nameEdit()->setCaption(MyGUI::UString(name));
    }

    EffectCraftPanel::~EffectCraftPanel()
    {
        if (mRoot != nullptr)
            MyGUI::Gui::getInstance().destroyWidget(mRoot);
    }

    void EffectCraftPanel::show()
    {
        if (mRoot == nullptr)
            mRoot = createPanelRoot("ControllerMenus");
        if (mRoot == nullptr)
            return;
        mRoot->setVisible(true);
        mPicker = Picker::Effects;
        mListFocused = false;
        mList.reset();
        mPendingEffect = nullptr;
        mHeldDirection.reset();
        // The highlight starts on the first thing still to choose.
        mLineFocus = 0;
        focusNextLine();
        update();
    }

    void EffectCraftPanel::hide()
    {
        if (mRoot != nullptr)
            mRoot->setVisible(false);
        mEntries.clear();
    }

    bool EffectCraftPanel::isSelfEnchanting() const
    {
        // The window has no enchanter only when the player enchants with their own soul gem.
        return mEnchant != nullptr && (merchant().isEmpty() || merchant() == MWMechanics::getPlayer());
    }

    bool EffectCraftPanel::isEditing() const
    {
        return mEditor.mAddEffectDialog.isVisible();
    }

    std::vector<EffectCraftPanel::Line> EffectCraftPanel::lines() const
    {
        std::vector<Line> result;
        if (mEnchant != nullptr)
            result = { { Line::Kind::Item }, { Line::Kind::SoulGem }, { Line::Kind::CastType } };
        for (std::size_t i = 0; i < mEditor.mEffects.size(); ++i)
            result.push_back({ Line::Kind::Effect, static_cast<std::int32_t>(i) });
        if (mEditor.mEffects.size() < sMaxEffects)
            result.push_back({ Line::Kind::AddEffect });
        return result;
    }

    void EffectCraftPanel::focusNextLine()
    {
        // The first of the item and the soul gem that is still missing, or else adding an effect.
        const std::vector<Line> all = lines();
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const bool missing = (all[i].mKind == Line::Kind::Item && mEnchant->mEnchanting.itemEmpty())
                || (all[i].mKind == Line::Kind::SoulGem && mEnchant->mEnchanting.soulEmpty())
                || all[i].mKind == Line::Kind::AddEffect;
            if (missing)
            {
                mLineFocus = static_cast<std::int32_t>(i);
                return;
            }
        }
        mLineFocus = static_cast<std::int32_t>(all.size()) - 1;
    }

    std::vector<EffectCraftPanel::Setting> EffectCraftPanel::settings() const
    {
        const EditEffectDialog& dialog = mEditor.mAddEffectDialog;
        std::vector<Setting> result = { Setting::Range };
        if (dialog.mMagnitudeBox->getVisible())
        {
            result.push_back(Setting::MagnitudeMin);
            result.push_back(Setting::MagnitudeMax);
        }
        if (dialog.mDurationBox->getVisible())
            result.push_back(Setting::Duration);
        if (dialog.mAreaBox->getVisible())
            result.push_back(Setting::Area);
        return result;
    }

    void EffectCraftPanel::setPicker(Picker picker)
    {
        mPicker = picker;
        mList.reset();
    }

    void EffectCraftPanel::readEntries()
    {
        mEntries.clear();
        switch (mPicker)
        {
            case Picker::Effects:
            {
                // The effects the player knows from their spells, grouped by school.
                std::map<std::string, std::vector<Entry>> groups;
                for (MyGUI::Button* button : mEditor.mAvailableButtons)
                {
                    // Each of the editor's effect buttons holds its effect's ID.
                    const ESM::RefId id = *button->getUserData<ESM::RefId>();
                    const ESM::MagicEffect* effect = store().get<ESM::MagicEffect>().find(id);
                    Entry entry;
                    entry.mId = id;
                    entry.mIcon = effectIcon(*effect);
                    entry.mName = escaped(effect->mName);
                    entry.mDetail = escaped(allowedRanges(*effect, mEditor.mConstantEffect));
                    const bool targetsOne
                        = effect->mData.mFlags & (ESM::MagicEffect::TargetSkill | ESM::MagicEffect::TargetAttribute);
                    entry.mAdded = !targetsOne
                        && std::any_of(mEditor.mEffects.begin(), mEditor.mEffects.end(),
                            [&](const ESM::ENAMstruct& added) { return added.mEffectID == id; });
                    const ESM::Skill* school = store().get<ESM::Skill>().search(effect->mData.mSchool);
                    groups[school != nullptr ? school->mName : std::string()].push_back(std::move(entry));
                }
                for (auto& [school, entries] : groups)
                {
                    mEntries.push_back(Entry{ .mHeader = escaped(school) });
                    std::stable_sort(entries.begin(), entries.end(),
                        [](const Entry& a, const Entry& b) { return a.mName < b.mName; });
                    for (Entry& entry : entries)
                        mEntries.push_back(std::move(entry));
                }
                break;
            }
            case Picker::Items:
            {
                const float mult = store().get<ESM::GameSetting>().find("fEnchantmentMult")->mValue.getFloat();
                for (const MWWorld::Ptr& item : inventoryItems(SortFilterItemModel::Filter_OnlyEnchantable))
                {
                    Entry entry;
                    entry.mItem = item;
                    entry.mName = escaped(item.getClass().getName(item));
                    entry.mDetail = "#{Interface:EnchantCapacity} "
                        + std::to_string(static_cast<std::int32_t>(
                            static_cast<float>(item.getClass().getEnchantmentPoints(item)) * mult));
                    entry.mAdded = item == mEnchant->mEnchanting.getOldItem();
                    mEntries.push_back(std::move(entry));
                }
                break;
            }
            case Picker::SoulGems:
            {
                for (const MWWorld::Ptr& gem : inventoryItems(SortFilterItemModel::Filter_OnlyChargedSoulstones))
                {
                    const ESM::Creature* soul = store().get<ESM::Creature>().search(gem.getCellRef().getSoul());
                    Entry entry;
                    entry.mItem = gem;
                    entry.mName = escaped(gem.getClass().getName(gem));
                    if (soul != nullptr)
                        entry.mDetail = escaped(soul->mName) + ",  #{Interface:EnchantSoulStrength} "
                            + std::to_string(soul->mData.mSoul);
                    entry.mAdded = gem == mEnchant->mEnchanting.getGem();
                    mEntries.push_back(std::move(entry));
                }
                break;
            }
            case Picker::Skills:
                for (const ESM::Skill& skill : store().get<ESM::Skill>())
                {
                    Entry entry;
                    entry.mId = skill.mId;
                    entry.mIcon = std::string(skill.mIcon.getNormalized().value());
                    entry.mName = escaped(skill.mName);
                    mEntries.push_back(std::move(entry));
                }
                break;
            case Picker::Attributes:
                for (const ESM::Attribute& attribute : store().get<ESM::Attribute>())
                {
                    Entry entry;
                    entry.mId = attribute.mId;
                    entry.mIcon = std::string(attribute.mIcon.getNormalized().value());
                    entry.mName = escaped(attribute.mName);
                    mEntries.push_back(std::move(entry));
                }
                break;
        }
        mList.setFocus(std::clamp(mList.getFocus(), 0, std::max(0, entryCount() - 1)));
    }

    std::int32_t EffectCraftPanel::entryCount() const
    {
        return static_cast<std::int32_t>(
            std::count_if(mEntries.begin(), mEntries.end(), [](const Entry& entry) { return entry.mHeader.empty(); }));
    }

    const EffectCraftPanel::Entry* EffectCraftPanel::focusedEntry() const
    {
        std::int32_t index = 0;
        for (const Entry& entry : mEntries)
        {
            if (!entry.mHeader.empty())
                continue;
            if (index++ == mList.getFocus())
                return &entry;
        }
        return nullptr;
    }

    void EffectCraftPanel::update()
    {
        if (mRoot == nullptr || !mRoot->getVisible())
            return;
        // The window opens before it knows who enchants or makes the spell, and the panel draws again once it does.
        if (merchant().isEmpty())
            return;
        readEntries();
        mLineFocus = std::clamp(mLineFocus, 0, static_cast<std::int32_t>(lines().size()) - 1);
        if (isEditing())
            mSettingFocus = std::clamp(mSettingFocus, 0, static_cast<std::int32_t>(settings().size()) - 1);

        clearPanel(mRoot);
        const MyGUI::IntSize size = mRoot->getSize();
        addRect(mRoot, 0, 0, size.width, size.height, MyGUI::Colour::Black)->setNeedMouseFocus(true);

        // The title, and the skill or the gold that decides what the player can make.
        const bool self = isSelfEnchanting();
        addText(mRoot, sMargin, 20, size.width - 2 * sMargin, 40,
            mSpell != nullptr ? "#{Interface:SpellmakingTitle}" : "#{Interface:EnchantTitle}", sFontTitle,
            sBrightColour);
        std::string status;
        if (self)
        {
            const MWWorld::Ptr player = MWMechanics::getPlayer();
            status = "#{sSkillEnchant}  "
                + std::to_string(static_cast<std::int32_t>(player.getClass().getSkill(player, ESM::Skill::Enchant)));
        }
        else if (!merchant().isEmpty())
            status = escaped(merchant().getClass().getName(merchant())) + "      #{Interface:BarterYourGold}  "
                + std::to_string(playerGold());
        addText(mRoot, sMargin, 20, size.width - 2 * sMargin, 40, status, sFontSmall, sDimColour,
            MyGUI::Align::Right | MyGUI::Align::VCenter);
        addRect(mRoot, sMargin, 66, size.width - 2 * sMargin, 1, sAccentColour, 0.2f);

        const std::int32_t top = 82;
        const std::int32_t bottom = size.height - sContentBottomMargin;
        const std::int32_t listW
            = static_cast<std::int32_t>((static_cast<float>(size.width - 2 * sMargin - 16)) * 0.42f);
        if (isEditing())
            drawEditor(sMargin, top, listW, bottom - top);
        else
            drawList(sMargin, top, listW, bottom - top);
        const std::int32_t px = sMargin + listW + 16;
        drawSummary(px, top, size.width - sMargin - px, bottom - top);
    }

    void EffectCraftPanel::drawList(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h)
    {
        addRect(mRoot, x, y, w, h, sPanelColour, 0.9f);
        std::string title = "#{sMagicEffects}";
        std::string empty = "#{Interface:EnchantNoEffects}";
        if (mPicker == Picker::Items)
        {
            title = "#{sItem}";
            empty = "#{Interface:EnchantNoItems}";
        }
        else if (mPicker == Picker::SoulGems)
        {
            title = "#{sSoulGem}";
            empty = "#{Interface:EnchantNoSoulGems}";
        }
        else if (mPicker == Picker::Skills)
            title = "#{Interface:EnchantWhichSkill}";
        else if (mPicker == Picker::Attributes)
            title = "#{Interface:EnchantWhichAttribute}";
        addText(mRoot, x + 16, y + 8, w - 32, 30, title, sFontLarge, sBrightColour);

        const std::int32_t listTop = y + 44;
        const std::int32_t listBottom = y + h - 6;
        std::vector<ControllerList::Row> rows;
        for (const Entry& entry : mEntries)
            rows.push_back({ entry.mHeader.empty() ? sEntryHeight : sHeaderHeight, entry.mHeader.empty() });

        // Where the list's focused entry is drawn, or -1 when it is out of view.
        std::int32_t focusedY = -1;
        const auto drawRow = [&](std::size_t i, std::int32_t rowY, bool isFocus) {
            const Entry& entry = mEntries[i];
            if (!entry.mHeader.empty())
            {
                addText(mRoot, x + 12, rowY + 4, w - 24, 24, entry.mHeader, sFontSmall, sBrightColour);
                addRect(mRoot, x + 12, rowY + 27, w - 24, 1, sAccentColour, 0.25f);
                return;
            }
            if (isFocus)
                focusedY = rowY;
            const bool focused = mListFocused && isFocus;
            const std::int32_t rx = x + 4;
            const std::int32_t rw = w - 8;
            if (focused)
            {
                addRect(mRoot, rx, rowY, rw, sEntryHeight - 2, sAccentColour, 0.16f);
                addRect(mRoot, rx, rowY, 3, sEntryHeight - 2, sAccentColour);
            }
            const std::int32_t iconSize = sEntryHeight - 16;
            if (!entry.mItem.isEmpty())
                addIcon(mRoot, rx + 10, rowY + 7, iconSize, entry.mItem, false);
            else if (!entry.mIcon.empty())
                addImage(mRoot, rx + 10, rowY + 7, iconSize, entry.mIcon);
            const std::int32_t textX = rx + 10 + iconSize + 12;
            const std::int32_t textW = rx + rw - 12 - textX;
            const bool hasDetail = !entry.mDetail.empty();
            addText(mRoot, textX, rowY + (hasDetail ? 2 : 0), textW, hasDetail ? 26 : sEntryHeight - 2, entry.mName,
                sFontNormal, focused ? sActiveColour : (entry.mAdded ? sNewColour : sBrightColour));
            if (hasDetail)
                addText(mRoot, textX, rowY + 26, textW, 22, entry.mDetail, sFontSmall, sDimColour);
        };
        // Pointing at an entry moves the highlight to the list and onto it. Clicking an entry picks it, as A does.
        if (!mList.draw(
                mRoot, x + 4, listTop, w - 8, listBottom - listTop, rows, drawRow,
                [this] {
                    mListFocused = true;
                    update();
                },
                [this] {
                    mListFocused = true;
                    pressButton(SDL_GAMEPAD_BUTTON_SOUTH);
                }))
        {
            std::int32_t ty = listTop;
            for (const std::string& line : wrapText(mRoot, localised(empty), w - 32, sFontNormal, 3))
            {
                addText(mRoot, x + 16, ty, w - 32, 26, escaped(line), sFontNormal, sDimColour);
                ty += 26;
            }
            return;
        }

        // The list only reacts to pointing at an entry other than its focused one. While the right side has the
        // highlight, pointing at the list's focused entry has to move the highlight to the list as well.
        if (!mListFocused && focusedY >= 0)
            addPointerTarget(
                mRoot, x + 4, focusedY, w - 8, sEntryHeight,
                [this] {
                    if (mListFocused)
                        return;
                    mListFocused = true;
                    update();
                },
                [this] {
                    mListFocused = true;
                    pressButton(SDL_GAMEPAD_BUTTON_SOUTH);
                });
    }

    void EffectCraftPanel::drawEditor(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h)
    {
        const EditEffectDialog& dialog = mEditor.mAddEffectDialog;
        const ESM::ENAMstruct& effect = dialog.mEffect;
        addRect(mRoot, x, y, w, h, sPanelColour, 0.9f);
        addRect(mRoot, x, y, w, 1, sAccentColour, 0.3f);

        // The effect, and the skill or attribute it works on.
        addImage(mRoot, x + 16, y + 14, 48, effectIcon(*dialog.mMagicEffect));
        std::string name = escaped(dialog.mMagicEffect->mName);
        if (const ESM::Skill* skill = store().get<ESM::Skill>().search(effect.mSkill))
            name += ": " + escaped(skill->mName);
        else if (const ESM::Attribute* attribute = store().get<ESM::Attribute>().search(effect.mAttribute))
            name += ": " + escaped(attribute->mName);
        addText(mRoot, x + 76, y + 14, w - 92, 48, name, sFontLarge, sBrightColour);

        // Each setting, with its value and a bar for where the value sits in its range.
        const std::vector<Setting> all = settings();
        std::int32_t ry = y + 80;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const bool focused = static_cast<std::int32_t>(i) == mSettingFocus;
            if (focused)
            {
                addRect(mRoot, x + 4, ry, w - 8, sSettingHeight - 4, sAccentColour, 0.16f);
                addRect(mRoot, x + 4, ry, 3, sSettingHeight - 4, sAccentColour);
            }
            std::string label;
            std::string value;
            const MyGUI::ScrollBar* slider = nullptr;
            switch (all[i])
            {
                case Setting::Range:
                    label = "#{sRange}";
                    value = rangeKey(effect.mRange);
                    break;
                case Setting::MagnitudeMin:
                    label = "#{sMagnitude}";
                    value = std::to_string(effect.mMagnMin);
                    slider = dialog.mMagnitudeMinSlider;
                    break;
                case Setting::MagnitudeMax:
                    label = "#{sMagnitude} #{sTo}";
                    value = std::to_string(effect.mMagnMax);
                    slider = dialog.mMagnitudeMaxSlider;
                    break;
                case Setting::Duration:
                    label = "#{sDuration}";
                    value = std::to_string(effect.mDuration);
                    slider = dialog.mDurationSlider;
                    break;
                case Setting::Area:
                    label = "#{sArea}";
                    value = std::to_string(effect.mArea);
                    slider = dialog.mAreaSlider;
                    break;
            }
            addText(mRoot, x + 20, ry + 2, w - 40, 28, label, sFontNormal, focused ? sActiveColour : sTextColour);
            addText(mRoot, x + 20, ry + 2, w - 40, 28, value, sFontLarge, sBrightColour,
                MyGUI::Align::Right | MyGUI::Align::VCenter);
            // Pointing at a setting highlights it. Clicking the range changes it, as left or right does.
            const std::int32_t index = static_cast<std::int32_t>(i);
            const bool isRange = all[i] == Setting::Range;
            addPointerTarget(
                mRoot, x + 4, ry, w - 8, sSettingHeight - 4,
                [this, index] {
                    if (mSettingFocus == index)
                        return;
                    mSettingFocus = index;
                    update();
                },
                [this, index, isRange] {
                    mSettingFocus = index;
                    if (isRange)
                        adjust(1);
                    update();
                });
            if (slider != nullptr && slider->getScrollRange() > 1)
            {
                const float fraction = static_cast<float>(slider->getScrollPosition())
                    / (static_cast<float>(slider->getScrollRange() - 1));
                addRect(mRoot, x + 20, ry + 36, w - 40, 6, MyGUI::Colour::Black, 0.6f);
                addRect(mRoot, x + 20, ry + 36,
                    std::max(2, static_cast<std::int32_t>((static_cast<float>(w - 40)) * fraction)), 6, sAccentColour,
                    0.8f);
                // Clicking the bar sets the value to the point clicked, and a finger can drag along it.
                addSliderPointerTarget(mRoot, x + 20, ry + 28, w - 40, 22, nullptr,
                    [this, index](float fraction) { setValueAt(index, fraction); });
            }
            ry += sSettingHeight;
        }

        // What the highlighted setting does, in the game's own words.
        std::vector<Hint> hints = { { SDL_GAMEPAD_BUTTON_DPAD_LEFT, "#{Interface:EnchantChange}" },
            { SDL_GAMEPAD_BUTTON_SOUTH, "#{Interface:OK}" } };
        if (dialog.mEditing)
            hints.emplace_back(SDL_GAMEPAD_BUTTON_WEST, "#{sDelete}");
        const std::int32_t hintsTop = drawHints(mRoot, x + 16, w - 32, y + h, hints);
        if (!all.empty())
        {
            std::string help = "#{sRangeDes}";
            const Setting focused = all[static_cast<std::size_t>(
                std::clamp(mSettingFocus, 0, static_cast<std::int32_t>(all.size()) - 1))];
            if (focused == Setting::MagnitudeMin || focused == Setting::MagnitudeMax)
                help = "#{sMagnitudeDes}";
            else if (focused == Setting::Duration)
                help = "#{sDurationDes}";
            else if (focused == Setting::Area)
                help = "#{sAreaDes}";
            // The game's description of the setting, and how to change it faster, as two paragraphs.
            std::vector<std::string> lines = wrapText(mRoot, localised(help), w - 32, sFontSmall, 3);
            if (focused != Setting::Range)
            {
                lines.emplace_back();
                for (std::string& line :
                    wrapText(mRoot, localised("#{Interface:EnchantFaster}"), w - 32, sFontSmall, 2))
                    lines.push_back(std::move(line));
            }
            std::int32_t hy = hintsTop - 12 - static_cast<std::int32_t>(lines.size()) * 21;
            for (const std::string& line : lines)
            {
                addText(mRoot, x + 16, hy, w - 32, 21, escaped(line), sFontSmall, sDimColour);
                hy += 21;
            }
        }
    }

    void EffectCraftPanel::drawSummary(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h)
    {
        addRect(mRoot, x, y, w, h, sPanelColour, 0.9f);
        addRect(mRoot, x, y, w, 1, sAccentColour, 0.3f);

        // The name of the new item or spell.
        const std::string name = nameEdit()->getCaption().asUTF8();
        const std::string placeholder
            = mSpell != nullptr ? "#{Interface:SpellmakingNewSpell}" : "#{Interface:EnchantNewItem}";
        addText(mRoot, x + 16, y + 10, w - 32, 34, name.empty() ? placeholder : escaped(name), sFontLarge,
            name.empty() ? sDimColour : sBrightColour);

        const std::vector<Line> all = lines();
        const bool editing = isEditing();
        const bool rightFocused = !mListFocused && !editing;
        std::int32_t ry = y + 52;
        // Pointing at a line moves the highlight onto it, and clicking a line chooses it, as A does. The lines can't
        // be chosen while an effect is being edited.
        const auto addLineTarget = [&](std::size_t i, std::int32_t height) {
            if (editing)
                return;
            const std::int32_t index = static_cast<std::int32_t>(i);
            addPointerTarget(
                mRoot, x + 4, ry, w - 8, height - 2,
                [this, index] {
                    if (!mListFocused && mLineFocus == index)
                        return;
                    mListFocused = false;
                    mLineFocus = index;
                    update();
                },
                [this, index] {
                    mListFocused = false;
                    mLineFocus = index;
                    pressButton(SDL_GAMEPAD_BUTTON_SOUTH);
                });
        };
        const auto highlight = [&](std::size_t i, std::int32_t height) {
            if (rightFocused && static_cast<std::int32_t>(i) == mLineFocus)
            {
                addRect(mRoot, x + 4, ry, w - 8, height - 2, sAccentColour, 0.16f);
                addRect(mRoot, x + 4, ry, 3, height - 2, sAccentColour);
            }
            return rightFocused && static_cast<std::int32_t>(i) == mLineFocus;
        };
        const std::int32_t labelW = 130;
        const std::int32_t valueX = x + 16 + labelW;
        const std::int32_t valueW = x + w - 16 - valueX;
        bool effectsHeading = false;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const Line& line = all[i];
            if (line.mKind == Line::Kind::Effect || line.mKind == Line::Kind::AddEffect)
            {
                if (!effectsHeading)
                {
                    effectsHeading = true;
                    ry += 6;
                    addText(mRoot, x + 16, ry, w - 32, 22, "#{sEffects}", sFontSmall, sDimColour);
                    ry += 24;
                }
                if (ry + sEffectLineHeight > y + h - 190)
                    break;
                const bool focused = highlight(i, sEffectLineHeight);
                addLineTarget(i, sEffectLineHeight);
                if (line.mKind == Line::Kind::AddEffect)
                    addText(mRoot, x + 20, ry, w - 40, sEffectLineHeight - 2, "+  #{Interface:EnchantAddEffect}",
                        sFontNormal, focused ? sActiveColour : sTextColour);
                else
                {
                    const ESM::ENAMstruct& effect = mEditor.mEffects[static_cast<std::size_t>(line.mEffect)];
                    const ESM::MagicEffect* magicEffect = store().get<ESM::MagicEffect>().find(effect.mEffectID);
                    addImage(mRoot, x + 20, ry + 3, sEffectLineHeight - 6, effectIcon(*magicEffect));
                    addText(mRoot, x + 20 + sEffectLineHeight + 4, ry, w - 44 - sEffectLineHeight,
                        sEffectLineHeight - 2, escaped(describeEffect(effect, mEditor.mConstantEffect)), sFontNormal,
                        focused ? sActiveColour : sNewColour);
                }
                ry += sEffectLineHeight;
                continue;
            }

            const bool focused = highlight(i, sLineHeight);
            addLineTarget(i, sLineHeight);
            const MyGUI::Colour labelColour = focused ? sActiveColour : sTextColour;
            MWMechanics::Enchanting& enchanting = mEnchant->mEnchanting;
            if (line.mKind == Line::Kind::Item || line.mKind == Line::Kind::SoulGem)
            {
                const bool isItem = line.mKind == Line::Kind::Item;
                const MWWorld::Ptr ptr = isItem ? enchanting.getOldItem() : enchanting.getGem();
                addText(mRoot, x + 20, ry, labelW, sLineHeight - 2, isItem ? "#{sItem}" : "#{sSoulGem}", sFontNormal,
                    labelColour);
                if (ptr.isEmpty())
                    addText(mRoot, valueX, ry, valueW, sLineHeight - 2,
                        isItem ? "#{Interface:EnchantChooseItem}" : "#{Interface:EnchantChooseSoulGem}", sFontNormal,
                        sDimColour);
                else
                {
                    addIcon(mRoot, valueX, ry + 4, sLineHeight - 10, ptr, false);
                    std::string text = escaped(ptr.getClass().getName(ptr));
                    if (!isItem)
                        if (const ESM::Creature* soul = store().get<ESM::Creature>().search(ptr.getCellRef().getSoul()))
                            text += " (" + escaped(soul->mName) + ")";
                    addText(mRoot, valueX + sLineHeight - 4, ry, valueW - sLineHeight + 4, sLineHeight - 2, text,
                        sFontNormal, sBrightColour);
                }
            }
            else
            {
                addText(
                    mRoot, x + 20, ry, labelW, sLineHeight - 2, "#{OMWEngine:EnchantType}", sFontNormal, labelColour);
                addText(mRoot, valueX, ry, valueW, sLineHeight - 2,
                    enchanting.itemEmpty() ? "-" : castStyleKey(enchanting.getCastStyle()), sFontNormal,
                    enchanting.itemEmpty() ? sDimColour : sBrightColour);
            }
            ry += sLineHeight;
        }

        // From the bottom up: the button hints, what the highlighted line is for, and the numbers.
        std::vector<Hint> hints;
        if (rightFocused && mLineFocus < static_cast<std::int32_t>(all.size()))
        {
            switch (all[static_cast<std::size_t>(mLineFocus)].mKind)
            {
                case Line::Kind::Item:
                case Line::Kind::SoulGem:
                case Line::Kind::AddEffect:
                    hints.emplace_back(SDL_GAMEPAD_BUTTON_SOUTH, "#{Interface:EnchantChoose}");
                    break;
                case Line::Kind::CastType:
                    if (!mEnchant->mEnchanting.itemEmpty())
                        hints.emplace_back(SDL_GAMEPAD_BUTTON_SOUTH, "#{Interface:EnchantChange}");
                    break;
                case Line::Kind::Effect:
                    hints.emplace_back(SDL_GAMEPAD_BUTTON_SOUTH, "#{Interface:EnchantEdit}");
                    break;
            }
        }
        else if (mListFocused && !isEditing() && focusedEntry() != nullptr)
            hints.emplace_back(SDL_GAMEPAD_BUTTON_SOUTH,
                mPicker == Picker::Effects ? "#{Interface:EnchantAdd}" : "#{Interface:EnchantChoose}");
        if (!isEditing())
        {
            hints.emplace_back(
                SDL_GAMEPAD_BUTTON_WEST, isSelfEnchanting() ? "#{Interface:Create}" : "#{Interface:Buy}");
            hints.emplace_back(SDL_GAMEPAD_BUTTON_LEFT_STICK, "#{Interface:AlchemyRename}");
        }
        std::int32_t by = drawHints(mRoot, x + 16, w - 32, y + h, hints) - 10;

        if (rightFocused && mLineFocus < static_cast<std::int32_t>(all.size()))
        {
            std::string help;
            switch (all[static_cast<std::size_t>(mLineFocus)].mKind)
            {
                case Line::Kind::Item:
                    help = "#{sEnchantmentHelp1}";
                    break;
                case Line::Kind::SoulGem:
                    help = "#{sEnchantmentHelp2}";
                    break;
                case Line::Kind::CastType:
                    help = "#{Interface:EnchantCastTypeHelp}";
                    break;
                default:
                    help = mSpell != nullptr ? "#{sSpellmakingHelp6}" : "#{sEnchantmentHelp10}";
                    break;
            }
            const std::vector<std::string> lines = wrapText(mRoot, localised(help), w - 32, sFontSmall, 3);
            by -= static_cast<std::int32_t>(lines.size()) * 21;
            std::int32_t hy = by;
            for (const std::string& line : lines)
            {
                addText(mRoot, x + 16, hy, w - 32, 21, escaped(line), sFontSmall, sDimColour);
                hy += 21;
            }
            by -= 10;
        }

        // The numbers, in two columns.
        std::vector<std::pair<std::string, std::pair<std::string, MyGUI::Colour>>> facts;
        if (mSpell != nullptr)
        {
            // The spellmaking window works these out whenever the effects change.
            const std::int32_t price = MyGUI::utility::parseInt(mSpell->mPriceLabel->getCaption());
            facts.push_back({ "#{sEnchantmentMenu4}", { mSpell->mMagickaCost->getCaption().asUTF8(), sBrightColour } });
            facts.push_back(
                { "#{sSpellmakingMenu1}", { mSpell->mSuccessChance->getCaption().asUTF8() + "%", sBrightColour } });
            facts.push_back({ "#{sBarterDialog7}",
                { std::to_string(price) + " #{Interface:BarterGoldShort}",
                    price > playerGold() ? sWorseColour : sBrightColour } });
        }
        else
        {
            MWMechanics::Enchanting& enchanting = mEnchant->mEnchanting;
            const std::int32_t points = static_cast<std::int32_t>(enchanting.getEnchantPoints(false));
            const std::int32_t maxPoints = enchanting.getMaxEnchantValue();
            facts.push_back({ "#{Interface:EnchantPoints}",
                { std::to_string(points) + " / " + std::to_string(maxPoints),
                    points > maxPoints ? sWorseColour : sBrightColour } });
            facts.push_back({ "#{sCastCost}", { std::to_string(enchanting.getEffectiveCastCost()), sBrightColour } });
            facts.push_back(
                { "#{Interface:MagicCharge}", { std::to_string(enchanting.getGemCharge()), sBrightColour } });
            if (!isSelfEnchanting())
            {
                const std::int32_t price = enchanting.getEnchantPrice();
                facts.push_back({ "#{sBarterDialog7}",
                    { std::to_string(price) + " #{Interface:BarterGoldShort}",
                        price > playerGold() ? sWorseColour : sBrightColour } });
            }
            else if (Settings::game().mShowEnchantChance)
                facts.push_back({ "#{Interface:MagicChance}",
                    { std::to_string(std::clamp(enchanting.getEnchantChance(), 0, 100)) + "%", sBrightColour } });
        }
        const std::int32_t rows = (static_cast<std::int32_t>(facts.size()) + 1) / 2;
        by -= rows * 28;
        const std::int32_t columnW = (w - 32 - 24) / 2;
        for (std::size_t i = 0; i < facts.size(); ++i)
        {
            const std::int32_t fx = x + 16 + static_cast<std::int32_t>(i % 2) * (columnW + 24);
            const std::int32_t fy = by + static_cast<std::int32_t>(i / 2) * 28;
            addText(mRoot, fx, fy, columnW, 26, facts[i].first, sFontNormal, sTextColour);
            addText(mRoot, fx, fy, columnW, 26, facts[i].second.first, sFontNormal, facts[i].second.second,
                MyGUI::Align::Right | MyGUI::Align::VCenter);
        }
        addRect(mRoot, x + 16, by - 8, w - 32, 1, sAccentColour, 0.2f);
    }

    void EffectCraftPanel::onFrame(float duration)
    {
        if (mRoot == nullptr || !mRoot->getVisible())
            return;
        const WindowBase* active = windowManager().getActiveControllerWindow();
        if (active != &mWindow && active != &mEditor.mAddEffectDialog)
        {
            mHeldDirection.reset();
            mAdjustTime = 0.f;
            return;
        }

        // While a value is being changed, holding left or right changes it faster and faster.
        const MWBase::InputManager& input = *MWBase::Environment::get().getInputManager();
        const bool sideways = input.isControllerButtonPressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT)
            || input.isControllerButtonPressed(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
            || std::abs(input.getControllerAxisValue(SDL_GAMEPAD_AXIS_LEFTX)) > 0.5f;
        mAdjustTime = sideways ? mAdjustTime + duration : 0.f;

        std::int32_t dx = 0;
        std::int32_t dy = 0;
        if (!mHeldDirection.update(duration, dx, dy))
            return;
        if (isEditing())
        {
            if (dy != 0)
                mSettingFocus = std::clamp(mSettingFocus + dy, 0, static_cast<std::int32_t>(settings().size()) - 1);
            else if (dx != 0)
            {
                const std::int32_t step = mAdjustTime > 3.f ? 10 : (mAdjustTime > 1.2f ? 5 : 1);
                adjust(dx * step);
            }
        }
        else if (dx < 0 && !mListFocused)
            mListFocused = true;
        else if (dx > 0 && mListFocused)
            mListFocused = false;
        else if (dy != 0 && mListFocused)
            mList.setFocus(std::clamp(mList.getFocus() + dy, 0, std::max(0, entryCount() - 1)));
        else if (dy != 0)
            mLineFocus = std::clamp(mLineFocus + dy, 0, static_cast<std::int32_t>(lines().size()) - 1);
        update();
    }

    bool EffectCraftPanel::onControllerButtonEvent(const SDL_GamepadButtonEvent& arg)
    {
        switch (arg.button)
        {
            case SDL_GAMEPAD_BUTTON_SOUTH:
                if (mListFocused)
                    chooseEntry();
                else
                    chooseLine();
                break;
            case SDL_GAMEPAD_BUTTON_EAST:
                if (mListFocused && mPicker != Picker::Effects)
                {
                    setPicker(Picker::Effects);
                    mListFocused = false;
                    mPendingEffect = nullptr;
                }
                else if (mListFocused)
                    mListFocused = false;
                else
                {
                    if (mSpell != nullptr)
                        mSpell->onCancelButtonClicked(nullptr);
                    else
                        mEnchant->onCancelButtonClicked(nullptr);
                    return true;
                }
                break;
            case SDL_GAMEPAD_BUTTON_WEST:
                if (mSpell != nullptr)
                    mSpell->onBuyButtonClicked(nullptr);
                else
                    mEnchant->onBuyButtonClicked(nullptr);
                break;
            case SDL_GAMEPAD_BUTTON_LEFT_STICK:
                rename();
                return true;
            default:
                // The d-pad and the left stick are read every frame in onFrame, so they repeat while held.
                return true;
        }
        update();
        return true;
    }

    bool EffectCraftPanel::onEditorButton(const SDL_GamepadButtonEvent& arg)
    {
        EditEffectDialog& dialog = mEditor.mAddEffectDialog;
        switch (arg.button)
        {
            case SDL_GAMEPAD_BUTTON_SOUTH:
                dialog.onOkButtonClicked(nullptr);
                playSound("Menu Click");
                break;
            case SDL_GAMEPAD_BUTTON_EAST:
                dialog.onCancelButtonClicked(nullptr);
                break;
            case SDL_GAMEPAD_BUTTON_WEST:
                if (dialog.mEditing)
                    dialog.onDeleteButtonClicked(nullptr);
                break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                adjust(-10);
                break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                adjust(10);
                break;
            default:
                // The d-pad and the left stick are read every frame in onFrame, so they repeat while held.
                return true;
        }
        if (!isEditing())
        {
            nameAfterFirstEffect();
            // Back on the right side, on the effect just added or edited.
            mListFocused = false;
            setPicker(Picker::Effects);
            const std::vector<Line> all = lines();
            for (std::size_t i = 0; i < all.size(); ++i)
                if (all[i].mKind == Line::Kind::Effect && all[i].mEffect == mEditor.mSelectedEffect)
                    mLineFocus = static_cast<std::int32_t>(i);
            mLineFocus = std::clamp(mLineFocus, 0, static_cast<std::int32_t>(all.size()) - 1);
        }
        update();
        return true;
    }

    void EffectCraftPanel::chooseEntry()
    {
        const Entry* entry = focusedEntry();
        if (entry == nullptr)
            return;
        switch (mPicker)
        {
            case Picker::Effects:
                addEffect(entry->mId);
                break;
            case Picker::Items:
                pickItem(entry->mItem);
                break;
            case Picker::SoulGems:
                pickSoulGem(entry->mItem);
                break;
            case Picker::Skills:
            case Picker::Attributes:
            {
                if (mPendingEffect == nullptr)
                    return;
                const ESM::RefId id = entry->mId;
                const bool skill = mPicker == Picker::Skills;
                setPicker(Picker::Effects);
                EditEffectDialog& dialog = mEditor.mAddEffectDialog;
                dialog.newEffect(mPendingEffect);
                if (skill)
                    dialog.setSkill(id);
                else
                    dialog.setAttribute(id);
                mPendingEffect = nullptr;
                mSettingFocus = 0;
                playSound("Menu Click");
                break;
            }
        }
    }

    void EffectCraftPanel::chooseLine()
    {
        const std::vector<Line> all = lines();
        if (mLineFocus >= static_cast<std::int32_t>(all.size()))
            return;
        const Line& line = all[static_cast<std::size_t>(mLineFocus)];
        switch (line.mKind)
        {
            case Line::Kind::Item:
                setPicker(Picker::Items);
                mListFocused = true;
                break;
            case Line::Kind::SoulGem:
                setPicker(Picker::SoulGems);
                mListFocused = true;
                break;
            case Line::Kind::CastType:
                if (mEnchant->mEnchanting.itemEmpty())
                    return;
                mEnchant->onTypeButtonClicked(nullptr);
                break;
            case Line::Kind::Effect:
                mEditor.mSelectedEffect = line.mEffect;
                mEditor.mAddEffectDialog.editEffect(mEditor.mEffects[static_cast<std::size_t>(line.mEffect)]);
                mEditor.mAddEffectDialog.setVisible(true);
                mSettingFocus = 0;
                break;
            case Line::Kind::AddEffect:
                setPicker(Picker::Effects);
                mListFocused = true;
                break;
        }
        playSound("Menu Click");
    }

    void EffectCraftPanel::addEffect(const ESM::RefId& id)
    {
        // The same checks as the enchanting window makes when an effect is clicked.
        if (mEditor.mEffects.size() >= sMaxEffects)
        {
            windowManager().messageBox("#{sNotifyMessage28}");
            return;
        }
        const ESM::MagicEffect* effect = store().get<ESM::MagicEffect>().find(id);
        const bool constant = mEditor.mConstantEffect;
        const bool allowSelf = (effect->mData.mFlags & ESM::MagicEffect::CastSelf) != 0 || constant;
        const bool allowTouch = (effect->mData.mFlags & ESM::MagicEffect::CastTouch) && !constant;
        const bool allowTarget = (effect->mData.mFlags & ESM::MagicEffect::CastTarget) && !constant;
        if (!allowSelf && !allowTouch && !allowTarget)
            return;

        // An effect on a skill or an attribute asks which one first, in the list.
        if (effect->mData.mFlags & (ESM::MagicEffect::TargetSkill | ESM::MagicEffect::TargetAttribute))
        {
            mPendingEffect = effect;
            setPicker(effect->mData.mFlags & ESM::MagicEffect::TargetSkill ? Picker::Skills : Picker::Attributes);
            playSound("Menu Click");
            return;
        }
        for (const ESM::ENAMstruct& added : mEditor.mEffects)
        {
            if (added.mEffectID == id)
            {
                windowManager().messageBox("#{sOnetypeEffectMessage}");
                return;
            }
        }
        mEditor.mAddEffectDialog.newEffect(effect);
        mSettingFocus = 0;
        playSound("Menu Click");
    }

    void EffectCraftPanel::pickItem(const MWWorld::Ptr& item)
    {
        // The same steps as the enchanting window takes when an item is picked.
        mEnchant->setItem(item);
        windowManager().playSound(item.getClass().getDownSoundId(item));
        mEnchant->mEnchanting.nextCastStyle();
        mEnchant->updateLabels();
        mEditor.updateEffectsView();
        setPicker(Picker::Effects);
        mListFocused = false;
        focusNextLine();
    }

    void EffectCraftPanel::pickSoulGem(const MWWorld::Ptr& gem)
    {
        // The same steps as the enchanting window takes when a soul gem is picked.
        mEnchant->mEnchanting.setSoulGem(gem);
        if (mEnchant->mEnchanting.getGemCharge() == 0)
        {
            windowManager().messageBox("#{sNotifyMessage32}");
            return;
        }
        mEnchant->setSoulGem(gem);
        windowManager().playSound(gem.getClass().getDownSoundId(gem));
        mEnchant->updateLabels();
        setPicker(Picker::Effects);
        mListFocused = false;
        focusNextLine();
    }

    void EffectCraftPanel::adjust(std::int32_t delta)
    {
        EditEffectDialog& dialog = mEditor.mAddEffectDialog;
        const std::vector<Setting> all = settings();
        if (all.empty() || delta == 0)
            return;
        const Setting setting
            = all[static_cast<std::size_t>(std::clamp(mSettingFocus, 0, static_cast<std::int32_t>(all.size()) - 1))];
        const auto move = [&](MyGUI::ScrollBar* slider, std::int32_t lowest) {
            const std::int32_t highest = static_cast<std::int32_t>(slider->getScrollRange()) - 1;
            const std::int32_t position
                = std::clamp(static_cast<std::int32_t>(slider->getScrollPosition()) + delta, lowest, highest);
            slider->setScrollPosition(static_cast<std::size_t>(position));
            return static_cast<std::size_t>(position);
        };
        switch (setting)
        {
            case Setting::Range:
                dialog.onRangeButtonClicked(nullptr);
                mSettingFocus = 0;
                break;
            case Setting::MagnitudeMin:
                dialog.onMagnitudeMinChanged(dialog.mMagnitudeMinSlider, move(dialog.mMagnitudeMinSlider, 0));
                break;
            case Setting::MagnitudeMax:
                dialog.onMagnitudeMaxChanged(dialog.mMagnitudeMaxSlider,
                    move(dialog.mMagnitudeMaxSlider,
                        static_cast<std::int32_t>(dialog.mMagnitudeMinSlider->getScrollPosition())));
                break;
            case Setting::Duration:
                dialog.onDurationChanged(dialog.mDurationSlider, move(dialog.mDurationSlider, 0));
                break;
            case Setting::Area:
                dialog.onAreaChanged(dialog.mAreaSlider, move(dialog.mAreaSlider, 0));
                break;
        }
        playSound("Menu Click");
    }

    void EffectCraftPanel::setValueAt(std::int32_t setting, float fraction)
    {
        const std::vector<Setting> all = settings();
        if (setting < 0 || setting >= static_cast<std::int32_t>(all.size()))
            return;
        const EditEffectDialog& dialog = mEditor.mAddEffectDialog;
        const MyGUI::ScrollBar* slider = nullptr;
        switch (all[static_cast<std::size_t>(setting)])
        {
            case Setting::Range:
                break;
            case Setting::MagnitudeMin:
                slider = dialog.mMagnitudeMinSlider;
                break;
            case Setting::MagnitudeMax:
                slider = dialog.mMagnitudeMaxSlider;
                break;
            case Setting::Duration:
                slider = dialog.mDurationSlider;
                break;
            case Setting::Area:
                slider = dialog.mAreaSlider;
                break;
        }
        mSettingFocus = setting;
        if (slider != nullptr && slider->getScrollRange() > 1)
        {
            const std::int32_t position
                = static_cast<std::int32_t>(std::lround(fraction * (static_cast<float>(slider->getScrollRange() - 1))));
            adjust(position - static_cast<std::int32_t>(slider->getScrollPosition()));
        }
        update();
    }

    void EffectCraftPanel::rename()
    {
        mRenameDialog = std::make_unique<TextInputDialog>();
        mRenameDialog->setTextLabel(windowManager().getGameSettingString("sName", "Name"));
        mRenameDialog->setTextInput(nameEdit()->getCaption().asUTF8());
        mRenameDialog->setNextButtonShow(false);
        mRenameDialog->eventDone += MyGUI::newDelegate(this, &EffectCraftPanel::onRenameDone);
        mRenameDialog->setVisible(true);
    }

    void EffectCraftPanel::onRenameDone(WindowBase* /*sender*/)
    {
        const std::string name = mRenameDialog->getTextInput();
        if (!name.empty())
            nameEdit()->setCaption(MyGUI::UString(name));
        windowManager().removeDialog(std::move(mRenameDialog));
        update();
    }
}
