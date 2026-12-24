// GmSpawnEditor.cpp -- M4b server-side GM spawn point editor.
//
// See GmSpawnEditor.h and docs/GM-M4b-刷怪点编辑-说明.md for the design.
// This file only ever writes overlay/undo files below the resource/audit roots;
// the original .skb is read-only and is treated as an immutable base layer.
#include "..\stdafx.h"
#include "DefaultHeader.h"
#include "Map.h"
#include "Npclist.h"
#include "Npc_pattern.h"
#include "GmMapEditor.h"
#include "GmSpawnEditor.h"
#include "..\LowerLayers\mylog.h"
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <ctype.h>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>

extern char GameServerDataPath[FILENAME_MAX];
extern NPC_Generation NPC_Gen_Ref[Num_Of_NPC_Generation];
extern DWORD global_time;

namespace gmspawn
{

namespace
{

const int kMaxSlots = 1000;            // effective MAX_GENERATE_POSITION_ (Npc_pattern.h)
const int kMaxCustomPoints = 128;
const int kFirstCustomId = 100001;
const int kMaxUndo = 400;
const int kMaxGlobalUndo = 100;

struct BaseSnap
{
    int npcindex;
    int x, y;
    int eventno;
    int maxno;
};

struct BaseOverride
{
    int npc;      // -1 = inherit SKB template
    int x, y;     // -1 = inherit SKB coordinate
    int count;    // -1 = inherit SKB
    int range;    // -1 = inherit SKB (maxno>1 ? 3 : 0)
    int respawn;  // -1 = legacy death timing
    bool disabled;
    BaseOverride() : npc(-1), x(-1), y(-1), count(-1), range(-1), respawn(-1), disabled(false) {}
    bool HasFields() const { return npc >= 0 || x >= 0 || y >= 0 || count >= 0 || range >= 0 || respawn >= 0; }
    bool Any() const { return disabled || HasFields(); }
};

struct ExtraPoint
{
    int id, npc, x, y;
    int count, range, respawn;
    int enabled;
};

struct GlobalCfg
{
    int enabled;
    int default_count;
    int default_range;
    int default_respawn;
    int max_count;
    int max_range;
    int max_total_alive;
};

struct Knobs
{
    int count, range, respawn;
    int npc, x, y;
    bool any;
    Knobs() : count(-1), range(-1), respawn(-1), npc(-1), x(-1), y(-1), any(false) {}
};

std::string g_auditDir;
std::string g_mapKey;
std::string g_overlayPath;
std::string g_backupDir;
std::string g_globalPath;
std::string g_globalBackupDir;

bool g_ready = false;
int g_baseCount = 0;
int g_w = 0, g_h = 0;
std::vector<BaseSnap> g_base;
std::map<int, BaseOverride> g_baseOverride;
std::vector<ExtraPoint> g_extra;
int g_nextId = kFirstCustomId;
GlobalCfg g_global = {1, 1, 0, 60, 20, 10, 480};

std::vector<char> g_managedBase;          // per base index: driven by gmspawn::Tick
std::vector<unsigned int> g_nextDue;      // per slot: earliest next spawn time (global_time ms)
std::vector<char> g_killScheduled;        // per slot: OnNpcKilled already set due

std::vector<std::string> g_undoFiles;
int g_undoSeq = 0;
std::vector<std::string> g_globalUndoFiles;
int g_globalUndoSeq = 0;

void Trace(const char *fmt, ...)
{
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    MyLog(LOG_IMPORTANT, "GmSpawn: %s", buf);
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
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

std::string DirName(const std::string &path)
{
    size_t n = path.find_last_of("\\/");
    return n == std::string::npos ? std::string() : path.substr(0, n);
}

void TrimCR(std::string &s)
{
    while (!s.empty() && (s[s.size() - 1] == '\r' || s[s.size() - 1] == '\n' ||
                          s[s.size() - 1] == ' ' || s[s.size() - 1] == '\t'))
        s.resize(s.size() - 1);
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    if (i) s.erase(0, i);
}

std::vector<std::string> SplitWS(const std::string &s)
{
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string t;
    while (iss >> t) out.push_back(t);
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
    return got == (size_t)n;
}

bool WriteTextFile(const std::string &path, const std::string &text)
{
    EnsureDir(DirName(path));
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

bool FileExists(const std::string &path)
{
    DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool IsProtectedIndex(int idx)
{
    if (idx >= 18 && idx <= 24) return true;     // guards 18-20, functional NPCs 21-24
    if (idx >= 71 && idx <= 80) return true;     // shops / event NPCs
    if (idx >= 92 && idx <= 95) return true;     // training dummies (NPC_AdjustPosition special)
    return false;
}

bool IsEditableTemplate(int idx)
{
    if (idx < 1 || idx >= Num_Of_NPC_Generation) return false; // row 0 is unused
    if (IsProtectedIndex(idx)) return false;
    const NPC_Generation &t = NPC_Gen_Ref[idx];
    if (t.SprNO == 0) return false;              // row not loaded
    if (t.nAppearType != 0) return false;        // boss / phase-appear template
    return t.nNpcRace == HOBBIT || t.nNpcRace == DWARF ||
           t.nNpcRace == ANIMAL || t.nNpcRace == NORM_MON;
}

bool IsBaseEditable(int idx)
{
    if (idx < 0 || idx >= g_baseCount) return false;
    if (g_base[idx].eventno > 0) return false;   // talk / quest script point
    return IsEditableTemplate(g_base[idx].npcindex);
}

int EffCountBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.count >= 0) return it->second.count;
    int m = g_base[idx].maxno;
    return m > 0 ? m : 1;
}

int EffRangeBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.range >= 0) return it->second.range;
    // Legacy: random +-3 only when maxno > 1.
    return g_base[idx].maxno > 1 ? 3 : 0;
}

int EffRespawnBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.respawn >= 0) return it->second.respawn;
    return 0;
}

int EffNpcBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.npc >= 0) return it->second.npc;
    return g_base[idx].npcindex;
}

int EffXBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.x >= 0) return it->second.x;
    return g_base[idx].x;
}

int EffYBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.y >= 0) return it->second.y;
    return g_base[idx].y;
}

bool EffEnabledBase(int idx)
{
    if (!g_global.enabled) return true;
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    if (it != g_baseOverride.end() && it->second.disabled) return false;
    return true;
}

bool EffEditedBase(int idx)
{
    std::map<int, BaseOverride>::const_iterator it = g_baseOverride.find(idx);
    return it != g_baseOverride.end() && it->second.Any();
}

bool EffEnabledExtra(const ExtraPoint &e)
{
    return g_global.enabled && e.enabled != 0;
}

bool IsExtraEnabled(int idx)
{
    return idx >= 0 && idx < (int)g_extra.size() && EffEnabledExtra(g_extra[idx]);
}

long long TotalFor(const std::map<int, BaseOverride> &ov, const std::vector<ExtraPoint> &extra)
{
    long long sum = 0;
    for (int i = 0; i < g_baseCount; ++i)
    {
        bool en = true;
        int c = g_base[i].maxno > 0 ? g_base[i].maxno : 1;
        if (g_global.enabled)
        {
            std::map<int, BaseOverride>::const_iterator it = ov.find(i);
            if (it != ov.end())
            {
                if (it->second.disabled) en = false;
                if (it->second.count >= 0) c = it->second.count;
            }
        }
        if (en) sum += c;
    }
    if (g_global.enabled)
    {
        for (size_t i = 0; i < extra.size(); ++i)
            if (extra[i].enabled) sum += extra[i].count;
    }
    return sum;
}

long long CurrentTotal()
{
    return TotalFor(g_baseOverride, g_extra);
}

// ---------------------------------------------------------------------------
// Overlay text building / parsing
// ---------------------------------------------------------------------------

std::string BuildGlobalText(const GlobalCfg &g)
{
    char b[256];
    snprintf(b, sizeof(b), "enabled=%d\ndefault_count=%d\ndefault_range=%d\ndefault_respawn=%d\n"
                 "max_count=%d\nmax_range=%d\nmax_total_alive=%d\n",
             g.enabled, g.default_count, g.default_range, g.default_respawn,
             g.max_count, g.max_range, g.max_total_alive);
    return std::string("#GMSPAWN-G1\n") + b;
}

std::string BuildOverlayText()
{
    std::ostringstream os;
    os << "#GMSPAWN1\n";
    os << "S N " << g_nextId << "\n";
    for (std::map<int, BaseOverride>::const_iterator it = g_baseOverride.begin();
         it != g_baseOverride.end(); ++it)
    {
        if (it->first < 0 || it->first >= g_baseCount) continue;
        const BaseOverride &o = it->second;
        if (o.disabled) os << "S D " << it->first << "\n";
        if (o.HasFields())
        {
            os << "S B " << it->first;
            if (o.npc >= 0) os << " npc=" << o.npc;
            if (o.x >= 0) os << " x=" << o.x;
            if (o.y >= 0) os << " y=" << o.y;
            if (o.count >= 0) os << " count=" << o.count;
            if (o.range >= 0) os << " range=" << o.range;
            if (o.respawn >= 0) os << " respawn=" << o.respawn;
            os << "\n";
        }
    }
    for (size_t i = 0; i < g_extra.size(); ++i)
    {
        const ExtraPoint &e = g_extra[i];
        os << "S A " << e.id << " " << e.npc << " " << e.x << " " << e.y
           << " count=" << e.count << " range=" << e.range << " respawn=" << e.respawn
           << " enabled=" << (e.enabled ? 1 : 0) << "\n";
    }
    return os.str();
}

void SetGlobalDefaults(GlobalCfg &g)
{
    g.enabled = 1;
    g.default_count = 1;
    g.default_range = 0;
    g.default_respawn = 60;
    g.max_count = 20;
    g.max_range = 10;
    g.max_total_alive = 480;
}

// Returns true when the candidate value was accepted.
bool ValidateGlobal(GlobalCfg &g)
{
    if (g.enabled != 0 && g.enabled != 1) return false;
    if (g.max_count < 1 || g.max_count > 20) return false;
    if (g.max_range < 0 || g.max_range > 10) return false;
    if (g.max_total_alive < 1 || g.max_total_alive > 480) return false;
    if (g.default_count < 1 || g.default_count > g.max_count) return false;
    if (g.default_range < 0 || g.default_range > g.max_range) return false;
    if (g.default_respawn < 5 || g.default_respawn > 3600) return false;
    return true;
}

