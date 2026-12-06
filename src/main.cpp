#include <Geode/Geode.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/general.hpp>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

class RaterPopup : public Popup {
protected:
    GJGameLevel* m_level = nullptr;

    TextInput* m_f1_2 = nullptr;   // 1-2/240 frames
    TextInput* m_f3_4 = nullptr;   // 3-4/240 frames
    TextInput* m_f5_8 = nullptr;   // 5-8/240 frames
    TextInput* m_f9_15 = nullptr;  // 9-15/240 frames
    TextInput* m_f16_30 = nullptr; // 16-30/240 frames
    TextInput* m_avgCps = nullptr;
    TextInput* m_peakCps = nullptr;

    bool m_chokepoint = false;
    bool m_memory = false;
    bool m_waveShip = false;

    CCLabelBMFont* m_resultLabel = nullptr;
    std::string m_lastRatingStr = "Unrated";

    int parseInt(TextInput* input) {
        if (!input) return 0;
        auto str = input->getString();
        if (str.empty()) return 0;
        return numFromString<int>(str).unwrapOr(0);
    }

    float parseFloat(TextInput* input) {
        if (!input) return 0.0f;
        auto str = input->getString();
        if (str.empty()) return 0.0f;
        return numFromString<float>(str).unwrapOr(0.0f);
    }

    std::string getLengthName(int lengthEnum) {
        switch (lengthEnum) {
            case 0: return "Tiny";
            case 1: return "Short";
            case 2: return "Medium";
            case 3: return "Long";
            case 4: return "XL";
            default: return "Unknown";
        }
    }

    void recalculate() {
        int b1_2 = parseInt(m_f1_2);
        int b3_4 = parseInt(m_f3_4);
        int b5_8 = parseInt(m_f5_8);
        int b9_15 = parseInt(m_f9_15);
        int b16_30 = parseInt(m_f16_30);
        float avgCps = parseFloat(m_avgCps);
        float peakCps = parseFloat(m_peakCps);

        // Weighted difficulty score (tune these weights to match your GDPS_Rater.exe)
        float score = (b1_2 * 3.2f)
                    + (b3_4 * 1.8f)
                    + (b5_8 * 0.9f)
                    + (b9_15 * 0.35f)
                    + (b16_30 * 0.12f)
                    + (avgCps * 1.4f)
                    + (peakCps * 0.45f);

        // Length multiplier
        int len = m_level ? m_level->m_levelLength : 2;
        if (len == 3) score *= 1.12f;      // Long
        else if (len == 4) score *= 1.25f; // XL

        // Gameplay Modifiers
        if (m_chokepoint) score += 4.5f;
        if (m_memory) score += 5.0f;
        if (m_waveShip) score += 3.5f;

        // Map score to Star / Demon tier
        if (score < 8.0f) m_lastRatingStr = "Auto 1* / Easy 2*";
        else if (score < 14.0f) m_lastRatingStr = "Normal 3*";
        else if (score < 22.0f) m_lastRatingStr = "Hard 4* - 5*";
        else if (score < 32.0f) m_lastRatingStr = "Harder 6* - 7*";
        else if (score < 45.0f) m_lastRatingStr = "Insane 8* - 9*";
        else if (score < 65.0f) m_lastRatingStr = "Easy Demon 10*";
        else if (score < 90.0f) m_lastRatingStr = "Medium Demon 10*";
        else if (score < 125.0f) m_lastRatingStr = "Hard Demon 10*";
        else if (score < 170.0f) m_lastRatingStr = "Insane Demon 10*";
        else m_lastRatingStr = "Extreme Demon 10*";

        if (m_resultLabel) {
            m_resultLabel->setString(
                fmt::format("Score: {:.1f}  |  {}", score, m_lastRatingStr).c_str()
            );
        }
    }

    TextInput* addBucketInput(const char* label, CCPoint pos, float width = 54.f) {
        auto lbl = CCLabelBMFont::create(label, "goldFont.fnt");
        lbl->setScale(0.38f);
        lbl->setPosition({pos.x, pos.y + 18.f});
        m_mainLayer->addChild(lbl);

        auto input = TextInput::create(width, "0");
        input->setCommonFilter(CommonFilter::Float);
        input->setPosition(pos);
        input->setCallback([this](const std::string&) {
            this->recalculate();
        });
        m_mainLayer->addChild(input);
        return input;
    }

    void addToggle(const char* text, CCPoint pos, bool* flag) {
        auto toggler = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(RaterPopup::onToggleOption),
            0.65f
        );
        toggler->setUserData(flag);
        toggler->setPosition(pos);
        m_buttonMenu->addChild(toggler);

