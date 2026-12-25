// GmMapEditor.cpp -- M4a in-game GM map editor: overlay persistence, attribute
// overrides, tile-stamp, GM warp records, backups and undo.
//
// Design: the original .map/.toi2 files are read-only for this feature.  All
// GM edits are stored in a small text overlay under
//   <GameServerDataPath>/gm-map-overlay/<mapfile>.gm-map.txt
// and each mutation first snapshots the previous overlay to
//   <AuditDir>/gm-map-backups/<mapfile>/undo-<n>.txt
// so "还原上一次" is a real undo stack and "还原全部" restores the untouched
// base map.  Only the MapServer main thread touches this state; the GM token
// check and JSONL audit line are done in AdminControl.cpp before/after calls.
#include "..\stdafx.h"
#include "DefaultHeader.h"
#include "Map.h"
#include "Object.h"
#include "..\LowerLayers\mylog.h"
#include "GmMapEditor.h"
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <map>
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>

extern char GameServerDataPath[FILENAME_MAX];
extern CHARLIST *CheckServerId(WORD id);
extern int MapMove(int idUser, const char *pMapName, int nX, int nY);

namespace gmmap
{

namespace {

const int kMaxDim = VILLAGE_SIZE; // 720
const int kMaxWarps = 64;
const int kMaxObjLines = 256;

struct WarpRec
{
    int id;
    int x, y, w, h;
    std::string target;
    int tx, ty;
    std::string name;
};

std::string g_auditDir;
std::string g_mapKey;
std::string g_overlayPath;
std::string g_backupDir;
bool g_ready = false;
int g_w = 0, g_h = 0;

std::map<int, unsigned char> g_attr;          // tile index -> 5-bit attribute mask
std::map<int, unsigned long long> g_tiles;    // tile index -> full TILE (8 bytes)
std::map<int, unsigned short> g_ground;       // tile index -> back (ground) sprite id
std::vector<WarpRec> g_warps;
std::vector<std::string> g_objLines;          // opaque visual-object overlay (client-owned)
std::vector<std::string> g_undoFiles;
int g_undoSeq = 0;
int g_rev = 0;

unsigned char g_noAttack[kMaxDim][kMaxDim];
unsigned char g_noMagic[kMaxDim][kMaxDim];
std::map<int, int> g_lastWarpTile;

void Trace(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    MyLog(LOG_IMPORTANT, "GmMap: %s", buf);
}

std::string LowerKey(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        if (isalnum((unsigned char)c)) out.push_back((char)tolower((unsigned char)c));
        else if (c == '-' || c == '_') out.push_back('_');
    }
    if (out.empty()) out = "map";
    return out;
}

bool EnsureDir(const std::string &path)
{
    if (path.empty()) return false;
    if (CreateDirectoryA(path.c_str(), NULL)) return true;
    DWORD e = GetLastError();
    return e == ERROR_ALREADY_EXISTS;
}

void TrimCR(std::string &s)
{
    while (!s.empty() && (s[s.size() - 1] == '\r' || s[s.size() - 1] == '\n')) s.resize(s.size() - 1);
}

std::vector<std::string> Split(const std::string &s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(s[i]);
    }
    out.push_back(cur);
    return out;
}

bool ParseInt(const std::string &s, int &v)
{
    if (s.empty()) return false;
    char *end = NULL;
    long x = strtol(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    v = (int)x;
    return true;
}

bool ParseU64Hex(const std::string &s, unsigned long long &v)
{
    if (s.size() != 16) return false;
    for (size_t i = 0; i < s.size(); ++i)
        if (!isxdigit((unsigned char)s[i])) return false;
    v = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        int d = (int)(strchr("0123456789abcdef", tolower((unsigned char)s[i])) - "0123456789abcdef");
        if (d < 0 || d >= 16) return false;
        v = (v << 4) | (unsigned long long)d;
    }
    return true;
}

std::string Hex16(unsigned long long v)
{
    char b[32];
    snprintf(b, sizeof(b), "%016llx", v);
    return std::string(b);
}

unsigned long long TileBits(const TILE &t)
{
    static_assert(sizeof(TILE) == 8, "TILE must remain 8 bytes");
    unsigned long long v = 0;
    memcpy(&v, &t, 8);
    return v;
}

TILE TileFromBits(unsigned long long v)
{
    TILE t;
    memset(&t, 0, sizeof(t));
    memcpy(&t, &v, 8);
    return t;
}

void ResetRuntimeMasks()
{
    memset(g_noAttack, 0, sizeof(g_noAttack));
    memset(g_noMagic, 0, sizeof(g_noMagic));
}

