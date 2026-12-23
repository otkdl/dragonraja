// GmDevClient.h -- GM_DEV_BUILD only: loopback client for the MapServer
// AdminControl "GM" namespace (read-only PING / STATUS / WHO in M1).
#pragma once

#ifdef GM_DEV_BUILD

#include <string>
#include <vector>

// Same reason as GmDevConfig.h: pin layout across TUs (game headers may leave a
// non-default #pragma pack active before including this header).
#pragma pack(push, 8)

struct GmPortProbe
{
    int port;
    bool reachable;
    bool pingOk;
    std::string errorCode;   // ERR code from the GM channel, or UNREACHABLE
    std::string mapName;     // STATUS map= value (e.g. MA-IN)
    std::string mapfile;     // STATUS mapfile= value
    int players;
    int preview;
    int ownPort;
    bool gmEnabled;
    int auditSeq;
    std::string who;         // decoded UTF-8 names returned by GM WHO
    std::string whoError;

    GmPortProbe();
};

bool GmDevProbePort(int port, bool wantWho, GmPortProbe &out);
void GmDevProbeAll(bool wantWho, std::vector<GmPortProbe> &out);

#pragma pack(pop)

#endif // GM_DEV_BUILD
