// GmDevConfig.cpp -- configuration loader (compiled in every build since task-125).
// Reads <exe dir>\gm-dev.txt (key=value, ASCII).  If the file is missing or
// malformed the GM shell stays disabled (menu off, channel off) -- fail-closed.
#include "stdafx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "GmDevConfig.h"
#include "Tool.h"

namespace {

GmDevConfig g_gmConfig;

std::string Trim(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

bool IsHex64(const std::string &s)
{
    if (s.size() != 64) return false;
    for (size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

std::string ToLowerAscii(const std::string &s)
{
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i)
    {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    }
    return out;
}

std::string GetExeDirectory()
{
    char path[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return std::string();
    std::string s(path, (size_t)n);
    size_t p = s.find_last_of("\\/");
    if (p == std::string::npos) return std::string();
    return s.substr(0, p);
}

std::string JoinPath(const std::string &dir, const std::string &file)
{
    if (file.empty()) return std::string();
    if (file.size() >= 2 && file[1] == ':') return file;
    if (file[0] == '\\' || file[0] == '/') return file;
    if (dir.empty()) return file;
    if (dir[dir.size() - 1] == '\\' || dir[dir.size() - 1] == '/') return dir + file;
    return dir + "\\" + file;
}

bool ReadWholeFile(const std::string &path, std::string &out)
{
    out.clear();
    FILE *fp = fopen(path.c_str(), "rb");
    if (!fp) return false;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0)
    {
        out.append(buf, n);
        if (out.size() > 1024 * 1024) break;
    }
    fclose(fp);
    return true;
}

void SplitCsv(const std::string &value, std::vector<std::string> &out)
{
    out.clear();
    size_t start = 0;
    while (start <= value.size())
    {
        size_t comma = value.find(',', start);
        std::string part = (comma == std::string::npos) ? value.substr(start) : value.substr(start, comma - start);
        part = Trim(part);
        if (!part.empty()) out.push_back(part);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
}

} // namespace

GmDevConfig::GmDevConfig()
    : loaded(false), configVersion(0), enableMenu(false), notdead(false),
      gamemakemode(false), viewcharacterframe(false), gmEnabled(false),
      gmModeDefault(true), gmVisual(true), hasToken(false), adminHostValid(true), operatorName("local-gm"),
      adminHost("127.0.0.1"), auditDir("D:\\DragonRajaGM\\audit")
{
}

const GmDevConfig &GmDevGetConfig()
{
    return g_gmConfig;
}

std::string GmDevGetClientDir()
{
    if (!g_gmConfig.clientDir.empty()) return g_gmConfig.clientDir;
    return GetExeDirectory();
}

std::string GmDevNormalizeMap(const char *mapName)
{
    std::string out;
    if (!mapName) return out;
    for (const char *p = mapName; *p && out.size() < 64; ++p)
    {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    }
    return out;
}

int GmDevFindPortForMap(const char *mapName)
{
    std::string norm = GmDevNormalizeMap(mapName);
    if (norm.empty()) return 0;
    for (size_t i = 0; i < g_gmConfig.mapPorts.size(); ++i)
    {
        if (g_gmConfig.mapPorts[i].normalized == norm) return g_gmConfig.mapPorts[i].port;
    }
    return 0;
}

void GmDevLoadConfig()
{
    g_gmConfig = GmDevConfig();
    g_gmConfig.clientDir = GetExeDirectory();
    g_gmConfig.configPath = JoinPath(g_gmConfig.clientDir, "gm-dev.txt");

    std::string text;
    if (!ReadWholeFile(g_gmConfig.configPath, text))
    {
        // No gm-dev.txt: menu off, GM off.  Normal gameplay is untouched.
        SysInfo.enable_menu = 0;
        SysInfo.notdead = 0;
        SysInfo.gamemakemode = 0;
        SysInfo.viewcharacterframe = 0;
        return;
    }
    g_gmConfig.loaded = true;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        text = text.substr(3);

    std::string operatorRaw;
    std::string tokenFileRaw = "gm-token.txt";
    std::string portsRaw;
    std::string mapPortsRaw;
    std::string auditDirRaw;
    std::string adminHostRaw = "127.0.0.1";

    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find('\n', pos);
        std::string line = (end == std::string::npos) ? text.substr(pos) : text.substr(pos, end - pos);
        pos = (end == std::string::npos) ? text.size() + 1 : end + 1;
        line = Trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = ToLowerAscii(Trim(line.substr(0, eq)));
        std::string val = Trim(line.substr(eq + 1));
        if (key == "config_version") g_gmConfig.configVersion = atoi(val.c_str());
        else if (key == "enable_menu") g_gmConfig.enableMenu = (atoi(val.c_str()) != 0);
        else if (key == "notdead") g_gmConfig.notdead = (atoi(val.c_str()) != 0);
        else if (key == "gamemakemode") g_gmConfig.gamemakemode = (atoi(val.c_str()) != 0);
        else if (key == "viewcharacterframe") g_gmConfig.viewcharacterframe = (atoi(val.c_str()) != 0);
        else if (key == "gm_enabled") g_gmConfig.gmEnabled = (atoi(val.c_str()) != 0);
        else if (key == "gm_mode_default") g_gmConfig.gmModeDefault = (atoi(val.c_str()) != 0);
        else if (key == "gm_visual") g_gmConfig.gmVisual = (atoi(val.c_str()) != 0);
        else if (key == "gm_operator") operatorRaw = val;
        else if (key == "gm_admin_host") adminHostRaw = val;
        else if (key == "gm_admin_ports") portsRaw = val;
        else if (key == "gm_admin_map_ports") mapPortsRaw = val;
        else if (key == "gm_token_file") tokenFileRaw = val;
        else if (key == "gm_audit_dir") auditDirRaw = val;
    }

    if (!operatorRaw.empty()) g_gmConfig.operatorName = operatorRaw.substr(0, 63);
    if (!auditDirRaw.empty()) g_gmConfig.auditDir = auditDirRaw;

    // Only loopback admin endpoints are accepted.  Any other host disables the
    // GM channel queries in the client (the server itself also binds loopback).
    if (adminHostRaw.empty()) adminHostRaw = "127.0.0.1";
    if (adminHostRaw != "127.0.0.1")
    {
        g_gmConfig.adminHostValid = false;
        g_gmConfig.adminHost = adminHostRaw;
    }

    std::vector<std::string> parts;
    SplitCsv(portsRaw, parts);
    for (size_t i = 0; i < parts.size() && g_gmConfig.adminPorts.size() < 128; ++i)
    {
        int p = atoi(parts[i].c_str());
        if (p <= 0 || p > 65535) continue;
        bool dup = false;
        for (size_t j = 0; j < g_gmConfig.adminPorts.size(); ++j) if (g_gmConfig.adminPorts[j] == p) dup = true;
        if (!dup) g_gmConfig.adminPorts.push_back(p);
    }
    SplitCsv(mapPortsRaw, parts);
    for (size_t i = 0; i < parts.size() && g_gmConfig.mapPorts.size() < 128; ++i)
    {
        size_t colon = parts[i].find(':');
        if (colon == std::string::npos) continue;
        std::string name = Trim(parts[i].substr(0, colon));
        int p = atoi(Trim(parts[i].substr(colon + 1)).c_str());
        if (name.empty() || p <= 0 || p > 65535) continue;
        GmDevMapPort mp;
        mp.name = name;
        mp.normalized = GmDevNormalizeMap(name.c_str());
        mp.port = p;
        bool dup = false;
        for (size_t j = 0; j < g_gmConfig.mapPorts.size(); ++j) if (g_gmConfig.mapPorts[j].normalized == mp.normalized) dup = true;
        if (!dup) g_gmConfig.mapPorts.push_back(mp);
    }

    // Token file (relative to the GM client directory).  Never log its content.
    g_gmConfig.tokenPath = JoinPath(g_gmConfig.clientDir, tokenFileRaw);
    std::string tokenText;
    if (!ReadWholeFile(g_gmConfig.tokenPath, tokenText))
    {
        g_gmConfig.hasToken = false;
        g_gmConfig.tokenError = "token file not found";
    }
    else
    {
        tokenText = Trim(tokenText);
        if (!IsHex64(tokenText))
        {
            g_gmConfig.hasToken = false;
            g_gmConfig.tokenError = "token file is not 64 hex chars";
        }
        else
        {
            g_gmConfig.hasToken = true;
            g_gmConfig.token = ToLowerAscii(tokenText);
        }
    }

    // Apply the legacy SysInfo fields only in the GM shell.  task-125: the normal
    // player build loads gm-dev.txt too (for the loopback mercenary channel) but
    // must not inherit GM menu / notdead / game-make-mode switches.
#ifdef GM_DEV_BUILD
    SysInfo.enable_menu = g_gmConfig.enableMenu ? 1 : 0;
    SysInfo.notdead = g_gmConfig.notdead ? 1 : 0;
    SysInfo.gamemakemode = g_gmConfig.gamemakemode ? 1 : 0;
    SysInfo.viewcharacterframe = g_gmConfig.viewcharacterframe ? 1 : 0;
#endif
}
