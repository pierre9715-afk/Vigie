// Palettes and backgrounds (included by main.cpp before any drawing)
static ImU32 BG, PANEL, HOVER, SEL, LINE, TRACK, TXT, MUT, DIM, CV, CR, CD, CU, RED, CK, CDK,
    NONE = 0, B1, B2, POP, ACC, ACCH, ACS, ACSH, GRN, GRNH, DNG, DNGH, DNGT, DSO, DSOH, WRN, WRNT;
static float thR = 1;
static int theme = 0;
struct Theme {
    const char *n;
    bool light;
    unsigned bg, panel;
    float pa;
    unsigned txt, mut, dim, line, acc, cv, cr, cd, cu, ck, cdk, red;
    float r;
    int deco;
};
static const Theme TH[] = {{"Nuit", 0, 0x0F1114, 0x16191D, 1, 0xE9ECF0, 0x949CA8, 0x7C8490, 0x262B32, 0x3E74D2, 0xF0A348,
                            0x48BEA0, 0x5C9CF6, 0xE07AB0, 0x6EC8E2, 0xC4BE68, 0xE55656, 1, 0},
                           {"Cyberpunk", 0, 0x08060F, 0x120D1E, .84f, 0xF2ECFF, 0xA79BC9, 0x8D80B4, 0x3A2460, 0xD6006E, 0xFFE600,
                            0x00F0C8, 0x00C8FF, 0xFF2E97, 0x9D7BFF, 0xFF9A3C, 0xFF4058, .2f, 1},
                           {"Classique", 1, 0xF0F0F0, 0xFFFFFF, 1, 0x1A1A1A, 0x595959, 0x707070, 0xD0D0D0, 0x0F6CBD, 0xB35C00,
                            0x1C7C54, 0x0F6CBD, 0xA4338A, 0x0B7A8C, 0x7A6A00, 0xC42B1C, .4f, 0},
                           {"Nature", 0, 0x101A12, 0x182418, .82f, 0xEEF2E2, 0xA9B89A, 0x8B9B7E, 0x31432F, 0x3F7A30, 0xE0A94A,
                            0x7CC463, 0x6DB7C9, 0xD98C6A, 0xA8C98A, 0xCBB26A, 0xE0705C, 1.3f, 2},
                           {"Terminal", 0, 0x050805, 0x0A110B, .9f, 0xB8FFC4, 0x6CC97E, 0x56AC6A, 0x1C4526, 0x1C7E39, 0xE6D24A,
                            0x4CF27A, 0x5FE0D0, 0xF08A5A, 0xA6F05A, 0xD0C060, 0xFF6A4A, 0, 3},
                           {"Océan", 0, 0x071722, 0x0C2230, .82f, 0xE3F3FA, 0x92B5C6, 0x7799AB, 0x1B3D50, 0x126F9B, 0xF2B45C,
                            0x3FCFB4, 0x4FB3F0, 0xF08FA8, 0x8AD8F2, 0xD6CE7A, 0xF0605A, 1.2f, 4},
                           {"Crépuscule", 0, 0x1C1018, 0x281722, .8f, 0xFBEBE4, 0xC4A0A0, 0xAC898C, 0x47283A, 0xBC4826, 0xFFB257,
                            0x8CC98A, 0x7FA8F0, 0xF47C9C, 0xF09070, 0xE0C868, 0xF4606A, 1, 5},
                           {"Givre", 1, 0xE2ECF4, 0xFAFDFF, .86f, 0x142433, 0x4B6174, 0x5F7487, 0xC2D2DF, 0x2B6CB0, 0xA8540C,
                            0x127862, 0x2468B4, 0xA03E7C, 0x0C7088, 0x78690C, 0xC0362C, 1.1f, 6},
                           {"Papier", 1, 0xEDE3CD, 0xFAF4E6, .94f, 0x33281A, 0x6B5A42, 0x7E6D54, 0xD8CAAE, 0x8A4B22, 0xA0540A,
                            0x3A7236, 0x2F6690, 0x9A3F60, 0x1F7270, 0x7C6A10, 0xB03020, .5f, 7},
                           {"Sang et cendre", 0, 0x0B0909, 0x161111, .88f, 0xEDE4DC, 0xA8988F, 0x90807A, 0x3A2323, 0x9E1B1B,
                            0xD98A3C, 0xB8A878, 0x8FA0B0, 0xD07070, 0xC9B8A8, 0xA8905A, 0xF04A3C, 0, 8},
                           {"Cosmos", 0, 0x06070F, 0x0E1122, .8f, 0xE8EAFB, 0x9AA2CC, 0x828AB4, 0x262C4E, 0x5A55D6, 0xF4B860,
                            0x62D2A8, 0x6EA8FF, 0xE684D8, 0xA99BFF, 0xD8CF7E, 0xF4708A, 1.1f, 9},
                           {"Synthwave", 0, 0x140A26, 0x20103A, .78f, 0xFDEBFF, 0xB99AD6, 0xA284C2, 0x47267A, 0xB824A4, 0xFFB03A,
                            0x3DE8C0, 0x4CC4FF, 0xFF5FA8, 0xFF8A5C, 0xF0E05A, 0xFF5A78, .8f, 10},
                           {"Vaisseau", 0, 0x1A1B17, 0x24251F, .94f, 0xE8E2CC, 0xA8A38C, 0x928E78, 0x45463A, 0xA85A16, 0xE8A33A,
                            0x8FB86A, 0x7FA8B8, 0xD0846A, 0xC8C08A, 0xB09A50, 0xE8604A, .2f, 11},
                           {"Contraste élevé", 0, 0x000000, 0x000000, 1, 0xFFFFFF, 0xE0E0E0, 0xC8C8C8, 0x8A8A8A, 0x1AEBFF,
                            0xFFD800, 0x3FF23F, 0x4AC8FF, 0xFF8AE0, 0x1AEBFF, 0xFFF27A, 0xFF6060, .3f, 0}};
