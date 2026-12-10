#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <vector>
#include <deque>
#include <chrono>
#include <algorithm>

using namespace geode::prelude;

// Shared state for all modules
struct EclipseState {
    // Global
    static inline float speed = 1.0f;
    static inline bool safeMode = true;
    static inline bool startPosSwitcher = true;

    // Player
    static inline bool noclip = false;
    static inline bool noclipTint = true;
    static inline bool jumpHack = false;
    static inline bool noSpikes = false;
    static inline bool autoRetry = false;

    // Visual
    static inline bool showHitboxes = false;
    static inline bool showTrajectory = false;
    static inline bool layoutMode = false;
    static inline bool noParticles = false;
    static inline bool solidWaveTrail = false;
    static inline bool practiceMusic = true;

    // HUD Labels
    static inline bool hudFPS = true;
    static inline bool hudAttempts = true;
    static inline bool hudCPS = true;
    static inline bool hudNoclipAcc = true;

    // Bypass
    static inline bool unlockAllIcons = false;
    static inline bool copyBypass = false;
    static inline bool levelEditBypass = false;
    static inline bool verifyBypass = false;

    static inline int activeTab = 0; // 0: Global, 1: Player, 2: Visual, 3: HUD, 4: Bypass

    static bool isCheating() {
        return noclip || jumpHack || noSpikes || speed != 1.0f;
    }
};

// Helper interface for StartPos switching from keyboard hook
class IStartPosControllable {
public:
    virtual void switchStartPos(int delta) = 0;
};
static inline IStartPosControllable* g_activePlayLayer = nullptr;

// Tabbed Mod Menu Popup (Geode v5.0.0 non-templated Popup)
class EclipseCloneMenu : public geode::Popup {
protected:
    CCNode* m_contentArea = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;
    std::vector<ButtonSprite*> m_tabSprites;

    bool init() {
        if (!Popup::init(410.f, 270.f)) {
            return false;
        }

        this->setTitle("Eclipse Mod Menu (v5.0.0)");
        auto winSize = m_mainLayer->getContentSize();

        // Top Navigation Bar (5 Categories)
        auto tabMenu = CCMenu::create();
        tabMenu->setPosition({winSize.width / 2, winSize.height - 46.f});
        tabMenu->setContentSize({380.f, 28.f});
        tabMenu->setLayout(RowLayout::create()->setGap(4.f));

        const char* tabNames[] = {"Global", "Player", "Visual", "HUD", "Bypass"};
        for (int i = 0; i < 5; ++i) {
            auto spr = ButtonSprite::create(
                tabNames[i], "bigFont.fnt",
                (EclipseState::activeTab == i) ? "GJ_button_01.png" : "GJ_button_04.png",
                0.6f
            );
            spr->setScale(0.48f);
            m_tabSprites.push_back(spr);

            auto btn = CCMenuItemSpriteExtra::create(
                spr, this, menu_selector(EclipseCloneMenu::onSelectTab)
            );
            btn->setTag(i);
            tabMenu->addChild(btn);
        }
        tabMenu->updateLayout();
        m_mainLayer->addChild(tabMenu);

        // Container for active tab options
        m_contentArea = CCNode::create();
        m_contentArea->setPosition({20.f, 16.f});
        m_contentArea->setContentSize({370.f, 185.f});
        m_mainLayer->addChild(m_contentArea);

        this->buildTabContent(EclipseState::activeTab);
        return true;
    }

    void onSelectTab(CCObject* sender) {
        int tab = sender->getTag();
        EclipseState::activeTab = tab;
        for (int i = 0; i < (int)m_tabSprites.size(); ++i) {
            m_tabSprites[i]->updateBGImage(i == tab ? "GJ_button_01.png" : "GJ_button_04.png");
        }
        this->buildTabContent(tab);
    }

    void addToggleRow(CCMenu* parent, const char* title, bool* targetBool) {
        auto row = CCMenu::create();
        row->setContentSize({340.f, 22.f});
        row->setLayout(RowLayout::create()->setGap(10.f)->setAxisAlignment(AxisAlignment::Start));

        auto toggler = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(EclipseCloneMenu::onGenericToggle), 0.6f
        );
        toggler->toggle(*targetBool);
        toggler->setUserData(targetBool);

