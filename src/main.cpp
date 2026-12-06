#include <Geode/Geode.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/general.hpp>
#include <cmath>
#include <algorithm>
#include <vector>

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

    // CPS, Time Override & Notes Inputs
    TextInput* m_avgCps     = nullptr;
    TextInput* m_peakCps    = nullptr;
    TextInput* m_timeSecIn  = nullptr;
    TextInput* m_notesInput = nullptr;

    // Gameplay Modifiers
    bool m_chokepoint = false;
    bool m_memory     = false;
    bool m_waveShip   = false;
    bool m_twoPlayer  = false;

    // Feature Tier & +/-1 Star Override State
    int m_featureIdx   = 0; // 0=Rate, 1=Featured, 2=Epic, 3=Legendary, 4=Mythic
    int m_starOverride = 0; // -1, 0, or +1

    CCLabelBMFont* m_resultLabel   = nullptr;
    CCLabelBMFont* m_statsLabel    = nullptr;
    CCLabelBMFont* m_featureLabel  = nullptr;
    CCLabelBMFont* m_overrideLabel = nullptr;

    std::string m_lastRatingStr = "Auto 1* / Easy 2*";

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

    std::string formatTimeMMSS(int totalSeconds) {
        if (totalSeconds <= 0) return "0:00";
        int mins = totalSeconds / 60;
        int secs = totalSeconds % 60;
        return fmt::format("{}:{:02d}", mins, secs);
    }

    int detectLevelSeconds(GJGameLevel* level) {
        if (!level) return 60;
        if (auto playLayer = PlayLayer::get()) {
            if (playLayer->m_levelLength > 0.0f) {
                return std::max(1, static_cast<int>(std::round(playLayer->m_levelLength)));
            }
        }
        if (level->m_timestamp > 0) {
            return std::max(1, static_cast<int>(std::round(level->m_timestamp / 240.0f)));
        }
        switch (level->m_levelLength) {
            case 0: return 8;
            case 1: return 20;
            case 2: return 45;
            case 3: return 80;
            case 4: return 140;
            default: return 45;
        }
    }

    const char* getFeatureName() {
        switch (m_featureIdx) {
            case 1: return "Featured";
            case 2: return "Epic";
            case 3: return "Legendary";
            case 4: return "Mythic";
            default: return "Star Rate Only";
        }
    }

    std::string getOverrideStr() {
        if (m_starOverride > 0) return "+1*";
        if (m_starOverride < 0) return "-1*";
        return "0*";
    }

    std::string applyStarOverride(const std::string& baseRating, int delta) {
        if (delta == 0) return baseRating;
        static const std::vector<std::string> tiers = {
            "Auto 1* / Easy 2*",
            "Normal 3*",
            "Hard 4* - 5*",
            "Harder 6* - 7*",
            "Insane 8* - 9*",
            "Easy Demon 10*",
            "Medium Demon 10*",
            "Hard Demon 10*",
            "Insane Demon 10*",
            "Extreme Demon 10*"
        };
        for (int i = 0; i < static_cast<int>(tiers.size()); ++i) {
            if (tiers[i] == baseRating) {
                int nextIdx = std::clamp(i + delta, 0, static_cast<int>(tiers.size()) - 1);
                return fmt::format("{} (Adjusted {})", tiers[nextIdx], delta > 0 ? "+1" : "-1");
            }
        }
        return baseRating;
    }

    void recalculate() {
        int b0_1   = parseInt(m_f0_1);
        int b2     = parseInt(m_f2);
        int b3     = parseInt(m_f3);
        int b4     = parseInt(m_f4);     // 60fps frame perfects (4/240)
        int b5_6   = parseInt(m_f5_6);   // 40-48fps frame perfects
        int b7_8   = parseInt(m_f7_8);   // 30fps frame perfects (8/240)
        int b9_12  = parseInt(m_f9_12);  // 20-26fps timings
        int b13_16 = parseInt(m_f13_16); // 15-18fps timings
        int b17_24 = parseInt(m_f17_24);
        int b25_30 = parseInt(m_f25_30);
        int b31_40 = parseInt(m_f31_40);
        int b41_60 = parseInt(m_f41_60);

        float avgCps  = parseFloat(m_avgCps);
        float peakCps = parseFloat(m_peakCps);
        int levelSecs = parseInt(m_timeSecIn);

        int ultraTightClicks = b0_1 + b2 + b3 + b4;            // <= 60fps FPs
        int demonClicks      = ultraTightClicks + b5_6 + b7_8; // <= 30fps FPs
        int totalClicks      = demonClicks + b9_12 + b13_16 + b17_24 + b25_30 + b31_40 + b41_60;

        // Strong Calibrated 240Hz Safe-Frame Scoring:
        // - 0-1 to 4/240 (240fps - 60fps FPs): Hard / Insane / Extreme Demon drivers
        // - 5-6 & 7-8/240 (48fps - 30fps FPs): Insane 8*-9* -> Easy/Medium Demon drivers
        // - 9-16/240: Harder 6*-7* -> Insane 8* drivers
        float frameScore =
              (b0_1   * 14.00f)
            + (b2     * 10.50f)
            + (b3     * 8.00f)
            + (b4     * 6.00f)
            + (b5_6   * 4.50f)
            + (b7_8   * 3.40f)
            + (b9_12  * 1.50f)
            + (b13_16 * 0.65f)
            + (b17_24 * 0.25f)
            + (b25_30 * 0.10f)
            + (b31_40 * 0.05f)
            + (b41_60 * 0.02f);

        // CPS contribution
        float cpsScore = (avgCps * 2.10f) + (std::max(0.0f, peakCps - 4.0f) * 0.90f);
        float score = frameScore + cpsScore;

        // Continuous Level Time Endurance Multiplier (60s = 1.00x baseline)
        float timeMult = 1.0f;
        if (levelSecs > 0) {
            timeMult = std::clamp(0.84f + (levelSecs / 240.0f), 0.84f, 1.42f);
        }
        score *= timeMult;

        // Gameplay Modifiers
        if (m_chokepoint) score += 7.5f;
        if (m_memory)     score += 8.0f;
        if (m_waveShip)   score += 6.0f;
        if (m_twoPlayer)  score += 9.5f;

        // Demon Gate: levels with ZERO <=30fps timings (0-8/240) cap around Insane 9*
        if (demonClicks == 0 && score > 52.0f) {
            score = 43.0f + (score - 43.0f) * 0.30f;
        }

        // Base Star / Demon Tier
        std::string baseRating;
        if (score < 9.0f)        baseRating = "Auto 1* / Easy 2*";
        else if (score < 16.0f)  baseRating = "Normal 3*";
        else if (score < 25.0f)  baseRating = "Hard 4* - 5*";
        else if (score < 37.0f)  baseRating = "Harder 6* - 7*";
        else if (score < 52.0f)  baseRating = "Insane 8* - 9*";
        else if (score < 78.0f)  baseRating = "Easy Demon 10*";
        else if (score < 112.0f) baseRating = "Medium Demon 10*";
        else if (score < 155.0f) baseRating = "Hard Demon 10*";
        else if (score < 210.0f) baseRating = "Insane Demon 10*";
        else                     baseRating = "Extreme Demon 10*";

        m_lastRatingStr = applyStarOverride(baseRating, m_starOverride);

        if (m_resultLabel) {
            m_resultLabel->setString(
                fmt::format("Score: {:.1f}  |  {}", score, m_lastRatingStr).c_str()
            );
        }

        if (m_statsLabel) {
            int objs = m_level ? m_level->m_objectCount.value() : 0;
            std::string ldmWarn = (objs >= 50000) ? " [High Obj - Check LDM]" : "";
            m_statsLabel->setString(
                fmt::format(
                    "Time: {} ({}s, {:.2f}x)  |  <=30fps (0-8f): {}  |  Clicks: {}  |  Objs: {}{}",
                    formatTimeMMSS(levelSecs), levelSecs, timeMult, demonClicks, totalClicks, objs, ldmWarn
                ).c_str()
            );
        }
    }

    TextInput* addBucketInput(const char* label, CCPoint pos, float width = 50.f) {
        auto lbl = CCLabelBMFont::create(label, "goldFont.fnt");
        lbl->setScale(0.34f);
        lbl->setPosition({pos.x, pos.y + 16.f});
        m_mainLayer->addChild(lbl);

        auto input = TextInput::create(width, "0");
        input->setCommonFilter(CommonFilter::Float);
        input->setScale(0.85f);
        input->setPosition(pos);
        input->setCallback([this](const std::string&) {
            this->recalculate();
        });
        m_mainLayer->addChild(input);
        return input;
    }

    void addToggle(const char* text, CCPoint pos, bool* flag, bool initialState = false) {
        *flag = initialState;
        auto toggler = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(RaterPopup::onToggleOption),
            0.56f
        );
        toggler->toggle(initialState);
        toggler->setUserData(flag);
        toggler->setPosition(pos);
        m_buttonMenu->addChild(toggler);

        auto lbl = CCLabelBMFont::create(text, "bigFont.fnt");
        lbl->setScale(0.31f);
        lbl->setAnchorPoint({0.f, 0.5f});
        lbl->setPosition({pos.x + 14.f, pos.y});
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

    void onCycleFeature(CCObject*) {
        m_featureIdx = (m_featureIdx + 1) % 5;
        if (m_featureLabel) {
            m_featureLabel->setString(fmt::format("Tier: {}", getFeatureName()).c_str());
        }
    }

    void onCycleOverride(CCObject*) {
        if (m_starOverride == 0) m_starOverride = 1;
        else if (m_starOverride == 1) m_starOverride = -1;
        else m_starOverride = 0;

        if (m_overrideLabel) {
            m_overrideLabel->setString(fmt::format("Adj: {}", getOverrideStr()).c_str());
        }
        this->recalculate();
    }

    void onResetAll(CCObject*) {
        TextInput* allInputs[] = {
            m_f0_1, m_f2, m_f3, m_f4, m_f5_6, m_f7_8,
            m_f9_12, m_f13_16, m_f17_24, m_f25_30, m_f31_40, m_f41_60,
            m_avgCps, m_peakCps
        };
        for (auto* inp : allInputs) {
            if (inp) inp->setString("");
        }
        if (m_notesInput) m_notesInput->setString("");
        if (m_timeSecIn) {
            m_timeSecIn->setString(fmt::format("{}", detectLevelSeconds(m_level)));
        }
        m_featureIdx = 0;
        m_starOverride = 0;
        if (m_featureLabel)  m_featureLabel->setString("Tier: Star Rate Only");
        if (m_overrideLabel) m_overrideLabel->setString("Adj: 0*");
        this->recalculate();
        Notification::create("Reset all inputs!", NotificationIcon::Info)->show();
    }

    void onCopyLog(CCObject*) {
        this->recalculate();
        std::string name    = m_level ? std::string(m_level->m_levelName) : "Unknown";
        int id              = m_level ? m_level->m_levelID.value() : 0;
        std::string creator = m_level ? std::string(m_level->m_creatorName) : "Unknown";
        int objs            = m_level ? m_level->m_objectCount.value() : 0;
        int secs            = parseInt(m_timeSecIn);
        std::string lenStr  = getLengthName(m_level ? m_level->m_levelLength : 2);

        std::string userNotes = m_notesInput ? m_notesInput->getString() : "";
        if (userNotes.empty()) {
            userNotes = "Verified with Antic's Counter (240Hz) + GDPS Mod Rater v2.1";
        }

        std::string logText = fmt::format(
            "**Level Name & ID:** {} ({})\n"
            "**Creator:** {}\n"
            "**Length & Time:** {} ({} / {}s)  |  **Objects:** {}\n"
            "**Antic's Counter (240Hz):** 0-1f: {} | 2f: {} | 3f: {} | 4f: {} | 5-6f: {} | 7-8f: {} | 9-12f: {} | 13-16f: {} | 17-24f: {} | 25-30f: {} | 31-40f: {} | 41-60f: {}\n"
            "**CPS:** Avg {} / Peak {}\n"
            "**Modifiers:** Chokepoint: {} | Memory/2.2: {} | Wave/Ship/Swing: {} | 2P: {}\n"
            "**Calculator Output:** {}\n"
            "**Feature Tier:** {}\n"
            "**Notes:** {}",
            name, id, creator, lenStr, formatTimeMMSS(secs), secs, objs,
            parseInt(m_f0_1), parseInt(m_f2), parseInt(m_f3), parseInt(m_f4),
            parseInt(m_f5_6), parseInt(m_f7_8), parseInt(m_f9_12), parseInt(m_f13_16),
            parseInt(m_f17_24), parseInt(m_f25_30), parseInt(m_f31_40), parseInt(m_f41_60),
            parseFloat(m_avgCps), parseFloat(m_peakCps),
            m_chokepoint ? "Yes" : "No",
            m_memory ? "Yes" : "No",
            m_waveShip ? "Yes" : "No",
            m_twoPlayer ? "Yes" : "No",
            m_lastRatingStr,
            getFeatureName(),
            userNotes
        );

        clipboard::write(logText);
        Notification::create("Copied #mod-logs report to clipboard!", NotificationIcon::Success)->show();
    }

    bool init(GJGameLevel* level) {
        if (!Popup::init(460.f, 315.f)) return false;

        m_level = level;
        this->setTitle("GDPS Mod Rater v2.1 (Antic's 240Hz Only)");

        auto winSize = m_mainLayer->getContentSize();
        int initialSecs = detectLevelSeconds(level);

        // Level Info Header
        std::string infoStr = level
            ? fmt::format(
                "{} (ID: {}) - {} [{} | {}]",
                level->m_levelName,
                level->m_levelID.value(),
                level->m_creatorName,
                getLengthName(level->m_levelLength),
                formatTimeMMSS(initialSecs)
              )
            : "No Level Loaded";
        auto infoLbl = CCLabelBMFont::create(infoStr.c_str(), "chatFont.fnt");
        infoLbl->setScale(0.62f);
        infoLbl->setPosition({winSize.width / 2, winSize.height - 42.f});
        m_mainLayer->addChild(infoLbl);

        // 6 X-columns evenly spaced across 460px popup
        float colX[6] = {55.f, 125.f, 195.f, 265.f, 335.f, 405.f};

        // Row 1: Tight / Demon Safe-Frame Buckets (0-1 through 7-8)
        float row1Y = winSize.height - 78.f;
        m_f0_1 = addBucketInput("0-1/240", {colX[0], row1Y});
        m_f2   = addBucketInput("2/240",   {colX[1], row1Y});
        m_f3   = addBucketInput("3/240",   {colX[2], row1Y});
        m_f4   = addBucketInput("4/240",   {colX[3], row1Y});
        m_f5_6 = addBucketInput("5-6/240", {colX[4], row1Y});
        m_f7_8 = addBucketInput("7-8/240", {colX[5], row1Y});

        // Row 2: Wider / Endurance Safe-Frame Buckets (9-12 through 41-60)
        float row2Y = winSize.height - 120.f;
        m_f9_12  = addBucketInput("9-12/240",  {colX[0], row2Y});
        m_f13_16 = addBucketInput("13-16/240", {colX[1], row2Y});
        m_f17_24 = addBucketInput("17-24/240", {colX[2], row2Y});
        m_f25_30 = addBucketInput("25-30/240", {colX[3], row2Y});
        m_f31_40 = addBucketInput("31-40/240", {colX[4], row2Y});
        m_f41_60 = addBucketInput("41-60/240", {colX[5], row2Y});

        // Row 3: Avg CPS, Peak CPS, Level Time (Seconds) + 4 Gameplay Modifiers
        float row3Y = winSize.height - 166.f;
        m_avgCps    = addBucketInput("Avg CPS",   {56.f, row3Y}, 52.f);
        m_peakCps   = addBucketInput("Peak CPS",  {118.f, row3Y}, 52.f);
        m_timeSecIn = addBucketInput("Time (sec)",{180.f, row3Y}, 52.f);
        m_timeSecIn->setString(fmt::format("{}", initialSecs));

        bool is2P = level ? level->m_twoPlayerMode : false;
        addToggle("Chokepoints",   {232.f, row3Y + 12.f}, &m_chokepoint, false);
        addToggle("Memory/2.2",    {232.f, row3Y - 6.f},  &m_memory, false);
        addToggle("Wave/Ship/Swg", {344.f, row3Y + 12.f}, &m_waveShip, false);
        addToggle("2-Player Mode", {344.f, row3Y - 6.f},  &m_twoPlayer, is2P);

        // Row 4: Moderator Notes Input
        float row4Y = winSize.height - 208.f;
        auto notesLbl = CCLabelBMFont::create("Notes:", "goldFont.fnt");
        notesLbl->setScale(0.38f);
        notesLbl->setAnchorPoint({0.f, 0.5f});
        notesLbl->setPosition({34.f, row4Y});
        m_mainLayer->addChild(notesLbl);

        m_notesInput = TextInput::create(355.f, "Optional notes (e.g., chokepoint at 68%, clean sync)...");
        m_notesInput->setScale(0.85f);
        m_notesInput->setPosition({255.f, row4Y});
        m_mainLayer->addChild(m_notesInput);

        // Live Stats & Output Banners
        m_statsLabel = CCLabelBMFont::create("", "chatFont.fnt");
        m_statsLabel->setScale(0.55f);
        m_statsLabel->setPosition({winSize.width / 2, 82.f});
        m_mainLayer->addChild(m_statsLabel);

        m_resultLabel = CCLabelBMFont::create("Score: 0.0  |  Auto 1* / Easy 2*", "goldFont.fnt");
        m_resultLabel->setScale(0.54f);
        m_resultLabel->setPosition({winSize.width / 2, 62.f});
        m_mainLayer->addChild(m_resultLabel);

        // Bottom Action Bar: Feature Tier Cycle | +/-1* Override | Copy #mod-logs | Reset
        float btnY = 26.f;

        auto featSpr = ButtonSprite::create("Tier: Star Rate Only", "goldFont.fnt", "GJ_button_04.png", 0.52f);
        m_featureLabel = featSpr->m_label;
        auto featBtn = CCMenuItemSpriteExtra::create(featSpr, this, menu_selector(RaterPopup::onCycleFeature));
        featBtn->setPosition({82.f, btnY});
        m_buttonMenu->addChild(featBtn);

        auto ovrSpr = ButtonSprite::create("Adj: 0*", "goldFont.fnt", "GJ_button_05.png", 0.52f);
        m_overrideLabel = ovrSpr->m_label;
        auto ovrBtn = CCMenuItemSpriteExtra::create(ovrSpr, this, menu_selector(RaterPopup::onCycleOverride));
        ovrBtn->setPosition({184.f, btnY});
        m_buttonMenu->addChild(ovrBtn);

        auto copySpr = ButtonSprite::create("Copy #mod-logs", "goldFont.fnt", "GJ_button_01.png", 0.56f);
        auto copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(RaterPopup::onCopyLog));
        copyBtn->setPosition({296.f, btnY});
        m_buttonMenu->addChild(copyBtn);

        auto resetSpr = ButtonSprite::create("Reset", "goldFont.fnt", "GJ_button_06.png", 0.52f);
        auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(RaterPopup::onResetAll));
        resetBtn->setPosition({398.f, btnY});
        m_buttonMenu->addChild(resetBtn);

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

// 1. Pause Menu Button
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

// 2. Level Complete End-Screen Button
class $modify(MyEndLevelLayer, EndLevelLayer) {
    void customSetup() {
        EndLevelLayer::customSetup();

        auto rightMenu = this->getChildByID("right-button-menu");
        if (!rightMenu) {
            if (auto mainLayer = this->getChildByID("main-layer")) {
                rightMenu = mainLayer->getChildByID("button-menu");
            }
        }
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
            menu_selector(MyEndLevelLayer::onOpenRaterEnd)
        );
        btn->setID("gdps-mod-rater-end-btn"_spr);
        rightMenu->addChild(btn);
        rightMenu->updateLayout();
    }

    void onOpenRaterEnd(CCObject*) {
        auto playLayer = PlayLayer::get();
        GJGameLevel* level = playLayer ? playLayer->m_level : nullptr;
        RaterPopup::create(level)->show();
    }
};
