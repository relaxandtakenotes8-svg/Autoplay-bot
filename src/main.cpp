#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <vector>
#include <cmath>

using namespace geode::prelude;

namespace ap {

struct Settings {
    bool enabled = false;
    bool lines   = true;
    bool orbs    = true;
    int  look    = 60; // frames simulados (a 60 Hz)
    int  early   = 3;  // anticipacion: frames de margen para saltar antes
} S;

enum Mode { Cube, Ship, Ball, Ufo, Wave, Robot, Spider, Swing };
enum Kind { Hazard = 0, Solid = 1, Orb = 2 };

struct Obj {
    CCRect r;
    int kind;
    int orb; // 0 amarillo, 1 rosa, 2 rojo, 3 azul, 4 verde
};

std::vector<Obj> objs; // ordenados por x minimo

constexpr float GROUND = 105.f; // centro del jugador en el suelo
constexpr float CEIL   = 375.f; // centro del jugador en el techo

struct St {
    float x, y, yv, vx;
    int   s;      // +1 gravedad normal, -1 invertida
    bool  ground;
    bool  prev;   // boton en el frame anterior
    int   mode;
    std::vector<int> used; // indices de orbes ya usados
};

static bool hit(CCRect const& a, CCRect const& b) {
    return a.getMinX() < b.getMaxX() && a.getMaxX() > b.getMinX() &&
           a.getMinY() < b.getMaxY() && a.getMaxY() > b.getMinY();
}

static CCRect box(float x, float y, float h) {
    return CCRect(x - h, y - h, h * 2, h * 2);
}

// primer indice cuyo maxX >= x (aprox: usamos minX con margen)
static size_t firstNear(float x) {
    size_t lo = 0, hi = objs.size();
    while (lo < hi) {
        size_t m = (lo + hi) / 2;
        if (objs[m].r.getMinX() < x - 120.f) lo = m + 1; else hi = m;
    }
    return lo;
}

// avanza un frame. Devuelve false si muere.
static bool step(St& st, bool in) {
    bool rising = in && !st.prev;
    st.prev = in;
    float s = (float)st.s;
    float prevY = st.y;

    // orbes
    if (S.orbs && rising) {
        CCRect pr = box(st.x, st.y, 18.f);
        for (size_t i = firstNear(st.x); i < objs.size(); i++) {
            auto& o = objs[i];
            if (o.r.getMinX() > st.x + 40.f) break;
            if (o.kind != Orb) continue;
            if (std::find(st.used.begin(), st.used.end(), (int)i) != st.used.end()) continue;
            if (!hit(pr, o.r)) continue;
            st.used.push_back((int)i);
            switch (o.orb) {
                case 0: st.yv = s * 11.2f; break;
                case 1: st.yv = s * 7.9f;  break;
                case 2: st.yv = s * 15.2f; break;
                case 3: st.s = -st.s; s = (float)st.s; st.yv = s * -2.f; break;
                case 4: st.s = -st.s; s = (float)st.s; st.yv = s * 11.f; break;
            }
            st.ground = false;
            break;
        }
    }

    // fisica por vehiculo
    switch (st.mode) {
        case Cube:
        case Robot: {
            float jump = st.mode == Robot ? 10.5f : 11.18f;
            if (st.ground && in) { st.yv = s * jump; st.ground = false; }
            else if (!st.ground) {
                st.yv -= s * 0.958f;
                if (st.yv * s < -15.f) st.yv = -15.f * s;
            }
            st.y += st.yv;
        } break;
        case Ship: {
            st.yv += s * (in ? 0.8f : -0.64f);
            st.yv = std::clamp(st.yv, -8.f, 8.f);
            st.y += st.yv;
        } break;
        case Ball: {
            if (st.ground && rising) { st.s = -st.s; s = (float)st.s; st.ground = false; st.yv = 0; }
            if (!st.ground) {
                st.yv -= s * 0.7f;
                if (st.yv * s < -15.f) st.yv = -15.f * s;
            }
            st.y += st.yv;
        } break;
        case Ufo: {
            if (rising) st.yv = s * 8.f; else st.yv -= s * 0.55f;
            st.yv = std::clamp(st.yv, -10.f, 10.f);
            st.y += st.yv;
        } break;
        case Wave: {
            st.yv = (in ? 1.f : -1.f) * s * st.vx;
            st.y += st.yv;
        } break;
        case Spider: {
            if (st.ground && rising) {
                st.s = -st.s; s = (float)st.s;
                st.y = s > 0 ? GROUND : CEIL;
                st.yv = 0;
            } else if (!st.ground) {
                st.yv -= s * 0.958f;
                if (st.yv * s < -15.f) st.yv = -15.f * s;
                st.y += st.yv;
            }
        } break;
        case Swing: {
            if (rising) st.s = -st.s;
            s = (float)st.s;
            st.yv -= s * 0.6f;
            st.yv = std::clamp(st.yv, -8.f, 8.f);
            st.y += st.yv;
        } break;
    }
    st.x += st.vx;
    st.ground = false;

    // suelo y techo
    bool cubeLike = st.mode == Cube || st.mode == Robot;
    float hi = (cubeLike && st.s > 0) ? 1e6f : CEIL;
    if (st.y <= GROUND) {
        st.y = GROUND;
        if (st.s > 0) { st.ground = true; if (st.mode != Wave) st.yv = 0; }
        else st.yv = std::max(st.yv, 0.f);
    }
    if (st.y >= hi) {
        st.y = hi;
        if (st.s < 0) { st.ground = true; if (st.mode != Wave) st.yv = 0; }
        else st.yv = std::min(st.yv, 0.f);
    }

    // objetos
    float hh = st.mode == Wave ? 5.f : 9.f;
    CCRect hz = box(st.x, st.y, hh);
    CCRect sd = box(st.x, st.y, 14.f);
    for (size_t i = firstNear(st.x); i < objs.size(); i++) {
        auto& o = objs[i];
        if (o.r.getMinX() > st.x + 40.f) break;
        if (o.kind == Hazard) {
            if (hit(hz, o.r)) return false;
        } else if (o.kind == Solid) {
            if (!hit(sd, o.r)) continue;
            float top = o.r.getMaxY(), bot = o.r.getMinY();
            if (st.s > 0 && prevY - 15.f >= top - 8.f) {
                st.y = top + 15.f; st.ground = true; if (st.mode != Wave) st.yv = 0;
            } else if (st.s < 0 && prevY + 15.f <= bot + 8.f) {
                st.y = bot - 15.f; st.ground = true; if (st.mode != Wave) st.yv = 0;
            } else if (!cubeLike && prevY + 15.f <= bot + 8.f) {
                st.y = bot - 15.f; st.yv = std::min(st.yv, 0.f);
            } else if (!cubeLike && prevY - 15.f >= top - 8.f) {
                st.y = top + 15.f; st.yv = std::max(st.yv, 0.f);
            } else {
                return false; // choque de frente
            }
            sd = box(st.x, st.y, 14.f);
            hz = box(st.x, st.y, hh);
        }
    }
    return true;
}

// patron: las primeras k pulsaciones valen s0, despues !s0
static int evaluate(St st, bool s0, int k, int horizon, std::vector<CCPoint>* path) {
    bool held0 = st.prev;
    for (int t = 0; t < horizon; t++) {
        int u = t - S.early; // la accion se supone con retraso: asi el bot actua antes
        bool in = u < 0 ? held0 : (u < k ? s0 : !s0);
        if (!step(st, in)) { if (path) path->push_back({st.x, st.y}); return t; }
        if (path && t % 2 == 0) path->push_back({st.x, st.y});
    }
    return horizon;
}

} // namespace ap

