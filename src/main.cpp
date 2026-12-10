#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <cmath>

using namespace geode::prelude;

// ---------- small helpers ----------

namespace acr {
    static std::filesystem::path getPath(const char* key) {
        auto p = Mod::get()->getSettingValue<std::filesystem::path>(key);
        std::error_code ec;
        if (p.empty()) return {};
        if (!std::filesystem::exists(p, ec)) return {};
        return p;
    }

    static bool isReadableFile(const std::filesystem::path& p) {
        std::error_code ec;
        if (p.empty()) return false;
        if (!std::filesystem::is_regular_file(p, ec)) return false;
        if (std::filesystem::file_size(p, ec) == 0) return false;
        std::ifstream f(p, std::ios::binary);
        return f.good();
    }

    static ccColor3B neonAt(float t) {
        static const ccColor3B palette[5] = {
            { 255,  60, 200 },
            { 120,  80, 255 },
            {  60, 220, 255 },
            {  90, 255, 120 },
            { 255, 200,  60 },
        };
        const int N = 5;
        float f = std::fmod(t, (float)N);
        if (f < 0) f += N;
        int i = (int)f;
        float u = f - i;
        const auto& a = palette[i];
        const auto& b = palette[(i + 1) % N];
        auto mix = [u](uint8_t x, uint8_t y) -> uint8_t {
            return (uint8_t)std::round(x * (1.0f - u) + y * u);
        };
        return { mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b) };
    }
}

// ---------- PlayLayer hook ----------

