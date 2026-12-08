// Cookie Trainer's own themes (included by ui.cpp, inside its drawing namespace).
//
// Each one draws the whole menu its own way: Cookie Box, Receipt, Tabloid, Trainer Facts, Highway, Case File, Flip Phone.
// Same items, navigation, fade and highlight animation as the classic drawMenu; only the drawing differs.
// Sizes are in pixels at 1080p (UX / UY), so the look keeps its proportions at any resolution. Lettering in another
// font comes from data/glyphs (tools/make_style_assets.py), the pictures from data/styles, the icons in each theme's
// own art from data/icons/<theme> (tools/make_icons.py).

// ---- units: pixels at 1080p -> screen fractions ----
float UX(float px) { return px / 1080.f * g_winH / g_winW; }
float UY(float px) { return px / 1080.f; }

// ---- glyph fonts: one PNG per character (data/glyphs/<font>/<set>_<code>.png + metrics.txt) ----
namespace gf {
struct Font {
    const char* dir;
    const char* sets;  // the colour sets, one letter each
    int state = 0;     // 0 not loaded, 1 ready, -1 missing
    float cap = 1.f, pad = 0.f, height = 1.f, baseline = 0.f;
    float adv[128] = {}, img[128] = {};
    int tex[4][128];
    std::map<int, float> kern;
};
Font poppins{"glyphs\\poppins", "cy"}, overpass{"glyphs\\overpass", "w"}, typewriter{"glyphs\\typewriter", "ir"},
    lcd{"glyphs\\lcd", "dl"};

bool load(Font& f) {
    if (f.state) return f.state > 0;
    f.state = -1;
    for (auto& set : f.tex) for (int& t : set) t = -1;
    std::string text;
    for (const std::string& l : util::readLines(util::dataDir() + util::toWide(f.dir) + L"\\metrics.txt")) text += l + "\n";
    std::istringstream in(text);
    std::string kind;
    int glyphs = 0;
    const int nsets = int(strlen(f.sets));
    while (in >> kind) {
        if (kind == "font") {
            in >> f.cap >> f.pad >> f.height >> f.baseline;
        } else if (kind == "c") {
            int code; float adv, w;
            in >> code >> adv >> w;
            if (code < 32 || code > 126) continue;
            f.adv[code] = adv;
            f.img[code] = w;
            if (code == 32) continue;
            bool all = true;
            for (int s = 0; s < nsets; ++s) {
                f.tex[s][code] = loadTexture(util::fmt("%s\\%c_%03d.png", f.dir, f.sets[s], code));
                all = all && f.tex[s][code] >= 0;
            }
            glyphs += all ? 1 : 0;
        } else if (kind == "k") {
            int a, b; float k;
            in >> a >> b >> k;
            f.kern[a << 8 | b] = k;
        } else {
            std::getline(in, kind);
        }
    }
    if (glyphs >= 60) f.state = 1;
    else util::log("CookieTrainer\\%s missing: that lettering falls back to the overlay font", f.dir);
    return f.state > 0;
}
// Only plain ASCII has glyphs: anything else is drawn in the overlay's font.
bool usable(Font& f, const std::string& s) {
    if (!load(f)) return false;
    for (unsigned char c : s) if (c < 32 || c > 126) return false;
    return true;
}
float kernOf(Font& f, unsigned char a, unsigned char b) {
    auto it = f.kern.find(int(a) << 8 | int(b));
    return it == f.kern.end() ? 0.f : it->second;
}
// Width of s with capitals capH (screen-height units) tall.
float width(Font& f, const std::string& s, float capH) {
    if (!usable(f, s)) return estW(s, capH / 0.70f);
    const float sx = capH / f.cap * (g_winH / g_winW);
    float px = 0.f;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        px += f.adv[c] + (i + 1 < s.size() ? kernOf(f, c, (unsigned char)s[i + 1]) : 0.f);
    }
    return px * sx;
}
std::string fitTo(Font& f, const std::string& s, float capH, float maxW) {
    if (width(f, s, capH) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && width(f, t + "...", capH) > maxW) t.pop_back();
    return t + "...";
}
// Draws s with its capitals centred on cy; align 0 left, 1 centre, 2 right. col: the fallback colour, and its alpha
// is the opacity.
void draw(Font& f, int set, const std::string& s, float x, float cy, float capH, uint32_t col, int align) {
    if (s.empty()) return;
    if (!usable(f, s)) { text(s, x, cy, capH / 0.70f, col, align); return; }
    const float w = width(f, s, capH);
    float pen = align == 1 ? x - w * 0.5f : align == 2 ? x - w : x;
    const float sy = capH / f.cap, sx = sy * (g_winH / g_winW);
    const float top = SnapY(cy - (f.baseline - f.cap * 0.5f) * sy);
    const float opacity = float(col & 0xFF) / 255.f * g_alpha;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        const int t = f.tex[set][c];
        if (t >= 0) drawImage(t, SnapX(pen - f.pad * sx), top, f.img[c] * sx, f.height * sy, opacity);
        pen += (f.adv[c] + (i + 1 < s.size() ? kernOf(f, c, (unsigned char)s[i + 1]) : 0.f)) * sx;
    }
}
}  // namespace gf