// Base bits are only used when no overlay override exists.  TileMap has the
// base values after MapReadFile / map startup; overrides are written on top.
unsigned char EffectiveMask(int x, int y)
{
    const int idx = y * g_w + x;
    std::map<int, unsigned char>::const_iterator it = g_attr.find(idx);
    if (it != g_attr.end()) return it->second;
    const TILE &t = TileMap[x][y];
    unsigned char m = 0;
    if (t.attr_dont) m |= 1;
    if (t.attr_no_battle) m |= 2;
    if (t.canmatch) m |= 4;
    if (g_noAttack[x][y]) m |= 8;
    if (g_noMagic[x][y]) m |= 16;
    return m;
}

void ApplyMaskToRuntime(int x, int y, unsigned char m)
{
    TileMap[x][y].attr_dont = (m & 1) ? 1 : 0;
    TileMap[x][y].attr_no_battle = (m & 2) ? 1 : 0;
    TileMap[x][y].canmatch = (m & 4) ? 1 : 0;
    g_noAttack[x][y] = (m & 8) ? 1 : 0;
    g_noMagic[x][y] = (m & 16) ? 1 : 0;
}

void ApplyAllOverridesToRuntime()
{
    ResetRuntimeMasks();
    // Tile overrides first (they carry only visual fields; attributes are
    // preserved from the destination and are re-overridden below).
    for (std::map<int, unsigned long long>::const_iterator it = g_tiles.begin(); it != g_tiles.end(); ++it)
    {
        int idx = it->first;
        if (idx < 0 || idx >= g_w * g_h) continue;
        int x = idx % g_w, y = idx / g_w;
        TileMap[x][y] = TileFromBits(it->second);
    }
    for (std::map<int, unsigned short>::const_iterator it = g_ground.begin(); it != g_ground.end(); ++it)
    {
        int idx = it->first;
        if (idx < 0 || idx >= g_w * g_h) continue;
        TileMap[idx % g_w][idx / g_w].back = it->second;
    }
    for (std::map<int, unsigned char>::const_iterator it = g_attr.begin(); it != g_attr.end(); ++it)
    {
        int idx = it->first;
        if (idx < 0 || idx >= g_w * g_h) continue;
        ApplyMaskToRuntime(idx % g_w, idx / g_w, it->second);
    }
}

struct UndoSnapshot { std::string text; };

std::string BuildOverlayText()
{
    std::string s = "#GMMAP1\n";
    for (std::map<int, unsigned char>::const_iterator it = g_attr.begin(); it != g_attr.end(); ++it)
    {
        char line[64];
        snprintf(line, sizeof(line), "A %d %u\n", it->first, (unsigned int)it->second);
        s += line;
    }
    for (std::map<int, unsigned long long>::const_iterator it = g_tiles.begin(); it != g_tiles.end(); ++it)
    {
        char line[96];
        snprintf(line, sizeof(line), "T %d %s\n", it->first, Hex16(it->second).c_str());
        s += line;
    }
    for (std::map<int, unsigned short>::const_iterator it = g_ground.begin(); it != g_ground.end(); ++it)
    {
        char line[64];
        snprintf(line, sizeof(line), "G %d %u\n", it->first, (unsigned int)it->second);
        s += line;
    }
    for (size_t i = 0; i < g_warps.size(); ++i)
    {
        char line[512];
        snprintf(line, sizeof(line), "W %d %d %d %d %d %s %d %d %s\n",
                 g_warps[i].id, g_warps[i].x, g_warps[i].y, g_warps[i].w, g_warps[i].h,
                 g_warps[i].target.c_str(), g_warps[i].tx, g_warps[i].ty, g_warps[i].name.c_str());
        s += line;
    }
    for (size_t i = 0; i < g_objLines.size(); ++i)
    {
        s += "O " + g_objLines[i] + "\n";
    }
    return s;
}

bool WriteTextFile(const std::string &path, const std::string &text)
{
    std::string tmp = path + ".tmp";
    FILE *fp = fopen(tmp.c_str(), "wb");
    if (!fp) return false;
    size_t n = fwrite(text.data(), 1, text.size(), fp);
    fclose(fp);
    if (n != text.size()) { remove(tmp.c_str()); return false; }
    if (!MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        remove(tmp.c_str());
        return false;
    }
    return true;
}

