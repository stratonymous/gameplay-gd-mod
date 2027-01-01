#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

// ---- generator (pure C++) ----
struct Section { int mode, speed, mini; float length, spacing; };
struct Style {
    std::vector<Section> sections;
    int yellow = 1, pink = 0, red = 0;
};

static bool isMode(int id) {
    return id == 12 || id == 13 || id == 47 || id == 111 || id == 660 || id == 745 || id == 1331 || id == 1933;
}
static bool isSpeed(int id) { return (id >= 200 && id <= 203) || id == 1334; }
static float unitsPerSecond(int id) {
    if (id == 200) return 251.f;
    if (id == 202) return 387.f;
    if (id == 203) return 468.f;
    if (id == 1334) return 576.f;
    return 312.f;
}
static std::vector<std::string> cut(std::string const& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    for (std::string part; std::getline(ss, part, sep);) out.push_back(part);
    return out;
}

// Measures a level. Only numbers are kept, never its objects.
static void study(std::string const& text, Style& style) {
    auto parts = cut(text, ';');
    if (parts.empty()) return;
    Section cur{12, 201, 0, 0, 0};
    auto head = cut(parts[0], ',');
    for (size_t k = 0; k + 1 < head.size(); k += 2) {
        int const speeds[] = {201, 200, 202, 203, 1334};
        if (head[k] == "kA4") cur.speed = speeds[std::clamp(std::atoi(head[k + 1].c_str()), 0, 4)];
    }
    std::vector<std::pair<float, int>> objs;
    for (size_t i = 1; i < parts.size(); i++) {
        auto kv = cut(parts[i], ',');
        int id = 0;
        float x = 0;
        for (size_t k = 0; k + 1 < kv.size(); k += 2) {
            if (kv[k] == "1") id = std::atoi(kv[k + 1].c_str());
            if (kv[k] == "2") x = static_cast<float>(std::atof(kv[k + 1].c_str()));
        }
        if (id) objs.push_back({x, id});
    }
    std::sort(objs.begin(), objs.end());
    float start = 0, last = -1000;
    int events = 0;
    auto finish = [&](float at) {
        float length = at - start;
        if (length < 300) return;
        cur.length = length;
        cur.spacing = events ? length / events : 300.f;
        style.sections.push_back(cur);
        start = at;
        events = 0;
    };
    for (auto [x, id] : objs) {
        if (isMode(id) || isSpeed(id)) {
            finish(x);
            if (isMode(id)) cur.mode = id;
            else cur.speed = id;
        }
        if (id == 99) cur.mini = 0;
        if (id == 101) cur.mini = 1;
        bool orb = id == 36 || id == 141 || id == 1333 || id == 84 || id == 1022 || id == 1330;
        bool pad = id == 35 || id == 140 || id == 1332 || id == 67;
        if ((orb || pad || id == 8 || id == 10 || id == 11) && x - last > 60) {
            events++;
            last = x;
        }
        if (id == 36 || id == 35) style.yellow++;
        if (id == 141 || id == 140) style.pink++;
        if (id == 1333 || id == 1332) style.red++;
    }
    if (!objs.empty()) finish(objs.back().first);
}

static void add(std::string& out, int id, float x, float y, int rot = 0) {
    out += "1," + std::to_string(id) + ",2," + std::to_string(std::lround(x)) + ",3," + std::to_string(std::lround(y));
    if (rot) out += ",6," + std::to_string(rot);
    out += ";";
}