// ---- shared pieces ----
// Faux bold for the overlay's one weight: the text again one pixel to the right.
void bold(const std::string& s, float x, float cy, float size, uint32_t c, int align) {
    text(s, x, cy, size, c, align);
    text(s, x + PX(1), cy, size, c, align);
}
// Word wrap by any measure (the overlay's font or a glyph font).
std::vector<std::string> wrapBy(const std::string& s, float maxW, size_t maxLines, const std::function<float(const std::string&)>& width) {
    std::vector<std::string> lines;
    std::string cur;
    bool overflow = false;
    for (const std::string& w : util::split(s, ' ')) {
        if (w.empty()) continue;
        const std::string trial = cur.empty() ? w : cur + " " + w;
        if (cur.empty() || width(trial) <= maxW) { cur = trial; continue; }
        lines.push_back(cur);
        cur = w;
        if (lines.size() == maxLines) { overflow = true; break; }
    }
    if (!overflow && !cur.empty()) lines.push_back(cur);
    if (overflow && !lines.empty()) {
        std::string& l = lines.back();
        while (!l.empty() && width(l + " ...") > maxW) l.pop_back();
        l += " ...";
    }
    return lines;
}
// The selected row's description (and the EXP note, and what the worker is busy with).
std::string descOf(const Item* cur) {
    std::string d = cur ? cur->desc : std::string("Nothing here yet.");
    if (cur && cur->badge == Badge::Exp)
        d += settings.experimental ? "  [EXP: built on natives not yet checked in game]" : "  [EXP: locked, see Menu Settings]";
    if (jobs::busy()) d = std::string("Working: ") + jobs::current() + "...   " + d;
    return d;
}
// Wrapped lines, kept until the text or width changes (wrapping every frame would be waste). slot: one per caller.
const std::vector<std::string>& cachedWrap(int slot, const std::string& s, float maxW, size_t maxLines,
                                           const std::function<float(const std::string&)>& width) {
    struct Cache { std::string s; float w = -1.f; size_t n = 0; std::vector<std::string> lines; };
    static Cache c[4];
    Cache& k = c[slot & 3];
    if (k.s != s || k.w != maxW || k.n != maxLines) {
        k.lines = wrapBy(s, maxW, maxLines, width);
        k.s = s; k.w = maxW; k.n = maxLines;
    }
    return k.lines;
}
// Keys for the footer hints, keyboard or pad.
struct Keys { std::string move, select, star, back, close; };
Keys keys(bool ascii) {
    if (g_usingPad) return {"D-PAD", "A", "X", "B", "RB+LEFT"};
    return {ascii ? "UP/DN" : "\xE2\x86\x91\xE2\x86\x93", "ENTER", "SPACE", "BKSP", util::upper(keyName(hotkey(Hotkey::Menu)))};
}
// Key hints joined by sep, dropping the last ones until they fit.
std::string hintLine(std::vector<std::string> parts, const char* sep, float maxW, const std::function<float(const std::string&)>& width) {
    for (;;) {
        std::string h;
        for (size_t i = 0; i < parts.size(); ++i) h += (i ? sep : "") + parts[i];
        if (parts.size() <= 1 || width(h) <= maxW) return h;
        parts.pop_back();
    }
}
std::string pageCrumb(const char* sep, bool upper) {
    std::string s;
    for (size_t i = 0; i < g_nav.size(); ++i) {
        const std::string part = i == 0 ? std::string("Home") : get(g_nav[i].menu).title;
        s += (i ? sep : "") + (upper ? util::upper(part) : part);
    }
    return s;
}
// A picture from data/styles: its texture and width / height (cached).
struct Pic { int tex = -2; float aspect = 1.f; };
Pic& pic(const char* name) {
    static std::map<std::string, Pic> s_pics;
    Pic& p = s_pics[name];
    if (p.tex == -2) {
        const std::string rel = std::string("styles\\") + name + ".png";
        p.tex = loadTexture(rel);
        p.aspect = pngAspect(util::dataDir() + util::toWide(rel));
        if (p.aspect <= 0.f) p.aspect = 1.f;
    }
    return p;
}
// Draws a picture h tall (screen-height units); returns its width.
float drawPic(const char* name, float x, float y, float h, float opacity = 1.f) {
    Pic& p = pic(name);
    const float w = h * p.aspect * (g_winH / g_winW);
    if (p.tex >= 0) drawImage(p.tex, SnapX(x), SnapY(y), w, h, opacity * g_alpha);
    return w;
}
// Outline of a box, t thick.
void frameRect(float x, float y, float w, float h, float tx, float ty, uint32_t c) {
    rect(x, y, w, ty, c);
    rect(x, y + h - ty, w, ty, c);
    rect(x, y + ty, tx, h - 2.f * ty, c);
    rect(x + w - tx, y + ty, tx, h - 2.f * ty, c);
}
// A section icon (or the Favorites star) in this theme's art: icons\<dir>\<name>_<variant>.png, else the classic one.
bool styleIcon(const char* dir, const std::string& name, char variant, float x, float cy, float px, uint32_t fallbackCol) {
    static std::map<std::string, int> s_tex;
    const std::string rel = util::fmt("icons\\%s\\%s_%c.png", dir, name.c_str(), variant);
    auto it = s_tex.find(rel);
    const int t = it != s_tex.end() ? it->second : (s_tex[rel] = loadTexture(rel));
    if (t < 0) { drawIcon(name, x, cy, px, fallbackCol); return false; }
    drawImage(t, SnapX(x), SnapY(cy - UY(px) * 0.5f), UX(px), UY(px), g_alpha * float(fallbackCol & 0xFF) / 255.f);
    return true;
}
// rowMarks for the themes: the star left of the value, the section icon left of the label, both in the theme's art.
float styleMarks(const char* dir, char variant, const Menu& m, const Item& it, float lx, float cy, float* end, float iconPx,
                 uint32_t textCol) {
    if (!it.noFav && favorites::has(favorites::keyOf(m, it))) {
        favorites::remember(m, it);
        styleIcon(dir, "star", variant, *end - UX(iconPx * 0.85f), cy, iconPx * 0.8f, textCol);
        *end -= UX(iconPx + 4.f);
    }
    if (!it.icon.empty()) {
        styleIcon(dir, it.icon, variant, lx, cy, iconPx, textCol);
        lx += UX(iconPx + 8.f);
    }
    return lx;
}
// The text entry box, in the theme's colours.
void entryBox(float x, float w, float top, uint32_t frame, uint32_t bg, uint32_t field, uint32_t ink, uint32_t dim) {
    if (!g_text.active) return;
    const float bw = w - UX(24), bh = UY(92), bx = x + UX(12), by = top;
    rect(bx - UX(3), by - UY(3), bw + UX(6), bh + UY(6), frame);
    rect(bx, by, bw, bh, bg);
    text(g_text.prompt, bx + UX(12), by + UY(18), UY(14), dim, 0);
    rect(bx + UX(12), by + UY(34), bw - UX(24), UY(30), field);
    const bool caret = std::fmod(util::now(), 1.0) < 0.55;
    text(fit(g_text.value, bw - UX(48), UY(17)) + (caret ? "|" : " "), bx + UX(20), by + UY(49), UY(17), ink, 0);
    text("Enter saves, Esc cancels", bx + bw - UX(12), by + UY(80), UY(12), dim, 2);
}

struct SCtx {
    Menu& m;
    Frame& f;
    int n = 0, vis = 0;
    bool scroll = false;
    float x = 0, w = 0, y = 0;
    const Item* cur = nullptr;
};
template <class F> void eachRow(SCtx& c, float y0, float rh, F fn) {
    for (int i = 0; i < c.vis; ++i) {
        const int idx = c.f.top + i;
        const float rowY = y0 + float(i) * rh;
        fn(c.m.items[size_t(idx)], idx == c.f.sel, rowY, rowY + rh * 0.5f);
    }
}
// The selected row's top, following the highlight animation.
float selY(float y0, float rh) { return y0 + g_hl * rh; }
void scrollBar(const SCtx& c, float x, float y0, float h, float wpx, uint32_t track, uint32_t thumb) {
    if (!c.scroll) return;
    const float th_ = std::max(UY(16), h * float(c.vis) / float(c.n));
    const float ty = y0 + (h - th_) * float(c.f.top) / float(std::max(1, c.n - c.vis));
    rect(x, y0, UX(wpx), h, track);
    rect(x, ty, UX(wpx), th_, thumb);
}

// A dashed line; a right-pointing triangle (built from one-pixel columns: the overlay has no triangles).
void dashH(float x0, float x1, float y, float dashPx, float gapPx, float thickPx, uint32_t c) {
    for (float xx = x0; xx < x1; xx += UX(dashPx + gapPx)) rect(xx, y, std::min(UX(dashPx), x1 - xx), UY(thickPx), c);
}
void triRight(float x, float cy, float hpx, uint32_t c) {
    const int cols = int(hpx * 0.6f);
    for (int k = 0; k < cols; ++k) {
        const float h = hpx * (1.f - float(k) / float(cols));
        rect(x + UX(float(k)), cy - UY(h * 0.5f), UX(1), UY(h), c);
    }
}
std::string pageTitle(const SCtx& c) { return g_nav.size() == 1 ? std::string("Main Menu") : c.m.title; }
std::string counter(const SCtx& c, const char* fmt) { return util::fmt(fmt, c.n > 0 ? c.f.sel + 1 : 0, c.n); }
std::string emptyText(const SCtx& c) { return c.m.filter.empty() ? "(empty)" : "(no matches)"; }
// The right-hand value of a row as plain text (what the text-only themes show).
std::string plainValue(const Item& it) {
    if (it.type == Type::Toggle) return *it.b ? "ON" : "OFF";
    if (it.type == Type::Int || it.type == Type::Float || it.type == Type::List) return valueText(it);
    return it.value ? it.value() : std::string();
}