class APPanel : public CCNode {
public:
    CCMenu*  m_menu = nullptr;
    CCNode*  m_body = nullptr;
    CCMenu*  m_bodyMenu = nullptr;
    CCLabelBMFont* m_lookLabel = nullptr;
    CCLabelBMFont* m_earlyLabel = nullptr;
    bool m_open = false;

    static APPanel* create() {
        auto r = new APPanel();
        if (r->init()) { r->autorelease(); return r; }
        delete r; return nullptr;
    }

    CCMenuItemToggler* addRow(char const* text, bool on, SEL_MenuHandler cb, float y) {
        auto t = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.5f);
        t->toggle(on);
        t->setPosition({16.f, y});
        m_bodyMenu->addChild(t);
        auto l = CCLabelBMFont::create(text, "bigFont.fnt");
        l->setScale(0.4f);
        l->setAnchorPoint({0.f, 0.5f});
        l->setPosition({34.f, y});
        m_body->addChild(l);
        return t;
    }

    bool init() {
        if (!CCNode::init()) return false;
        auto win = CCDirector::get()->getWinSize();
        this->setPosition({10.f, win.height - 36.f});

        m_menu = CCMenu::create();
        m_menu->setPosition({0, 0});
        this->addChild(m_menu);
        auto btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("AP", 30, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.6f),
            this, menu_selector(APPanel::onOpen));
        btn->setAnchorPoint({0.f, 0.f});
        btn->setPosition({0, 0});
        m_menu->addChild(btn);

        m_body = CCNode::create();
        m_body->setPosition({0, -180.f});
        this->addChild(m_body);
        auto bg = CCScale9Sprite::create("GJ_square01.png");
        bg->setContentSize({190.f, 170.f});
        bg->setAnchorPoint({0.f, 0.f});
        m_body->addChild(bg, -1);
        m_bodyMenu = CCMenu::create();
        m_bodyMenu->setPosition({0, 0});
        m_body->addChild(m_bodyMenu);

        addRow("Bot ON",             ap::S.enabled, menu_selector(APPanel::onEnabled), 148.f);
        addRow("Lineas simulacion",  ap::S.lines,   menu_selector(APPanel::onLines),   118.f);
        addRow("Clic en orbes",      ap::S.orbs,    menu_selector(APPanel::onOrbs),    88.f);

        m_lookLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_lookLabel->setScale(0.4f);
        m_lookLabel->setAnchorPoint({0.f, 0.5f});
        m_lookLabel->setPosition({16.f, 56.f});
        m_body->addChild(m_lookLabel);
        m_earlyLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_earlyLabel->setScale(0.4f);
        m_earlyLabel->setAnchorPoint({0.f, 0.5f});
        m_earlyLabel->setPosition({16.f, 26.f});
        m_body->addChild(m_earlyLabel);
        auto mk = [&](char const* t, SEL_MenuHandler cb, float x, float y) {
            auto b = CCMenuItemSpriteExtra::create(
                ButtonSprite::create(t, 20, true, "bigFont.fnt", "GJ_button_04.png", 20.f, 0.5f), this, cb);
            b->setPosition({x, y});
            m_bodyMenu->addChild(b);
        };
        mk("-", menu_selector(APPanel::onLookDown),  130.f, 56.f);
        mk("+", menu_selector(APPanel::onLookUp),    165.f, 56.f);
        mk("-", menu_selector(APPanel::onEarlyDown), 130.f, 26.f);
        mk("+", menu_selector(APPanel::onEarlyUp),   165.f, 26.f);
        refreshLook();

        m_body->setVisible(false);
        m_bodyMenu->setEnabled(false);
        return true;
    }

    void refreshLook() {
        m_lookLabel->setString(fmt::format("Lookahead: {}", ap::S.look).c_str());
        m_earlyLabel->setString(fmt::format("Anticipacion: {}", ap::S.early).c_str());
    }
    void onOpen(CCObject*) {
        m_open = !m_open;
        m_body->setVisible(m_open);
        m_bodyMenu->setEnabled(m_open);
    }
    void onEnabled(CCObject* o) { ap::S.enabled = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onLines(CCObject* o)   { ap::S.lines   = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onOrbs(CCObject* o)    { ap::S.orbs    = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onLookDown(CCObject*)  { ap::S.look = std::max(20, ap::S.look - 10); refreshLook(); }
    void onLookUp(CCObject*)    { ap::S.look = std::min(150, ap::S.look + 10); refreshLook(); }
    void onEarlyDown(CCObject*) { ap::S.early = std::max(0, ap::S.early - 1); refreshLook(); }
    void onEarlyUp(CCObject*)   { ap::S.early = std::min(12, ap::S.early + 1); refreshLook(); }
};

#include <Geode/modify/PlayLayer.hpp>
class $modify(APPlayLayer, PlayLayer) {
    struct Fields {
        CCDrawNode* draw = nullptr;
        bool held = false;
    };

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();

        ap::objs.clear();
        for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
            if (!obj) continue;
            ap::Obj o;
            o.orb = -1;
            switch (obj->m_objectType) {
                case GameObjectType::Hazard:        o.kind = ap::Hazard; break;
                case GameObjectType::Solid:         o.kind = ap::Solid;  break;
                case GameObjectType::YellowJumpRing: o.kind = ap::Orb; o.orb = 0; break;
                case GameObjectType::PinkJumpRing:   o.kind = ap::Orb; o.orb = 1; break;
                case GameObjectType::RedJumpRing:    o.kind = ap::Orb; o.orb = 2; break;
                case GameObjectType::GravityRing:    o.kind = ap::Orb; o.orb = 3; break;
                case GameObjectType::GreenRing:      o.kind = ap::Orb; o.orb = 4; break;
                default: continue;
            }
            o.r = obj->getObjectRect();
            ap::objs.push_back(o);
        }
        std::sort(ap::objs.begin(), ap::objs.end(),
                  [](auto& a, auto& b) { return a.r.getMinX() < b.r.getMinX(); });

        m_fields->draw = CCDrawNode::create();
        m_objectLayer->addChild(m_fields->draw, 1000);
        m_uiLayer->addChild(APPanel::create(), 1000);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->held = false;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto f = m_fields.self();
        if (f->draw) f->draw->clear();
        if (!ap::S.enabled || !m_player1 || m_player1->m_isDead) return;

        auto p = m_player1;
        ap::St st;
        st.x = p->getPositionX();
        st.y = p->getPositionY();
        st.yv = (float)p->m_yVelocity;
        st.vx = 5.77f * p->m_playerSpeed;
        st.s = p->m_isUpsideDown ? -1 : 1;
        st.ground = p->m_isOnGround;
        st.prev = f->held;
        st.mode = p->m_isShip ? ap::Ship : p->m_isBall ? ap::Ball : p->m_isBird ? ap::Ufo :
                  p->m_isDart ? ap::Wave : p->m_isRobot ? ap::Robot :
                  p->m_isSpider ? ap::Spider : p->m_isSwing ? ap::Swing : ap::Cube;

        int H = ap::S.look;
        static int const ks[] = {1, 2, 3, 4, 6, 8, 10, 14, 20, 30, 1000};
        bool best0 = f->held; int bestK = 1000; int bestScore = -1;
        for (int pass = 0; pass < 2; pass++) {
            bool s0 = pass == 0 ? f->held : !f->held;
            for (int k : ks) {
                int sc = ap::evaluate(st, s0, k, H, nullptr);
                if (sc > bestScore) { bestScore = sc; best0 = s0; bestK = k; }
                if (sc >= H) break;
            }
            if (bestScore >= H) break;
        }

        // aplicar input del primer frame del mejor plan
        bool in = best0;
        if (in && !f->held) p->pushButton(PlayerButton::Jump);
        if (!in && f->held) p->releaseButton(PlayerButton::Jump);
        f->held = in;

        // lineas de simulacion: "no clic" y "clic ahora" (mejor patron)
        if (ap::S.lines && f->draw) {
            auto drawPath = [&](std::vector<CCPoint> const& v, bool ok, ccColor4F ok4, ccColor4F bad4) {
                for (size_t i = 1; i < v.size(); i++)
                    f->draw->drawSegment(v[i - 1], v[i], 1.2f, ok ? ok4 : bad4);
            };
            std::vector<CCPoint> a, b;
            int sa = ap::evaluate(st, false, 1000, H, &a);
            int sb = -1; int kb = 1;
            for (int k : ks) {
                int sc = ap::evaluate(st, true, k, H, nullptr);
                if (sc > sb) { sb = sc; kb = k; }
                if (sc >= H) break;
            }
            ap::evaluate(st, true, kb, H, &b);
            drawPath(a, sa >= H, {0.2f, 1.f, 0.2f, 1.f}, {1.f, 0.2f, 0.2f, 1.f});
            drawPath(b, sb >= H, {0.2f, 0.9f, 1.f, 1.f}, {1.f, 0.7f, 0.1f, 1.f});
        }
    }
};