        auto label = CCLabelBMFont::create(title, "bigFont.fnt");
        label->setScale(0.40f);

        row->addChild(toggler);
        row->addChild(label);
        row->updateLayout();
        parent->addChild(row);
    }

    void onGenericToggle(CCObject* sender) {
        auto toggler = static_cast<CCMenuItemToggler*>(sender);
        if (auto ptr = static_cast<bool*>(toggler->getUserData())) {
            *ptr = !toggler->isToggled();
        }
    }

    void buildTabContent(int tab) {
        m_contentArea->removeAllChildren();
        m_speedLabel = nullptr;

        auto listMenu = CCMenu::create();
        listMenu->setPosition({185.f, 100.f});
        listMenu->setContentSize({350.f, 165.f});
        listMenu->setLayout(
            ColumnLayout::create()
                ->setGap(5.f)
                ->setAxisReverse(true)
                ->setAxisAlignment(AxisAlignment::End)
                ->setCrossAxisLineAlignment(AxisAlignment::Start)
        );
        m_contentArea->addChild(listMenu);

        if (tab == 0) { // GLOBAL
            addToggleRow(listMenu, "Safe Mode (Block Cheated Wins)", &EclipseState::safeMode);
            addToggleRow(listMenu, "StartPos Switcher (Q / E Keys)", &EclipseState::startPosSwitcher);
            listMenu->updateLayout();

            // Speedhack bar
            auto speedBar = CCMenu::create();
            speedBar->setPosition({185.f, 28.f});

            m_speedLabel = CCLabelBMFont::create(
                fmt::format("Speedhack: {:.2f}x", EclipseState::speed).c_str(), "goldFont.fnt"
            );
            m_speedLabel->setScale(0.5f);
            m_speedLabel->setPosition({0.f, 18.f});
            speedBar->addChild(m_speedLabel);

            float speeds[] = {0.25f, 0.5f, 1.0f, 1.5f, 2.0f};
            const char* labels[] = {"0.25x", "0.5x", "1.0x", "1.5x", "2.0x"};
            for (int i = 0; i < 5; ++i) {
                auto spr = ButtonSprite::create(labels[i], "goldFont.fnt", "GJ_button_01.png", 0.5f);
                spr->setScale(0.52f);
                auto btn = CCMenuItemSpriteExtra::create(
                    spr, this, menu_selector(EclipseCloneMenu::onSetSpeed)
                );
                btn->setTag(static_cast<int>(speeds[i] * 100));
                btn->setPosition({(i - 2) * 62.f, -4.f});
                speedBar->addChild(btn);
            }
            m_contentArea->addChild(speedBar);

        } else if (tab == 1) { // PLAYER
            addToggleRow(listMenu, "Noclip (Invincible)", &EclipseState::noclip);
            addToggleRow(listMenu, "Noclip Collision Red Tint", &EclipseState::noclipTint);
            addToggleRow(listMenu, "Jump Hack (Infinite Jumps)", &EclipseState::jumpHack);
            addToggleRow(listMenu, "No Spikes (Ignore Hazards)", &EclipseState::noSpikes);
            addToggleRow(listMenu, "Instant Auto-Retry", &EclipseState::autoRetry);
            listMenu->updateLayout();

        } else if (tab == 2) { // VISUAL
            addToggleRow(listMenu, "Show Hitboxes", &EclipseState::showHitboxes);
            addToggleRow(listMenu, "Show Predicted Trajectory", &EclipseState::showTrajectory);
            addToggleRow(listMenu, "Layout Mode (Hide Background)", &EclipseState::layoutMode);
            addToggleRow(listMenu, "No Particles", &EclipseState::noParticles);
            addToggleRow(listMenu, "Solid Wave Trail", &EclipseState::solidWaveTrail);
            addToggleRow(listMenu, "Practice Music Sync", &EclipseState::practiceMusic);
            listMenu->updateLayout();

        } else if (tab == 3) { // HUD LABELS
            addToggleRow(listMenu, "Show FPS Counter", &EclipseState::hudFPS);
            addToggleRow(listMenu, "Show Attempt Counter", &EclipseState::hudAttempts);
            addToggleRow(listMenu, "Show Clicks Per Second (CPS)", &EclipseState::hudCPS);
            addToggleRow(listMenu, "Show Noclip Accuracy %", &EclipseState::hudNoclipAcc);
            listMenu->updateLayout();

        } else if (tab == 4) { // BYPASS
            addToggleRow(listMenu, "Unlock All Icons & Colors", &EclipseState::unlockAllIcons);
            addToggleRow(listMenu, "Copy Bypass (No Password)", &EclipseState::copyBypass);
            addToggleRow(listMenu, "Level Edit Bypass", &EclipseState::levelEditBypass);
            addToggleRow(listMenu, "Verify Bypass (Upload Any)", &EclipseState::verifyBypass);
            listMenu->updateLayout();

            if (PlayLayer::get()) {
                auto spr = ButtonSprite::create("Instant Complete Level", "bigFont.fnt", "GJ_button_02.png", 0.6f);
                spr->setScale(0.55f);
                auto btn = CCMenuItemSpriteExtra::create(
                    spr, this, menu_selector(EclipseCloneMenu::onInstantComplete)
                );
                btn->setPosition({185.f, 14.f});
                auto m = CCMenu::create();
                m->setPosition({0.f, 0.f});
                m->addChild(btn);
                m_contentArea->addChild(m);
            }
        }
    }

    void onSetSpeed(CCObject* sender) {
        float val = sender->getTag() / 100.f;
        EclipseState::speed = val;
        CCDirector::sharedDirector()->getScheduler()->setTimeScale(val);
        if (m_speedLabel) {
            m_speedLabel->setString(fmt::format("Speedhack: {:.2f}x", val).c_str());
        }
    }

    void onInstantComplete(CCObject*) {
        if (auto pl = PlayLayer::get()) {
            this->onClose(nullptr);
            pl->levelComplete();
        }
    }

