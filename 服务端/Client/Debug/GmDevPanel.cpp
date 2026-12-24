// GmDevPanel.cpp -- GM_DEV_BUILD only: M2.1 in-game GM overlay panel.
// Renders on the RGB565 back buffer (scale-aware for 1280x720 and fullscreen)
// and owns the F9 hotkey / drag / button hit-testing.  It never sends legacy
// CMD_* packets; the GM mode button uses the token-HMAC GMDEV_OP_* channel.
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "GmDevPanel.h"
#include "GmDevPanelLayout.h"
#include "GmDevSelf.h"
#include "GmDevConfig.h"
#include "dragon.h"
#include "map.h"
#include "Char.h"
#include "WideStartUi.h"
#include "RGB565Target.h"
#include "../../Library/Shared/GmDevSelfProtocol.h"

namespace {

using namespace gmdevpanel;

bool g_visible = false;
bool g_dragging = false;
int g_panelX = kDefaultX;
int g_panelY = kDefaultY;
int g_dragOffX = 0;
int g_dragOffY = 0;
int g_pressed = kHitNone;
int g_hover = kHitNone;

void Trace(const char *fmt, ...)
{
    char buf[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    WideTrace("GM_PANEL", buf);
}

void EndCapture()
{
    if (g_dragging || g_pressed != kHitNone) ReleaseCapture();
    g_dragging = false;
    g_pressed = kHitNone;
}

void FillL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF c)
{
    if (!v.valid()) return;
    int x0 = (int)((long)lx * v.width / 1280);
    int y0 = (int)((long)ly * v.height / 720);
    int x1 = (int)((long)(lx + lw) * v.width / 1280);
    int y1 = (int)((long)(ly + lh) * v.height / 720);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > v.width) x1 = v.width; if (y1 > v.height) y1 = v.height;
    if (x1 <= x0 || y1 <= y0) return;
    // M2.1-fix: draw fills through the same GDI DC as TextOutA.  Mixing direct
    // RGB565 writes with GDI text is not ordered: while chat is active the GDI
    // batch can flush old panel/chat text after our pixel fill, leaving ghost
    // text over the new frame.  GDI FillRect + TextOut + GdiFlush is ordered.
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    HBRUSH br = CreateSolidBrush(c);
    if (!br) return;
    RECT r;
    r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void BoxL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF fill, COLORREF border)
{
    const int bw = (v.width > 1280) ? 2 : 1;
    FillL(v, lx, ly, lw, lh, border);
    if (lw > bw * 2 && lh > bw * 2)
        FillL(v, lx + bw, ly + bw, lw - bw * 2, lh - bw * 2, fill);
}

HFONT g_fontNormal = NULL;
HFONT g_fontBold = NULL;
int g_fontHeight = 0;

void EnsureFonts(int viewHeight)
{
    int fh = -(14 * viewHeight / 720);
    if (fh > -11) fh = -11;
    if (g_fontHeight == fh && g_fontNormal && g_fontBold) return;
    if (g_fontNormal) { DeleteObject(g_fontNormal); g_fontNormal = NULL; }
    if (g_fontBold) { DeleteObject(g_fontBold); g_fontBold = NULL; }
    g_fontHeight = fh;
    g_fontNormal = CreateFontA(fh, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontBold = CreateFontA(fh, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
}

void TextL(HDC hdc, const drt::RGB565View &v, int lx, int ly, const char *text,
           COLORREF color, bool bold = false)
{
    if (!hdc || !text || !text[0]) return;
    int x = (int)((long)lx * v.width / 1280);
    int y = (int)((long)ly * v.height / 720);
    HFONT f = bold ? g_fontBold : g_fontNormal;
    HFONT old = f ? (HFONT)SelectObject(hdc, f) : NULL;
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, x, y, text, (int)strlen(text));
    if (old) SelectObject(hdc, old);
}

void ModeButtonText(char *out, size_t outSize, const GmDevSelfSnapshot &st, bool usable)
{
    switch (st.state)
    {
    case GMDEV_SELF_STATE_PENDING:
        snprintf(out, outSize, "请求中… 等待服务端回执");
        return;
    case GMDEV_SELF_STATE_ON:
        snprintf(out, outSize, "点击关闭 GM 模式（当前：开）");
        return;
    case GMDEV_SELF_STATE_OFF:
        snprintf(out, outSize, "点击开启 GM 模式（当前：关）");
        return;
    case GMDEV_SELF_STATE_ERROR:
        snprintf(out, outSize, "请求出错 — 点击重试开启");
        return;
    case GMDEV_SELF_STATE_UNCONFIRMED:
        snprintf(out, outSize, "未确认（无回包）— 点击重试开启");
        return;
    default:
        break;
    }
    if (!usable)
        snprintf(out, outSize, "GM 未启用/缺少令牌（不可发送）");
    else
        snprintf(out, outSize, "GM 模式未确认 — 点击开启");
}

} // namespace

