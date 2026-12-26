// GmDevClient.h -- loopback client for the MapServer AdminControl "GM"
// namespace (read-only PING / STATUS / WHO in M1).
// task-125: compiled in every build so the player-facing mercenary windows can
// send MERC DETAIL/HIRE/HEAL/REVIVE; only gm-dev.txt (fail-closed) gates it.
#pragma once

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

// task-113 (M1): send one arbitrary AdminControl op (e.g. "MERC\t<base64>") on the
// loopback GM channel.  Used by the mercenary panel; same token/timeout as probes.
bool GmDevAdminOp(int port, const std::string &op, std::string &reply, std::string &errorCode);

#pragma pack(pop)