bool ReadTextFile(const std::string &path, std::string &out)
{
    FILE *fp = fopen(path.c_str(), "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n < 0 || n > 4 * 1024 * 1024) { fclose(fp); return false; }
    out.resize((size_t)n);
    size_t got = n ? fread(&out[0], 1, (size_t)n, fp) : 0;
    fclose(fp);
    if (got != (size_t)n) return false;
    return true;
}

void ClearState()
{
    g_attr.clear();
    g_tiles.clear();
    g_ground.clear();
    g_warps.clear();
    g_objLines.clear();
}

bool IsWarpTargetSafe(const std::string &s)
{
    if (s.empty() || s.size() > 40) return false;
    for (size_t i = 0; i < s.size(); ++i)
    {
        unsigned char c = (unsigned char)s[i];
        if (!(isalnum(c) || c == '_' || c == '-' || c == '.')) return false;
    }
    return true;
}

std::string SafeName(const std::string &s, size_t maxLen)
{
    std::string out;
    for (size_t i = 0; i < s.size() && out.size() < maxLen; ++i)
    {
        unsigned char c = (unsigned char)s[i];
        if (c >= 32 && c < 127) out.push_back((char)c);
        else out.push_back('_');
    }
    if (out.empty()) out = "warp";
    return out;
}

bool ParseOverlayText(const std::string &text, bool &badLine)
{
    badLine = false;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line))
    {
        TrimCR(line);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> tok = Split(line, ' ');
        if (tok.empty()) continue;
        if (tok[0] == "A" && tok.size() >= 3)
        {
            int idx = 0, mask = 0;
            if (ParseInt(tok[1], idx) && ParseInt(tok[2], mask) && idx >= 0 && idx < g_w * g_h)
                g_attr[idx] = (unsigned char)(mask & 31);
            else badLine = true;
        }
        else if (tok[0] == "T" && tok.size() >= 3)
        {
            int idx = 0;
            unsigned long long bits = 0;
            if (ParseInt(tok[1], idx) && ParseU64Hex(tok[2], bits) && idx >= 0 && idx < g_w * g_h)
                g_tiles[idx] = bits;
            else badLine = true;
        }
        else if (tok[0] == "G" && tok.size() >= 3)
        {
            int idx = 0, back = 0;
            if (ParseInt(tok[1], idx) && ParseInt(tok[2], back) && idx >= 0 && idx < g_w * g_h && back >= 0 && back < 4096)
                g_ground[idx] = (unsigned short)back;
            else badLine = true;
        }
        else if (tok[0] == "W" && tok.size() >= 10)
        {
            WarpRec w;
            w.id = w.x = w.y = w.w = w.h = w.tx = w.ty = 0;
            w.target = tok[6];
            w.name = tok[9];
            if (ParseInt(tok[1], w.id) && ParseInt(tok[2], w.x) && ParseInt(tok[3], w.y) &&
                ParseInt(tok[4], w.w) && ParseInt(tok[5], w.h) &&
                ParseInt(tok[7], w.tx) && ParseInt(tok[8], w.ty) &&
                IsWarpTargetSafe(w.target))
            {
                if (w.w < 1) w.w = 1;
                if (w.h < 1) w.h = 1;
                g_warps.push_back(w);
            }
            else badLine = true;
        }
        else if (tok[0] == "O")
        {
            std::string payload = line.size() > 2 ? line.substr(2) : "";
            if (!payload.empty() && g_objLines.size() < (size_t)kMaxObjLines)
                g_objLines.push_back(payload);
        }
    }
    return true;
}

void ScanUndoFiles()
{
    g_undoFiles.clear();
    g_undoSeq = 0;
    if (g_backupDir.empty()) return;
    WIN32_FIND_DATAA fd;
    std::string pat = g_backupDir + "\\undo-*.txt";
    HANDLE h = FindFirstFileA(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            std::string name = fd.cFileName;
            if (name.size() > 11) g_undoFiles.push_back(name);
            std::string num = name.substr(5, name.size() - 9);
            int n = atoi(num.c_str());
            if (n > g_undoSeq) g_undoSeq = n;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(g_undoFiles.begin(), g_undoFiles.end());
}

bool PushUndo()
{
    if (!EnsureDir(g_backupDir)) return false;
    if (g_undoFiles.size() > 400)
    {
        // Keep the undo stack bounded: drop the oldest snapshot file.
        std::string oldPath = g_backupDir + "\\" + g_undoFiles.front();
        DeleteFileA(oldPath.c_str());
        g_undoFiles.erase(g_undoFiles.begin());
    }
    int n = ++g_undoSeq;
    char name[64];
    snprintf(name, sizeof(name), "undo-%05d.txt", n);
    std::string path = g_backupDir + "\\" + name;
    if (!WriteTextFile(path, BuildOverlayText())) return false;
    g_undoFiles.push_back(name);
    return true;
}

bool SaveOverlay()
{
    EnsureDir(g_overlayPath.substr(0, g_overlayPath.find_last_of("\\/")));
    return WriteTextFile(g_overlayPath, BuildOverlayText());
}

// Reload the untouched .map and re-apply the current overlay state.
bool ReloadRuntimeFromBase()
{
    if (g_w <= 0 || g_h <= 0) return false;
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/map/%s.map", GameServerDataPath, MapName);
    if (!MapReadFile(&g_Map.file, path)) return false;
    ApplyAllOverridesToRuntime();
    return true;
}

bool LoadOverlayText(const std::string &text)
{
    ClearState();
    bool bad = false;
    ParseOverlayText(text, bad);
    if (!ReloadRuntimeFromBase()) return false;
    g_rev++;
    g_warps.size();
    return true;
}

bool GetMapBounds()
{
    g_w = g_Map.file.wWidth;
    g_h = g_Map.file.wHeight;
    return g_w > 0 && g_h > 0 && g_w <= kMaxDim && g_h <= kMaxDim;
}

} // namespace