static std::string generate(std::vector<Style> const& styles, unsigned seed) {
    std::mt19937 rng(seed);
    auto roll = [&](int n) { return static_cast<int>(rng() % n); };
    std::string out = "kA2,0,kA4,0,kA6,0,kA7,0;";
    float x = 450, seconds = 0;
    int lastMode = 0;
    for (size_t i = 0; seconds < 60 && i < 40; i++) {
        auto const& style = styles[i % styles.size()];
        Section s = style.sections[roll(static_cast<int>(style.sections.size()))];
        for (int tries = 0; tries < 10 && s.mode == lastMode; tries++)
            s = style.sections[roll(static_cast<int>(style.sections.size()))];
        lastMode = s.mode;

        float v = unitsPerSecond(s.speed);
        float time = std::clamp(s.length / v, 4.f, 9.f);
        float end = x + time * v;
        float jump = v * 0.43f;
        float gapScale = std::clamp(s.spacing / 250.f, 0.85f, 1.3f);

        int portals[] = {10, s.mode, s.speed, s.mini ? 101 : 99};
        for (int n = 0; n < 4; n++)
            for (int y = 45; y <= 285; y += 80) add(out, portals[n], x + n * 30, y);
        float from = x + 300, to = end - 150;

        if (s.mode == 12 || s.mode == 745) {
            std::discrete_distribution<int> orbs{double(style.yellow), double(style.pink), double(style.red)};
            float rest = std::clamp(s.spacing - jump, 90.f, 210.f);
            for (float at = from; at + jump * 2 < to; ) {
                bool useOrb = s.mode == 12 && roll(100) < 45;
                if (useOrb) {
                    int const ids[] = {36, 141, 1333};
                    int pick = orbs(rng);
                    int spikes = pick == 2 ? 5 : 4;
                    add(out, ids[pick], at + jump * 0.7f, 70);
                    for (int j = 0; j < spikes; j++) add(out, 8, at + jump * 0.7f - 30 + j * 30, 15);
                    at += jump * 2 + rest;
                } else {
                    int spikes = 1 + roll(3);
                    for (int j = 0; j < spikes; j++) add(out, 8, at + jump / 2 + (j - (spikes - 1) / 2.f) * 30, 15);
                    at += jump + rest;
                }
            }
        } else if (s.mode == 47 || s.mode == 1331) {
            for (float bx = x + 150; bx < end; bx += 30) add(out, 1, bx, 195);
            float step = std::clamp(s.spacing, v * 0.45f, v * 0.9f);
            bool top = false;
            for (float at = from; at < to; at += step, top = !top)
                for (int j = 0; j < 2; j++) add(out, 8, at + j * 30, top ? 165 : 15, top ? 180 : 0);
        } else if (s.mode == 111) {
            float step = std::clamp(s.spacing, v * 0.6f, v * 1.1f);
            int low = 90;
            for (float at = from; at < to; at += step) {
                low = std::clamp(low + (roll(3) - 1) * 30, 30, 150);
                int gap = static_cast<int>(135 * gapScale) / 30 * 30;
                for (int y = 15; y < low; y += 30) add(out, 1, at, y);
                for (int y = low + gap + 15; y < 315; y += 30) add(out, 1, at, y);
            }
        } else {
            bool wave = s.mode == 660;
            float mid = 150, dir = roll(2) ? 1.f : -1.f, left = 0;
            float slope = wave ? (s.mini ? 2.f : 1.f) : 0.45f;
            float gap = (wave ? 110.f : 120.f) * gapScale;
            for (float bx = x + 150; bx < end; bx += 30) {
                if (bx > from) {
                    if (left <= 0) {
                        dir = -dir;
                        left = 60.f + 30.f * roll(3);
                    }
                    mid = std::clamp(mid + dir * 30 * std::min(slope, 1.f), 90.f, 210.f);
                    left -= 30;
                }
                float wide = bx < from ? gap + 90 : gap;
                int lo = static_cast<int>((mid - wide / 2) / 30) * 30;
                int hi = static_cast<int>(std::ceil((mid + wide / 2) / 30)) * 30;
                for (int y = 15; y < lo; y += 30) add(out, 1, bx, y);
                for (int y = hi + 15; y < 315; y += 30) add(out, 1, bx, y);
            }
        }
        x = end;
        seconds += time;
    }
    return out;
}
// ---- end generator ----

class RemixPopup : public Popup, public LevelDownloadDelegate {
    TextInput* m_input = nullptr;
    std::vector<int> m_queue;
    std::vector<Style> m_styles;
    size_t m_next = 0;

    bool init() override {
        if (!Popup::init(340.f, 160.f)) return false;
        this->setTitle("Level Remixer");
        m_input = TextInput::create(280.f, "Level IDs, e.g. 128, 10565740");
        m_input->setFilter("0123456789, ");
        m_input->setMaxCharCount(100);
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0, 8});
        auto button = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Remix"), this, menu_selector(RemixPopup::onRemix));
        m_buttonMenu->addChildAtPosition(button, Anchor::Bottom, {0, 30});
        return true;
    }

    void onRemix(CCObject*) {
        if (!m_queue.empty()) return;
        for (auto& part : string::split(m_input->getString(), ",")) {
            int id = numFromString<int>(string::trim(part)).unwrapOr(0);
            if (id > 0) m_queue.push_back(id);
        }
        if (m_queue.empty()) return;
        m_styles.clear();
        m_next = 0;
        GameLevelManager::get()->m_levelDownloadDelegate = this;
        Notification::create("Downloading levels...")->show();
        fetch();
    }

    void fetch() {
        GameLevelManager::get()->downloadLevel(m_queue[m_next], false, 0);
    }

    void levelDownloadFinished(GJGameLevel* level) override {
        std::string raw = level->m_levelString;
        std::string text = cocos2d::ZipUtils::decompressString(raw, false, 0);
        Style style;
        study(text, style);
        if (!style.sections.empty()) m_styles.push_back(std::move(style));
        advance();
    }

    void levelDownloadFailed(int) override {
        Notification::create("One level failed to download")->show();
        advance();
    }

    void advance() {
        if (++m_next < m_queue.size()) return fetch();
        GameLevelManager::get()->m_levelDownloadDelegate = nullptr;
        m_queue.clear();
        build();
    }

    void build() {
        if (m_styles.empty()) {
            Notification::create("No usable gameplay found")->show();
            return;
        }
        std::string out = generate(m_styles, std::random_device{}());

        auto level = GameLevelManager::get()->createNewLevel();
        level->m_levelName = "Remix";
        level->m_levelString = cocos2d::ZipUtils::compressString(out, false, -1, 0);
        CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, EditLevelLayer::scene(level)));
    }

    void onClose(CCObject* sender) override {
        auto manager = GameLevelManager::get();
        if (manager->m_levelDownloadDelegate == this) manager->m_levelDownloadDelegate = nullptr;
        Popup::onClose(sender);
    }

public:
    static RemixPopup* create() {
        auto popup = new RemixPopup;
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class $modify(RemixMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        if (auto menu = this->getChildByID("bottom-menu")) {
            auto button = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Remix"), this, menu_selector(RemixMenu::onRemix));
            menu->addChild(button);
            menu->updateLayout();
        }
        return true;
    }

    void onRemix(CCObject*) {
        RemixPopup::create()->show();
    }
};