bool ParseGlobalKV(const std::vector<std::string> &tok, size_t from, GlobalCfg &g)
{
    for (size_t i = from; i < tok.size(); ++i)
    {
        size_t eq = tok[i].find('=');
        if (eq == std::string::npos) return false;
        std::string k = tok[i].substr(0, eq), v = tok[i].substr(eq + 1);
        int n = 0;
        if (!ParseInt(v, n)) return false;
        if (k == "enabled") g.enabled = n;
        else if (k == "default_count") g.default_count = n;
        else if (k == "default_range") g.default_range = n;
        else if (k == "default_respawn") g.default_respawn = n;
        else if (k == "max_count") g.max_count = n;
        else if (k == "max_range") g.max_range = n;
        else if (k == "max_total_alive") g.max_total_alive = n;
        else return false;
    }
    return true;
}

bool LoadGlobalFromDisk()
{
    SetGlobalDefaults(g_global);
    std::string text;
    if (!ReadTextFile(g_globalPath, text)) return false;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line))
    {
        TrimCR(line);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> tok = SplitWS(line);
        if (tok.empty()) continue;
        GlobalCfg cand = g_global;
        if (ParseGlobalKV(tok, 0, cand) && ValidateGlobal(cand)) g_global = cand;
        else Trace("ignored bad global line: %s", line.c_str());
    }
    return true;
}

bool ParseKnobs(const std::vector<std::string> &tok, size_t from, Knobs &k, std::string &err,
                bool requireAny, bool allowGeometry)
{
    for (size_t i = from; i < tok.size(); ++i)
    {
        size_t eq = tok[i].find('=');
        if (eq == std::string::npos) { err = "bad field " + tok[i]; return false; }
        std::string key = tok[i].substr(0, eq), val = tok[i].substr(eq + 1);
        int v = 0;
        if (!ParseInt(val, v)) { err = "bad number " + tok[i]; return false; }
        if (key == "count")
        {
            if (v < 1 || v > g_global.max_count) { err = "count out of range"; return false; }
            k.count = v; k.any = true;
        }
        else if (key == "range")
        {
            if (v < 0 || v > g_global.max_range) { err = "range out of range"; return false; }
            k.range = v; k.any = true;
        }
        else if (key == "respawn")
        {
            if (v < 5 || v > 3600) { err = "respawn out of range (5..3600)"; return false; }
            k.respawn = v; k.any = true;
        }
        else if (key == "enabled")
        {
            // Custom S A lines carry enabled=0|1; ParseOverlayText parses it separately.
            // Accept it here so the shared knob parser does not reject the line.
            if (v != 0 && v != 1) { err = "enabled must be 0 or 1"; return false; }
        }
        else if (allowGeometry && key == "npc")
        {
            if (!IsEditableTemplate(v)) { err = "template is not editable"; return false; }
            k.npc = v; k.any = true;
        }
        else if (allowGeometry && key == "x")
        {
            if (v < 0 || v >= g_w) { err = "x outside map"; return false; }
            k.x = v; k.any = true;
        }
        else if (allowGeometry && key == "y")
        {
            if (v < 0 || v >= g_h) { err = "y outside map"; return false; }
            k.y = v; k.any = true;
        }
        else { err = "unknown field " + key; return false; }
    }
    if (requireAny && !k.any) { err = "no fields"; return false; }
    return true;
}

bool ParseOverlayText(const std::string &text)
{
    g_baseOverride.clear();
    g_extra.clear();
    g_nextId = kFirstCustomId;
    std::set<int> seenIds;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line))
    {
        TrimCR(line);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> tok = SplitWS(line);
        if (tok.size() < 2 || tok[0] != "S") continue;
        const std::string &kind = tok[1];
        if (kind == "N" && tok.size() >= 3)
        {
            int n = 0;
            if (ParseInt(tok[2], n) && n >= kFirstCustomId) g_nextId = n;
            continue;
        }
        if (kind == "D" && tok.size() >= 3)
        {
            int idx = 0;
            if (!ParseInt(tok[2], idx) || idx < 0 || idx >= g_baseCount || !IsBaseEditable(idx))
            {
                Trace("ignored spawn disable for invalid/protected base index: %s", line.c_str());
                continue;
            }
            g_baseOverride[idx].disabled = true;
            continue;
        }
        if (kind == "B" && tok.size() >= 3)
        {
            int idx = 0;
            if (!ParseInt(tok[2], idx) || idx < 0 || idx >= g_baseCount || !IsBaseEditable(idx))
            {
                Trace("ignored spawn override for invalid/protected base index: %s", line.c_str());
                continue;
            }
            Knobs k;
            std::string err;
            if (!ParseKnobs(tok, 3, k, err, true, true))
            {
                Trace("ignored bad spawn override: %s (%s)", line.c_str(), err.c_str());
                continue;
            }
            BaseOverride &o = g_baseOverride[idx];
            if (k.npc >= 0) o.npc = k.npc;
            if (k.x >= 0) o.x = k.x;
            if (k.y >= 0) o.y = k.y;
            if (k.count >= 0) o.count = k.count;
            if (k.range >= 0) o.range = k.range;
            if (k.respawn >= 0) o.respawn = k.respawn;
            continue;
        }
        if (kind == "A" && tok.size() >= 6)
        {
            ExtraPoint e;
            if (!ParseInt(tok[2], e.id) || !ParseInt(tok[3], e.npc) || !ParseInt(tok[4], e.x) ||
                !ParseInt(tok[5], e.y))
            {
                Trace("ignored bad custom spawn header: %s", line.c_str());
                continue;
            }
            if (e.id < kFirstCustomId || seenIds.find(e.id) != seenIds.end())
            {
                Trace("ignored duplicate/invalid custom spawn id: %s", line.c_str());
                continue;
            }
            if (!IsEditableTemplate(e.npc) || e.x < 0 || e.y < 0 || e.x >= g_w || e.y >= g_h)
            {
                Trace("ignored custom spawn with invalid template/coords: %s", line.c_str());
                continue;
            }
            Knobs k;
            std::string err;
            if (!ParseKnobs(tok, 6, k, err, false, false))
            {
                Trace("ignored bad custom spawn fields: %s (%s)", line.c_str(), err.c_str());
                continue;
            }
            e.count = k.count >= 0 ? k.count : g_global.default_count;
            e.range = k.range >= 0 ? k.range : g_global.default_range;
            e.respawn = k.respawn >= 0 ? k.respawn : g_global.default_respawn;
            e.enabled = 1;
            for (size_t i = 6; i < tok.size(); ++i)
            {
                if (tok[i].compare(0, 8, "enabled=") == 0)
                {
                    int en = 0;
                    if (ParseInt(tok[i].substr(8), en)) e.enabled = en ? 1 : 0;
                }
            }
            seenIds.insert(e.id);
            g_extra.push_back(e);
            if (e.id + 1 > g_nextId) g_nextId = e.id + 1;
            continue;
        }
        Trace("ignored unknown spawn overlay line: %s", line.c_str());
    }
    std::sort(g_extra.begin(), g_extra.end(),
              [](const ExtraPoint &a, const ExtraPoint &b) { return a.id < b.id; });
    for (size_t i = 0; i < g_extra.size(); ++i)
    {
        if (g_extra[i].id + 1 > g_nextId) g_nextId = g_extra[i].id + 1;
    }
    if (g_nextId < kFirstCustomId) g_nextId = kFirstCustomId;
    return true;
}

