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

    // 12 Safe-Frame Buckets (240Hz)
    TextInput* m_f0_1   = nullptr;
    TextInput* m_f2     = nullptr;
    TextInput* m_f3     = nullptr;
    TextInput* m_f4     = nullptr;
    TextInput* m_f5_6   = nullptr;
    TextInput* m_f7_8   = nullptr;
    TextInput* m_f9_12  = nullptr;
    TextInput* m_f13_16 = nullptr;
    TextInput* m_f17_24 = nullptr;
    TextInput* m_f25_30 = nullptr;
    TextInput* m_f31_40 = nullptr;
    TextInput* m_f41_60 = nullptr;

    // CPS Inputs
    TextInput* m_avgCps  = nullptr;
    TextInput* m_peakCps = nullptr;

    // Gameplay Modifiers
    bool m_chokepoint = false;
    bool m_memory     = false;
    bool m_waveShip   = false;

    CCLabelBMFont* m_resultLabel = nullptr;
    std::string m_lastRatingStr  = "Auto 1* / Easy 2*";

    int parseInt(TextInput* input) {
        if (!input) return 0;
        auto str = input->getString();
        if (str.empty()) return 0;
        return std::max(0, numFromString<int>(str).unwrapOr(0));
    }

    float parseFloat(TextInput* input) {
        if (!input) return 0.0f;
        auto str = input->getString();
        if (str.empty()) return 0.0f;
        return std::max(0.0f, numFromString<float>(str).unwrapOr(0.0f));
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
        int b0_1   = parseInt(m_f0_1);
        int b2     = parseInt(m_f2);
        int b3     = parseInt(m_f3);
        int b4     = parseInt(m_f4);
        int b5_6   = parseInt(m_f5_6);
        int b7_8   = parseInt(m_f7_8);
        int b9_12  = parseInt(m_f9_12);
        int b13_16 = parseInt(m_f13_16);
        int b17_24 = parseInt(m_f17_24);
        int b25_30 = parseInt(m_f25_30);
        int b31_40 = parseInt(m_f31_40);
        int b41_60 = parseInt(m_f41_60);

        float avgCps  = parseFloat(m_avgCps);
        float peakCps = parseFloat(m_peakCps);

        // Calibrated 240Hz Safe-Frame Scoring:
        // - 0-1 to 4/240 drive true Demon difficulty
        // - 5-6 to 12/240 drive Harder 6* - Insane 9* & entry Demons
        // - 13-60/240 add light endurance/consistency weight without overrating old 1.0 levels
        float frameScore =
              (b0_1   * 4.50f)
            + (b2     * 3.10f)
            + (b3     * 2.20f)
            + (b4     * 1.60f)
            + (b5_6   * 1.05f)
            + (b7_8   * 0.68f)
            + (b9_12  * 0.40f)
            + (b13_16 * 0.22f)
            + (b17_24 * 0.11f)
            + (b25_30 * 0.06f)
            + (b31_40 * 0.03f)
            + (b41_60 * 0.015f);

        // CPS contribution (handles spam/speed sections cleanly)
        float cpsScore = (avgCps * 1.35f) + (std::max(0.0f, peakCps - 5.0f) * 0.55f);

        float score = frameScore + cpsScore;

        // Length multiplier (endurance factor)
        int len = m_level ? m_level->m_levelLength : 2;
        if (len == 0) score *= 0.85f;      // Tiny
        else if (len == 1) score *= 0.93f; // Short
        else if (len == 3) score *= 1.12f; // Long
        else if (len == 4) score *= 1.24f; // XL

        // Gameplay Modifiers
        if (m_chokepoint) score += 4.5f;
        if (m_memory)     score += 5.0f;
        if (m_waveShip)   score += 3.5f;

        // Tight-timing Demon gate: prevents levels with zero 0-4/240 timings
        // from accidentally crossing into Hard+ Demon purely from high object/click count
        int tightClicks = b0_1 + b2 + b3 + b4;
        if (tightClicks == 0 && score > 54.0f) {
            score = 44.0f + (score - 44.0f) * 0.35f;
        }

        // Map score to Star / Demon tier
        if (score < 7.5f)        m_lastRatingStr = "Auto 1* / Easy 2*";
        else if (score < 13.5f)  m_lastRatingStr = "Normal 3*";
        else if (score < 21.0f)  m_lastRatingStr = "Hard 4* - 5*";
        else if (score < 31.0f)  m_lastRatingStr = "Harder 6* - 7*";
        else if (score < 45.0f)  m_lastRatingStr = "Insane 8* - 9*";
        else if (score < 66.0f)  m_lastRatingStr = "Easy Demon 10*";
        else if (score < 92.0f)  m_lastRatingStr = "Medium Demon 10*";
        else if (score < 128.0f) m_lastRatingStr = "Hard Demon 10*";
        else if (score < 175.0f) m_lastRatingStr = "Insane Demon 10*";
        else                     m_lastRatingStr = "Extreme Demon 10*";

        if (m_resultLabel) {
            m_resultLabel->setString(
                fmt::format("Score: {:.1f}  |  {}", score, m_lastRatingStr).c_str()
            );
        }
    }

    TextInput* addBucketInput(const char* label, CCPoint pos, float width = 50.f) {
        auto lbl = CCLabelBMFont::create(label, "goldFont.fnt");
        lbl->setScale(0.35f);
        lbl->setPosition({pos.x, pos.y + 17.f});
        m_mainLayer->addChild(lbl);

        auto input = TextInput::create(width, "0");
        input->setCommonFilter(CommonFilter::Float);
        input->setScale(0.88f);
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
            0.60f
        );
        toggler->setUserData(flag);
        toggler->setPosition(pos);
        m_buttonMenu->addChild(toggler);

        auto lbl = CCLabelBMFont::create(text, "bigFont.fnt");
        lbl->setScale(0.33f);
        lbl->setAnchorPoint({0.f, 0.5f});
        lbl->setPosition({pos.x + 15.f, pos.y});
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
            "**Antic's Counter (240Hz):** 0-1f: {} | 2f: {} | 3f: {} | 4f: {} | 5-6f: {} | 7-8f: {} | 9-12f: {} | 13-16f: {} | 17-24f: {} | 25-30f: {} | 31-40f: {} | 41-60f: {}\n"
            "**CPS:** Avg {} / Peak {}\n"
            "**Modifiers:** Chokepoint: {} | Memory/2.2: {} | Wave/Ship/Swing: {}\n"
            "**Calculator Output:** {}\n"
            "**Feature Tier:** [Rate / Feature / Epic / Legendary / Mythic]\n"
            "**Notes:** Verified with Antic's Counter + GDPS Mod Rater v1.1",
            name, id, creator, lenStr,
            parseInt(m_f0_1), parseInt(m_f2), parseInt(m_f3), parseInt(m_f4),
            parseInt(m_f5_6), parseInt(m_f7_8), parseInt(m_f9_12), parseInt(m_f13_16),
            parseInt(m_f17_24), parseInt(m_f25_30), parseInt(m_f31_40), parseInt(m_f41_60),
            parseFloat(m_avgCps), parseFloat(m_peakCps),
            m_chokepoint ? "Yes" : "No",
            m_memory ? "Yes" : "No",
            m_waveShip ? "Yes" : "No",
            m_lastRatingStr
        );

        clipboard::write(logText);
        Notification::create("Copied #mod-logs report to clipboard!", NotificationIcon::Success)->show();
    }

    bool init(GJGameLevel* level) {
        if (!Popup::init(440.f, 285.f)) return false;

        m_level = level;
        this->setTitle("GDPS Mod Rater v1.1 (Antic's 240Hz Only)");

        auto winSize = m_mainLayer->getContentSize();

        // Level Info Header
        std::string infoStr = level
            ? fmt::format("{} (ID: {}) - {} [{}]", level->m_levelName, level->m_levelID.value(), level->m_creatorName, getLengthName(level->m_levelLength))
            : "No Level Loaded";
        auto infoLbl = CCLabelBMFont::create(infoStr.c_str(), "chatFont.fnt");
        infoLbl->setScale(0.65f);
        infoLbl->setPosition({winSize.width / 2, winSize.height - 44.f});
        m_mainLayer->addChild(infoLbl);

        // 6 X-columns evenly spaced across 440px popup
        float colX[6] = {55.f, 121.f, 187.f, 253.f, 319.f, 385.f};

        // Row 1: Tight / Demon Safe-Frame Buckets (0-1 through 7-8)
        float row1Y = winSize.height - 82.f;
        m_f0_1 = addBucketInput("0-1/240", {colX[0], row1Y});
        m_f2   = addBucketInput("2/240",   {colX[1], row1Y});
        m_f3   = addBucketInput("3/240",   {colX[2], row1Y});
        m_f4   = addBucketInput("4/240",   {colX[3], row1Y});
        m_f5_6 = addBucketInput("5-6/240", {colX[4], row1Y});
        m_f7_8 = addBucketInput("7-8/240", {colX[5], row1Y});

        // Row 2: Wider / Endurance Safe-Frame Buckets (9-12 through 41-60)
        float row2Y = winSize.height - 126.f;
        m_f9_12  = addBucketInput("9-12/240",  {colX[0], row2Y});
        m_f13_16 = addBucketInput("13-16/240", {colX[1], row2Y});
        m_f17_24 = addBucketInput("17-24/240", {colX[2], row2Y});
        m_f25_30 = addBucketInput("25-30/240", {colX[3], row2Y});
        m_f31_40 = addBucketInput("31-40/240", {colX[4], row2Y});
        m_f41_60 = addBucketInput("41-60/240", {colX[5], row2Y});

        // Row 3: CPS Inputs + Gameplay Modifiers
        float row3Y = winSize.height - 178.f;
        m_avgCps  = addBucketInput("Avg CPS",  {78.f, row3Y}, 60.f);
        m_peakCps = addBucketInput("Peak CPS", {154.f, row3Y}, 60.f);

        addToggle("Chokepoint Heavy", {228.f, row3Y + 14.f}, &m_chokepoint);
        addToggle("Memory / 2.2 Cam", {228.f, row3Y - 4.f},  &m_memory);
        addToggle("Wave/Ship/Swing",  {228.f, row3Y - 22.f}, &m_waveShip);

        // Output Banner
        m_resultLabel = CCLabelBMFont::create("Score: 0.0  |  Auto 1* / Easy 2*", "goldFont.fnt");
        m_resultLabel->setScale(0.55f);
        m_resultLabel->setPosition({winSize.width / 2, 60.f});
        m_mainLayer->addChild(m_resultLabel);

        // Copy Mod Log Button
        auto copySpr = ButtonSprite::create("Copy #mod-logs", "goldFont.fnt", "GJ_button_01.png", 0.7f);
        auto copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(RaterPopup::onCopyLog));
        copyBtn->setPosition({winSize.width / 2, 26.f});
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
