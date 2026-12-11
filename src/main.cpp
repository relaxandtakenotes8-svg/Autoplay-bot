#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace ap {

struct Settings {
    bool enabled = false;
    bool lines   = true;
    bool orbs    = true;
    bool usePlan = true;
    int  look    = 60;   // frames que simula el modo reactivo
    int  early   = 3;    // anticipacion del modo reactivo
    int  lat     = 1;    // latencia (frames) que compensa el plan del scan
    int  beam    = 200;  // estados que conserva el scan por frame
    float pad    = 1.5f; // margen extra (px) en las hitbox de peligro
} S;

enum Mode { Cube, Ship, Ball, Ufo, Wave, Robot, Spider, Swing };
enum Kind { Hazard = 0, Solid = 1, Orb = 2, Portal = 3 };

struct Obj {
    CCRect r;
    int kind;
    int orb; // 0 amarillo, 1 rosa, 2 rojo, 3 azul, 4 verde
    int pid; // id del portal
};

std::vector<Obj> objs; // ordenados por x minimo
float maxW = 60.f;     // ancho maximo de un bloque solido

struct St {
    float x = 0, y = 0, yv = 0;
    float spd = 0.9f;   // multiplicador m_playerSpeed
    float size = 1.f;   // 1 normal, 0.6 mini
    int   s = 1;        // +1 gravedad normal, -1 invertida
    bool  ground = false;
    bool  prev = false; // boton en el frame anterior
    int   mode = Cube;
    int   usedOrb = -1;
    int   usedPortal = -1;
};

static bool hit(CCRect const& a, CCRect const& b) {
    return a.getMinX() < b.getMaxX() && a.getMaxX() > b.getMinX() &&
           a.getMinY() < b.getMaxY() && a.getMaxY() > b.getMinY();
}

static CCRect box(float x, float y, float h) {
    return CCRect(x - h, y - h, h * 2, h * 2);
}

static size_t firstNear(float x) {
    float lim = x - maxW - 40.f;
    size_t lo = 0, hi = objs.size();
    while (lo < hi) {
        size_t m = (lo + hi) / 2;
        if (objs[m].r.getMinX() < lim) lo = m + 1; else hi = m;
    }
    return lo;
}

static void applyPortal(St& st, int id) {
    switch (id) {
        case 12:   st.mode = Cube;   break;
        case 13:   st.mode = Ship;   break;
        case 47:   st.mode = Ball;   break;
        case 111:  st.mode = Ufo;    break;
        case 660:  st.mode = Wave;   break;
        case 745:  st.mode = Robot;  break;
        case 1331: st.mode = Spider; break;
        case 1933: st.mode = Swing;  break;
        case 10:   if (st.s < 0) { st.s = 1;  st.yv *= 0.5f; } break;
        case 11:   if (st.s > 0) { st.s = -1; st.yv *= 0.5f; } break;
        case 99:   st.size = 1.f;  break;
        case 101:  st.size = 0.6f; break;
        case 200:  st.spd = 0.7f;  break;
        case 201:  st.spd = 0.9f;  break;
        case 202:  st.spd = 1.1f;  break;
        case 203:  st.spd = 1.3f;  break;
        case 1334: st.spd = 1.6f;  break;
    }
}