void ScanUndoFiles(const std::string &dir, std::vector<std::string> &files, int &seq)
{
    files.clear();
    seq = 0;
    WIN32_FIND_DATAA fd;
    std::string pat = dir + "\\undo-*.txt";
    HANDLE h = FindFirstFileA(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            std::string name = fd.cFileName;
            if (name.size() > 11)
            {
                files.push_back(name);
                int n = atoi(name.substr(5, name.size() - 9).c_str());
                if (n > seq) seq = n;
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(files.begin(), files.end());
}

bool PushUndoTo(const std::string &dir, std::vector<std::string> &files, int &seq,
                const std::string &text, int maxKeep)
{
    if (!EnsureDir(dir)) return false;
    if ((int)files.size() > maxKeep)
    {
        DeleteFileA((dir + "\\" + files.front()).c_str());
        files.erase(files.begin());
    }
    int n = ++seq;
    char name[64];
    snprintf(name, sizeof(name), "undo-%05d.txt", n);
    if (!WriteTextFile(dir + "\\" + name, text)) return false;
    files.push_back(name);
    return true;
}

bool SaveOverlay()
{
    return WriteTextFile(g_overlayPath, BuildOverlayText());
}

// ---------------------------------------------------------------------------
// Runtime sync: stable slots + legacy skip + targeted respawn
// ---------------------------------------------------------------------------

bool SafeFreeTile(int x, int y)
{
    if (x < 0 || y < 0 || x >= g_w || y >= g_h) return false;
    if (TileMap[x][y].attr_dont) return false;
    if (TileMap[x][y].occupied) return false;
    return true;
}

// Bounds-safe equivalent of NPC_AdjustPosition() for overlay points.  The
// original searches +-2 around the requested tile but FreeTile() dereferences
// TileMap before its own bounds checks; we validate first.
bool PickFreeTile(int *px, int *py)
{
    int ax = *px, ay = *py;
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            const int cx[4] = { ax + i, ax + i, ax - i, ax - i };
            const int cy[4] = { ay + j, ay - j, ay + j, ay - j };
            for (int k = 0; k < 4; ++k)
            {
                if (SafeFreeTile(cx[k], cy[k]))
                {
                    *px = cx[k];
                    *py = cy[k];
                    return true;
                }
            }
        }
    }
    return false;
}

bool PickSpawnPos(int baseX, int baseY, int range, int *px, int *py)
{
    int x = baseX, y = baseY;
    if (range > 0)
    {
        int span = range * 2 + 1;
        x = baseX - range + (rand() % span);
        y = baseY - range + (rand() % span);
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= g_w) x = g_w - 1;
    if (y >= g_h) y = g_h - 1;
    if (!PickFreeTile(&x, &y)) return false;
    *px = x;
    *py = y;
    return true;
}

void ClearManagedNpcs(const std::vector<char> &oldManaged, const std::vector<char> &newManaged)
{
    for (int i = MAX_NPC_LIST - 1; i >= NPC_LIST_START; --i)
    {
        CHARLIST *n = &NPCList[i];
        if (n->bAlive == REMOVE_) continue;
        if (n->generationtype != GT_SKB_FILE) continue;
        int gp = n->generationpos;
        if (gp < 0) continue;
        bool drop = false;
        if (gp >= g_baseCount) drop = true; // custom slot (old or new)
        else if (gp < g_baseCount && (oldManaged[gp] || newManaged[gp])) drop = true;
        if (drop) DeleteNpc(i);
    }
    for (int i = 0; i < g_baseCount; ++i)
    {
        if ((i < (int)oldManaged.size() && oldManaged[i]) ||
            (i < (int)newManaged.size() && newManaged[i]))
            NPCgeneratePosition[i].curnpc = 0;
    }
}

void RebuildPlan(bool fillNow);

// Forward declarations for helpers used by RebuildPlan.
int EffectiveRespawnSlot(int slot);