// =============================================================================================
//  A: Cookie Box. A cream bakery box with a thick chocolate outline and a hard shadow, a caramel lid with sprinkles,
//  dashed dough lines between rows, the selected row a chocolate bar; the description on a tag hanging under it.
// =============================================================================================
namespace cookiebox {
constexpr uint32_t Choc = 0x341E12FF, Cream = 0xFFF3E0FF, Caramel = 0xF0963EFF, Dough = 0xE7C496FF, Tag = 0xFFE278FF,
                   TagInk = 0x8C5A1EFF, Muted = 0x9A7458FF, MutedSel = 0xD8B898FF;
constexpr uint32_t kSprinkle[4] = {0xFF5C8CFF, 0x50C8FFFF, 0xFFD640FF, 0x78DC8CFF};

float value(const Item& it, float R, float cy, bool sel) {
    const uint32_t tc = sel ? Cream : Choc, mc = sel ? MutedSel : Muted;
    float end = R;
    if (it.badge == Badge::NA) {
        bold("N/A", R, cy, UY(13), mc, 2);
        return R - estW("N/A", UY(13)) - UX(12);
    }
    switch (it.type) {
    case Type::Toggle: {
        const bool on = *it.b;
        const float bx = R - UX(46), by = cy - UY(12);
        rect(bx, by, UX(46), UY(24), sel ? Cream : Choc);
        rect(bx + UX(3), by + UY(3), UX(40), UY(18), on ? Caramel : Cream);
        rect(on ? R - UX(21) : bx + UX(3), by + UY(3), UX(18), UY(18), Choc);
        bold(on ? "ON" : "OFF", bx - UX(10), cy, UY(13), tc, 2);
        end = bx - UX(20) - estW("OFF", UY(13));
        break;
    }
    case Type::Int:
    case Type::Float: {
        bold(valueText(it), R, cy, UY(16), tc, 2);
        const float sx = R - UX(44) - UX(110);
        const int on = int(std::round(fraction(it) * 10.f));
        for (int k = 0; k < 10; ++k) rect(sx + UX(float(k) * 11.f), cy - UY(6), UX(7), UY(12), k < on ? Caramel : sel ? 0x6E5040FF : Dough);
        end = sx - UX(10);
        break;
    }
    case Type::List: {
        const std::string v = "\xE2\x80\xB9 " + fit(valueText(it), UX(150), UY(16)) + " \xE2\x80\xBA";
        bold(v, R, cy, UY(16), tc, 2);
        end = R - estW(v, UY(16)) - UX(12);
        break;
    }
    case Type::Link: {
        bold("\xE2\x86\x92", R, cy, UY(18), tc, 2);
        end = R - UX(26);
        const std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) { text(v, end, cy, UY(14), mc, 2); end -= estW(v, UY(14)) + UX(10); }
        break;
    }
    case Type::Action:
    case Type::Info: {
        std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) {
            v = fit(v, UX(170), UY(14));
            text(v, R, cy, UY(14), mc, 2);
            end = R - estW(v, UY(14)) - UX(10);
        }
        break;
    }
    }
    if (it.badge == Badge::Exp) {
        const float ew = UX(34);
        rect(end - ew, cy - UY(9), ew, UY(18), Caramel);
        bold("EXP", end - ew * 0.5f, cy, UY(11), Choc, 1);
        end -= ew + UX(8);
    }
    return end;
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y, B = UX(4), BY = UY(4);
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float hdr = UY(96), ttl = UY(58), foot = settings.showHints ? UY(40) : UY(4);
    const float ry = y + hdr + ttl, H = hdr + ttl + listH + foot;
    // the box: shadow, outline, cream
    rect(x + UX(8), y + UY(8), w, H, Choc);
    rect(x, y, w, H, Choc);
    rect(x + B, y + BY, w - 2.f * B, H - 2.f * BY, Cream);
    // the lid: caramel with sprinkles, the wordmark, the version
    rect(x + B, y + BY, w - 2.f * B, hdr - BY, Caramel);
    static const float kSp[][3] = {{.05f, .20f, 0}, {.10f, .78f, 1}, {.62f, .14f, 1}, {.70f, .70f, 0}, {.78f, .40f, 1}, {.86f, .80f, 0},
                                   {.92f, .30f, 1}, {.55f, .82f, 0}, {.04f, .55f, 1}, {.66f, .44f, 0}, {.95f, .62f, 0}, {.58f, .30f, 1},
                                   {.83f, .14f, 0}, {.74f, .90f, 1}, {.50f, .12f, 0}, {.90f, .88f, 1}};
    for (size_t i = 0; i < sizeof kSp / sizeof kSp[0]; ++i) {
        const bool horiz = kSp[i][2] > 0.5f;
        rect(x + w * kSp[i][0], y + hdr * kSp[i][1], UX(horiz ? 10.f : 4.f), UY(horiz ? 4.f : 10.f), kSprinkle[i & 3]);
    }
    drawPic("box_wordmark", x + UX(20), y + UY(16), UY(66));
    const std::string ver = "v" COOKIETRAINER_VERSION_STRING;
    const float vw = estW(ver, UY(12)) + UX(18);
    rect(x + w - vw - UX(18), y + UY(16), vw, UY(24), Choc);
    bold(ver, x + w - vw * 0.5f - UX(18), y + UY(28), UY(12), Cream, 1);
    rect(x, y + hdr - BY, w, BY, Choc);
    // the title strip
    const float tcy = y + hdr + ttl * 0.5f;
    const std::string cnt = counter(c, "%d/%d");
    const float cw = estW(cnt, UY(15)) + UX(22);
    rect(x + w - cw - UX(20), tcy - UY(14), cw, UY(28), Choc);
    rect(x + w - cw - UX(17), tcy - UY(11), cw - UX(6), UY(22), Cream);
    bold(cnt, x + w - cw * 0.5f - UX(20), tcy, UY(15), Choc, 1);
    float cap = UY(17);
    const std::string title = util::upper(pageTitle(c));
    const float room = w - cw - UX(60);
    if (gf::width(gf::poppins, title, cap) > room) cap *= room / gf::width(gf::poppins, title, cap);
    gf::draw(gf::poppins, 0, title, x + UX(22), tcy, cap, Choc, 0);
    rect(x, ry - BY, w, BY, Choc);
    // rows
    const float right = x + w - UX(22) - (c.scroll ? UX(10) : 0.f);
    if (c.n == 0) text(emptyText(c), x + w * 0.5f, ry + rh * 0.5f, UY(16), Muted, 1);
    else {
        const float hy = selY(ry, rh);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float rowY, float) {
            if (rowY > ry + UY(1) && std::fabs(rowY - hy) > UY(1) && std::fabs(rowY - (hy + rh)) > UY(1))
                dashH(x + UX(18), x + w - UX(18), rowY - UY(1), 6, 5, 2, Dough);
        });
        rect(x + B, hy, w - 2.f * B, rh, Choc);
        triRight(x + UX(14), hy + rh * 0.5f, 14, Caramel);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float, float cy) {
            float end = value(it, right, cy, sel);
            const uint32_t col = it.badge == Badge::NA ? (sel ? MutedSel : Muted) : sel ? Cream : Choc;
            const float lx = styleMarks("box", sel ? 's' : 'n', c.m, it, x + UX(34), cy, &end, 20.f, col);
            const std::string l = fit(it.label, end - lx, UY(17));
            if (sel) bold(l, lx, cy, UY(17), col, 0); else text(l, lx, cy, UY(17), col, 0);
        });
        scrollBar(c, x + w - UX(14), ry + UY(4), listH - UY(8), 4.f, Dough, Choc);
    }
    // the footer
    if (settings.showHints) {
        const float fy = ry + listH;
        rect(x, fy, w, BY, Choc);
        rect(x + B, fy + BY, w - 2.f * B, foot - 2.f * BY, Dough);
        const Keys k = keys(false);
        const std::string h = hintLine({k.move + " MOVE", k.select + " PICK", k.star + " FAVE", k.back + " BACK", k.close + " CLOSE"}, "    ",
                                       w - UX(30), [](const std::string& t) { return estW(t, UY(13)); });
        bold(h, x + w * 0.5f, fy + foot * 0.5f, UY(13), Choc, 1);
    }
    // the tag: what the row does
    const std::string desc = descOf(c.cur);
    const auto& lines = cachedWrap(0, desc, w - UX(84), 3, [](const std::string& t) { return estW(t, UY(15)); });
    const float ty = y + H + UY(26), tH = UY(34) + float(std::max<size_t>(lines.size(), 1)) * UY(19) + UY(8);
    rect(x + UX(28), ty + UY(6), w - UX(40), tH, Choc);
    rect(x + UX(20), ty, w - UX(40), tH, Choc);
    rect(x + UX(23), ty + UY(3), w - UX(46), tH - UY(6), Tag);
    rect(x + UX(w > 0 ? 40.f : 0.f), ty - UY(26), UX(3), UY(26), Choc);  // the string it hangs from
    rect(x + w - UX(43), ty - UY(26), UX(3), UY(26), Choc);
    bold("WHAT IT DOES", x + UX(38), ty + UY(16), UY(11), TagInk, 0);
    for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x + UX(38), ty + UY(36) + UY(19) * float(i), UY(15), Choc, 0);
    entryBox(x, w, ry + UY(30), Choc, Cream, 0xFFFFFFFF, Choc, Muted);
}
}  // namespace cookiebox