        auto lbl = CCLabelBMFont::create(text, "bigFont.fnt");
        lbl->setScale(0.35f);
        lbl->setAnchorPoint({0.f, 0.5f});
        lbl->setPosition({pos.x + 16.f, pos.y});
        m_mainLayer->addChild(lbl);
    }

    void onToggleOption(CCObject* sender) {
        auto toggler = static_cast<CCMenuItemToggler*>(sender);
        bool* flag = static_cast<bool*>(toggler->getUserData());
        if (flag) {
            *flag = !toggler->isToggled();
            this->recalculate();
        }
    }

    void onCopyLog(CCObject*) {
        this->recalculate();
        std::string name = m_level ? std::string(m_level->m_levelName) : "Unknown";
        int id = m_level ? m_level->m_levelID.value() : 0;
        std::string creator = m_level ? std::string(m_level->m_creatorName) : "Unknown";
        std::string lenStr = getLengthName(m_level ? m_level->m_levelLength : 2);

        std::string logText = fmt::format(
            "**Level Name & ID:** {} ({})\n"
            "**Creator:** {}\n"
            "**Length:** {}\n"
            "**Antic's Counter (240Hz):** 1-2f: {} | 3-4f: {} | 5-8f: {} | 9-15f: {} | 16-30f: {}\n"
            "**CPS:** Avg {} / Peak {}\n"
            "**Calculator Output:** {}\n"
            "**Feature Tier:** [Rate / Feature / Epic / Legendary / Mythic]\n"
            "**Notes:** Verified with Antic's Counter + GDPS Mod Rater v1.0",
            name, id, creator, lenStr,
            parseInt(m_f1_2), parseInt(m_f3_4), parseInt(m_f5_8),
            parseInt(m_f9_15), parseInt(m_f16_30),
            parseFloat(m_avgCps), parseFloat(m_peakCps),
            m_lastRatingStr
        );

        clipboard::write(logText);
        Notification::create("Copied #mod-logs report to clipboard!", NotificationIcon::Success)->show();
    }

    bool init(GJGameLevel* level) {
        if (!Popup::init(410.f, 255.f)) return false;

        m_level = level;
        this->setTitle("GDPS Mod Rater v1.0 (Antic's 240Hz Only)");

        auto winSize = m_mainLayer->getContentSize();

        // Level Info Header
        std::string infoStr = level
            ? fmt::format("{} (ID: {}) - {} [{}]", level->m_levelName, level->m_levelID.value(), level->m_creatorName, getLengthName(level->m_levelLength))
            : "No Level Loaded";
        auto infoLbl = CCLabelBMFont::create(infoStr.c_str(), "chatFont.fnt");
        infoLbl->setScale(0.65f);
        infoLbl->setPosition({winSize.width / 2, winSize.height - 46.f});
        m_mainLayer->addChild(infoLbl);

        // Row 1: Safe-Frame Buckets
        float row1Y = winSize.height - 88.f;
        m_f1_2   = addBucketInput("1-2/240",   {65.f, row1Y});
        m_f3_4   = addBucketInput("3-4/240",   {135.f, row1Y});
        m_f5_8   = addBucketInput("5-8/240",   {205.f, row1Y});
        m_f9_15  = addBucketInput("9-15/240",  {275.f, row1Y});
        m_f16_30 = addBucketInput("16-30/240", {345.f, row1Y});

        // Row 2: CPS Inputs + Modifiers
        float row2Y = winSize.height - 138.f;
        m_avgCps  = addBucketInput("Avg CPS",  {75.f, row2Y}, 62.f);
        m_peakCps = addBucketInput("Peak CPS", {150.f, row2Y}, 62.f);

        addToggle("Chokepoint Heavy", {215.f, row2Y + 12.f}, &m_chokepoint);
        addToggle("Memory / 2.2 Cam", {215.f, row2Y - 6.f},  &m_memory);
        addToggle("Wave/Ship/Swing",  {215.f, row2Y - 24.f}, &m_waveShip);

        // Output Banner
        m_resultLabel = CCLabelBMFont::create("Score: 0.0  |  Auto 1* / Easy 2*", "goldFont.fnt");
        m_resultLabel->setScale(0.55f);
        m_resultLabel->setPosition({winSize.width / 2, 62.f});
        m_mainLayer->addChild(m_resultLabel);

        // Copy Mod Log Button
        auto copySpr = ButtonSprite::create("Copy #mod-logs", "goldFont.fnt", "GJ_button_01.png", 0.7f);
        auto copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(RaterPopup::onCopyLog));
        copyBtn->setPosition({winSize.width / 2, 28.f});
        m_buttonMenu->addChild(copyBtn);

        this->recalculate();
        return true;
    }

public:
    static RaterPopup* create(GJGameLevel* level) {
        auto ret = new RaterPopup();
        if (ret && ret->init(level)) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

class $modify(MyPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto rightMenu = this->getChildByID("right-button-menu");
        if (!rightMenu) return;

        auto spr = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_starsIcon_001.png",
            1.0f,
            CircleBaseColor::Green,
            CircleBaseSize::Small
        );

        auto btn = CCMenuItemSpriteExtra::create(
            spr,
            this,
            menu_selector(MyPauseLayer::onOpenRater)
        );
        btn->setID("gdps-mod-rater-btn"_spr);
        rightMenu->addChild(btn);
        rightMenu->updateLayout();
    }

    void onOpenRater(CCObject*) {
        auto playLayer = PlayLayer::get();
        GJGameLevel* level = playLayer ? playLayer->m_level : nullptr;
        RaterPopup::create(level)->show();
    }
};