bool IsReady() { return g_ready; }
std::string MapKey() { return g_mapKey; }
std::string MapFilePath()
{
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/map/%s.map", GameServerDataPath, MapName);
    return std::string(path);
}

bool IsNoAttack(int tileX, int tileY)
{
    if (!g_ready || tileX < 0 || tileY < 0 || tileX >= g_w || tileY >= g_h) return false;
    return g_noAttack[tileX][tileY] != 0;
}

bool IsNoMagic(int tileX, int tileY)
{
    if (!g_ready || tileX < 0 || tileY < 0 || tileX >= g_w || tileY >= g_h) return false;
    return g_noMagic[tileX][tileY] != 0;
}

bool IsNoWalk(int tileX, int tileY)
{
    if (!g_ready || tileX < 0 || tileY < 0 || tileX >= g_w || tileY >= g_h) return false;
    return TileMap[tileX][tileY].attr_dont != 0;
}

bool LoadAtStartup(const std::string &auditDir)
{
    g_ready = false;
    g_auditDir = auditDir;
    if (!GetMapBounds())
    {
        Trace("invalid map bounds, editor disabled");
        return false;
    }
    g_mapKey = LowerKey(MapName);
    g_overlayPath = std::string(GameServerDataPath) + "\\gm-map-overlay\\" + g_mapKey + ".gm-map.txt";
    g_backupDir = g_auditDir + "\\gm-map-backups\\" + g_mapKey;
    EnsureDir(std::string(GameServerDataPath) + "\\gm-map-overlay");
    EnsureDir(g_auditDir + "\\gm-map-backups");
    EnsureDir(g_backupDir);
    ClearState();
    ResetRuntimeMasks();
    g_lastWarpTile.clear();
    ScanUndoFiles();
    std::string text;
    if (ReadTextFile(g_overlayPath, text))
    {
        bool bad = false;
        ParseOverlayText(text, bad);
        if (bad) Trace("overlay had malformed lines (ignored): %s", g_overlayPath.c_str());
    }
    ApplyAllOverridesToRuntime();
    g_ready = true;
    Trace("loaded overlay map=%s key=%s size=%dx%d attrs=%u tiles=%u ground=%u warps=%u obj=%u undo=%u",
          MapName, g_mapKey.c_str(), g_w, g_h, (unsigned)g_attr.size(), (unsigned)g_tiles.size(),
          (unsigned)g_ground.size(), (unsigned)g_warps.size(), (unsigned)g_objLines.size(), (unsigned)g_undoFiles.size());
    return true;
}

std::string BuildSyncText()
{
    std::ostringstream os;
    os << "V 1\n";
    os << "M " << MapName << " " << g_w << " " << g_h << " " << g_undoFiles.size()
       << " " << g_mapKey << "\n";
    os << BuildOverlayText();
    os << "E\n";
    return os.str();
}

bool ApplyAttr(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "editor not ready"; return false; }
    std::vector<std::string> t = Split(payload, ',');
    if (t.size() < 6) { msg = "bad attr args"; return false; }
    int x0, y0, x1, y1, mode, mask;
    if (!ParseInt(t[0], x0) || !ParseInt(t[1], y0) || !ParseInt(t[2], x1) || !ParseInt(t[3], y1) ||
        !ParseInt(t[4], mode) || !ParseInt(t[5], mask))
    { msg = "bad attr numbers"; return false; }
    if (mode < 0 || mode > 2 || (mask & ~31) != 0 || mask == 0) { msg = "bad attr mode/mask"; return false; }
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= g_w) x1 = g_w - 1; if (y1 >= g_h) y1 = g_h - 1;
    if (x0 > x1 || y0 > y1) { msg = "rect outside map"; return false; }

    std::map<int, unsigned char> changes;
    for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x)
    {
        unsigned char cur = EffectiveMask(x, y);
        unsigned char nw = cur;
        if (mode == 0) nw = (unsigned char)(cur | mask);
        else if (mode == 1) nw = (unsigned char)(cur & ~mask);
        else nw = (unsigned char)(cur ^ mask);
        nw &= 31;
        if (nw != cur) changes[y * g_w + x] = nw;
    }
    if (changes.empty()) { msg = "no change"; args = "noop"; detail = "changed=0"; return true; }
    if (!PushUndo()) { msg = "backup failed"; return false; }
    for (std::map<int, unsigned char>::const_iterator it = changes.begin(); it != changes.end(); ++it)
    {
        g_attr[it->first] = it->second;
        ApplyMaskToRuntime(it->first % g_w, it->first / g_w, it->second);
    }
    if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
    g_rev++;
    char b[160];
    snprintf(b, sizeof(b), "x0=%d y0=%d x1=%d y1=%d mode=%d mask=%d", x0, y0, x1, y1, mode, mask);
    args = b;
    snprintf(b, sizeof(b), "changed=%u undo=%u", (unsigned)changes.size(), (unsigned)g_undoFiles.size());
    detail = b;
    snprintf(b, sizeof(b), "attr rect=%d,%d-%d,%d changed=%u", x0, y0, x1, y1, (unsigned)changes.size());
    msg = b;
    return true;
}