void GmDevPanelToggle()
{
    if (!Hero || !Hero->name[0])
    {
        Trace("toggle refused: not in world");
        return;
    }
    g_visible = !g_visible;
    EndCapture();
    g_hover = kHitNone;
    if (g_visible) ClampPosition(g_panelX, g_panelY);
    Trace("toggle visible=%d at=%d,%d", g_visible ? 1 : 0, g_panelX, g_panelY);
}

bool GmDevPanelVisible()
{
    return g_visible;
}

bool GmDevPanelMouse(UINT message, int lx, int ly)
{
    if (!g_visible || !Hero) return false;
    const Layout L = BuildLayout(g_panelX, g_panelY);

    if (message == WM_MOUSEMOVE)
    {
        if (g_dragging)
        {
            g_panelX = lx - g_dragOffX;
            g_panelY = ly - g_dragOffY;
            ClampPosition(g_panelX, g_panelY);
            return true;
        }
        g_hover = HitTest(L, lx, ly);
        return g_hover != kHitNone;
    }

    if (message == WM_LBUTTONDOWN)
    {
        const int hit = HitTest(L, lx, ly);
        if (hit == kHitNone) return false;
        g_pressed = hit;
        SetCapture(g_hwndMain);
        if (hit == kHitTitle)
        {
            g_dragging = true;
            g_dragOffX = lx - g_panelX;
            g_dragOffY = ly - g_panelY;
        }
        Trace("mouse down hit=%d at=%d,%d", hit, lx, ly);
        return true;
    }

    if (message == WM_LBUTTONUP)
    {
        if (g_pressed == kHitNone && !g_dragging) return false;
        const int pressed = g_pressed;
        g_pressed = kHitNone;
        if (g_dragging)
        {
            g_dragging = false;
            g_hover = HitTest(BuildLayout(g_panelX, g_panelY), lx, ly);
            ReleaseCapture();
            Trace("drag end at=%d,%d", g_panelX, g_panelY);
            return true;
        }
        const int hit = HitTest(L, lx, ly);
        ReleaseCapture();
        g_hover = hit;
        if (hit != pressed) return true;
        switch (pressed)
        {
        case kHitClose:
        case kHitHide:
            g_visible = false;
            EndCapture();
            Trace("hide by button");
            break;
        case kHitMode:
            if (GmDevSelfPending())
            {
                Trace("mode click ignored: pending");
            }
            else
            {
                const bool currentlyOn = GmDevSelfGet().state == GMDEV_SELF_STATE_ON;
                const bool requestOn = !currentlyOn;
                const bool sent = GmDevSelfRequestMode(requestOn, GMDEV_REASON_MANUAL);
                Trace("mode click request_on=%d sent=%d", requestOn ? 1 : 0, sent ? 1 : 0);
            }
            break;
        case kHitRefresh:
            if (!GmDevSelfPending())
            {
                const bool sent = GmDevSelfQuery();
                Trace("refresh click sent=%d", sent ? 1 : 0);
            }
            break;
        default:
            break;
        }
        return true;
    }

    if (message == WM_LBUTTONDBLCLK)
        return HitTest(L, lx, ly) != kHitNone;

    if (message == WM_RBUTTONDOWN)
    {
        if (HitTest(L, lx, ly) == kHitNone) return false;
        SetCapture(g_hwndMain);
        return true;
    }
    if (message == WM_RBUTTONUP || message == WM_RBUTTONDBLCLK)
    {
        if (HitTest(L, lx, ly) == kHitNone) return false;
        ReleaseCapture();
        return true;
    }
    return false;
}