void FillSlotImpl(int slot)
{
    int npc = 0, bx = 0, by = 0, count = 0, range = 0;
    if (slot < g_baseCount)
    {
        if (!IsBaseEditable(slot) && !g_managedBase[slot]) return;
        if (!EffEnabledBase(slot)) return;
        npc = EffNpcBase(slot);
        bx = EffXBase(slot);
        by = EffYBase(slot);
        count = EffCountBase(slot);
        range = EffRangeBase(slot);
    }
    else
    {
        int k = slot - g_baseCount;
        if (k < 0 || k >= (int)g_extra.size()) return;
        const ExtraPoint &e = g_extra[k];
        if (!EffEnabledExtra(e)) return;
        npc = e.npc; bx = e.x; by = e.y; count = e.count; range = e.range;
    }
    if (count <= 0) return;
    // Never fill disabled/managed slots through the legacy path.
    int guard = 0;
    while (NPCgeneratePosition[slot].curnpc < count && guard++ < 32)
    {
        int id = GetAliveNPCList();
        if (id < 0) return;
        int x = bx, y = by;
        if (!PickSpawnPos(bx, by, range, &x, &y))
        {
            g_nextDue[slot] = global_time + 1000;
            return;
        }
        int ev = -1;
        if (slot < g_baseCount) ev = g_base[slot].eventno > 0 ? -1 : g_base[slot].eventno;
        if (NPC_Create(id, npc, x, y, ev, slot, GT_SKB_FILE) <= 0)
        {
            g_nextDue[slot] = global_time + 1000;
            return;
        }
        g_nextDue[slot] = 0;
        g_killScheduled[slot] = 0;
    }
}

void RebuildPlan(bool fillNow)
{
    if (g_w <= 0 || g_h <= 0) return;
    std::vector<char> newManaged(g_baseCount, 0);
    for (int i = 0; i < g_baseCount; ++i)
    {
        if (!IsBaseEditable(i)) continue;
        if (!g_global.enabled) continue;
        if (EffEditedBase(i)) newManaged[i] = 1;
    }
    std::vector<char> oldManaged = g_managedBase;
    if ((int)oldManaged.size() != g_baseCount) oldManaged.assign(g_baseCount, 0);
    ClearManagedNpcs(oldManaged, newManaged);
    g_managedBase = newManaged;
    g_nextDue.assign(kMaxSlots, 0);
    g_killScheduled.assign(kMaxSlots, 0);

    int nbase = g_baseCount;
    int usable = (int)g_extra.size();
    if (nbase + usable > kMaxSlots) usable = kMaxSlots - nbase;
    if (usable < 0) usable = 0;
    for (int k = 0; k < usable; ++k)
    {
        int slot = nbase + k;
        sNPCgeneratePosition &g = NPCgeneratePosition[slot];
        g.curnpc = 0;
        g.npcindex = (short)g_extra[k].npc;
        g.eventno = -1;
        g.x = (short)g_extra[k].x;
        g.y = (short)g_extra[k].y;
        g.maxno = (short)g_extra[k].count;
    }
    NPCgeneratePositionMax = nbase + usable;

    if (fillNow)
    {
        for (int i = 0; i < g_baseCount; ++i)
            if (g_managedBase[i]) FillSlotImpl(i);
        for (int k = 0; k < usable; ++k)
            if (EffEnabledExtra(g_extra[k])) FillSlotImpl(nbase + k);
    }
}