// =============================================================================================
//  B: Receipt. A till receipt with torn edges: the store's name, dashed rules, rows in capitals with dotted leaders,
//  the selected row printed inverted, a NOTE, the keys, a barcode and a thank-you.
// =============================================================================================
namespace receipt {
constexpr uint32_t Ink = 0x28262EFF, Paper = 0xFAF8F0FF, Red = 0xD6303CFF, Grey = 0x787680FF, Dot = 0xA09EA5FF;

std::string valueStr(const Item& it) {
    if (it.badge == Badge::NA) return "N/A";
    switch (it.type) {
    case Type::Toggle: return *it.b ? "[X] ON" : "[ ] OFF";
    case Type::List: return "< " + util::upper(fit(valueText(it), UX(140), UY(15))) + " >";
    case Type::Int:
    case Type::Float: return util::upper(valueText(it));
    case Type::Link: { const std::string v = it.value ? it.value() : std::string(); return v.empty() ? ">" : v + (v == "1" ? " ITEM  >" : " ITEMS  >"); }
    case Type::Action: { const std::string v = it.value ? it.value() : std::string(); return v.empty() ? "RUN" : util::upper(fit(v, UX(150), UY(14))); }
    case Type::Info: return util::upper(fit(it.value ? it.value() : std::string(), UX(170), UY(14)));
    }
    return std::string();
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y;
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float ry = y + UY(160);
    const std::string desc = descOf(c.cur);
    const auto& lines = cachedWrap(0, "NOTE: " + desc, w - UX(48), 3, [](const std::string& t) { return estW(t, UY(14)); });
    const float noteY = ry + listH + UY(14), noteH = float(std::max<size_t>(lines.size(), 1)) * UY(18);
    const float tailY = noteY + noteH + UY(10);
    const float H = tailY - y + (settings.showHints ? UY(104) : UY(70));
    // shadow, paper, torn edges
    for (int k : {10, 6, 3}) rect(x + UX(float(k)), y + UY(float(k)), w, H, WithA(0x000000FF, uint32_t(0x22 + (10 - k) * 3)));
    rect(x, y, w, H, Paper);
    Pic& top = pic("receipt_edge_top");
    const float eh = UY(7), ew = eh * top.aspect * (g_winH / g_winW);
    const int tiles = std::max(1, int(std::round(w / ew)));
    for (int i = 0; i < tiles; ++i) {
        if (top.tex >= 0) drawImage(top.tex, SnapX(x + w * float(i) / float(tiles)), SnapY(y - eh), w / float(tiles), eh, g_alpha);
        Pic& bot = pic("receipt_edge_bottom");
        if (bot.tex >= 0) drawImage(bot.tex, SnapX(x + w * float(i) / float(tiles)), SnapY(y + H), w / float(tiles), eh, g_alpha);
    }
    // the store
    const float cx = x + w * 0.5f;
    Pic& wm = pic("receipt_wordmark");
    const float wmH = UY(24), wmW = wmH * wm.aspect * (g_winH / g_winW);
    drawPic("receipt_wordmark", cx - wmW * 0.5f, y + UY(20), wmH);
    text("STORE #006 \xC2\xB7 VICE CITY, LEONIDA", cx, y + UY(62), UY(13), Ink, 1);
    text("OPEN 24/7 \xC2\xB7 STORY MODE ONLY", cx, y + UY(80), UY(13), Ink, 1);
    dashH(x + UX(18), x + w - UX(18), y + UY(98), 4, 5, 1, Ink);
    bold(fit("DEPT: " + util::upper(pageTitle(c)), w * 0.62f, UY(14)), x + UX(22), y + UY(116), UY(14), Ink, 0);
    text(counter(c, "ITEM %d/%d"), x + w - UX(22), y + UY(116), UY(14), Ink, 2);
    text(fit(pageCrumb(" > ", true), w - UX(44), UY(12)), x + UX(22), y + UY(136), UY(12), Grey, 0);
    dashH(x + UX(18), x + w - UX(18), y + UY(152), 4, 5, 1, Ink);
    // rows
    const float right = x + w - UX(22) - (c.scroll ? UX(6) : 0.f);
    if (c.n == 0) text(util::upper(emptyText(c)), cx, ry + rh * 0.5f, UY(15), Grey, 1);
    else {
        const float hy = selY(ry, rh);
        rect(x + UX(12), hy + UY(2), w - UX(24), rh - UY(4), Ink);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float, float cy) {
            const uint32_t tc = sel ? Paper : it.badge == Badge::NA ? Grey : Ink;
            std::string v = valueStr(it);
            const uint32_t vc = sel ? Paper : (it.type == Type::Toggle && *it.b && it.badge != Badge::NA) ? Red : tc;
            float end = right;
            if (!v.empty()) {
                if (sel) bold(v, right, cy, UY(15), vc, 2); else text(v, right, cy, UY(15), vc, 2);
                end = right - estW(v, UY(15)) * 1.08f - UX(10);
            }
            if (it.badge == Badge::Exp) { text("*EXP", end, cy, UY(11), sel ? Paper : Grey, 2); end -= estW("*EXP", UY(11)) + UX(10); }
            const float lx = styleMarks("receipt", sel ? 's' : 'n', c.m, it, x + UX(22), cy, &end, 18.f, tc);
            const std::string l = fit(util::upper(it.label), end - lx - UX(8), UY(15));
            if (sel) bold(l, lx, cy, UY(15), tc, 0); else text(l, lx, cy, UY(15), tc, 0);
            for (float dx = lx + estW(l, UY(15)) * 1.12f + UX(8); dx < end - UX(4); dx += UX(7))  // dotted leaders
                rect(dx, cy + UY(4), UX(2), UY(2), sel ? WithA(Paper, 0x90) : Dot);
        });
        scrollBar(c, x + w - UX(16), ry + UY(2), listH - UY(4), 2.f, WithA(Ink, 0x20), Ink);
    }
    // the note, keys, barcode
    dashH(x + UX(18), x + w - UX(18), noteY - UY(8), 4, 5, 1, Ink);
    for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x + UX(22), noteY + UY(18) * (float(i) + 0.5f), UY(14), Ink, 0);
    if (!lines.empty()) bold("NOTE:", x + UX(22), noteY + UY(9), UY(14), Ink, 0);
    dashH(x + UX(18), x + w - UX(18), tailY, 4, 5, 1, Ink);
    float by = tailY + UY(10);
    if (settings.showHints) {
        const Keys k = keys(false);
        const std::string h = hintLine({k.move + " MOVE", k.select + " BUY", k.star + " SAVE", k.back + " BACK", k.close + " CLOSE"}, " \xC2\xB7 ",
                                       w - UX(30), [](const std::string& t) { return estW(t, UY(12)); });
        text(h, cx, tailY + UY(20), UY(12), Ink, 1);
        by = tailY + UY(36);
    }
    Pic& bc = pic("receipt_barcode");
    const float bh = UY(30), bw = bh * bc.aspect * (g_winH / g_winW) * 0.7f;
    if (bc.tex >= 0) drawImage(bc.tex, SnapX(cx - bw * 0.5f), SnapY(by), bw, bh, g_alpha);
    bold("THANK YOU FOR CHEATING RESPONSIBLY", cx, by + UY(44), UY(11), Ink, 1);
    entryBox(x, w, ry + UY(30), Ink, Paper, 0xFFFFFFFF, Ink, Grey);
}
}  // namespace receipt

