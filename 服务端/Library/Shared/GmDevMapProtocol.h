// GmDevMapProtocol.h -- M4a GM map editor channel (GM_DEV_BUILD client <-> MapServer).
//
// Unlike GmDevSelfRequest (fixed 56 bytes, 1 KiB tab-text payload), map data
// and edits are variable length.  A request packet is laid out as:
//
//   GmDevMapReqHeader (28 bytes) | data[dataLen] | hmac[32]
//
// and the HMAC-SHA256 (same token as GmDevSelf) covers header+data, i.e. all
// bytes preceding hmac.  The op/seq/arg/dataLen fields are therefore
// authenticated too.  ACKs are:
//
//   GmDevMapAckHeader (28 bytes) | data[dataLen]
//
// Big map snapshots are pulled with repeated MAP_OP_SYNC requests where the
// request seq is the byte offset and the ACK carries total (full text length).
// Every op is handled on the MapServer main thread and the edits are written
// to the GM map overlay file only; the original .map/.toi2 are never touched.
#ifndef GM_DEV_MAP_PROTOCOL_H
#define GM_DEV_MAP_PROTOCOL_H

#include <stddef.h>
#include <string.h>
#include "GmDevSelfProtocol.h"

#pragma pack(push, 1)

#define GMDEV_MAP_VERSION 1u
#define GMDEV_MAP_REQ_MAGIC 0x50334D47u /* bytes "GM3P" */
#define GMDEV_MAP_ACK_MAGIC 0x41334D47u /* bytes "GM3A" */
// Client packets use MAX_PACKET_SIZE 3000 (network.h), so keep both request
// payload and ACK payload <= 2048; sync is chunked at this size.
#define GMDEV_MAP_MAX_DATA 2048
#define GMDEV_MAP_HMAC_SIZE 32
#define GMDEV_MAP_REQ_OVERHEAD (28 + GMDEV_MAP_HMAC_SIZE)

enum GmDevMapOp
{
    GMDEV_MAP_OP_SYNC = 1,   // seq = byte offset of the overlay sync text; ACK data = chunk
    GMDEV_MAP_OP_ATTR = 2,   // data: "x0,y0,x1,y1,mode,mask" (tile coordinates, inclusive rect)
    GMDEV_MAP_OP_TILE = 3,   // data: "srcx,srcy,x0,y0,x1,y1[,bits[,p0|p1..]]" (copy visual tile fields; optional bits/palette)
    GMDEV_MAP_OP_OBJ  = 4,   // data: opaque visual-object overlay command (client-owned)
    GMDEV_MAP_OP_WARP = 5,   // data: "add x y w h map tx ty name" / "move id x y" / "del id" / "target id map tx ty" / "set id map tx ty name"
    GMDEV_MAP_OP_REVERT = 6, // data: "last" or "all"
    GMDEV_MAP_OP_PING = 7,
    GMDEV_MAP_OP_GROUND = 8, // data: "x0,y0,x1,y1,back" (paint ground/back layer only)
    GMDEV_MAP_OP_SPAWN = 9,  // M4b: spawn point mutation (see GmSpawnEditor)
    GMDEV_MAP_OP_SPAWN_SYNC = 10, // M4b: chunked spawn sync (seq=byte offset)
    GMDEV_MAP_OP_SPAWN_GLOBAL = 11, // M4b: global spawn defaults
    GMDEV_MAP_OP_TELEPORT = 12 // GM map teleport: data "MAPFILE x y" (tile coords, UTF-8/ASCII); GM mode required
};

enum GmDevMapResult
{
    GMDEV_MAP_OK = 0,
    GMDEV_MAP_DISABLED = -1,
    GMDEV_MAP_AUTH_FAILED = -2,
    GMDEV_MAP_BAD_REQUEST = -3,
    GMDEV_MAP_STALE = -4,
    GMDEV_MAP_REPLAY = -5,
    GMDEV_MAP_NO_CHAR = -6,
    GMDEV_MAP_AUDIT_FAILED = -7,
    GMDEV_MAP_UNSUPPORTED = -8,
    GMDEV_MAP_TOKEN_MISSING = -9,
    GMDEV_MAP_NOT_GM_MODE = -10,
    GMDEV_MAP_FAILED = -11,
    GMDEV_MAP_TOO_LARGE = -12,
    GMDEV_MAP_IO_FAILED = -13
};

