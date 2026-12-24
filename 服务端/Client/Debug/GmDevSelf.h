// GmDevSelf.h -- GM_DEV_BUILD only: client state for the M2.0 self-operation
// channel (token-HMAC GM mode ON/OFF/QUERY over the player's own connection).
#pragma once

#ifdef GM_DEV_BUILD
#include <windows.h>

enum GmDevSelfState
{
    GMDEV_SELF_STATE_UNKNOWN = 0,
    GMDEV_SELF_STATE_OFF = 1,
    GMDEV_SELF_STATE_ON = 2,
    GMDEV_SELF_STATE_PENDING = 3,
    GMDEV_SELF_STATE_UNCONFIRMED = 4,
    GMDEV_SELF_STATE_ERROR = 5
};

struct GmDevSelfSnapshot
{
    int state;
    int lastResult;
    int gmMode;
    int hidden;                    // M2.2 independent gm_hidden (0/1)
    unsigned int lastOp;           // last sent/acked self op (M2.2 UI)
    unsigned int auditSeq;
    unsigned int pendingOp;
    unsigned int pendingSince;
    unsigned long lastChange;
    char detail[64];
    char payload[1024];            // WHO/WHERE tab/newline text (M2.2)
};

// Called every game frame (GameProc).  Detects entering/leaving the world or a
// character change, sends the default-on handshake (or a QUERY if
// gm_mode_default=0), and marks a pending request as unconfirmed on timeout.
void GmDevSelfTick();

// Receives CMD_GM_DEV_SELF_ACK payload (called from network.cpp HandleCommand).
void GmDevSelfOnAck(const unsigned char *data, int size);

// Manual actions (panel buttons).  Return false only when refused locally
// (pending request / no GM config / no world); server results arrive via ACK.
bool GmDevSelfRequestMode(bool on, unsigned int reason);
bool GmDevSelfQuery();
bool GmDevSelfRequestVisibility(bool hidden); // M2.2 HIDE / SHOW
bool GmDevSelfRequestWho();                   // M2.2 read-only
bool GmDevSelfRequestWhere();                 // M2.2 read-only
bool GmDevSelfHidden();                       // M2.2 panel state

const GmDevSelfSnapshot &GmDevSelfGet();
const char *GmDevSelfStateShort();     // 开 / 关 / 待确认 / 未确认 / 出错 / 未启用
const char *GmDevSelfStateText();      // longer display text for the panel
const char *GmDevSelfResultName(int result);
bool GmDevSelfCanSend();
bool GmDevSelfPending();

#endif // GM_DEV_BUILD