public:
    static EclipseCloneMenu* create() {
        auto ret = new EclipseCloneMenu();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    static void toggle() {
        if (auto existing = CCScene::get()->getChildByID("eclipse-clone-menu"_spr)) {
            existing->removeFromParent();
        } else {
            auto popup = EclipseCloneMenu::create();
            popup->setID("eclipse-clone-menu"_spr);
            popup->show();
        }
    }
};

// Gameplay, Visuals, StartPos Switcher & HUD Labels
class $modify(EclipsePlayLayer, PlayLayer), public IStartPosControllable {
    struct Fields {
        CCDrawNode* overlayDrawer = nullptr;
        CCLayerColor* noclipOverlay = nullptr;
        CCLabelBMFont* hudLabel = nullptr;
        CCLabelBMFont* startPosBanner = nullptr;

        // StartPos Switcher state
        std::vector<StartPosObject*> startPositions;
        int currentStartPosIdx = -1;

        // Noclip accuracy tracking
        int totalFrames = 0;
        int deathFrames = 0;
        bool diedThisFrame = false;

        // FPS & CPS tracking
        float fpsTimer = 0.f;
        int frameCount = 0;
        float currentFPS = 60.f;
        std::deque<std::chrono::steady_clock::time_point> clickTimestamps;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) {
            return false;
        }

        g_activePlayLayer = this;