// Attribute bits used by the overlay (attr line: "A <tileIndex> <mask>").
// The first three are the original TILE bits (they can also be cleared by an
// override); the last two are GM-only masks enforced by MapServer hooks.
enum GmDevMapAttrBits
{
    GMDEV_MAP_ATTR_DONT        = 1u << 0, // attr_dont: cannot walk
    GMDEV_MAP_ATTR_NO_BATTLE   = 1u << 1, // attr_no_battle (original No Mgc./Atk.)
    GMDEV_MAP_ATTR_CANMATCH    = 1u << 2, // canmatch (Duel Area)
    GMDEV_MAP_ATTR_NO_ATTACK   = 1u << 3, // GM-only: no physical battle here
    GMDEV_MAP_ATTR_NO_MAGIC    = 1u << 4  // GM-only: no magic cast here
};

struct GmDevMapReqHeader
{
    unsigned int magic;
    unsigned short version;
    unsigned short op;
    unsigned int nonce;
    unsigned int ts;
    unsigned int seq;
    unsigned int arg;
    unsigned int dataLen;
};

struct GmDevMapAckHeader
{
    unsigned int magic;
    unsigned short version;
    unsigned short op;
    int result;
    unsigned int nonce;
    unsigned int seq;
    unsigned int total;
    unsigned int dataLen;
};

#pragma pack(pop)

namespace gmdevmap
{

inline bool VerifyPacket(const unsigned char *raw, size_t size, const char *token)
{
    if (!raw || !token) return false;
    if (size < sizeof(GmDevMapReqHeader) + GMDEV_MAP_HMAC_SIZE) return false;
    GmDevMapReqHeader h;
    memcpy(&h, raw, sizeof(h));
    if (h.dataLen > GMDEV_MAP_MAX_DATA) return false;
    if (size != sizeof(h) + (size_t)h.dataLen + GMDEV_MAP_HMAC_SIZE) return false;
    unsigned char expect[32];
    gmdev::HmacSha256(token, strlen(token), raw, size - GMDEV_MAP_HMAC_SIZE, expect);
    return gmdev::ConstantTimeEqual(expect, raw + size - GMDEV_MAP_HMAC_SIZE, 32);
}

// Fill a request packet buffer: header | data | hmac.  Returns total bytes, or 0.
inline size_t BuildPacket(unsigned short op, unsigned int nonce, unsigned int ts,
                          unsigned int seq, unsigned int arg,
                          const void *data, unsigned int dataLen,
                          const char *token, unsigned char *out, size_t outCap)
{
    if (!out || !token || dataLen > GMDEV_MAP_MAX_DATA) return 0;
    const size_t total = sizeof(GmDevMapReqHeader) + dataLen + GMDEV_MAP_HMAC_SIZE;
    if (outCap < total) return 0;
    GmDevMapReqHeader h;
    memset(&h, 0, sizeof(h));
    h.magic = GMDEV_MAP_REQ_MAGIC;
    h.version = GMDEV_MAP_VERSION;
    h.op = op;
    h.nonce = nonce;
    h.ts = ts;
    h.seq = seq;
    h.arg = arg;
    h.dataLen = dataLen;
    memcpy(out, &h, sizeof(h));
    if (dataLen && data) memcpy(out + sizeof(h), data, dataLen);
    gmdev::HmacSha256(token, strlen(token), out, total - GMDEV_MAP_HMAC_SIZE,
                      out + total - GMDEV_MAP_HMAC_SIZE);
    return total;
}

inline void InitAck(GmDevMapAckHeader &h, unsigned short op, int result,
                    unsigned int nonce, unsigned int seq, unsigned int total,
                    unsigned int dataLen)
{
    memset(&h, 0, sizeof(h));
    h.magic = GMDEV_MAP_ACK_MAGIC;
    h.version = GMDEV_MAP_VERSION;
    h.op = op;
    h.result = result;
    h.nonce = nonce;
    h.seq = seq;
    h.total = total;
    h.dataLen = dataLen;
}

} // namespace gmdevmap

#endif // GM_DEV_MAP_PROTOCOL_H