// =============================================================================================
//  C: Tabloid. A gossip magazine: a pink masthead, a black headline bar with the page title in yellow, white rows,
//  the selected row a yellow bar that runs off the page with a pink tab; THE SCOOP in a cyan box.
// =============================================================================================
namespace tabloid {
constexpr uint32_t Black = 0x0E0C12FF, White = 0xFFFFFFFF, Pink = 0xFF2E88FF, Yellow = 0xFFE600FF, Cyan = 0x00DCFFFF,
                   Grey = 0xE1E1E6FF, GreyText = 0x6E6E78FF;

float value(const Item& it, float R, float cy, bool sel) {
    float end = R;
    if (it.badge == Badge::NA) {
        rect(R - UX(44), cy - UY(11), UX(44), UY(22), Grey);
        bold("N/A", R - UX(22), cy, UY(12), GreyText, 1);
        return R - UX(54);
    }
    switch (it.type) {
    case Type::Toggle: {
        const bool on = *it.b;
        rect(R - UX(54), cy - UY(12), UX(54), UY(24), on ? Pink : Grey);
        bold(on ? "YES" : "NO", R - UX(27), cy, UY(13), on ? White : GreyText, 1);
        end = R - UX(66);
        break;
    }
    case Type::Int:
    case Type::Float: {
        bold(valueText(it), R, cy, UY(17), Black, 2);
        const float tx = R - UX(150), tw = UX(100), t = fraction(it);
        rect(tx, cy - UY(3), tw, UY(6), Grey);
        rect(tx, cy - UY(3), tw * t, UY(6), Pink);
        rect(tx + tw * t - UX(4), cy - UY(9), UX(8), UY(18), Black);
        end = tx - UX(12);
        break;
    }
    case Type::List: {
        const std::string v = "\xE2\x80\xB9 " + fit(valueText(it), UX(150), UY(16)) + " \xE2\x80\xBA";
        bold(v, R, cy, UY(16), Black, 2);
        end = R - estW(v, UY(16)) - UX(12);
        break;
    }
    case Type::Link: {
        bold("\xC2\xBB", R, cy, UY(22), Black, 2);
        end = R - UX(22);
        const std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) { bold(v, end, cy, UY(13), Pink, 2); end -= estW(v, UY(13)) + UX(10); }
        break;
    }
    case Type::Action:
    case Type::Info: {
        std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) {
            v = fit(v, UX(170), UY(14));
            text(v, R, cy, UY(14), GreyText, 2);
            end = R - estW(v, UY(14)) - UX(10);
        }
        break;
    }
    }
    if (it.badge == Badge::Exp) {
        rect(end - UX(36), cy - UY(9), UX(36), UY(18), Black);
        bold("EXP", end - UX(18), cy, UY(11), Yellow, 1);
        end -= UX(44);
    }
    return end;
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y;
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float mast = UY(112), bar = UY(50), ry = y + mast + bar;
    // masthead
    rect(x, y, w, mast, Pink);
    drawPic("tabloid_masthead", x + UX(18), y + UY(12), UY(86));
    rect(x + w - UX(150), y + UY(14), UX(136), UY(42), Yellow);
    bold("ISSUE " COOKIETRAINER_VERSION_STRING, x + w - UX(82), y + UY(35), UY(13), Black, 1);
    bold("STORY MODE ONLY \xC2\xB7 FREE", x + w - UX(16), y + UY(94), UY(12), White, 2);
    // headline bar
    rect(x, y + mast, w, bar, Black);
    const std::string pg = counter(c, "PAGE %d OF %d");
    bold(pg, x + w - UX(18), y + mast + bar * 0.5f, UY(13), White, 2);
    float cap = UY(19);
    const std::string title = util::upper(pageTitle(c));
    const float room = w - estW(pg, UY(13)) - UX(56);
    if (gf::width(gf::poppins, title, cap) > room) cap *= room / gf::width(gf::poppins, title, cap);
    gf::draw(gf::poppins, 1, title, x + UX(18), y + mast + bar * 0.5f, cap, Yellow, 0);
    // rows
    rect(x, ry, w, listH, White);
    const float right = x + w - UX(18) - (c.scroll ? UX(8) : 0.f);
    if (c.n == 0) text(emptyText(c), x + w * 0.5f, ry + rh * 0.5f, UY(17), GreyText, 1);
    else {
        const float hy = selY(ry, rh);
        eachRow(c, ry, rh, [&](const Item&, bool, float rowY, float) {
            if (rowY > ry + UY(1)) rect(x + UX(16), rowY, w - UX(32), UY(1), Grey);
        });
        rect(x - UX(10), hy - UY(2), w + UX(20), rh + UY(4), Yellow);
        rect(x - UX(10), hy - UY(2), UX(8), rh + UY(4), Pink);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float, float cy) {
            float end = value(it, right, cy, sel);
            const uint32_t col = it.badge == Badge::NA ? GreyText : Black;
            const float lx = styleMarks("tabloid", 'n', c.m, it, x + UX(22), cy, &end, 20.f, col);
            const std::string l = fit(it.label, end - lx, sel ? UY(18) : UY(17));
            if (sel) bold(l, lx, cy, UY(18), col, 0); else text(l, lx, cy, UY(17), col, 0);
        });
        scrollBar(c, x + w - UX(8), ry + UY(4), listH - UY(8), 3.f, Grey, Pink);
    }
    float fy = ry + listH;
    if (settings.showHints) {
        rect(x, fy, w, UY(34), Black);
        const Keys k = keys(false);
        const std::string h = hintLine({k.move + " MOVE", k.select + " SELECT", k.star + " FAVE", k.back + " BACK", k.close + " CLOSE"}, "   ",
                                       w - UX(30), [](const std::string& t) { return estW(t, UY(12)); });
        bold(h, x + w * 0.5f, fy + UY(17), UY(12), Cyan, 1);
        fy += UY(34);
    }
    // THE SCOOP
    const std::string desc = descOf(c.cur);
    const auto& lines = cachedWrap(0, desc, w - UX(76), 3, [](const std::string& t) { return estW(t, UY(14)); });
    const float dy = fy + UY(16), dh = UY(36) + float(std::max<size_t>(lines.size(), 1)) * UY(18) + UY(8);
    rect(x + UX(20), dy, w - UX(40), dh, Cyan);
    bold("THE SCOOP", x + UX(36), dy + UY(18), UY(14), Black, 0);
    for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x + UX(36), dy + UY(40) + UY(18) * float(i), UY(14), Black, 0);
    entryBox(x, w, ry + UY(30), Black, White, 0xFFF9C0FF, Black, GreyText);
}
}  // namespace tabloid

// =============================================================================================
//  D: Trainer Facts. A nutrition label: "Trainer Facts", serving size (rows on the page), Fun 100%, thick and thin
//  rules, % Daily Value down the right, a starred footnote with the description, and the ingredients (the keys).
// =============================================================================================
namespace facts {
constexpr uint32_t Black = 0x111111FF, White = 0xFFFFFFFF, Grey = 0x8A8A8AFF;

std::string valueStr(const Item& it) {
    if (it.badge == Badge::NA) return "0% (N/A)";
    switch (it.type) {
    case Type::Toggle: return *it.b ? "100%" : "0%";
    case Type::Int:
    case Type::Float: return valueText(it) + "    " + util::fmt("%d%%", int(std::round(fraction(it) * 100.f)));
    case Type::List: return "\xE2\x80\xB9 " + fit(valueText(it), UX(140), UY(14)) + " \xE2\x80\xBA";
    case Type::Link: { const std::string v = it.value ? it.value() : std::string(); return v.empty() ? "\xE2\x80\xBA" : v + (v == "1" ? " variety \xE2\x80\xBA" : " varieties \xE2\x80\xBA"); }
    default: return fit(it.value ? it.value() : std::string(), UX(170), UY(14));
    }
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y;
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float x0 = x + UX(12), x1 = x + w - UX(12);
    const float ry = y + UY(192);
    const std::string desc = descOf(c.cur);
    const auto& notes = cachedWrap(0, "* " + desc, x1 - x0, 3, [](const std::string& t) { return estW(t, UY(12)); });
    const Keys k = keys(false);
    const std::string ingr = "INGREDIENTS: " + k.move + " MOVE, " + k.select + " SELECT, " + k.star + " FAVORITE, " + k.back + " BACK, " + k.close +
                             " CLOSE. MAY CONTAIN TRACES OF CHEATS.";
    const auto& ing = cachedWrap(1, ingr, x1 - x0, 2, [](const std::string& t) { return estW(t, UY(10)); });
    const float ny = ry + listH + UY(8) + UY(6);
    const float iy = ny + float(std::max<size_t>(notes.size(), 1)) * UY(16) + UY(8);
    const float H = (settings.showHints ? iy + float(ing.size()) * UY(13) + UY(10) : iy) - y;
    rect(x, y, w, H, Black);
    rect(x + UX(2), y + UY(2), w - UX(4), H - UY(4), White);
    drawPic("facts_heading", x0, y + UY(10), UY(40));
    rect(x0, y + UY(58), x1 - x0, UY(1), Black);
    text(fit(pageCrumb(" \xC2\xB7 ", false), x1 - x0, UY(13)), x0, y + UY(72), UY(13), Black, 0);
    bold("Serving size", x0, y + UY(92), UY(15), Black, 0);
    bold(util::fmt("%d rows (%d of %d)", c.n, c.n > 0 ? c.f.sel + 1 : 0, c.n), x1, y + UY(92), UY(15), Black, 2);
    rect(x0, y + UY(104), x1 - x0, UY(10), Black);
    bold("Amount per serving", x0, y + UY(124), UY(11), Black, 0);
    drawPic("facts_fun", x0, y + UY(134), UY(24));
    Pic& hundred = pic("facts_100");
    drawPic("facts_100", x1 - UY(24) * hundred.aspect * (g_winH / g_winW), y + UY(134), UY(24));
    rect(x0, y + UY(164), x1 - x0, UY(5), Black);
    bold("% Daily Value*", x1, y + UY(180), UY(10), Black, 2);
    rect(x0, y + UY(190), x1 - x0, UY(1), Black);
    // rows
    const float right = x1 - UX(4) - (c.scroll ? UX(6) : 0.f);
    if (c.n == 0) text(emptyText(c), x0, ry + rh * 0.5f, UY(14), Grey, 0);
    else {
        const float hy = selY(ry, rh);
        rect(x0, hy, x1 - x0, rh - UY(1), Black);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float rowY, float cy) {
            rect(x0, rowY + rh - UY(1), x1 - x0, UY(1), Black);
            const uint32_t tc = sel ? White : it.badge == Badge::NA ? Grey : Black;
            std::string v = valueStr(it);
            float end = right;
            if (!v.empty()) { bold(v, right, cy, UY(14), tc, 2); end = right - estW(v, UY(14)) - UX(10); }
            if (it.badge == Badge::Exp) { text("EXP\xE2\x80\xA0", end, cy, UY(10), sel ? White : Grey, 2); end -= estW("EXP+", UY(10)) + UX(8); }
            const bool sub = it.type == Type::Info;  // indented, regular weight: like the label's sub-rows
            const float lx = styleMarks("facts", sel ? 's' : 'n', c.m, it, x0 + (sub ? UX(18) : UX(2)), cy, &end, 16.f, tc);
            const std::string l = fit(it.label, end - lx, UY(14));
            if (sub) text(l, lx, cy, UY(14), tc, 0); else bold(l, lx, cy, UY(14), tc, 0);
        });
        scrollBar(c, x1 - UX(3), ry, listH, 2.f, 0xDDDDDDFF, Black);
    }
    rect(x0, ry + listH, x1 - x0, UY(8), Black);
    for (size_t i = 0; i < notes.size(); ++i) text(notes[i], x0, ny + UY(16) * (float(i) + 0.5f), UY(12), Black, 0);
    if (settings.showHints) {
        rect(x0, iy - UY(4), x1 - x0, UY(1), Black);
        for (size_t i = 0; i < ing.size(); ++i) text(ing[i], x0, iy + UY(13) * (float(i) + 0.5f), UY(10), Black, 0);
    }
    entryBox(x, w, ry + UY(30), Black, White, 0xF2F2F2FF, Black, Grey);
}
}  // namespace facts

