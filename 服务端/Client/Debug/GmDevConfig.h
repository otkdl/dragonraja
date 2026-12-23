// GmDevConfig.h -- GM_DEV_BUILD only: reads gm-dev.txt (key=value) from the
// GM client directory.  Normal Release builds never compile this code.
#pragma once

#ifdef GM_DEV_BUILD

#include <string>
#include <vector>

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

#endif // GM_DEV_BUILD