bool GmDevPanelOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    if (!Hero || !Hero->name[0]) return false;
    if (wParam == VK_F9 || wParam == VK_ESCAPE)
        Trace("keydown vk=%u repeat=%d chat=%d hero=%d visible=%d", (unsigned)wParam,
              (lParam & (1L << 30)) ? 1 : 0, IsChatBoxActive() ? 1 : 0, Hero ? 1 : 0, g_visible ? 1 : 0);
    if (wParam == VK_F9 && (lParam & (1L << 30)) == 0)
    {
        // F9 is a non-text hotkey: allow it even when the chat input happens to
        // be in message mode (the game may leave chat mode active on entering
        // the world).  Esc still yields to an active chat input.
        GmDevPanelToggle();
        return true;
    }
    if (wParam == VK_ESCAPE && g_visible)
    {
        // M2.1-fix: while panel is visible, Esc always hides it (also when chat is active).
        // The following Esc key-up may end chat mode normally; the next Esc returns to chat handling.
        g_visible = false;
        EndCapture();
        Trace("hide by ESC");
        return true;
    }
    return false;
}

void GmDevPanelTick()
{
    if (!Hero || !Hero->name[0])
    {
        if (g_dragging || g_pressed != kHitNone) EndCapture();
        return;
    }
    ClampPosition(g_panelX, g_panelY);
}