class $modify(ACRPlayLayer, PlayLayer) {
    struct Fields {
        CCNode*         overlay      = nullptr;
        CCSprite*       bannerSprite = nullptr;
        CCSprite*       bannerShadow = nullptr;
        CCLabelBMFont*  fontLabel    = nullptr;
        CCLabelBMFont*  fontShadow   = nullptr;
        bool            labelHidden  = false;
        float           pulseTime    = 0.f;
        int             lastAttempt  = -1;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        if (Mod::get()->getSettingValue<bool>("enabled")) {
            this->acrBuild();
            this->acrPlayFade();
            this->scheduleUpdate();
        }
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!Mod::get()->getSettingValue<bool>("enabled")) return;
        this->acrSyncAttempt(true);
        this->acrPlayFade();
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();
        if (!Mod::get()->getSettingValue<bool>("enabled")) return;
        if (m_fields->labelHidden && m_attemptLabel && m_attemptLabel->isVisible()) {
            m_attemptLabel->setVisible(false);
        }
    }

    void onExit() {
        this->acrDestroy();
        PlayLayer::onExit();
    }

    void update(float dt) {
        PlayLayer::update(dt);
        auto f = m_fields;
        if (!f->overlay) return;

        if (Mod::get()->getSettingValue<bool>("fx-pulse")) {
            float speed = (float)Mod::get()->getSettingValue<double>("fx-pulse-speed");
            f->pulseTime += dt * speed;
            auto c = acr::neonAt(f->pulseTime);
            if (f->bannerSprite) f->bannerSprite->setColor(c);
            if (f->fontLabel)    f->fontLabel->setColor(c);
        }

        if (m_attempts != f->lastAttempt) {
            this->acrSyncAttempt(false);
        }
    }

    void acrBuild() {
        auto f = m_fields;
        this->acrDestroy();

        if (!m_attemptLabel) return;

        auto parent   = m_attemptLabel->getParent();
        if (!parent) parent = this;
        auto position = m_attemptLabel->getPosition();
        int  zOrder   = m_attemptLabel->getZOrder();

        auto overlay = CCNode::create();
        overlay->setPosition(position);
        overlay->setAnchorPoint({ 0.5f, 0.5f });
        parent->addChild(overlay, zOrder + 1);
        f->overlay = overlay;

        bool wantImage = Mod::get()->getSettingValue<bool>("image-enabled");
        bool wantFont  = Mod::get()->getSettingValue<bool>("font-enabled");
        bool built     = false;

        if (wantImage) built |= this->acrBuildBanner();
        if (wantFont)  built |= this->acrBuildFont();

        if (built) {
            m_attemptLabel->setVisible(false);
            f->labelHidden = true;
            this->acrSyncAttempt(true);
        } else {
            f->overlay->removeFromParentAndCleanup(true);
            f->overlay = nullptr;
            f->labelHidden = false;
            log::warn("Attempt Counter Redux: no valid banner or font selected, using vanilla label.");
        }
    }

    bool acrBuildBanner() {
        auto f = m_fields;
        auto path = acr::getPath("image-path");
        if (!acr::isReadableFile(path)) return false;

        auto image = new cocos2d::CCImage();
        if (!image->initWithImageFile(path.string().c_str(), cocos2d::CCImage::kFmtPng)) {
            image->release();
            log::warn("Attempt Counter Redux: failed to read PNG at {}", path.string());
            return false;
        }
        auto tex = new cocos2d::CCTexture2D();
        if (!tex->initWithImage(image)) {
            image->release();
            tex->release();
            return false;
        }
        image->release();

        auto sprite = CCSprite::createWithTexture(tex);
        tex->release();
        if (!sprite) return false;

        float scale   = (float)Mod::get()->getSettingValue<double>("image-scale");
        int   opacity = (int)Mod::get()->getSettingValue<int64_t>("image-opacity");
        float dx      = (float)Mod::get()->getSettingValue<double>("image-offset-x");
        float dy      = (float)Mod::get()->getSettingValue<double>("image-offset-y");

        sprite->setScale(scale);
        sprite->setOpacity((GLubyte)std::clamp(opacity, 0, 255));
        sprite->setPosition({ dx, dy });
        sprite->setAnchorPoint({ 0.5f, 0.5f });

        if (Mod::get()->getSettingValue<bool>("fx-shadow")) {
            float off = (float)Mod::get()->getSettingValue<double>("fx-shadow-offset");
            auto shadow = CCSprite::createWithTexture(sprite->getTexture());
            if (shadow) {
                shadow->setScale(scale);
                shadow->setColor({ 0, 0, 0 });
                shadow->setOpacity((GLubyte)std::min(180, opacity));
                shadow->setAnchorPoint({ 0.5f, 0.5f });
                shadow->setPosition({ dx + off, dy - off });
                f->overlay->addChild(shadow, 0);
                f->bannerShadow = shadow;
            }
        }

        f->overlay->addChild(sprite, 1);
        f->bannerSprite = sprite;
        return true;
    }

    bool acrBuildFont() {
        auto f = m_fields;
        auto fnt = acr::getPath("font-path");
        if (!acr::isReadableFile(fnt)) return false;

        auto pngGuess = fnt;
        pngGuess.replace_extension(".png");
        if (!acr::isReadableFile(pngGuess)) {
            log::warn("Attempt Counter Redux: {} has no matching .png next to it", fnt.string());
            return false;
        }

        auto fu = CCFileUtils::sharedFileUtils();
        auto folder = fnt.parent_path().string();
        if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') folder.push_back('/');
        fu->addSearchPath(folder.c_str());

        auto filename = fnt.filename().string();

        float scale = (float)Mod::get()->getSettingValue<double>("font-scale");
        float dx    = (float)Mod::get()->getSettingValue<double>("font-offset-x");
        float dy    = (float)Mod::get()->getSettingValue<double>("font-offset-y");
        auto  text  = Mod::get()->getSettingValue<std::string>("font-prefix") + "1";

        auto label = CCLabelBMFont::create(text.c_str(), filename.c_str());
        if (!label) {
            log::warn("Attempt Counter Redux: CCLabelBMFont failed to parse {}", filename);
            return false;
        }
        label->setScale(scale);
        label->setAnchorPoint({ 0.5f, 0.5f });
        label->setPosition({ dx, dy });

        if (Mod::get()->getSettingValue<bool>("fx-shadow")) {
            float off = (float)Mod::get()->getSettingValue<double>("fx-shadow-offset");
            auto shadow = CCLabelBMFont::create(text.c_str(), filename.c_str());
            if (shadow) {
                shadow->setScale(scale);
                shadow->setAnchorPoint({ 0.5f, 0.5f });
                shadow->setPosition({ dx + off, dy - off });
                shadow->setColor({ 0, 0, 0 });
                shadow->setOpacity(180);
                f->overlay->addChild(shadow, 2);
                f->fontShadow = shadow;
            }
        }

        f->overlay->addChild(label, 3);
        f->fontLabel = label;
        return true;
    }

    void acrDestroy() {
        auto f = m_fields;
        if (f->overlay) {
            f->overlay->removeFromParentAndCleanup(true);
        }
        f->overlay      = nullptr;
        f->bannerSprite = nullptr;
        f->bannerShadow = nullptr;
        f->fontLabel    = nullptr;
        f->fontShadow   = nullptr;

        if (f->labelHidden && m_attemptLabel) {
            m_attemptLabel->setVisible(true);
            f->labelHidden = false;
        }
    }

    void acrSyncAttempt(bool force) {
        auto f = m_fields;
        if (!force && f->lastAttempt == m_attempts) return;
        f->lastAttempt = m_attempts;
        if (!f->fontLabel) return;
        auto text = Mod::get()->getSettingValue<std::string>("font-prefix")
                  + std::to_string(m_attempts);
        f->fontLabel->setString(text.c_str());
        if (f->fontShadow) f->fontShadow->setString(text.c_str());
    }

    void acrPlayFade() {
        if (!Mod::get()->getSettingValue<bool>("fx-fade")) return;
        auto f = m_fields;
        if (!f->overlay) return;
        float dur = (float)Mod::get()->getSettingValue<double>("fx-fade-duration");
        auto applyFade = [dur](CCNode* node) {
            if (!node) return;
            if (auto rgba = dynamic_cast<CCRGBAProtocol*>(node)) {
                GLubyte target = rgba->getOpacity();
                rgba->setOpacity(0);
                node->runAction(CCFadeTo::create(dur, target));
            }
        };
        applyFade(f->bannerShadow);
        applyFade(f->bannerSprite);
        applyFade(f->fontShadow);
        applyFade(f->fontLabel);
    }
};

// ---------- react to setting changes ----------

static void rebuildCurrentPlayLayer() {
    if (auto pl = PlayLayer::get()) {
        static_cast<ACRPlayLayer*>(pl)->acrBuild();
        static_cast<ACRPlayLayer*>(pl)->acrPlayFade();
    }
}

$on_mod(Loaded) {
    listenForAllSettingChanges([](std::shared_ptr<SettingV3>) {
        rebuildCurrentPlayLayer();
    }, Mod::get());
}
