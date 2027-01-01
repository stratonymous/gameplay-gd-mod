#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <map>
#include <random>
#include <set>

using namespace geode::prelude;

struct Obj { float x; std::string data; };
struct Chunk { int mode, speed, size, gravity; float width; std::vector<Obj> objs; };

static const std::set<int> MODES = {12,13,47,111,660,745,1331,1933};
static const std::set<int> SPEEDS = {200,201,202,203,1334};
static const std::set<int> TRIGGERS = {29,30,105,744,899,900,901,915,1006,1007,1049,1268,1346,1347,1520,1585,1595,1611,1612,1613,1616,1811,1812,1815,1817,1912,1913,1914,1915,1916,1917,2062,2067};

static std::vector<Chunk> slice(GJGameLevel* level) {
    std::string raw = level->m_levelString;
    std::string text = cocos2d::ZipUtils::decompressString(raw, false, 0);
    std::vector<std::pair<int, Obj>> all;
    auto parts = string::split(text, ";");
    // parts[0] is the level header
    for (size_t i = 1; i < parts.size(); i++) {
        auto kv = string::split(parts[i], ",");
        int id = 0; float x = 0;
        for (size_t k = 0; k + 1 < kv.size(); k += 2) {
            if (kv[k] == "1") id = numFromString<int>(kv[k + 1]).unwrapOr(0);
            if (kv[k] == "2") x = numFromString<float>(kv[k + 1]).unwrapOr(0.f);
        }
        if (id && !TRIGGERS.contains(id)) all.push_back({id, {x, parts[i]}});
    }
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.second.x < b.second.x; });

    std::vector<Chunk> out;
    Chunk cur{12, 201, 99, 10, 0, {}};
    float start = 0;
    auto cut = [&](float at) {
        cur.width = at - start;
        if (cur.width >= 300 && !cur.objs.empty()) out.push_back(cur);
        cur.objs.clear();
        start = at;
    };
    for (auto& [id, obj] : all) {
        bool isState = MODES.contains(id) || SPEEDS.contains(id) || id == 99 || id == 101 || id == 10 || id == 11;
        if (MODES.contains(id) || SPEEDS.contains(id) || obj.x - start > 900) cut(obj.x);
        if (MODES.contains(id)) cur.mode = id;
        if (SPEEDS.contains(id)) cur.speed = id;
        if (id == 99 || id == 101) cur.size = id;
        if (id == 10 || id == 11) cur.gravity = id;
        // portals at the start of a chunk are re-added when stitching
        if (!(isState && obj.x - start < 30)) cur.objs.push_back({obj.x - start, obj.data});
    }
    if (!all.empty()) cut(all.back().second.x);
    return out;
}

static std::string moveTo(std::string const& data, float x) {
    auto kv = string::split(data, ",");
    std::string out;
    for (size_t k = 0; k + 1 < kv.size(); k += 2) {
        if (kv[k] == "57") continue; // drop group IDs
        if (!out.empty()) out += ",";
        out += kv[k] + "," + (kv[k] == "2" ? fmt::format("{}", x) : kv[k + 1]);
    }
    return out;
}

class RemixPopup : public Popup, public LevelDownloadDelegate {
    TextInput* m_input = nullptr;
    std::vector<int> m_queue;
    std::vector<std::vector<Chunk>> m_pools;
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
        m_pools.clear();
        m_next = 0;
        GameLevelManager::get()->m_levelDownloadDelegate = this;
        Notification::create("Downloading levels...")->show();
        fetch();
    }

    void fetch() {
        GameLevelManager::get()->downloadLevel(m_queue[m_next], false, 0);
    }

    void levelDownloadFinished(GJGameLevel* level) override {
        auto chunks = slice(level);
        if (!chunks.empty()) m_pools.push_back(std::move(chunks));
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
        if (m_pools.empty()) {
            Notification::create("No usable gameplay found")->show();
            return;
        }
        std::mt19937 rng(std::random_device{}());
        for (auto& pool : m_pools) std::shuffle(pool.begin(), pool.end(), rng);

        std::string out = "kA2,0,kA4,0,kA6,0,kA7,0;";
        float x = 300;
        // about one minute at normal speed
        for (size_t i = 0; x < 19000 && i < 200; i++) {
            auto& pool = m_pools[i % m_pools.size()];
            auto& c = pool[(i / m_pools.size()) % pool.size()];
            int n = 0;
            for (int portal : {c.mode, c.speed, c.size, c.gravity}) {
                // stacked so that the player cannot fly past them
                for (int y = 45; y <= 285; y += 80)
                    out += fmt::format("1,{},2,{},3,{};", portal, x + n * 30, y);
                n++;
            }
            for (auto& o : c.objs) out += moveTo(o.data, x + 150 + o.x) + ";";
            x += c.width + 240;
        }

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