        // Collect all StartPosObjects in the level sorted by X position
        if (m_objects) {
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (obj && obj->m_objectID == 31) {
                    m_fields->startPositions.push_back(static_cast<StartPosObject*>(obj));
                }
            }
            std::sort(m_fields->startPositions.begin(), m_fields->startPositions.end(),
                [](StartPosObject* a, StartPosObject* b) {
                    return a->getPositionX() < b->getPositionX();
                }
            );
            if (!m_fields->startPositions.empty()) {
                m_fields->currentStartPosIdx = static_cast<int>(m_fields->startPositions.size()) - 1;
            }
        }

        // Hitbox & Trajectory drawer
        m_fields->overlayDrawer = CCDrawNode::create();
        m_fields->overlayDrawer->setZOrder(999);
        if (m_objectLayer) {
            m_objectLayer->addChild(m_fields->overlayDrawer);
        }

        // Noclip tint flash overlay
        m_fields->noclipOverlay = CCLayerColor::create({255, 0, 0, 0});
        m_fields->noclipOverlay->setZOrder(998);
        this->addChild(m_fields->noclipOverlay);

        // Top-Left HUD Label
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        m_fields->hudLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_fields->hudLabel->setAnchorPoint({0.f, 1.f});
        m_fields->hudLabel->setPosition({8.f, winSize.height - 6.f});
        m_fields->hudLabel->setScale(0.32f);
        m_fields->hudLabel->setOpacity(190);
        m_fields->hudLabel->setZOrder(1000);
        this->addChild(m_fields->hudLabel);

        // Bottom-Center StartPos Banner
        m_fields->startPosBanner = CCLabelBMFont::create("", "goldFont.fnt");
        m_fields->startPosBanner->setPosition({winSize.width / 2, 22.f});
        m_fields->startPosBanner->setScale(0.45f);
        m_fields->startPosBanner->setOpacity(0);
        m_fields->startPosBanner->setZOrder(1000);
        this->addChild(m_fields->startPosBanner);

        return true;
    }

    void onQuit() {
        if (g_activePlayLayer == this) {
            g_activePlayLayer = nullptr;
        }
        PlayLayer::onQuit();
    }

    void resetLevel() {
        m_fields->totalFrames = 0;
        m_fields->deathFrames = 0;
        m_fields->diedThisFrame = false;
        PlayLayer::resetLevel();
    }

    void switchStartPos(int delta) override {
        if (!EclipseState::startPosSwitcher || m_fields->startPositions.empty()) return;

        int total = static_cast<int>(m_fields->startPositions.size());
        // Range: -1 (0% beginning) to total - 1
        m_fields->currentStartPosIdx += delta;
        if (m_fields->currentStartPosIdx < -1) m_fields->currentStartPosIdx = total - 1;
        if (m_fields->currentStartPosIdx >= total) m_fields->currentStartPosIdx = -1;

        StartPosObject* target = (m_fields->currentStartPosIdx >= 0)
            ? m_fields->startPositions[m_fields->currentStartPosIdx]
            : nullptr;

        this->setStartPosObject(target);
        this->resetLevel();
        this->startMusic();

        if (m_fields->startPosBanner) {
            if (target) {
                float pct = (m_levelLength > 0.f) ? (target->getPositionX() / m_levelLength) * 100.f : 0.f;
                m_fields->startPosBanner->setString(
                    fmt::format("StartPos {}/{} ({:.1f}%)", m_fields->currentStartPosIdx + 1, total, pct).c_str()
                );
            } else {
                m_fields->startPosBanner->setString("StartPos: Beginning (0%)");
            }
            m_fields->startPosBanner->setOpacity(255);
        }
    }

    void recordClick() {
        auto now = std::chrono::steady_clock::now();
        m_fields->clickTimestamps.push_back(now);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        // Noclip accuracy frame accounting
        if (!m_player1->m_isDead) {
            m_fields->totalFrames++;
            if (m_fields->diedThisFrame) {
                m_fields->deathFrames++;
            }
        }
        m_fields->diedThisFrame = false;

        // Fade out noclip red tint & StartPos banner
        if (m_fields->noclipOverlay && m_fields->noclipOverlay->getOpacity() > 0) {
            GLubyte op = m_fields->noclipOverlay->getOpacity();
            m_fields->noclipOverlay->setOpacity(op > 8 ? op - 8 : 0);
        }
        if (m_fields->startPosBanner && m_fields->startPosBanner->getOpacity() > 0) {
            GLubyte op = m_fields->startPosBanner->getOpacity();
            m_fields->startPosBanner->setOpacity(op > 4 ? op - 4 : 0);
        }

        // Draw Hitboxes & Trajectory
        if (m_fields->overlayDrawer) {
            m_fields->overlayDrawer->clear();

            // 1. Player Hitboxes
            if (EclipseState::showHitboxes && m_player1) {
                auto drawBox = [&](PlayerObject* p, ccColor4F color) {
                    if (!p) return;
                    auto rect = p->getObjectRect();
                    CCPoint verts[4] = {
                        {rect.getMinX(), rect.getMinY()},
                        {rect.getMinX(), rect.getMaxY()},
                        {rect.getMaxX(), rect.getMaxY()},
                        {rect.getMaxX(), rect.getMinY()}
                    };
                    m_fields->overlayDrawer->drawPolygon(verts, 4, {0, 0, 0, 0}, 1.f, color);
                };
                drawBox(m_player1, {1.f, 0.2f, 0.2f, 1.f});
                if (m_gameState.m_isDualMode) {
                    drawBox(m_player2, {0.2f, 0.6f, 1.f, 1.f});
                }
            }

            // 2. Predicted Trajectory Arc
            if (EclipseState::showTrajectory && m_player1 && !m_player1->m_isDead) {
                CCPoint pos = m_player1->getPosition();
                float vx = m_player1->m_playerSpeed * 311.58f;
                float vy = static_cast<float>(m_player1->m_yVelocity) * 60.f;
                float grav = m_player1->m_isUpsideDown ? 2750.f : -2750.f;
                float step = 1.f / 60.f;

                CCPoint prev = pos;
                for (int i = 0; i < 45; ++i) {
                    pos.x += vx * step;
                    if (!m_player1->m_isShip && !m_player1->m_isBird && !m_player1->m_isDart) {
                        vy += grav * step;
                    }
                    pos.y += vy * step;
                    m_fields->overlayDrawer->drawSegment(prev, pos, 1.2f, {0.1f, 1.f, 0.4f, 0.85f});
                    prev = pos;
                }
            }
        }

        // Layout Mode
        if (EclipseState::layoutMode && m_background) {
            m_background->setVisible(false);
        }

        // Update FPS, CPS & HUD Labels
        m_fields->frameCount++;
        m_fields->fpsTimer += (dt / std::max(EclipseState::speed, 0.01f));
        if (m_fields->fpsTimer >= 0.5f) {
            m_fields->currentFPS = m_fields->frameCount / m_fields->fpsTimer;
            m_fields->frameCount = 0;
            m_fields->fpsTimer = 0.f;
        }

        auto now = std::chrono::steady_clock::now();
        while (!m_fields->clickTimestamps.empty() &&
               std::chrono::duration<float>(now - m_fields->clickTimestamps.front()).count() > 1.0f) {
            m_fields->clickTimestamps.pop_front();
        }

        if (m_fields->hudLabel) {
            std::string hudText;
            if (EclipseState::hudFPS) {
                hudText += fmt::format("FPS: {:.0f}\n", m_fields->currentFPS);
            }
            if (EclipseState::hudAttempts) {
                hudText += fmt::format("Attempt: {}\n", m_attempts);
            }
            if (EclipseState::hudCPS) {
                hudText += fmt::format("CPS: {}\n", m_fields->clickTimestamps.size());
            }
            if (EclipseState::hudNoclipAcc && EclipseState::noclip) {
                float acc = (m_fields->totalFrames > 0)
                    ? (100.f * (m_fields->totalFrames - m_fields->deathFrames) / m_fields->totalFrames)
                    : 100.f;
                hudText += fmt::format("Accuracy: {:.2f}%\n", acc);
            }
            m_fields->hudLabel->setString(hudText.c_str());
        }
    }
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (object == m_anticheatSpike) {
            PlayLayer::destroyPlayer(player, object);
            return;
        }

        if (EclipseState::noSpikes && object && object->m_objectType == GameObjectType::Hazard) {
            return;
        }

        if (EclipseState::noclip) {
            m_fields->diedThisFrame = true;
            if (EclipseState::noclipTint && m_fields->noclipOverlay) {
                m_fields->noclipOverlay->setOpacity(75);
            }
            return;
        }

        PlayLayer::destroyPlayer(player, object);

        if (EclipseState::autoRetry && !m_isPracticeMode) {
            this->resetLevel();
        }
    }

    void levelComplete() {
        if (EclipseState::safeMode && EclipseState::isCheating()) {
            bool wasPractice = m_isPracticeMode;
            m_isPracticeMode = true;
            PlayLayer::levelComplete();
            m_isPracticeMode = wasPractice;
            return;
        }
        PlayLayer::levelComplete();
    }
    void startMusic() {
        if (EclipseState::practiceMusic && m_isPracticeMode) {
            bool prev = m_isPracticeMode;
            m_isPracticeMode = false;
            PlayLayer::startMusic();
            m_isPracticeMode = prev;
            return;
        }
        PlayLayer::startMusic();
    }
};