// =============================================================================================
//  E: Highway. A green motorway sign on two posts: a CT shield, the page title in highway lettering, a yellow EXIT
//  number, rows as lanes (the selected one a white panel), OPEN / CLOSED, LIMIT signs, distances; the description on a
//  yellow advisory sign between the posts.
// =============================================================================================
namespace highway {
constexpr uint32_t Green = 0x0B6B3AFF, White = 0xFFFFFFFF, Yellow = 0xFFD200FF, Black = 0x111111FF, Post = 0x8C929CFF,
                   Faint = 0xFFFFFFB4;

float value(const Item& it, float R, float cy, bool sel) {
    const uint32_t tc = sel ? Green : White;
    float end = R;
    if (it.badge == Badge::NA) {
        text("NO EXIT", R, cy, UY(12), sel ? Green : Faint, 2);
        return R - estW("NO EXIT", UY(12)) - UX(10);
    }
    switch (it.type) {
    case Type::Toggle: {
        if (*it.b) {
            roundRect(R - UX(58), cy - UY(11), UX(58), UY(22), Yellow, 4.f);
            bold("OPEN", R - UX(29), cy, UY(11), Black, 1);
        } else {
            roundRect(R - UX(58), cy - UY(11), UX(58), UY(22), tc, 4.f);
            roundRect(R - UX(56), cy - UY(9), UX(54), UY(18), sel ? White : Green, 3.f);
            bold("CLOSED", R - UX(29), cy, UY(10), tc, 1);
        }
        end = R - UX(70);
        break;
    }
    case Type::Int:
    case Type::Float: {  // a speed-limit sign
        const std::string v = valueText(it);
        const float bw = std::max(UX(38), estW(v, UY(15)) + UX(14));
        rect(R - bw, cy - UY(13), bw, UY(26), sel ? Black : White);
        rect(R - bw + UX(2), cy - UY(11), bw - UX(4), UY(22), White);
        bold(v, R - bw * 0.5f, cy, UY(15), Black, 1);
        text("LIMIT", R - bw - UX(8), cy, UY(10), tc, 2);
        end = R - bw - UX(16) - estW("LIMIT", UY(10));
        break;
    }
    case Type::List: {
        const std::string v = "\xE2\x80\xB9 " + fit(valueText(it), UX(150), UY(16)) + " \xE2\x80\xBA";
        bold(v, R, cy, UY(16), tc, 2);
        end = R - estW(v, UY(16)) - UX(12);
        break;
    }
    case Type::Link: {
        bold("\xE2\x86\x92", R, cy, UY(19), tc, 2);
        end = R - UX(26);
        const std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) { const std::string d = v + " mi"; text(d, end, cy, UY(13), tc, 2); end -= estW(d, UY(13)) + UX(10); }
        break;
    }
    case Type::Action:
    case Type::Info: {
        std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) {
            v = fit(v, UX(170), UY(14));
            text(v, R, cy, UY(14), sel ? Green : Faint, 2);
            end = R - estW(v, UY(14)) - UX(10);
        }
        break;
    }
    }
    if (it.badge == Badge::Exp) {
        rect(end - UX(36), cy - UY(9), UX(36), UY(18), Yellow);
        bold("EXP", end - UX(18), cy, UY(10), Black, 1);
        end -= UX(44);
    }
    return end;
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y;
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float ry = y + UY(112), foot = settings.showHints ? UY(32) : UY(4);
    const float H = UY(112) + listH + foot + UY(12);
    const std::string desc = util::upper(descOf(c.cur));
    const auto& lines = cachedWrap(0, desc, w * 0.78f - UX(28), 4, [](const std::string& t) { return estW(t, UY(13)) * 1.1f; });
    const float dw = w * 0.82f, dx = x + (w - dw) * 0.5f, dy = y + H + UY(26);
    const float dh = UY(22) + float(std::max<size_t>(lines.size(), 1)) * UY(18);
    // posts behind everything
    for (float px : {x + w * 0.22f, x + w * 0.78f - UX(14)}) rect(px, y + H - UY(10), UX(14), dh + UY(60), Post);
    // the sign: white border, green face
    roundRect(x, y, w, H, White, 16.f);
    roundRect(x + UX(4), y + UY(4), w - UX(8), H - UY(8), Green, 13.f);
    roundRect(x + UX(8), y + UY(8), w - UX(16), H - UY(16), White, 11.f);
    roundRect(x + UX(11), y + UY(11), w - UX(22), H - UY(22), Green, 9.f);
    // header
    drawPic("highway_shield", x + UX(22), y + UY(22), UY(52));
    text("COOKIE TRAINER", x + UX(88), y + UY(32), UY(13), White, 0);
    const std::string ex = util::fmt("EXIT %d", c.n > 0 ? c.f.sel + 1 : 0);
    const float exw = estW(ex, UY(13)) + UX(20);
    rect(x + w - exw - UX(24), y + UY(22), exw, UY(24), Yellow);
    bold(ex, x + w - exw * 0.5f - UX(24), y + UY(34), UY(13), Black, 1);
    float cap = UY(19);
    const std::string title = pageTitle(c);
    const float room = w - UX(88) - UX(30);
    if (gf::width(gf::overpass, title, cap) > room) cap *= room / gf::width(gf::overpass, title, cap);
    gf::draw(gf::overpass, 0, title, x + UX(88), y + UY(60), cap, White, 0);
    text(fit(pageCrumb(" \xE2\x80\xBA ", false), room, UY(11)), x + UX(88), y + UY(84), UY(11), Faint, 0);
    rect(x + UX(18), y + UY(100), w - UX(36), UY(3), White);
    // lanes
    const float right = x + w - UX(26) - (c.scroll ? UX(8) : 0.f);
    if (c.n == 0) text(emptyText(c), x + w * 0.5f, ry + rh * 0.5f, UY(16), Faint, 1);
    else {
        const float hy = selY(ry, rh);
        roundRect(x + UX(14), hy + UY(2), w - UX(28) - (c.scroll ? UX(8) : 0.f), rh - UY(4), White, 6.f);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float, float cy) {
            float end = value(it, right, cy, sel);
            const uint32_t col = sel ? Green : it.badge == Badge::NA ? Faint : White;
            const float lx = styleMarks("highway", 'n', c.m, it, x + UX(26), cy, &end, 20.f, col);
            const std::string l = fit(it.label, end - lx, UY(17));
            if (sel) bold(l, lx, cy, UY(17), col, 0); else text(l, lx, cy, UY(17), col, 0);
        });
        scrollBar(c, x + w - UX(22), ry + UY(4), listH - UY(8), 3.f, 0xFFFFFF40, White);
    }
    if (settings.showHints) {
        const Keys k = keys(false);
        const std::string h = hintLine({k.move + " CHANGE LANES", k.select + " TAKE EXIT", k.star + " FAVE", k.back + " U-TURN", k.close + " PARK"},
                                       "   ", w - UX(40), [](const std::string& t) { return estW(t, UY(11)); });
        text(h, x + w * 0.5f, ry + listH + foot * 0.5f, UY(11), Faint, 1);
    }
    // the advisory sign
    rect(dx, dy, dw, dh, Black);
    rect(dx + UX(3), dy + UY(3), dw - UX(6), dh - UY(6), Yellow);
    for (size_t i = 0; i < lines.size(); ++i) bold(lines[i], dx + UX(14), dy + UY(20) + UY(18) * float(i), UY(13), Black, 0);
    entryBox(x, w, ry + UY(30), White, Green, 0x0E4F2CFF, White, Faint);
}
}  // namespace highway