static const int NTH = sizeof TH / sizeof *TH;
static ImU32 hx(unsigned c, float a = 1) { return IM_COL32(c >> 16 & 255, c >> 8 & 255, c & 255, (int)(a * 255 + .5f)); }
static ImU32 mix(ImU32 a, ImU32 b, float t) {
    auto f = [&](int s) {
        float x = (float)(a >> s & 255), y = (float)(b >> s & 255);
        return (ImU32)(x + (y - x) * t + .5f) << s;
    };
    return f(0) | f(8) | f(16) | 0xff000000u;
}
static float lum(ImU32 c) {
    auto f = [&](int s) {
        float v = (c >> s & 255) / 255.f;
        return v <= .03928f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f);
    };
    return .2126f * f(0) + .7152f * f(8) + .0722f * f(16);
}
static ImU32 on(ImU32 c) {
    return lum(c) > .24f ? IM_COL32(12, 14, 18, 255) : IM_COL32(255, 255, 255, 255);
} // readable text on a solid fill
static void palette(int i) {
    theme = i < 0 || i >= NTH ? 0 : i;
    auto &t = TH[theme];
    ImU32 p = hx(t.panel);
    BG = hx(t.bg);
    PANEL = hx(t.panel, t.pa);
    TXT = hx(t.txt);
    MUT = hx(t.mut);
    DIM = hx(t.dim);
    LINE = hx(t.line);
    ACC = hx(t.acc);
    CV = hx(t.cv);
    CR = hx(t.cr);
    CD = hx(t.cd);
    CU = hx(t.cu);
    CK = hx(t.ck);
    CDK = hx(t.cdk);
    RED = hx(t.red);
    thR = t.r;
    HOVER = mix(p, TXT, .045f);
    SEL = mix(p, TXT, .09f);
    TRACK = mix(p, TXT, .09f);
    B1 = mix(p, TXT, .095f);
    B2 = mix(p, TXT, .17f);
    POP = mix(p, TXT, t.light ? 0 : .04f);
    ImU32 far_ = t.light ? IM_COL32(0, 0, 0, 255) : IM_COL32(255, 255, 255, 255);
    ACCH = mix(ACC, far_, .14f);
    ACS = mix(p, ACC, .38f);
    ACSH = mix(p, ACC, .5f);
    GRN = mix(CR, IM_COL32(0, 0, 0, 255), t.light ? 0 : .28f);
    GRNH = mix(GRN, far_, .14f);
    DNG = mix(p, RED, t.light ? .12f : .27f);
    DNGH = mix(p, RED, t.light ? .25f : .5f);
    DNGT = mix(RED, TXT, t.light ? .25f : .72f);
    DSO = mix(RED, IM_COL32(0, 0, 0, 255), t.light ? 0 : .2f);
    DSOH = mix(DSO, far_, .12f);
    WRN = mix(p, CV, .15f);
    WRNT = mix(CV, TXT, .6f);
}
static void skin() {
    auto &t = TH[theme];
    auto &s = ImGui::GetStyle();
    s.ScrollbarRounding = S(5 * min(1.f, thR));
    s.PopupRounding = S(8 * thR);
    s.FrameRounding = S(6 * thR);
    auto *c = s.Colors;
    auto set = [&](int i, ImU32 v) { c[i] = ImGui::ColorConvertU32ToFloat4(v); };
    set(ImGuiCol_WindowBg, BG);
    set(ImGuiCol_ChildBg, NONE);
    set(ImGuiCol_PopupBg, POP);
    set(ImGuiCol_Border, mix(LINE, TXT, .12f));
    set(ImGuiCol_Text, TXT);
    set(ImGuiCol_TextDisabled, DIM);
    set(ImGuiCol_ScrollbarBg, NONE);
    set(ImGuiCol_ScrollbarGrab, mix(LINE, TXT, .14f));
    set(ImGuiCol_ScrollbarGrabHovered, mix(LINE, TXT, .28f));
    set(ImGuiCol_ScrollbarGrabActive, mix(LINE, TXT, .4f));
    set(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, t.light ? 90 : 150));
    set(ImGuiCol_TextSelectedBg, (CD & 0xffffff) | 0x66000000);
    set(ImGuiCol_FrameBg, NONE);
    set(ImGuiCol_NavHighlight, NONE);
    if (hw) {
        BOOL dk = !t.light;
        DwmSetWindowAttribute(hw, 20, &dk, sizeof dk);
        COLORREF cc = t.bg >> 16 | (t.bg & 0xff00) | (t.bg & 255) << 16,
                 ct = t.txt >> 16 | (t.txt & 0xff00) | (t.txt & 255) << 16;
        DwmSetWindowAttribute(hw, 35, &cc, sizeof cc);
        DwmSetWindowAttribute(hw, 36, &ct, sizeof ct);
    }
}
static float RR(float x) { return S(x * thR); }
static ImU32 al(ImU32 c, float a) { return (c & 0xffffff) | (ImU32)(a * 255) << 24; }
static void brd(ImDrawList *d, V a, V b) {
    d->AddRect(a, b, LINE, RR(10));
    int k = TH[theme].deco;
    if (k != 1 && k != 11 && k != 8) return;
    float n = S(k == 8 ? 9 : 13);
    ImU32 c = k == 1 ? al(CD, .85f) : k == 8 ? al(RED, .6f) : al(CV, .55f);
    float w = S(1.5f);
    d->AddLine(a, V(a.x + n, a.y), c, w);
    d->AddLine(a, V(a.x, a.y + n), c, w);
    d->AddLine(V(b.x - n, b.y), b, k == 1 ? al(CU, .85f) : c, w);
    d->AddLine(V(b.x, b.y - n), b, k == 1 ? al(CU, .85f) : c, w);
}
static unsigned rnd(unsigned &s) {
    s = s * 1664525u + 1013904223u;
    return s >> 8;
}
static float rf(unsigned &s) { return (rnd(s) & 0xffff) / 65535.f; }
// hills: band filled under a sum of sines
static void hill(ImDrawList *d, float W, float H, float base, float amp, float f, float ph, ImU32 c) {
    float st = S(8);
    for (float x = 0; x < W; x += st) {
        auto h = [&](float q) { return base - amp * (.6f * sinf(q * f + ph) + .4f * sinf(q * f * 2.3f + ph * 1.7f)); };
        d->AddQuadFilled(V(x, h(x)), V(x + st + .5f, h(x + st + .5f)), V(x + st + .5f, H), V(x, H), c);
    }
}
static void deco(ImDrawList *d, float W, float H) {
    int k = TH[theme].deco;
    if (!k) return;
    auto fl = d->Flags;
    d->Flags &= ~ImDrawListFlags_AntiAliasedFill;
    unsigned s = 7;
    if (k == 1) {
        float g = S(44);
        for (float x = 0; x < W; x += g)
            d->AddLine(V(x, 0), V(x, H), al(CD, .09f));
        for (float y = 0; y < H; y += g)
            d->AddLine(V(0, y), V(W, y), al(CU, .09f));
        d->AddRectFilledMultiColor(V(0, 0), V(W, S(170)), al(CU, .26f), al(CD, .2f), al(CD, 0), al(CU, 0));
        for (int i = 0; i < 14; i++) {
            float x = rf(s) * W, y = rf(s) * H, l = S(30 + rf(s) * 90);
            d->PathLineTo(V(x, y));
            d->PathLineTo(V(x + l, y));
            d->PathLineTo(V(x + l + S(16), y + S(16)));
            d->PathStroke(al(i & 1 ? CD : CU, .4f), 0, S(1.2f));
            d->AddCircleFilled(V(x, y), S(2.2f), al(i & 1 ? CD : CU, .4f));
        }
    } else if (k == 2) {
        d->AddRectFilledMultiColor(V(0, 0), V(W, H * .7f), al(CD, .1f), al(CV, .13f), al(CV, 0), al(CD, 0));
        hill(d, W, H, H * .62f, S(38), .0052f / dpi, 1.1f, al(CR, .1f));
        hill(d, W, H, H * .76f, S(30), .0078f / dpi, 2.7f, al(CR, .11f));
        for (int i = 0; i < 46; i++) {
            float x = rf(s) * W, h = S(26 + rf(s) * 46), y = H * .86f + rf(s) * S(26);
            ImU32 c = al(CR, .13f);
            for (int j = 0; j < 3; j++) {
                float w = h * (.42f - .09f * j), t = y - h * (.3f * j);
                d->AddTriangleFilled(V(x - w, t), V(x + w, t), V(x, t - h * .55f), c);
            }
        }
        hill(d, W, H, H * .93f, S(14), .011f / dpi, .4f, al(CR, .16f));
        for (int i = 0; i < 7; i++) {
            float x = W - S(20 + rf(s) * 330), y = S(8 + rf(s) * 40), r = S(7 + rf(s) * 7), an = rf(s) * 6.28f;
            V q(cosf(an) * r, sinf(an) * r), n(-q.y * .5f, q.x * .5f);
            d->AddBezierQuadratic(V(x - q.x, y - q.y), V(x + n.x * 2, y + n.y * 2), V(x + q.x, y + q.y), al(CR, .4f), S(1.4f));
            d->AddBezierQuadratic(V(x - q.x, y - q.y), V(x - n.x * 2, y - n.y * 2), V(x + q.x, y + q.y), al(CR, .4f), S(1.4f));
            d->AddLine(V(x - q.x * 1.5f, y - q.y * 1.5f), V(x + q.x * .6f, y + q.y * .6f), al(CR, .3f), S(1));
        }
    } else if (k == 3) {
        for (float y = 0; y < H; y += S(4))
            d->AddLine(V(0, y), V(W, y), al(CR, .035f));
        d->AddRectFilledMultiColor(V(0, 0), V(W, H * .5f), al(CR, .07f), al(CR, .07f), al(CR, 0), al(CR, 0));
    } else if (k == 4) {
        d->AddRectFilledMultiColor(V(0, 0), V(W, H), al(CD, .16f), al(CR, .1f), al(CD, 0), al(CD, 0));
        for (int i = 0; i < 5; i++)
            hill(d, W, H, H * (.5f + .11f * i), S(16), (.007f + .0016f * i) / dpi, i * 1.9f, al(i & 1 ? CR : CD, .055f));
        for (int i = 0; i < 34; i++) {
            float x = rf(s) * W, y = H * (.3f + rf(s) * .7f);
            d->AddCircle(V(x, y), S(2 + rf(s) * 6), al(CK, .16f), 0, S(1));
        }
    } else if (k == 5) {
        d->AddRectFilledMultiColor(V(0, 0), V(W, H), hx(0x3A1B45, .75f), hx(0x3A1B45, .75f), hx(0x9A3B22, .5f),
                                   hx(0x9A3B22, .5f));
        d->AddCircleFilled(V(W * .72f, H * .74f), S(120), al(CV, .13f), 64);
        d->AddCircleFilled(V(W * .72f, H * .74f), S(84), al(CV, .16f), 64);
        hill(d, W, H, H * .82f, S(26), .006f / dpi, 2, al(BG, .6f));
        hill(d, W, H, H * .9f, S(18), .01f / dpi, .5f, al(BG, .8f));
    } else if (k == 6) {
        d->AddRectFilledMultiColor(V(0, 0), V(W, H), hx(0xC9DDEE), hx(0xDCEAF5), hx(0xF2F8FC), hx(0xE8F1F8));
        for (int i = 0; i < 40; i++) {
            V c(rf(s) * W, rf(s) * H);
            float r = S(5 + rf(s) * 12);
            for (int j = 0; j < 3; j++) {
                float an = j * 1.0472f + .3f;
                d->AddLine(V(c.x - cosf(an) * r, c.y - sinf(an) * r), V(c.x + cosf(an) * r, c.y + sinf(an) * r), al(ACC, .16f),
                           S(1.1f));
            }
        }
    } else if (k == 7) {
        for (float y = S(26); y < H; y += S(26))
            d->AddLine(V(0, y), V(W, y), al(CD, .09f));
        d->AddLine(V(S(9), 0), V(S(9), H), al(RED, .25f), S(1.2f));
    } else if (k == 8) {
        d->AddRectFilledMultiColor(V(0, H * .35f), V(W, H), al(ACC, 0), al(ACC, 0), al(ACC, .42f), al(ACC, .42f));
        for (int i = 0; i < 90; i++) {
            float t = rf(s);
            V c(rf(s) * W, H * (.25f + .75f * t));
            d->AddCircleFilled(c, S(.8f + rf(s) * 1.6f), al(i % 3 ? CV : RED, .12f + .4f * t));
        }
    } else if (k == 9) {
        d->AddRectFilledMultiColor(V(0, 0), V(W, H), al(ACC, .2f), al(CU, .1f), al(CD, .05f), al(ACC, .12f));
        for (int i = 0; i < 260; i++) {
            V c(rf(s) * W, rf(s) * H);
            float r = rf(s);
            d->AddCircleFilled(c, S(.5f + r * r * 1.5f), al(i % 7 ? TXT : CV, .2f + .55f * r));
        }
        V p(W * .83f, H * .86f);
        d->AddCircleFilled(p, S(74), al(CK, .22f), 64);
        d->AddEllipse(p, V(S(124), S(22)), al(CV, .4f), -.32f, 0, S(2));
    } else if (k == 10) {
        float hz = H * .6f;
        d->AddRectFilledMultiColor(V(0, 0), V(W, hz), hx(0x140A26), hx(0x140A26), hx(0x5A1A6E), hx(0x5A1A6E));
        V c(W * .5f, hz);
        float r = S(150);
        d->PushClipRect(V(0, 0), V(W, hz));
        d->AddCircleFilled(c, r, al(CK, .26f), 96);
        for (int i = 0; i < 7; i++) {
            float y = hz - S(8 + i * 17);
            d->AddRectFilled(V(c.x - r, y), V(c.x + r, y + S(7 - i * .8f)), hx(0x4A1862));
        }
        d->PopClipRect();
        for (int i = -26; i <= 26; i++)
            d->AddLine(V(c.x + i * S(26), hz), V(c.x + i * S(150), H), al(CU, .32f));
        for (int i = 0; i < 12; i++) {
            float t = i / 11.f;
            float y = hz + (H - hz) * t * t;
            d->AddLine(V(0, y), V(W, y), al(CU, .34f));
        }
    } else if (k == 11) {
        float w = S(14);
        d->PushClipRect(V(0, H - S(6)), V(W, H));
        for (float x = -w; x < W + w; x += w * 2)
            d->AddQuadFilled(V(x, H), V(x + w, H), V(x + w + S(6), H - S(6)), V(x + S(6), H - S(6)), al(CV, .6f));
        d->PopClipRect();
        for (float x = S(70); x < W; x += S(140))
            for (float y = S(12); y < H; y += S(160))
                d->AddCircleFilled(V(x, y), S(2.2f), al(TXT, .1f));
    }
    d->Flags = fl;
}