int EffectiveRespawnSlot(int slot)
{
    if (slot < 0 || slot >= kMaxSlots) return 0;
    if (slot < g_baseCount) return EffRespawnBase(slot);
    int k = slot - g_baseCount;
    if (k < 0 || k >= (int)g_extra.size()) return 0;
    return g_extra[k].respawn;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

bool IsReady() { return g_ready; }

bool IsManagedSlot(int arrayIndex)
{
    if (arrayIndex < 0 || arrayIndex >= kMaxSlots) return false;
    if (arrayIndex < g_baseCount)
        return arrayIndex < (int)g_managedBase.size() && g_managedBase[arrayIndex] != 0;
    return arrayIndex >= g_baseCount && arrayIndex < g_baseCount + (int)g_extra.size();
}

void OnNpcKilled(void *npc)
{
    if (!g_ready || !npc) return;
    CHARLIST *d = (CHARLIST *)npc;
    if (d->generationtype != GT_SKB_FILE) return;
    int slot = d->generationpos;
    if (slot < 0 || slot >= kMaxSlots) return;
    if (!IsManagedSlot(slot)) return;
    int resp = EffectiveRespawnSlot(slot);
    if (resp <= 0) return;
    g_nextDue[slot] = global_time + (unsigned int)resp * 1000u;
    g_killScheduled[slot] = 1;
    if (d->deadcount > 2) d->deadcount = 2;
}

void OnGenerationRemoved(int arrayIndex)
{
    if (!g_ready || arrayIndex < 0 || arrayIndex >= kMaxSlots) return;
    if (!IsManagedSlot(arrayIndex)) return;
    if (g_killScheduled[arrayIndex])
    {
        g_killScheduled[arrayIndex] = 0;
        return;
    }
    int resp = EffectiveRespawnSlot(arrayIndex);
    unsigned int due = global_time + (resp > 0 ? (unsigned int)resp * 1000u : 10000u);
    if (g_nextDue[arrayIndex] < due) g_nextDue[arrayIndex] = due;
}

void Tick()
{
    if (!g_ready || g_baseCount <= 0) return;
    for (int i = 0; i < g_baseCount; ++i)
    {
        if (!g_managedBase[i]) continue;
        if (!EffEnabledBase(i)) continue;
        if (NPCgeneratePosition[i].curnpc >= EffCountBase(i)) continue;
        if (g_nextDue[i] > global_time) continue;
        FillSlotImpl(i);
    }
    int nbase = g_baseCount;
    for (int k = 0; k < (int)g_extra.size(); ++k)
    {
        int slot = nbase + k;
        if (slot >= kMaxSlots) break;
        const ExtraPoint &e = g_extra[k];
        if (!EffEnabledExtra(e)) continue;
        if (NPCgeneratePosition[slot].curnpc >= e.count) continue;
        if (g_nextDue[slot] > global_time) continue;
        FillSlotImpl(slot);
    }
}

std::string BuildSyncText()
{
    std::ostringstream os;
    os << "V 1\n";
    os << "G " << g_global.enabled << " " << g_global.default_count << " "
       << g_global.default_range << " " << g_global.default_respawn << " "
       << g_global.max_count << " " << g_global.max_range << " "
       << g_global.max_total_alive << "\n";
    os << "C " << g_baseCount << " " << (int)g_extra.size() << " " << g_nextId << "\n";
    for (int i = 0; i < g_baseCount; ++i)
    {
        os << "P " << i << " " << EffNpcBase(i) << " " << EffXBase(i) << " "
           << EffYBase(i) << " " << EffCountBase(i) << " " << EffRangeBase(i) << " "
           << EffRespawnBase(i) << " " << (EffEnabledBase(i) ? 1 : 0) << " "
           << (IsBaseEditable(i) ? 1 : 0) << " 0 " << (EffEditedBase(i) ? 1 : 0) << "\n";
    }
    for (size_t i = 0; i < g_extra.size(); ++i)
    {
        const ExtraPoint &e = g_extra[i];
        os << "P " << e.id << " " << e.npc << " " << e.x << " " << e.y << " "
           << e.count << " " << e.range << " " << e.respawn << " "
           << (EffEnabledExtra(e) ? 1 : 0) << " 1 1 1\n";
    }
    os << "E\n";
    return os.str();
}

bool LoadAtStartup(const std::string &auditDir)
{
    g_ready = false;
    g_auditDir = auditDir;
    g_mapKey = LowerKey(MapName);
    g_overlayPath = std::string(GameServerDataPath) + "\\gm-spawn-overlay\\" + g_mapKey + ".gm-spawn.txt";
    g_globalPath = std::string(GameServerDataPath) + "\\gm-spawn-overlay\\_spawn-global.gm-spawn.txt";
    g_backupDir = g_auditDir + "\\gm-spawn-backups\\" + g_mapKey;
    g_globalBackupDir = g_auditDir + "\\gm-spawn-backups\\_global";
    EnsureDir(std::string(GameServerDataPath) + "\\gm-spawn-overlay");
    EnsureDir(g_auditDir + "\\gm-spawn-backups");
    EnsureDir(g_backupDir);
    EnsureDir(g_globalBackupDir);

    g_w = g_Map.file.wWidth;
    g_h = g_Map.file.wHeight;
    g_baseCount = NPCgeneratePositionMax;
    if (g_baseCount < 0) g_baseCount = 0;
    if (g_baseCount > kMaxSlots) g_baseCount = kMaxSlots;
    g_base.clear();
    g_base.reserve(g_baseCount);
    for (int i = 0; i < g_baseCount; ++i)
    {
        BaseSnap b;
        b.npcindex = NPCgeneratePosition[i].npcindex;
        b.x = NPCgeneratePosition[i].x;
        b.y = NPCgeneratePosition[i].y;
        b.eventno = NPCgeneratePosition[i].eventno;
        b.maxno = NPCgeneratePosition[i].maxno;
        if (b.maxno <= 0) b.maxno = 1;
        g_base.push_back(b);
    }
    g_managedBase.assign(g_baseCount, 0);
    g_nextDue.assign(kMaxSlots, 0);
    g_killScheduled.assign(kMaxSlots, 0);
    g_baseOverride.clear();
    g_extra.clear();
    g_nextId = kFirstCustomId;
    g_undoFiles.clear();
    g_undoSeq = 0;
    g_globalUndoFiles.clear();
    g_globalUndoSeq = 0;

    LoadGlobalFromDisk();
    ScanUndoFiles(g_backupDir, g_undoFiles, g_undoSeq);
    ScanUndoFiles(g_globalBackupDir, g_globalUndoFiles, g_globalUndoSeq);

    std::string text;
    if (ReadTextFile(g_overlayPath, text)) ParseOverlayText(text);
    g_ready = true;
    RebuildPlan(false);
    Trace("loaded spawn overlay map=%s key=%s size=%dx%d base=%d custom=%d overrides=%d globalEnabled=%d nextId=%d",
          MapName, g_mapKey.c_str(), g_w, g_h, g_baseCount, (int)g_extra.size(),
          (int)g_baseOverride.size(), g_global.enabled, g_nextId);
    return true;
}

bool ApplyGlobal(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "spawn editor not ready"; return false; }
    std::string p = payload;
    TrimCR(p);
    std::vector<std::string> tok = SplitWS(p);
    if (tok.empty()) { msg = "empty spawn global payload"; return false; }
    GlobalCfg cand = g_global;
    if (!ParseGlobalKV(tok, 0, cand) || !ValidateGlobal(cand))
    {
        msg = "bad global value (ranges: enabled 0/1, count 1..20, range 0..10, respawn 5..3600, total 1..480)";
        return false;
    }
    if (!EnsureDir(g_globalBackupDir) ||
        !PushUndoTo(g_globalBackupDir, g_globalUndoFiles, g_globalUndoSeq, BuildGlobalText(g_global), kMaxGlobalUndo))
    {
        msg = "global backup failed";
        return false;
    }
    if (!WriteTextFile(g_globalPath, BuildGlobalText(cand)))
    {
        msg = "global write failed";
        return false;
    }
    g_global = cand;
    RebuildPlan(true);
    char b[256];
    snprintf(b, sizeof(b), "enabled=%d default_count=%d default_range=%d default_respawn=%d max_count=%d max_range=%d max_total_alive=%d",
             g_global.enabled, g_global.default_count, g_global.default_range, g_global.default_respawn,
             g_global.max_count, g_global.max_range, g_global.max_total_alive);
    args = p.substr(0, 200);
    detail = b;
    msg = "spawn global updated";
    Trace("global updated %s", b);
    return true;
}