// =============================================================================================
//  G: Flip Phone. An old phone: a dark body, a green LCD with a status bar (signal, VICE MOBILE, battery), the page
//  title in an inverted bar, numbered rows in pixel lettering, the description under them, Select / Back soft keys.
// =============================================================================================
namespace phone {
constexpr uint32_t Body = 0x32343AFF, BodyEdge = 0x1C1E22FF, Bezel = 0x121416FF, Lcd = 0xACBE78FF, Dark = 0x1E2C16FF,
                   Light = 0xB8CC84FF, Key = 0x24262BFF, Label = 0x9A9CA4FF;
constexpr int D = 0, L = 1;  // lcd sets
gf::Font& f = gf::lcd;

std::string valueStr(const Item& it) {
    if (it.badge == Badge::NA) return "N/A";
    switch (it.type) {
    case Type::Toggle: return *it.b ? "[x]" : "[ ]";
    case Type::Int:
    case Type::Float: {
        const int on = int(std::round(fraction(it) * 6.f));
        return std::string(size_t(on), '|') + std::string(size_t(6 - on), '.') + " " + valueText(it);
    }
    case Type::List: { std::string v = valueText(it); if (v.size() > 12) v = v.substr(0, 11) + "~"; return "<" + v + ">"; }
    case Type::Link: return ">>";
    default: { std::string v = it.value ? it.value() : std::string(); if (v.size() > 16) v = v.substr(0, 15) + "~"; return v; }
    }
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y;
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float sx = x + UX(26), sw = w - UX(52), sy = y + UY(48);   // the screen (bezel)
    const float lx0 = sx + UX(8), lw = sw - UX(16), ly0 = sy + UY(8);  // the LCD
    const float cap = UY(9.5f), capS = UY(7.5f);
    const std::string desc = descOf(c.cur);
    const auto& lines = cachedWrap(0, desc, lw - UX(20), 3, [&](const std::string& t) { return gf::width(f, t, capS); });
    const float ry = ly0 + UY(50);
    const float dy = ry + listH + UY(10), dH = float(std::max<size_t>(lines.size(), 1)) * UY(15);
    const float lcdH = dy + dH + UY(34) - ly0;
    const float sh = lcdH + UY(16), H = (sy - y) + sh + UY(96);
    // body
    roundRect(x + UX(6), y + UY(8), w, H, 0x00000060, 36.f);
    roundRect(x, y, w, H, BodyEdge, 36.f);
    roundRect(x + UX(4), y + UY(4), w - UX(8), H - UY(8), Body, 32.f);
    text("COOKIE-TEL", x + w * 0.5f, y + UY(28), UY(12), Label, 1);
    roundRect(sx, sy, sw, sh, Bezel, 10.f);
    rect(lx0, ly0, lw, lcdH, Lcd);
    // status bar: signal, carrier, battery
    for (int i = 0; i < 4; ++i) rect(lx0 + UX(8 + i * 5.f), ly0 + UY(17 - i * 3.f), UX(3), UY(5 + i * 3.f), Dark);
    gf::draw(f, D, "VICE MOBILE", lx0 + lw * 0.5f, ly0 + UY(13), capS, Dark, 1);
    frameRect(lx0 + lw - UX(30), ly0 + UY(7), UX(20), UY(11), UX(2), UY(2), Dark);
    rect(lx0 + lw - UX(26), ly0 + UY(10), UX(12), UY(5), Dark);
    rect(lx0 + lw - UX(10), ly0 + UY(10), UX(2), UY(5), Dark);
    // title bar
    rect(lx0, ly0 + UY(24), lw, UY(24), Dark);
    const std::string cnt = counter(c, "%d/%d");
    gf::draw(f, L, cnt, lx0 + lw - UX(8), ly0 + UY(36), cap, Light, 2);
    gf::draw(f, L, gf::fitTo(f, util::upper(pageTitle(c)), cap, lw - gf::width(f, cnt, cap) - UX(28)), lx0 + UX(8), ly0 + UY(36), cap, Light, 0);
    // rows
    const float right = lx0 + lw - UX(8) - (c.scroll ? UX(6) : 0.f);
    if (c.n == 0) gf::draw(f, D, util::upper(emptyText(c)), lx0 + UX(8), ry + rh * 0.5f, cap, WithA(Dark, 0x99), 0);
    else {
        const float hy = selY(ry, rh);
        rect(lx0 + UX(2), hy, lw - UX(4), rh, Dark);
        int number = c.f.top + 1;
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float, float cy) {
            const int set = sel ? L : D;
            const uint32_t col = WithA(sel ? Light : Dark, it.badge == Badge::NA ? 0x80 : 0xFF);
            const std::string v = valueStr(it);
            float end = right;
            if (!v.empty()) { gf::draw(f, set, v, right, cy, cap, col, 2); end = right - gf::width(f, v, cap) - UX(8); }
            if (it.badge == Badge::Exp) { gf::draw(f, set, "!", end, cy, cap, col, 2); end -= UX(12); }
            gf::draw(f, set, std::to_string(number++), lx0 + UX(8), cy, capS, WithA(col, 0x90), 0);
            const float lx = styleMarks("phone", sel ? 's' : 'n', c.m, it, lx0 + UX(28), cy, &end, 16.f, col);
            gf::draw(f, set, gf::fitTo(f, it.label, cap, end - lx), lx, cy, cap, col, 0);
        });
        scrollBar(c, lx0 + lw - UX(5), ry, listH, 3.f, WithA(Dark, 0x30), Dark);
    }
    rect(lx0 + UX(6), dy - UY(5), lw - UX(12), UY(1), Dark);
    for (size_t i = 0; i < lines.size(); ++i) gf::draw(f, D, lines[i], lx0 + UX(10), dy + UY(15) * (float(i) + 0.5f), capS, Dark, 0);
    gf::draw(f, D, "Select", lx0 + UX(10), ly0 + lcdH - UY(12), cap, Dark, 0);
    gf::draw(f, D, "Back", lx0 + lw - UX(10), ly0 + lcdH - UY(12), cap, Dark, 2);
    if (settings.showHints) {  // the keys under the screen: soft keys, the d-pad, and what the keyboard does
        const float ky = sy + sh + UY(20);
        roundRect(x + UX(34), ky, UX(70), UY(26), Key, 13.f);
        roundRect(x + w - UX(104), ky, UX(70), UY(26), Key, 13.f);
        roundRect(x + w * 0.5f - UX(44), ky - UY(4), UX(88), UY(34), Key, 17.f);
        const Keys k = keys(false);
        const std::string h = hintLine({k.select + " SELECT", k.back + " BACK", k.star + " FAVE", k.close + " CLOSE"}, "   ", w - UX(40),
                                       [](const std::string& t) { return estW(t, UY(11)); });
        text(h, x + w * 0.5f, ky + UY(52), UY(11), Label, 1);
    }
    entryBox(x, w, ry + UY(20), Dark, Lcd, Light, Dark, WithA(Dark, 0x99));
}
}  // namespace phone