bool ApplyTile(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "editor not ready"; return false; }
    std::vector<std::string> t = Split(payload, ',');
    if (t.size() < 6) { msg = "bad tile args"; return false; }
    int sx, sy, x0, y0, x1, y1;
    if (!ParseInt(t[0], sx) || !ParseInt(t[1], sy) || !ParseInt(t[2], x0) || !ParseInt(t[3], y0) ||
        !ParseInt(t[4], x1) || !ParseInt(t[5], y1))
    { msg = "bad tile numbers"; return false; }
    // MAP-UX-1: optional 7th field = 16 hex digits of the full TILE visual bits
    // (the brush-library brush).  When present it is used as the stamp source
    // instead of TileMap[sx][sy], so a brush stays stable even after the cell
    // it was sampled from has been repainted.  Legacy 6-field payload unchanged.
    bool hasBits = false;
    unsigned long long srcBits = 0;
    if (t.size() >= 7 && t[6].size() == 16)
    {
        unsigned long long v = 0;
        bool hx = true;
        for (size_t i = 0; i < 16; ++i)
        {
            int c = tolower((unsigned char)t[6][i]);
            int d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
            if (d < 0) { hx = false; break; }
            v = (v << 4) | (unsigned long long)d;
        }
        if (hx) { hasBits = true; srcBits = v; }
    }
    // MAP-EDITOR-V2 (A): optional 8th field = multi-brush palette of 16-hex
    // TILE bits joined by '|' (2..8 entries).  When present one palette entry is
    // chosen per target cell using a fast position-mixed hash, inside this one
    // ApplyTile call: a single undo snapshot covers the whole random stroke.
    // Old 6/7-field payloads keep their exact old behaviour.
    std::vector<unsigned long long> palette;
    if (t.size() >= 8 && !t[7].empty())
    {
        std::vector<std::string> parts = Split(t[7], '|');
        if (parts.size() >= 2 && parts.size() <= 16)
        {
            bool allHex = true;
            for (size_t i = 0; i < parts.size(); ++i)
            {
                unsigned long long v = 0;
                if (parts[i].size() != 16) { allHex = false; break; }
                for (size_t k = 0; k < 16; ++k)
                {
                    int c = tolower((unsigned char)parts[i][k]);
                    int d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
                    if (d < 0) { allHex = false; break; }
                    v = (v << 4) | (unsigned long long)d;
                }
                if (!allHex) break;
                palette.push_back(v);
            }
            if (!allHex) palette.clear();
        }
    }
    const bool hasPalette = palette.size() >= 2;
    if (sx < 0 || sy < 0 || sx >= g_w || sy >= g_h) { msg = "source tile outside map"; return false; }
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= g_w) x1 = g_w - 1; if (y1 >= g_h) y1 = g_h - 1;
    if (x0 > x1 || y0 > y1) { msg = "rect outside map"; return false; }

    TILE src = hasBits ? TileFromBits(srcBits) : TileMap[sx][sy];
    const unsigned int rndSeed = (unsigned int)GetTickCount() * 2654435761u + (unsigned int)rand();
    struct Change { int idx; TILE tile; };
    std::vector<Change> changes;
    for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x)
    {
        if (hasPalette)
        {
            unsigned int h = rndSeed ^ (unsigned int)(x * 73856093) ^ (unsigned int)(y * 19349663) ^ (unsigned int)(g_rev * 83492791);
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            src = TileFromBits(palette[h % (unsigned int)palette.size()]);
        }
        TILE d = TileMap[x][y];
        // Copy only the visual fields.  Attributes stay the destination's
        // (including any GM attribute overrides already applied).
        d.back = src.back;
        d.front = src.front;
        d.empty__1 = src.empty__1;
        d.rooftype = src.rooftype;
        d.roof = src.roof;
        d.show_roof = src.show_roof;
        d.frontoffset = src.frontoffset;
        unsigned long long oldBits = TileBits(TileMap[x][y]);
        unsigned long long newBits = TileBits(d);
        if (oldBits != newBits)
        {
            Change c;
            c.idx = y * g_w + x;
            c.tile = d;
            changes.push_back(c);
        }
    }
    if (changes.empty()) { msg = "no change"; args = "noop"; detail = "changed=0"; return true; }
    if (!PushUndo()) { msg = "backup failed"; return false; }
    for (size_t i = 0; i < changes.size(); ++i)
    {
        int x = changes[i].idx % g_w, y = changes[i].idx / g_w;
        TileMap[x][y] = changes[i].tile;
        g_tiles[changes[i].idx] = TileBits(changes[i].tile);
        g_ground.erase(changes[i].idx);
    }
    if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
    g_rev++;
    char b[160];
    snprintf(b, sizeof(b), "src=%d,%d x0=%d y0=%d x1=%d y1=%d", sx, sy, x0, y0, x1, y1);
    args = b;
    if (hasPalette)
        snprintf(b, sizeof(b), "changed=%u undo=%u palette=%u", (unsigned)changes.size(), (unsigned)g_undoFiles.size(), (unsigned)palette.size());
    else
        snprintf(b, sizeof(b), "changed=%u undo=%u", (unsigned)changes.size(), (unsigned)g_undoFiles.size());
    detail = b;
    snprintf(b, sizeof(b), "tile rect=%d,%d-%d,%d changed=%u", x0, y0, x1, y1, (unsigned)changes.size());
    msg = b;
    return true;
}