// Player Hooks (Jump Hack, Solid Wave Trail & CPS Click Tracking)
class $modify(EclipsePlayerObject, PlayerObject) {
    bool pushButton(PlayerButton btn) {
        if (auto pl = static_cast<EclipsePlayLayer*>(PlayLayer::get())) {
            if (this == pl->m_player1) {
                pl->recordClick();
            }
        }
        return PlayerObject::pushButton(btn);
    }

    void update(float dt) {
        PlayerObject::update(dt);
        if (EclipseState::jumpHack) {
            m_isOnGround = true;
        }
        if (EclipseState::solidWaveTrail && m_waveTrail) {
            m_waveTrail->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        }
    }
};

// No Particles Hook
class $modify(EclipseParticles, CCParticleSystemQuad) {
    void draw() {
        if (EclipseState::noParticles && PlayLayer::get()) return;
        CCParticleSystemQuad::draw();
    }
};

// Unlock All Icons & Colors Hook
class $modify(EclipseStats, GameStatsManager) {
    bool isItemUnlocked(UnlockType type, int key) {
        if (EclipseState::unlockAllIcons) return true;
        return GameStatsManager::isItemUnlocked(type, key);
    }
};

// Copy Bypass & Level Edit Bypass
class $modify(EclipseLevelInfo, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (EclipseState::copyBypass && level) {
            level->m_password = 1;
        }
        if (!LevelInfoLayer::init(level, challenge)) return false;

        if (EclipseState::levelEditBypass) {
            if (auto menu = this->getChildByID("left-side-menu")) {
                auto spr = CCSprite::createWithSpriteFrameName("GJ_editBtn_001.png");
                spr->setScale(0.55f);
                auto btn = CCMenuItemSpriteExtra::create(
                    spr, this, menu_selector(LevelInfoLayer::onClone)
                );
                menu->addChild(btn);
                menu->updateLayout();
            }
        }
        return true;
    }
};