namespace
{

bool LoadOverlayTextIntoState(const std::string &text, bool fillNow)
{
    if (!ParseOverlayText(text)) return false;
    RebuildPlan(fillNow);
    return true;
}

bool DoRevert(const std::string &which, std::string &msg, std::string &args, std::string &detail)
{
    if (which == "all")
    {
        for (size_t i = 0; i < g_undoFiles.size(); ++i)
            DeleteFileA((g_backupDir + "\\" + g_undoFiles[i]).c_str());
        g_undoFiles.clear();
        g_undoSeq = 0;
        g_baseOverride.clear();
        g_extra.clear();
        g_nextId = kFirstCustomId;
        RebuildPlan(true);
        SaveOverlay();
        args = "all";
        detail = "restored original spawn state";
        msg = "spawn all reverted";
        Trace("revert all");
        return true;
    }
    if (which == "last")
    {
        args = "last";
        if (g_undoFiles.empty())
        {
            msg = "no undo snapshot";
            detail = "nothing to undo";
            return true;
        }
        std::string name = g_undoFiles.back();
        std::string text;
        if (!ReadTextFile(g_backupDir + "\\" + name, text))
        {
            msg = "undo file read failed";
            return false;
        }
        if (!LoadOverlayTextIntoState(text, true))
        {
            msg = "undo reload failed";
            return false;
        }
        g_undoFiles.pop_back();
        DeleteFileA((g_backupDir + "\\" + name).c_str());
        SaveOverlay();
        detail = "restored " + name + " undo_left=" + std::to_string((int)g_undoFiles.size());
        msg = "spawn last reverted";
        Trace("revert last %s", name.c_str());
        return true;
    }
    msg = "bad revert target";
    return false;
}

} // namespace