bool ApplyGround(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "editor not ready"; return false; }
    std::vector<std::string> t = Split(payload, ',');
    if (t.size() < 5) { msg = "bad ground args"; return false; }
    int x0, y0, x1, y1, back;
    if (!ParseInt(t[0], x0) || !ParseInt(t[1], y0) || !ParseInt(t[2], x1) || !ParseInt(t[3], y1) || !ParseInt(t[4], back))
    { msg = "bad ground numbers"; return false; }
    if (back < 0 || back > 4095) { msg = "bad ground sprite"; return false; }
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= g_w) x1 = g_w - 1; if (y1 >= g_h) y1 = g_h - 1;
    if (x0 > x1 || y0 > y1) { msg = "rect outside map"; return false; }

    std::map<int, unsigned short> changes;
    for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x)
    {
        if (TileMap[x][y].back == (unsigned)back) continue;
        changes[y * g_w + x] = (unsigned short)back;
    }
    if (changes.empty()) { msg = "no change"; args = "noop"; detail = "changed=0"; return true; }
    if (!PushUndo()) { msg = "backup failed"; return false; }
    for (std::map<int, unsigned short>::const_iterator it = changes.begin(); it != changes.end(); ++it)
    {
        int x = it->first % g_w, y = it->first / g_w;
        TileMap[x][y].back = it->second;
        g_ground[it->first] = it->second;
    }
    if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
    g_rev++;
    char b[160];
    snprintf(b, sizeof(b), "back=%d x0=%d y0=%d x1=%d y1=%d", back, x0, y0, x1, y1);
    args = b;
    snprintf(b, sizeof(b), "changed=%u undo=%u", (unsigned)changes.size(), (unsigned)g_undoFiles.size());
    detail = b;
    snprintf(b, sizeof(b), "ground rect=%d,%d-%d,%d back=%d changed=%u", x0, y0, x1, y1, back, (unsigned)changes.size());
    msg = b;
    return true;
}

bool ApplyObject(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "editor not ready"; return false; }
    std::string line = payload;
    for (size_t i = 0; i < line.size(); ++i)
        if (line[i] == '\r' || line[i] == '\n') line[i] = ' ';
    if (line.empty() || line.size() > 200) { msg = "bad obj payload"; return false; }
    if (g_objLines.size() >= (size_t)kMaxObjLines) { msg = "too many object edits"; return false; }
    if (!PushUndo()) { msg = "backup failed"; return false; }
    g_objLines.push_back(line);
    if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
    g_rev++;
    args = line.substr(0, 160);
    detail = "obj overlay lines=" + std::to_string((int)g_objLines.size());
    msg = "obj overlay saved";
    return true;
}