// avanza un frame (60 Hz). Devuelve false si muere.
static bool step(St& st, bool in) {
    bool rising = in && !st.prev;
    st.prev = in;
    float s = (float)st.s;
    float prevY = st.y;
    float vx = 5.77f * st.spd;
    float hf = 15.f * st.size;
    float gy = 90.f + hf;
    float cy = 390.f - hf;

    // orbes
    if (S.orbs && rising) {
        CCRect pr = box(st.x, st.y, 18.f);
        for (size_t i = firstNear(st.x); i < objs.size(); i++) {
            auto& o = objs[i];
            if (o.r.getMinX() > st.x + 40.f) break;
            if (o.kind != Orb || st.usedOrb == (int)i) continue;
            if (!hit(pr, o.r)) continue;
            st.usedOrb = (int)i;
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
            st.yv = (in ? 1.f : -1.f) * s * vx;
            st.y += st.yv;
        } break;
        case Spider: {
            if (st.ground && rising) {
                st.s = -st.s; s = (float)st.s;
                st.y = s > 0 ? gy : cy;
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
    st.x += vx;
    st.ground = false;

    bool cubeLike = st.mode == Cube || st.mode == Robot;
    float hi = (cubeLike && st.s > 0) ? 1e6f : cy;
    if (st.y <= gy) {
        st.y = gy;
        if (st.s > 0) { st.ground = true; if (st.mode != Wave) st.yv = 0; }
        else st.yv = std::max(st.yv, 0.f);
    }
    if (st.y >= hi) {
        st.y = hi;
        if (st.s < 0) { st.ground = true; if (st.mode != Wave) st.yv = 0; }
        else st.yv = std::min(st.yv, 0.f);
    }

    float hh = (st.mode == Wave ? 5.f : 9.f) * st.size + S.pad;
    float sh = 14.f * st.size;
    CCRect hz = box(st.x, st.y, hh);
    CCRect sd = box(st.x, st.y, sh);
    for (size_t i = firstNear(st.x); i < objs.size(); i++) {
        auto& o = objs[i];
        if (o.r.getMinX() > st.x + 40.f) break;
        if (o.kind == Hazard) {
            if (hit(hz, o.r)) return false;
        } else if (o.kind == Portal) {
            if (st.usedPortal != (int)i && hit(sd, o.r)) {
                applyPortal(st, o.pid);
                st.usedPortal = (int)i;
            }
        } else if (o.kind == Solid) {
            if (!hit(sd, o.r)) continue;
            float top = o.r.getMaxY(), bot = o.r.getMinY();
            if (st.s > 0 && prevY - hf >= top - 8.f) {
                st.y = top + hf; st.ground = true; if (st.mode != Wave) st.yv = 0;
            } else if (st.s < 0 && prevY + hf <= bot + 8.f) {
                st.y = bot - hf; st.ground = true; if (st.mode != Wave) st.yv = 0;
            } else if (!cubeLike && prevY + hf <= bot + 8.f) {
                st.y = bot - hf; st.yv = std::min(st.yv, 0.f);
            } else if (!cubeLike && prevY - hf >= top - 8.f) {
                st.y = top + hf; st.yv = std::max(st.yv, 0.f);
            } else {
                return false;
            }
            sd = box(st.x, st.y, sh);
            hz = box(st.x, st.y, hh);
        }
    }
    return true;
}

// modo reactivo: las primeras k pulsaciones valen s0, despues !s0
static int evaluate(St st, bool s0, int k, int horizon, std::vector<CCPoint>* path) {
    bool held0 = st.prev;
    for (int t = 0; t < horizon; t++) {
        int u = t - S.early;
        bool in = u < 0 ? held0 : (u < k ? s0 : !s0);
        if (!step(st, in)) { if (path) path->push_back({st.x, st.y}); return t; }
        if (path && t % 2 == 0) path->push_back({st.x, st.y});
    }
    return horizon;
}

// ---------------- SCAN DEL NIVEL (beam search) ----------------

struct HNode { int p; float y; uint8_t in; };

struct Scan {
    bool running = false;
    float startX = 0, endX = 0;
    size_t frame = 0;
    std::vector<St> cur;
    std::vector<std::vector<HNode>> hist;
    std::vector<float> fx;
} sc;

struct Plan {
    std::vector<float> x, y;
    std::vector<uint8_t> in;
    bool ready = false;
    float failX = -1.f;
} plan;

std::string status = "Sin plan";
bool scanRequest = false;
bool clearRequest = false;

static uint64_t keyOf(St const& n) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](int64_t v) { h ^= (uint64_t)v; h *= 1099511628211ull; };
    mix((int64_t)std::lround(n.x * 2.f));
    mix((int64_t)std::lround(n.y * 2.f));
    mix((int64_t)std::lround(n.yv * 4.f));
    mix(n.s); mix(n.ground); mix(n.prev); mix(n.mode);
    mix((int64_t)std::lround(n.size * 10.f));
    mix((int64_t)std::lround(n.spd * 10.f));
    mix(n.usedOrb); mix(n.usedPortal);
    return h;
}

static void finishScan(bool success) {
    size_t n = sc.hist.size();
    plan.in.assign(n, 0);
    plan.x.assign(n, 0.f);
    plan.y.assign(n, 0.f);
    int idx = 0;
    for (size_t f = n; f-- > 0;) {
        auto& h = sc.hist[f][idx];
        plan.in[f] = h.in;
        plan.y[f]  = h.y;
        plan.x[f]  = sc.fx[f];
        idx = h.p;
    }
    plan.ready = n > 0;
    plan.failX = success ? -1.f : (n ? sc.fx.back() : sc.startX);
    if (success) status = fmt::format("Plan listo ({} frames)", n);
    else status = fmt::format("Sin camino completo, falla en x={}", (int)plan.failX);
    sc.running = false;
    sc.hist.clear(); sc.hist.shrink_to_fit();
    sc.fx.clear();
    sc.cur.clear();
}

static void startScan(St s0) {
    plan = Plan();
    sc = Scan();
    float ex = 0.f;
    for (auto& o : objs)
        if (o.kind == Hazard || o.kind == Solid) ex = std::max(ex, o.r.getMaxX());
    if (ex <= s0.x + 100.f) { status = "No hay nivel que escanear"; return; }
    sc.endX = ex + 60.f;
    sc.startX = s0.x;
    sc.cur = {s0};
    sc.running = true;
    status = "Escaneando 0%";
}

static void stepFrame() {
    constexpr size_t MAXF = 60 * 60 * 6;
    float x0 = sc.cur[0].x;
    std::vector<St> next;
    std::vector<HNode> hn;
    std::unordered_set<uint64_t> seen;
    seen.reserve(sc.cur.size() * 4);
    for (size_t i = 0; i < sc.cur.size(); i++) {
        for (int in = 0; in < 2; in++) {
            St n = sc.cur[i];
            if (!step(n, in != 0)) continue;
            if (!seen.insert(keyOf(n)).second) continue;
            next.push_back(n);
            hn.push_back({(int)i, n.y, (uint8_t)in});
        }
    }
    if (next.empty()) { finishScan(false); return; }

    size_t W = (size_t)std::max(20, S.beam);
    if (next.size() > W) {
        std::vector<size_t> ord(next.size());
        for (size_t i = 0; i < ord.size(); i++) ord[i] = i;
        std::sort(ord.begin(), ord.end(), [&](size_t a, size_t b) {
            auto& A = next[a]; auto& B = next[b];
            if (A.s != B.s) return A.s < B.s;
            if (A.ground != B.ground) return A.ground < B.ground;
            if (A.y != B.y) return A.y < B.y;
            return A.yv < B.yv;
        });
        std::vector<St> n2; std::vector<HNode> h2;
        n2.reserve(W); h2.reserve(W);
        for (size_t k = 0; k < W; k++) {
            size_t i = ord[k * ord.size() / W];
            n2.push_back(next[i]); h2.push_back(hn[i]);
        }
        next = std::move(n2); hn = std::move(h2);
    }
    sc.fx.push_back(x0);
    sc.hist.push_back(std::move(hn));
    sc.cur = std::move(next);
    sc.frame++;
    if (sc.cur[0].x >= sc.endX) finishScan(true);
    else if (sc.frame >= MAXF) finishScan(false);
}

static void tickScan() {
    if (!sc.running) return;
    auto t0 = std::chrono::steady_clock::now();
    while (sc.running) {
        for (int i = 0; i < 4 && sc.running; i++) stepFrame();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        if (ms > 7) break;
    }
    if (sc.running && !sc.cur.empty()) {
        float pct = (sc.cur[0].x - sc.startX) / std::max(1.f, sc.endX - sc.startX) * 100.f;
        status = fmt::format("Escaneando {}%", (int)std::clamp(pct, 0.f, 100.f));
    }
}

// entrada del plan para el estado real. false = usar el modo reactivo
static bool planInput(St const& st, bool& in) {
    if (!plan.ready || plan.x.empty()) return false;
    float vx = 5.77f * st.spd;
    size_t now = std::lower_bound(plan.x.begin(), plan.x.end(), st.x) - plan.x.begin();
    size_t act = std::lower_bound(plan.x.begin(), plan.x.end(), st.x + S.lat * vx) - plan.x.begin();
    if (act >= plan.in.size() || now >= plan.in.size()) return false;
    if (now > 0 && std::fabs(plan.y[now - 1] - st.y) > 30.f) return false; // desincronizado
    in = plan.in[act] != 0;
    return true;
}

} // namespace ap