bool ApplyMutation(const std::string &payload, std::string &msg, std::string &args, std::string &detail)
{
    if (!g_ready) { msg = "spawn editor not ready"; return false; }
    std::string p = payload;
    TrimCR(p);
    std::vector<std::string> tok = SplitWS(p);
    if (tok.empty()) { msg = "empty spawn payload"; return false; }
    const std::string cmd = tok[0];
    args = p.substr(0, 180);

    if (cmd == "revert")
    {
        if (tok.size() < 2) { msg = "revert last|all"; return false; }
        return DoRevert(tok[1], msg, args, detail);
    }

    // Work on copies so a failed validation/write leaves runtime state intact.
    std::map<int, BaseOverride> newBase = g_baseOverride;
    std::vector<ExtraPoint> newExtra = g_extra;
    int newNext = g_nextId;
    const long long oldTotal = CurrentTotal();
    std::string opDetail = cmd;

    if (cmd == "base" || cmd == "baseoff" || cmd == "baseon" || cmd == "basereset")
    {
        if (tok.size() < 2) { msg = "missing base index"; return false; }
        int idx = 0;
        if (!ParseInt(tok[1], idx) || idx < 0 || idx >= g_baseCount)
        {
            msg = "bad base index";
            return false;
        }
        if (!IsBaseEditable(idx)) { msg = "point is protected"; return false; }
        if (cmd == "basereset")
        {
            newBase.erase(idx);
        }
        else if (cmd == "baseoff")
        {
            newBase[idx].disabled = true;
        }
        else if (cmd == "baseon")
        {
            newBase[idx].disabled = false;
            if (!newBase[idx].Any()) newBase.erase(idx);
        }
        else // base: npc=/x=/y= (template or coordinate override) + count/range/respawn
        {
            Knobs k;
            std::string err;
            if (!ParseKnobs(tok, 2, k, err, true, true)) { msg = err; return false; }
            BaseOverride &o = newBase[idx];
            if (k.npc >= 0) o.npc = k.npc;
            if (k.x >= 0) o.x = k.x;
            if (k.y >= 0) o.y = k.y;
            if (k.count >= 0) o.count = k.count;
            if (k.range >= 0) o.range = k.range;
            if (k.respawn >= 0) o.respawn = k.respawn;
        }
        const long long newTotal = TotalFor(newBase, newExtra);
        if (newTotal > g_global.max_total_alive && newTotal > oldTotal)
        {
            msg = "total alive limit exceeded";
            return false;
        }
        if (!PushUndoTo(g_backupDir, g_undoFiles, g_undoSeq, BuildOverlayText(), kMaxUndo))
        {
            msg = "backup failed";
            return false;
        }
        g_baseOverride = newBase;
        if (!SaveOverlay()) { msg = "spawn overlay write failed"; return false; }
        RebuildPlan(true);
        char b[200];
        snprintf(b, sizeof(b), "base=%d overrides=%d custom=%d total=%lld",
                 g_baseCount, (int)g_baseOverride.size(), (int)g_extra.size(), CurrentTotal());
        detail = b;
        msg = "spawn " + p.substr(0, 120);
        Trace("op %s ok (%s)", p.c_str(), b);
        return true;
    }

    if (cmd == "add")
    {
        if (tok.size() < 4) { msg = "add npc x y [count= range= respawn=]"; return false; }
        ExtraPoint e;
        if (!ParseInt(tok[1], e.npc) || !ParseInt(tok[2], e.x) || !ParseInt(tok[3], e.y))
        {
            msg = "bad add numbers";
            return false;
        }
        if (!IsEditableTemplate(e.npc)) { msg = "template is not editable"; return false; }
        if (e.x < 0 || e.y < 0 || e.x >= g_w || e.y >= g_h) { msg = "point outside map"; return false; }
        Knobs k;
        std::string err;
        if (!ParseKnobs(tok, 4, k, err, false, false)) { msg = err; return false; }
        e.count = k.count >= 0 ? k.count : g_global.default_count;
        e.range = k.range >= 0 ? k.range : g_global.default_range;
        e.respawn = k.respawn >= 0 ? k.respawn : g_global.default_respawn;
        e.enabled = 1;
        if (e.count < 1 || e.count > g_global.max_count || e.range < 0 || e.range > g_global.max_range ||
            e.respawn < 5 || e.respawn > 3600)
        {
            msg = "add values out of range";
            return false;
        }
        if ((int)newExtra.size() >= kMaxCustomPoints) { msg = "too many custom points"; return false; }
        if (g_baseCount + (int)newExtra.size() + 1 > kMaxSlots) { msg = "spawn slot limit reached"; return false; }
        e.id = newNext;
        if (e.id < kFirstCustomId) e.id = kFirstCustomId;
        newExtra.push_back(e);
        newNext = e.id + 1;
        const long long newTotal = TotalFor(newBase, newExtra);
        if (newTotal > g_global.max_total_alive && newTotal > oldTotal)
        {
            msg = "total alive limit exceeded";
            return false;
        }
        if (!PushUndoTo(g_backupDir, g_undoFiles, g_undoSeq, BuildOverlayText(), kMaxUndo))
        {
            msg = "backup failed";
            return false;
        }
        g_extra = newExtra;
        g_nextId = newNext;
        if (!SaveOverlay()) { msg = "spawn overlay write failed"; return false; }
        RebuildPlan(true);
        char b[200];
        snprintf(b, sizeof(b), "added id=%d npc=%d x=%d y=%d count=%d range=%d respawn=%d total=%lld",
                 e.id, e.npc, e.x, e.y, e.count, e.range, e.respawn, CurrentTotal());
        detail = b;
        char m[200];
        snprintf(m, sizeof(m), "spawn added id=%d", e.id);
        msg = m;
        Trace("op add ok (%s)", b);
        return true;
    }

    if (cmd == "set" || cmd == "disable" || cmd == "enable" || cmd == "del")
    {
        if (tok.size() < 2) { msg = "missing custom id"; return false; }
        int id = 0;
        if (!ParseInt(tok[1], id) || id < kFirstCustomId) { msg = "base point: use base/baseoff/basereset"; return false; }
        int at = -1;
        for (size_t i = 0; i < newExtra.size(); ++i)
            if (newExtra[i].id == id) { at = (int)i; break; }
        if (at < 0) { msg = "spawn point not found"; return false; }
        if (cmd == "del")
        {
            newExtra.erase(newExtra.begin() + at);
        }
        else if (cmd == "disable")
        {
            newExtra[at].enabled = 0;
        }
        else if (cmd == "enable")
        {
            newExtra[at].enabled = 1;
        }
        else
        {
            Knobs k;
            std::string err;
            if (!ParseKnobs(tok, 2, k, err, true, true)) { msg = err; return false; }
            if (k.npc >= 0) newExtra[at].npc = k.npc;
            if (k.x >= 0) newExtra[at].x = k.x;
            if (k.y >= 0) newExtra[at].y = k.y;
            if (k.count >= 0) newExtra[at].count = k.count;
            if (k.range >= 0) newExtra[at].range = k.range;
            if (k.respawn >= 0) newExtra[at].respawn = k.respawn;
        }
        const long long newTotal = TotalFor(newBase, newExtra);
        if (newTotal > g_global.max_total_alive && newTotal > oldTotal)
        {
            msg = "total alive limit exceeded";
            return false;
        }
        if (!PushUndoTo(g_backupDir, g_undoFiles, g_undoSeq, BuildOverlayText(), kMaxUndo))
        {
            msg = "backup failed";
            return false;
        }
        g_extra = newExtra;
        if (!SaveOverlay()) { msg = "spawn overlay write failed"; return false; }
        RebuildPlan(true);
        char b[200];
        snprintf(b, sizeof(b), "id=%d custom=%d total=%lld", id, (int)g_extra.size(), CurrentTotal());
        detail = b;
        msg = "spawn " + p.substr(0, 120);
        Trace("op %s ok (%s)", p.c_str(), b);
        return true;
    }

    msg = "unknown spawn cmd";
    return false;
}

} // namespace gmspawn