bool ApplyWarp(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "editor not ready"; return false; }
    std::vector<std::string> t = Split(payload, ' ');
    if (t.empty()) { msg = "bad warp cmd"; return false; }
    if (t[0] == "add" && t.size() >= 9)
    {
        if (g_warps.size() >= (size_t)kMaxWarps) { msg = "too many warps"; return false; }
        WarpRec w;
        int x, y, ww, hh, tx, ty;
        if (!ParseInt(t[1], x) || !ParseInt(t[2], y) || !ParseInt(t[3], ww) || !ParseInt(t[4], hh) ||
            !ParseInt(t[6], tx) || !ParseInt(t[7], ty) || !IsWarpTargetSafe(t[5]))
        { msg = "bad warp add args"; return false; }
        if (x < 0 || y < 0 || x >= g_w || y >= g_h || ww < 1 || hh < 1 || ww > 32 || hh > 32) { msg = "warp rect outside"; return false; }
        if (tx < 0 || ty < 0 || tx > 4096 || ty > 4096) { msg = "bad target coords"; return false; }
        int maxId = 0;
        for (size_t i = 0; i < g_warps.size(); ++i) if (g_warps[i].id > maxId) maxId = g_warps[i].id;
        w.id = maxId + 1;
        w.x = x; w.y = y; w.w = ww; w.h = hh;
        w.target = t[5]; w.tx = tx; w.ty = ty; w.name = SafeName(t.size() >= 9 ? t[8] : "warp", 24);
        if (!PushUndo()) { msg = "backup failed"; return false; }
        g_warps.push_back(w);
        if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
        g_rev++;
        char b[160]; snprintf(b, sizeof(b), "add id=%d x=%d y=%d target=%s %d,%d", w.id, x, y, w.target.c_str(), tx, ty);
        args = b; detail = "warps=" + std::to_string((int)g_warps.size()); msg = "warp added";
        return true;
    }
    if (t[0] == "move" && t.size() >= 4)
    {
        int id, x, y;
        if (!ParseInt(t[1], id) || !ParseInt(t[2], x) || !ParseInt(t[3], y) || x < 0 || y < 0 || x >= g_w || y >= g_h)
        { msg = "bad warp move"; return false; }
        for (size_t i = 0; i < g_warps.size(); ++i)
        {
            if (g_warps[i].id != id) continue;
            if (g_warps[i].x == x && g_warps[i].y == y) { msg = "no change"; return true; }
            if (!PushUndo()) { msg = "backup failed"; return false; }
            g_warps[i].x = x; g_warps[i].y = y;
            if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
            g_rev++;
            char b[128]; snprintf(b, sizeof(b), "move id=%d x=%d y=%d", id, x, y);
            args = b; detail = "warp moved"; msg = "warp moved";
            return true;
        }
        msg = "warp not found"; return false;
    }
    if (t[0] == "del" && t.size() >= 2)
    {
        int id;
        if (!ParseInt(t[1], id)) { msg = "bad warp del"; return false; }
        for (size_t i = 0; i < g_warps.size(); ++i)
        {
            if (g_warps[i].id != id) continue;
            if (!PushUndo()) { msg = "backup failed"; return false; }
            g_warps.erase(g_warps.begin() + i);
            if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
            g_rev++;
            char b[128]; snprintf(b, sizeof(b), "del id=%d", id);
            args = b; detail = "warps=" + std::to_string((int)g_warps.size()); msg = "warp deleted";
            return true;
        }
        msg = "warp not found"; return false;
    }
    if (t[0] == "target" && t.size() >= 5)
    {
        int id, tx, ty;
        if (!ParseInt(t[1], id) || !ParseInt(t[3], tx) || !ParseInt(t[4], ty) || !IsWarpTargetSafe(t[2]) ||
            tx < 0 || ty < 0 || tx > 4096 || ty > 4096)
        { msg = "bad warp target"; return false; }
        for (size_t i = 0; i < g_warps.size(); ++i)
        {
            if (g_warps[i].id != id) continue;
            if (!PushUndo()) { msg = "backup failed"; return false; }
            g_warps[i].target = t[2]; g_warps[i].tx = tx; g_warps[i].ty = ty;
            if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
            g_rev++;
            char b[160]; snprintf(b, sizeof(b), "target id=%d %s %d,%d", id, t[2].c_str(), tx, ty);
            args = b; detail = "warp target set"; msg = "warp target set";
            return true;
        }
        msg = "warp not found"; return false;
    }
    // MAP-EDITOR-V2 (C): one undoable command that updates the editable warp
    // fields together: "set <id> <targetMap> <tx> <ty> <name>".  The W overlay
    // line has no separate type column; `name` is the existing 9th token and
    // doubles as the player-facing label/type tag (default "warp").
    if (t[0] == "set" && t.size() >= 6)
    {
        int id, tx, ty;
        if (!ParseInt(t[1], id) || !ParseInt(t[3], tx) || !ParseInt(t[4], ty) ||
            !IsWarpTargetSafe(t[2]) || !IsWarpTargetSafe(t[5]) || t[5].size() > 24 ||
            tx < 0 || ty < 0 || tx > 4096 || ty > 4096)
        { msg = "bad warp set"; return false; }
        for (size_t i = 0; i < g_warps.size(); ++i)
        {
            if (g_warps[i].id != id) continue;
            if (g_warps[i].target == t[2] && g_warps[i].tx == tx && g_warps[i].ty == ty && g_warps[i].name == t[5])
            { msg = "no change"; return true; }
            if (!PushUndo()) { msg = "backup failed"; return false; }
            g_warps[i].target = t[2]; g_warps[i].tx = tx; g_warps[i].ty = ty; g_warps[i].name = t[5];
            if (!SaveOverlay()) { msg = "overlay write failed"; return false; }
            g_rev++;
            char b[200]; snprintf(b, sizeof(b), "set id=%d -> %s %d,%d name=%s", id, t[2].c_str(), tx, ty, t[5].c_str());
            args = b; detail = "warp updated"; msg = "warp updated";
            return true;
        }
        msg = "warp not found"; return false;
    }
    msg = "unknown warp cmd"; return false;
}