// =============================================================================================
//  F: Case File. A manila folder with a typed page in it: blue-lined paper and a red margin, a CLASSIFIED stamp and a
//  paperclip; rows typed in Courier, the selected one run over with a highlighter, red X ticks, a NOTES line.
// =============================================================================================
namespace casefile {
constexpr uint32_t Manila = 0xE6C68AFF, ManilaTab = 0xD6B270FF, ManilaEdge = 0xC29A58FF, Paper = 0xFCFAF2FF,
                   Line = 0xB9D0E8FF, Margin = 0xE27272FF, Ink = 0x222434FF, Red = 0xC42428FF, Highlight = 0xFFEC4CC4;
constexpr int I = 0, R = 1;  // typewriter sets: ink, red
gf::Font& tw = gf::typewriter;

float value(const Item& it, float right, float cy, bool sel) {
    const float cap = UY(9.2f);
    auto ink = [&](const std::string& s, float x, int align, float op = 1.f) {
        gf::draw(tw, I, s, x, cy, cap, WithA(Ink, uint32_t(255 * op)), align);
    };
    float end = right;
    if (it.badge == Badge::NA) {
        ink("[N/A]", right, 2, 0.5f);
        return right - gf::width(tw, "[N/A]", cap) - UX(10);
    }
    switch (it.type) {
    case Type::Toggle: {
        const float bs = UY(15), bx = right - UX(15), by = cy - bs * 0.5f;
        frameRect(bx, by, UX(15), bs, UX(2), UY(2), Ink);
        if (*it.b) gf::draw(tw, R, "X", bx + UX(7.5f), cy, UY(11), Red, 1);
        end = bx - UX(12);
        break;
    }
    case Type::Int:
    case Type::Float: {
        const int filled = int(std::round(fraction(it) * 10.f));
        const std::string bar = "[" + std::string(size_t(filled), '#') + std::string(size_t(10 - filled), '-') + "] " + valueText(it);
        ink(bar, right, 2);
        end = right - gf::width(tw, bar, cap) - UX(10);
        break;
    }
    case Type::List: {
        const std::string v = "< " + gf::fitTo(tw, valueText(it), cap, UX(150)) + " >";
        ink(v, right, 2);
        end = right - gf::width(tw, v, cap) - UX(10);
        break;
    }
    case Type::Link: {
        const std::string v = it.value ? it.value() : std::string();
        const std::string s = v.empty() ? "->" : "(" + v + ") ->";
        ink(s, right, 2, sel ? 1.f : 0.75f);
        end = right - gf::width(tw, s, cap) - UX(10);
        break;
    }
    case Type::Action:
    case Type::Info: {
        std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) {
            v = gf::fitTo(tw, v, cap, UX(170));
            ink(v, right, 2, it.type == Type::Info ? 0.6f : 0.8f);
            end = right - gf::width(tw, v, cap) - UX(10);
        }
        break;
    }
    }
    if (it.badge == Badge::Exp) {
        gf::draw(tw, R, "[EXP]", end, cy, UY(8), Red, 2);
        end -= gf::width(tw, "[EXP]", UY(8)) + UX(8);
    }
    return end;
}

void draw(SCtx& c) {
    const float x = c.x, w = c.w, y = c.y;
    const float rh = th::RowH, listH = float(std::max(c.vis, 1)) * rh;
    const float capRow = UY(9.2f), capNote = UY(8.f), lineH = UY(17);
    // paper and its parts
    const float px = x + UX(16), pw = w - UX(32), py = y + UY(40);
    const float marginX = px + UX(34), lx0 = marginX + UX(12), right = px + pw - UX(14) - (c.scroll ? UX(8) : 0.f);
    const float ry = py + UY(78);
    const std::string desc = descOf(c.cur);
    auto twW = [&](const std::string& s) { return gf::width(tw, s, capNote); };
    const std::vector<std::string>& notes = cachedWrap(0, desc, px + pw - UX(14) - lx0 - UX(62), 3, twW);
    const float notesY = ry + listH + UY(16);
    const float notesH = float(std::max<size_t>(notes.size(), 1)) * lineH;
    const float hintsY = notesY + notesH + UY(12);
    const float paperBottom = settings.showHints ? hintsY + UY(22) : hintsY;
    const float bottom = paperBottom + UY(14);

    // the folder: shadow, tab, body
    rect(x + UX(7), y + UY(29), w, bottom - y - UY(22), 0x00000050);
    rect(x + UX(10), y, UX(190), UY(30), ManilaTab);
    rect(x, y + UY(24), w, bottom - y - UY(24), Manila);
    rect(x, y + UY(24), w, UY(2), ManilaEdge);
    gf::draw(tw, I, util::fmt("VCPD - FILE %d/%d", c.n > 0 ? c.f.sel + 1 : 0, c.n), x + UX(22), y + UY(14), UY(7.5f), Ink, 0);
    // the page: lines, margin
    rect(px, py, pw, paperBottom - py, Paper);
    rect(px, py, pw, UY(2), 0xFFFFFFFF);
    for (int i = 0; i <= c.vis; ++i) rect(px, ry + float(i) * rh - UY(1), pw, UY(1), Line);
    rect(marginX, py, UX(2), paperBottom - py, Margin);

    // header, typed
    gf::draw(tw, I, "SUBJECT: COOKIE TRAINER", lx0, py + UY(20), UY(10.5f), Ink, 0);
    const std::string title = g_nav.size() == 1 ? std::string("MAIN MENU") : util::upper(c.m.title);
    gf::draw(tw, I, gf::fitTo(tw, "SECTION: " + title, UY(9.5f), pw * 0.62f), lx0, py + UY(41), UY(9.5f), Ink, 0);
    gf::draw(tw, I, gf::fitTo(tw, "PATH: " + pageCrumb(" / ", true), UY(7.5f), pw * 0.62f), lx0, py + UY(59), UY(7.5f), WithA(Ink, 0x8C), 0);
    const float stampH = UY(44), stampW = stampH * pic("case_stamp").aspect * (g_winH / g_winW);
    drawPic("case_stamp", px + pw - stampW - UX(46), py + UY(24), stampH, 0.9f);
    drawPic("case_clip", px + pw - UX(14), y + UY(4), UY(70));  // clipped over the page's edge

    // rows
    if (c.n == 0) {
        gf::draw(tw, I, c.m.filter.empty() ? "(nothing on file)" : "(no matches)", lx0, ry + rh * 0.5f, capRow, WithA(Ink, 0x99), 0);
    } else {
        const float hy = selY(ry, rh);
        rect(marginX + UX(5), hy + UY(5), right - marginX - UX(1), rh - UY(9), Highlight);
        eachRow(c, ry, rh, [&](const Item& it, bool sel, float, float cy) {
            float end = value(it, right, cy, sel);
            if (sel) gf::draw(tw, R, ">", px + UX(16), cy, UY(10), Red, 1);
            const uint32_t col = it.badge == Badge::NA ? WithA(Ink, 0x70) : it.type == Type::Info && !sel ? WithA(Ink, 0xB0) : Ink;
            const float lx = styleMarks("case", 'n', c.m, it, lx0, cy, &end, 22.f, col);
            gf::draw(tw, I, gf::fitTo(tw, it.label, capRow, end - lx), lx, cy, capRow, col, 0);
        });
        scrollBar(c, px + pw - UX(9), ry, listH, 3.f, Line, Ink);
    }

    // notes
    gf::draw(tw, R, "NOTES:", lx0, notesY + lineH * 0.5f, capNote, Red, 0);
    for (size_t i = 0; i < notes.size(); ++i)
        gf::draw(tw, I, notes[i], lx0 + UX(62), notesY + lineH * (float(i) + 0.5f), capNote, Ink, 0);
    if (settings.showHints) {
        const Keys k = keys(true);
        std::vector<std::string> parts = {k.move + " MOVE", k.select + " OPEN", k.star + " STAR", k.back + " BACK", k.close + " CLOSE"};
        if (c.cur && c.cur->adjustable()) parts.insert(parts.begin() + 1, "L/R CHANGE");
        const std::string h = hintLine(parts, "  ", px + pw - UX(14) - lx0, [&](const std::string& t) { return gf::width(tw, t, UY(7)); });
        gf::draw(tw, I, h, lx0, hintsY + UY(9), UY(7), WithA(Ink, 0x8C), 0);
    }
    entryBox(x, w, ry + UY(30), Ink, Paper, 0xFFF6B0FF, Ink, WithA(Ink, 0x99));
}
}  // namespace casefile

// =============================================================================================
//  Dispatch
// =============================================================================================
enum Style { StyleNone, StyleCookieBox, StyleReceipt, StyleTabloid, StyleFacts, StyleHighway, StyleCaseFile, StylePhone };

void drawMenuStyled(int style) {
    Frame& f = g_nav.back();
    SCtx c{get(f.menu), f};
    c.n = int(c.m.items.size());
    c.vis = std::min(c.n, th::MaxVisible);
    c.scroll = c.n > th::MaxVisible;
    c.x = settings.x - (1.f - g_alpha) * 0.015f;
    c.w = settings.width;
    c.y = settings.y;
    c.cur = c.n > 0 ? &c.m.items[size_t(f.sel)] : nullptr;
    switch (style) {
    case StyleCookieBox: cookiebox::draw(c); break;
    case StyleReceipt: receipt::draw(c); break;
    case StyleTabloid: tabloid::draw(c); break;
    case StyleFacts: facts::draw(c); break;
    case StyleHighway: highway::draw(c); break;
    case StyleCaseFile: casefile::draw(c); break;
    case StylePhone: phone::draw(c); break;
    default: break;
    }
}