void GmDevPanelRender()
{
    if (!g_visible || !Hero || !Hero->name[0]) return;
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    EnsureFonts(view.height);
    // M2.1-fix: panel fills + text now all go through GDI, in order.  Flush any
    // pending game/chat GDI batch first, then reset DC state that other draw
    // code may leave behind (chat can change text alignment/clip/ROP).
    GdiFlush();
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SetROP2(hdc, R2_COPYPEN);
    SelectClipRgn(hdc, NULL);
    const GmDevConfig &cfg = GmDevGetConfig();
    const GmDevSelfSnapshot &st = GmDevSelfGet();
    const Layout L = BuildLayout(g_panelX, g_panelY);

    const COLORREF cBg = RGB(24, 29, 36);
    const COLORREF cBg2 = RGB(32, 38, 48);
    const COLORREF cTitle = RGB(66, 48, 28);
    const COLORREF cBorder = RGB(196, 160, 92);
    const COLORREF cGold = RGB(236, 208, 144);
    const COLORREF cText = RGB(232, 232, 226);
    const COLORREF cDim = RGB(154, 158, 164);
    const COLORREF cGreen = RGB(130, 226, 150);
    const COLORREF cRed = RGB(244, 140, 126);
    const COLORREF cAmber = RGB(246, 198, 110);
    const COLORREF cBtn = RGB(58, 48, 32);
    const COLORREF cBtnHot = RGB(84, 68, 44);
    const COLORREF cRow = RGB(34, 40, 48);

    // Soft shadow + main panel.
    FillL(view, L.x + 5, L.y + 5, L.w, L.h, RGB(8, 10, 14));
    BoxL(view, L.x, L.y, L.w, L.h, cBg, cBorder);

    // Title bar.
    FillL(view, L.x + 1, L.y + 1, L.w - 2, kTitleH - 1, cTitle);
    FillL(view, L.x + 1, L.y + kTitleH - 1, L.w - 2, 1, cBorder);
    TextL(hdc, view, L.x + 14, L.y + 5, "GM 面板", cGold, true);
    TextL(hdc, view, L.x + 100, L.y + 8, "M2.1", cDim, false);
    {
        const bool hot = (g_hover == kHitClose);
        BoxL(view, L.closeBtn.x, L.closeBtn.y, L.closeBtn.w, L.closeBtn.h,
             hot ? RGB(120, 60, 48) : RGB(52, 44, 34), cBorder);
        TextL(hdc, view, L.closeBtn.x + 6, L.closeBtn.y + 1, "X", hot ? cText : cGold, true);
    }

    // Character / map / flags / GM mode overview (three 20px lines).
    char line[160];
    TextL(hdc, view, L.x + 24, L.y + 34, "角色：", cDim);
    snprintf(line, sizeof(line), "%s", (Hero->name[0] ? Hero->name : "-"));
    TextL(hdc, view, L.x + 116, L.y + 34, line, cText, true);
    TextL(hdc, view, L.x + 300, L.y + 34, "地图：", cDim);
    snprintf(line, sizeof(line), "%s", (MapName[0] ? MapName : "-"));
    TextL(hdc, view, L.x + 376, L.y + 34, line, cText, true);

    TextL(hdc, view, L.x + 24, L.y + 54, "启动默认：", cDim);
    TextL(hdc, view, L.x + 116, L.y + 54, cfg.gmModeDefault ? "开（进入自动 ON）" : "关（仅查询）", cGold);
    TextL(hdc, view, L.x + 300, L.y + 54, "通道：", cDim);
    const bool usable = GmDevSelfCanSend();
    TextL(hdc, view, L.x + 376, L.y + 54,
          usable ? "已配置（HMAC）" : (cfg.gmEnabled ? "未配置/缺令牌" : "GM 未启用"),
          usable ? cGreen : cRed);

    TextL(hdc, view, L.x + 24, L.y + 74, "GM 模式：", cDim);
    {
        const char *stateText = GmDevSelfStateText();
        COLORREF sc = cGold;
        if (st.state == GMDEV_SELF_STATE_ON) sc = cGreen;
        else if (st.state == GMDEV_SELF_STATE_OFF) sc = cText;
        else if (st.state == GMDEV_SELF_STATE_ERROR) sc = cRed;
        else if (st.state == GMDEV_SELF_STATE_UNKNOWN && !usable) sc = cDim;
        TextL(hdc, view, L.x + 116, L.y + 74, stateText, sc, true);
    }
    TextL(hdc, view, L.x + 300, L.y + 74, "审计号：", cDim);
    if (st.auditSeq)
        snprintf(line, sizeof(line), "#%u", st.auditSeq);
    else
        snprintf(line, sizeof(line), "-");
    TextL(hdc, view, L.x + 376, L.y + 74, line, cGold);

    // Full-width two-line GM mode button: action label + last ACK detail.
    {
        COLORREF fill = cBtn;
        if (st.state == GMDEV_SELF_STATE_ON) fill = RGB(34, 74, 48);
        else if (st.state == GMDEV_SELF_STATE_PENDING) fill = RGB(74, 62, 32);
        else if (st.state == GMDEV_SELF_STATE_ERROR) fill = RGB(76, 40, 34);
        else if (st.state == GMDEV_SELF_STATE_UNCONFIRMED) fill = RGB(70, 55, 30);
        if (g_hover == kHitMode || g_pressed == kHitMode)
        {
            int r = (int)GetRValue(fill), g = (int)GetGValue(fill), b = (int)GetBValue(fill);
            fill = RGB(r + 16, g + 14, b + 10);
        }
        BoxL(view, L.modeBtn.x, L.modeBtn.y, L.modeBtn.w, L.modeBtn.h, fill, cBorder);
        char label[160];
        ModeButtonText(label, sizeof(label), st, usable);
        COLORREF tc = cText;
        if (st.state == GMDEV_SELF_STATE_ON) tc = cGreen;
        else if (st.state == GMDEV_SELF_STATE_PENDING) tc = cAmber;
        else if (st.state == GMDEV_SELF_STATE_ERROR) tc = cRed;
        else if (st.state == GMDEV_SELF_STATE_UNCONFIRMED) tc = cAmber;
        else if (!usable) tc = cDim;
        TextL(hdc, view, L.modeBtn.x + 16, L.modeBtn.y + 5, label, tc, true);
        char detail[180];
        if (st.state == GMDEV_SELF_STATE_PENDING)
            snprintf(detail, sizeof(detail), "回执：等待服务端回执（最多 5 秒）…");
        else if (st.lastResult != 0 || st.state == GMDEV_SELF_STATE_ERROR)
            snprintf(detail, sizeof(detail), "回执：%s  %s", GmDevSelfResultName(st.lastResult), st.detail);
        else if (st.detail[0])
            snprintf(detail, sizeof(detail), "回执：%s", st.detail);
        else
            snprintf(detail, sizeof(detail), "回执：尚无（服务端未应答或尚未请求）");
        TextL(hdc, view, L.modeBtn.x + 16, L.modeBtn.y + 25, detail, cDim);
    }

    // M2.1 placeholder rows (disabled; later milestones).
    struct Row { Rect r; const char *label; const char *tag; };
    const Row rows[4] = {
        { L.visibilityRow, "可见性/装备外观", "M2.2 占位" },
        { L.soulRow,       "灵魂/技能状态",  "M2.3 占位" },
        { L.speedRow,      "移动速度",        "M2.4 占位" },
        { L.whoRow,        "Who/Where 查询", "M2.2 占位" }
    };
    for (int i = 0; i < 4; ++i)
    {
        TextL(hdc, view, L.x + 24, rows[i].r.y + 4, rows[i].label, cDim);
        BoxL(view, rows[i].r.x, rows[i].r.y, rows[i].r.w, rows[i].r.h, cRow, RGB(78, 72, 58));
        TextL(hdc, view, rows[i].r.x + 12, rows[i].r.y + 4, rows[i].tag, RGB(148, 144, 130));
    }

    // Footer notes.
    TextL(hdc, view, L.x + 24, L.y + 282, "M2.1：GM 模式开关（token-HMAC 自操作通道）。", cGold);
    TextL(hdc, view, L.x + 24, L.y + 300, "提示：F9 呼出/隐藏 · 拖动标题栏移动 · Esc 隐藏。", cDim);
    TextL(hdc, view, L.x + 24, L.y + 318, "后续里程碑占位（M2.2–M2.4）；当前不发送旧版 CMD。", cDim);

    // Footer buttons.
    {
        const bool hotR = (g_hover == kHitRefresh || g_pressed == kHitRefresh);
        BoxL(view, L.refreshBtn.x, L.refreshBtn.y, L.refreshBtn.w, L.refreshBtn.h,
             hotR ? cBtnHot : cBtn, cBorder);
        TextL(hdc, view, L.refreshBtn.x + 28, L.refreshBtn.y + 4, "刷新状态", cGold, true);
        const bool hotH = (g_hover == kHitHide || g_pressed == kHitHide);
        BoxL(view, L.hideBtn.x, L.hideBtn.y, L.hideBtn.w, L.hideBtn.h,
             hotH ? cBtnHot : cBtn, cBorder);
        TextL(hdc, view, L.hideBtn.x + 24, L.hideBtn.y + 4, "隐藏（F9）", cGold, true);
    }
    GdiFlush(); // commit panel pixels before the game flips the back buffer
    DRT_ReleaseGDI(hdc);
}

const char *GmDevPanelMenuLabel()
{
    static char buf[160];
    snprintf(buf, sizeof(buf), "GM 面板（F9） · GM 模式：%s", GmDevSelfStateShort());
    return buf;
}

#endif // GM_DEV_BUILD