class APPanel : public CCNode {
public:
    CCMenu* m_menu = nullptr;
    CCNode* m_body = nullptr;
    CCMenu* m_bodyMenu = nullptr;
    CCLabelBMFont* m_look = nullptr;
    CCLabelBMFont* m_early = nullptr;
    CCLabelBMFont* m_lat = nullptr;
    CCLabelBMFont* m_status = nullptr;
    bool m_open = false;

    static APPanel* create() {
        auto r = new APPanel();
        if (r->init()) { r->autorelease(); return r; }
        delete r; return nullptr;
    }

    CCLabelBMFont* addLabel(char const* text, float y) {
        auto l = CCLabelBMFont::create(text, "bigFont.fnt");
        l->setScale(0.4f);
        l->setAnchorPoint({0.f, 0.5f});
        l->setPosition({34.f, y});
        m_body->addChild(l);
        return l;
    }

    void addRow(char const* text, bool on, SEL_MenuHandler cb, float y) {
        auto t = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.5f);
        t->toggle(on);
        t->setPosition({16.f, y});
        m_bodyMenu->addChild(t);
        addLabel(text, y);
    }

    void addBtn(char const* t, int w, SEL_MenuHandler cb, float x, float y, char const* tex = "GJ_button_04.png") {
        auto b = CCMenuItemSpriteExtra::create(
            ButtonSprite::create(t, w, true, "bigFont.fnt", tex, 20.f, 0.5f), this, cb);
        b->setPosition({x, y});
        m_bodyMenu->addChild(b);
    }

    CCLabelBMFont* addSpin(SEL_MenuHandler dec, SEL_MenuHandler inc, float y) {
        auto l = addLabel("", y);
        l->setPositionX(16.f);
        addBtn("-", 20, dec, 135.f, y);
        addBtn("+", 20, inc, 170.f, y);
        return l;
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

        float H = 280.f;
        m_body = CCNode::create();
        m_body->setPosition({46.f, 30.f - H});
        this->addChild(m_body);
        auto bg = CCScale9Sprite::create("GJ_square01.png");
        bg->setContentSize({200.f, H});
        bg->setAnchorPoint({0.f, 0.f});
        m_body->addChild(bg, -1);
        m_bodyMenu = CCMenu::create();
        m_bodyMenu->setPosition({0, 0});
        m_body->addChild(m_bodyMenu);

        addRow("Bot ON",            ap::S.enabled, menu_selector(APPanel::onEnabled), 255.f);
        addRow("Lineas simulacion", ap::S.lines,   menu_selector(APPanel::onLines),   225.f);
        addRow("Clic en orbes",     ap::S.orbs,    menu_selector(APPanel::onOrbs),    195.f);
        addRow("Usar plan (scan)",  ap::S.usePlan, menu_selector(APPanel::onPlan),    165.f);
        m_look  = addSpin(menu_selector(APPanel::onLookDown),  menu_selector(APPanel::onLookUp),  135.f);
        m_early = addSpin(menu_selector(APPanel::onEarlyDown), menu_selector(APPanel::onEarlyUp), 105.f);
        m_lat   = addSpin(menu_selector(APPanel::onLatDown),   menu_selector(APPanel::onLatUp),    75.f);
        addBtn("Escanear", 80, menu_selector(APPanel::onScan),  60.f, 45.f, "GJ_button_01.png");
        addBtn("Borrar",   60, menu_selector(APPanel::onClear), 148.f, 45.f, "GJ_button_06.png");
        m_status = addLabel("", 18.f);
        m_status->setPositionX(14.f);
        m_status->setScale(0.33f);

        refresh();
        m_body->setVisible(false);
        m_bodyMenu->setEnabled(false);
        this->schedule(schedule_selector(APPanel::tick), 0.25f);
        return true;
    }

    void refresh() {
        m_look->setString(fmt::format("Lookahead: {}", ap::S.look).c_str());
        m_early->setString(fmt::format("Anticipacion: {}", ap::S.early).c_str());
        m_lat->setString(fmt::format("Latencia plan: {}", ap::S.lat).c_str());
    }
    void tick(float) { m_status->setString(ap::status.c_str()); }

    void onOpen(CCObject*) {
        m_open = !m_open;
        m_body->setVisible(m_open);
        m_bodyMenu->setEnabled(m_open);
    }
    void onEnabled(CCObject* o) { ap::S.enabled = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onLines(CCObject* o)   { ap::S.lines   = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onOrbs(CCObject* o)    { ap::S.orbs    = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onPlan(CCObject* o)    { ap::S.usePlan = !static_cast<CCMenuItemToggler*>(o)->isToggled(); }
    void onLookDown(CCObject*)  { ap::S.look  = std::max(20, ap::S.look - 10); refresh(); }
    void onLookUp(CCObject*)    { ap::S.look  = std::min(150, ap::S.look + 10); refresh(); }
    void onEarlyDown(CCObject*) { ap::S.early = std::max(0, ap::S.early - 1);  refresh(); }
    void onEarlyUp(CCObject*)   { ap::S.early = std::min(12, ap::S.early + 1); refresh(); }
    void onLatDown(CCObject*)   { ap::S.lat   = std::max(0, ap::S.lat - 1);    refresh(); }
    void onLatUp(CCObject*)     { ap::S.lat   = std::min(8, ap::S.lat + 1);    refresh(); }
    void onScan(CCObject*)      { ap::scanRequest = true; }
    void onClear(CCObject*)     { ap::clearRequest = true; }
};

static ap::St makeSt(PlayerObject* p, bool held) {
    ap::St st;
    st.x = p->getPositionX();
    st.y = p->getPositionY();
    st.yv = (float)p->m_yVelocity;
    st.spd = (float)p->m_playerSpeed;
    st.size = (float)p->m_vehicleSize;
    if (st.size < 0.3f || st.size > 1.5f) st.size = 1.f;
    st.s = p->m_isUpsideDown ? -1 : 1;
    st.ground = p->m_isOnGround;
    st.prev = held;
    st.mode = p->m_isShip ? ap::Ship : p->m_isBall ? ap::Ball : p->m_isBird ? ap::Ufo :
              p->m_isDart ? ap::Wave : p->m_isRobot ? ap::Robot :
              p->m_isSpider ? ap::Spider : p->m_isSwing ? ap::Swing : ap::Cube;
    return st;
}

class $modify(APPlayLayer, PlayLayer) {
    struct Fields {
        CCDrawNode* draw = nullptr;
        bool held = false;
    };

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();

        ap::objs.clear();
        ap::maxW = 60.f;
        for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
            if (!obj) continue;
            ap::Obj o;
            o.orb = -1; o.pid = 0;
            switch (obj->m_objectID) {
                case 12: case 13: case 47: case 111: case 660: case 745: case 1331: case 1933:
                case 10: case 11: case 99: case 101:
                case 200: case 201: case 202: case 203: case 1334:
                    o.kind = ap::Portal; o.pid = obj->m_objectID; break;
                default:
                    switch (obj->m_objectType) {
                        case GameObjectType::Hazard:         o.kind = ap::Hazard; break;
                        case GameObjectType::Solid:          o.kind = ap::Solid;  break;
                        case GameObjectType::YellowJumpRing: o.kind = ap::Orb; o.orb = 0; break;
                        case GameObjectType::PinkJumpRing:   o.kind = ap::Orb; o.orb = 1; break;
                        case GameObjectType::RedJumpRing:    o.kind = ap::Orb; o.orb = 2; break;
                        case GameObjectType::GravityRing:    o.kind = ap::Orb; o.orb = 3; break;
                        case GameObjectType::GreenRing:      o.kind = ap::Orb; o.orb = 4; break;
                        default: continue;
                    }
            }
            o.r = obj->getObjectRect();
            if (o.kind == ap::Solid) ap::maxW = std::min(600.f, std::max(ap::maxW, o.r.size.width));
            ap::objs.push_back(o);
        }
        std::sort(ap::objs.begin(), ap::objs.end(),
                  [](auto& a, auto& b) { return a.r.getMinX() < b.r.getMinX(); });

        ap::plan = ap::Plan();
        ap::sc = ap::Scan();
        ap::status = "Sin plan";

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

        if (ap::clearRequest) {
            ap::clearRequest = false;
            ap::sc = ap::Scan();
            ap::plan = ap::Plan();
            ap::status = "Sin plan";
        }
        if (ap::scanRequest && m_player1) {
            ap::scanRequest = false;
            ap::startScan(makeSt(m_player1, f->held));
        }
        ap::tickScan();

        if (f->draw) f->draw->clear();
        if (!ap::S.enabled || !m_player1 || m_player1->m_isDead) return;

        auto p = m_player1;
        ap::St st = makeSt(p, f->held);
        int H = ap::S.look;
        static int const ks[] = {1, 2, 3, 4, 6, 8, 10, 14, 20, 30, 1000};

        bool in = f->held;
        bool usedPlan = false;
        if (ap::S.usePlan) usedPlan = ap::planInput(st, in);

        if (!usedPlan) {
            bool best0 = f->held; int bestScore = -1;
            for (int pass = 0; pass < 2; pass++) {
                bool s0 = pass == 0 ? f->held : !f->held;
                for (int k : ks) {
                    int sc = ap::evaluate(st, s0, k, H, nullptr);
                    if (sc > bestScore) { bestScore = sc; best0 = s0; }
                    if (sc >= H) break;
                }
                if (bestScore >= H) break;
            }
            in = best0;
        }

        if (in && !f->held) p->pushButton(PlayerButton::Jump);
        if (!in && f->held) p->releaseButton(PlayerButton::Jump);
        f->held = in;

        if (ap::S.lines && f->draw) {
            auto drawPath = [&](std::vector<CCPoint> const& v, ccColor4F c) {
                for (size_t i = 1; i < v.size(); i++)
                    f->draw->drawSegment(v[i - 1], v[i], 1.2f, c);
            };
            if (usedPlan) {
                size_t i0 = std::lower_bound(ap::plan.x.begin(), ap::plan.x.end(), st.x) - ap::plan.x.begin();
                std::vector<CCPoint> v;
                for (size_t i = i0; i < ap::plan.x.size() && i < i0 + 90; i += 2)
                    v.push_back({ap::plan.x[i], ap::plan.y[i]});
                drawPath(v, {1.f, 0.3f, 1.f, 1.f});
            } else {
                std::vector<CCPoint> a, b;
                int sa = ap::evaluate(st, false, 1000, H, &a);
                int sb = -1; int kb = 1;
                for (int k : ks) {
                    int sc = ap::evaluate(st, true, k, H, nullptr);
                    if (sc > sb) { sb = sc; kb = k; }
                    if (sc >= H) break;
                }
                ap::evaluate(st, true, kb, H, &b);
                drawPath(a, sa >= H ? ccColor4F{0.2f, 1.f, 0.2f, 1.f} : ccColor4F{1.f, 0.2f, 0.2f, 1.f});
                drawPath(b, sb >= H ? ccColor4F{0.2f, 0.9f, 1.f, 1.f} : ccColor4F{1.f, 0.7f, 0.1f, 1.f});
            }
        }
    }
};