// Verify Bypass
class $modify(EclipseEditLevel, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (EclipseState::verifyBypass && level) {
            level->m_isVerifiedRaw = true;
        }
        return EditLevelLayer::init(level);
    }
};

// Pause Menu Button
class $modify(EclipsePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto gearSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        gearSpr->setScale(0.65f);
        auto menuBtn = CCMenuItemSpriteExtra::create(
            gearSpr, this, menu_selector(EclipsePauseLayer::onOpenMenu)
        );

        if (auto rightMenu = this->getChildByID("right-button-menu")) {
            rightMenu->addChild(menuBtn);
            rightMenu->updateLayout();
        }
    }

    void onOpenMenu(CCObject*) {
        EclipseCloneMenu::toggle();
    }
};

// Keyboard Shortcuts: TAB (Menu), Q (Previous StartPos), E (Next StartPos)
class $modify(EclipseKeyDispatcher, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        if (down && !repeat) {
            if (key == enumKeyCodes::KEY_Tab) {
                EclipseCloneMenu::toggle();
                return true;
            }
            if (g_activePlayLayer && EclipseState::startPosSwitcher) {
                if (key == enumKeyCodes::KEY_Q) {
                    g_activePlayLayer->switchStartPos(-1);
                    return true;
                }
                if (key == enumKeyCodes::KEY_E) {
                    g_activePlayLayer->switchStartPos(1);
                    return true;
                }
            }
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};