bool ApplyRevert(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "editor not ready"; return false; }
    std::string cmd = payload;
    while (!cmd.empty() && (cmd[cmd.size() - 1] == '\r' || cmd[cmd.size() - 1] == '\n')) cmd.resize(cmd.size() - 1);
    if (cmd == "all")
    {
        for (size_t i = 0; i < g_undoFiles.size(); ++i) DeleteFileA((g_backupDir + "\\" + g_undoFiles[i]).c_str());
        g_undoFiles.clear();
        g_undoSeq = 0;
        ClearState();
        if (!ReloadRuntimeFromBase()) { msg = "base reload failed"; return false; }
        SaveOverlay();
        g_rev++;
        args = "all"; detail = "restored original map state"; msg = "all reverted";
        return true;
    }
    if (cmd == "last")
    {
        if (g_undoFiles.empty()) { msg = "no undo snapshot"; args = "last"; detail = "nothing to undo"; return true; }
        std::string name = g_undoFiles.back();
        std::string path = g_backupDir + "\\" + name;
        std::string text;
        if (!ReadTextFile(path, text)) { msg = "undo file read failed"; return false; }
        if (!LoadOverlayText(text)) { msg = "undo reload failed"; return false; }
        g_undoFiles.pop_back();
        DeleteFileA(path.c_str());
        SaveOverlay();
        args = "last"; detail = "restored " + name + " undo_left=" + std::to_string((int)g_undoFiles.size());
        msg = "last reverted";
        return true;
    }
    msg = "bad revert target"; return false;
}

void Tick()
{
    if (!g_ready || g_warps.empty()) return;
    for (int cn = 1; cn < DRAGON_MAX_CONNECTIONS_; ++cn)
    {
        CHARLIST *ch = CheckServerId((WORD)cn);
        if (!ch || ch->Name[0] == '\0') { g_lastWarpTile.erase(cn); continue; }
        int tx = (int)ch->MoveSx;
        int ty = (int)ch->MoveSy;
        if (tx < 0 || ty < 0 || tx >= g_w || ty >= g_h) { g_lastWarpTile.erase(cn); continue; }
        int key = ty * g_w + tx;
        std::map<int, int>::iterator it = g_lastWarpTile.find(cn);
        if (it != g_lastWarpTile.end() && it->second == key) continue;
        g_lastWarpTile[cn] = key;
        for (size_t i = 0; i < g_warps.size(); ++i)
        {
            const WarpRec &w = g_warps[i];
            if (tx < w.x || ty < w.y || tx >= w.x + w.w || ty >= w.y + w.h) continue;
            if (!IsWarpTargetSafe(w.target)) break;
            // Never teleport into the same trigger rectangle (would loop every tick).
            if (w.target == std::string(MapName) && w.tx >= w.x && w.ty >= w.y &&
                w.tx < w.x + w.w && w.ty < w.y + w.h)
            {
                Trace("warp skipped self-loop cn=%d tile=%d,%d target=%s %d,%d", cn, tx, ty, w.target.c_str(), w.tx, w.ty);
                break;
            }
            Trace("warp fired cn=%d char=%s tile=%d,%d -> %s %d,%d", cn, ch->Name, tx, ty, w.target.c_str(), w.tx, w.ty);
            // Keep g_lastWarpTile[cn] == key: if the target map is down and MapMove
            // returns 0, the player must leave and re-enter the rectangle to retry.
            (void)MapMove(cn, w.target.c_str(), w.tx, w.ty);
            break;
        }
    }
}

} // namespace gmmap
