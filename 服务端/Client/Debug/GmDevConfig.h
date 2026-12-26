// GmDevConfig.h -- reads gm-dev.txt (key=value) from the client directory.
// task-125: compiled in every build; the player-facing mercenary windows need
// the same loopback channel as the GM panel.  A missing gm-dev.txt fails closed.
#pragma once

#include <string>
#include <vector>

// Game headers included before this file in some TUs leave non-default
// #pragma pack state behind.  Pin the layout so every TU sees the same
// GmDevConfig offsets (otherwise std::string fields are misread).
#pragma pack(push, 8)

struct GmDevMapPort
{
    std::string name;
    std::string normalized;
    int port;
};

struct GmDevConfig
{
    bool loaded;
    int configVersion;
    bool enableMenu;
    bool notdead;
    bool gamemakemode;
    bool viewcharacterframe;
    bool gmEnabled;
    bool gmModeDefault;      // gm_mode_default: default 1 -> auto GM_MODE_ON on entering world
    bool gmVisual;           // gm_visual: default 1 -> custom [GM] + 8-dir Santa (GM_DEV_BUILD)
    bool hasToken;
    bool adminHostValid;
    std::string operatorName;
    std::string adminHost;
    std::string auditDir;
    std::string clientDir;
    std::string configPath;
    std::string tokenPath;
    std::string tokenError;
    std::string token;            // loopback shared secret; never print/log
    std::vector<int> adminPorts;
    std::vector<GmDevMapPort> mapPorts;

    GmDevConfig();
};

const GmDevConfig &GmDevGetConfig();
void GmDevLoadConfig();
std::string GmDevNormalizeMap(const char *mapName);
int GmDevFindPortForMap(const char *mapName);
std::string GmDevGetClientDir();

#pragma pack(pop)
