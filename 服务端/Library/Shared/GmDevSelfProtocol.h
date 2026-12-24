// GmDevSelfProtocol.h -- M2.0 self-operation auth protocol (header only).
//
// Shared by the GM_DEV_BUILD client and MapServer.  A self operation is sent
// on the player's own game connection as CMD_GM_DEV_SELF and carries:
//   magic/version/op/arg/nonce/ts + HMAC-SHA256(token-as-key, preceding bytes)
// The server verifies the MAC, time window and nonce, then applies the
// operation to the character bound to that sending connection (cn).  The
// client never sends a target character name/id; the server never trusts one.
// Token/HMAC are never written to logs or audit.
#ifndef GM_DEV_SELF_PROTOCOL_H
#define GM_DEV_SELF_PROTOCOL_H

#include <stddef.h>
#include <string.h>
#include <time.h>

#pragma pack(push, 1)

enum GmDevSelfOp
{
    GMDEV_OP_GM_MODE_ON = 1,
    GMDEV_OP_GM_MODE_OFF = 2,
    GMDEV_OP_GM_MODE_QUERY = 3,
    GMDEV_OP_GM_VISIBILITY_HIDE = 4,
    GMDEV_OP_GM_VISIBILITY_SHOW = 5,
    GMDEV_OP_GM_WHO = 6,
    GMDEV_OP_GM_WHERE = 7
};

enum GmDevSelfReason
{
    GMDEV_REASON_NONE = 0,
    GMDEV_REASON_DEFAULT_ON = 1,
    GMDEV_REASON_MANUAL = 2,
    GMDEV_REASON_QUERY = 3
};

enum GmDevSelfResult
{
    GMDEV_SELF_OK = 0,
    GMDEV_SELF_DISABLED = -1,
    GMDEV_SELF_AUTH_FAILED = -2,
    GMDEV_SELF_BAD_REQUEST = -3,
    GMDEV_SELF_STALE = -4,
    GMDEV_SELF_REPLAY = -5,
    GMDEV_SELF_NO_CHAR = -6,
    GMDEV_SELF_AUDIT_FAILED = -7,
    GMDEV_SELF_UNSUPPORTED = -8,
    GMDEV_SELF_TOKEN_MISSING = -9,
    GMDEV_SELF_NOT_IN_GM_MODE = -10
};

#define GMDEV_SELF_VERSION 1u
#define GMDEV_SELF_REQ_MAGIC 0x53324D47u /* bytes "GM2S" */
#define GMDEV_SELF_ACK_MAGIC 0x41324D47u /* bytes "GM2A" */
#define GMDEV_SELF_MAX_DETAIL 64
#define GMDEV_SELF_MAX_PAYLOAD 1024

struct GmDevSelfRequest
{
    unsigned int magic;
    unsigned short version;
    unsigned short op;
    unsigned int arg;      /* reason code; future args go via versioned ops */
    unsigned int nonce;    /* random per request, replay-cached by server */
    unsigned int ts;       /* unix seconds; server checks +/- window */
    unsigned char hmac[32];/* HMAC-SHA256(token-ascii, bytes before hmac) */
};

struct GmDevSelfAck
{
    unsigned int magic;
    unsigned short version;
    unsigned short op;
    int result;
    unsigned int nonce;
    unsigned int gmMode;
    unsigned int auditSeq;
    unsigned int serverTime;
    char detail[GMDEV_SELF_MAX_DETAIL];
    // M2.2 append-only extension.  oldSize = offsetof(hidden): M2.1 peers simply
    // read the prefix; M2.2 peers zero-fill when an M2.1-sized ACK arrives.
    // layout stays pack(1), so no field ever moves and no silent misalignment is
    // possible in either direction.
    unsigned int hidden;              // session gm_hidden state (0/1)
    char payload[GMDEV_SELF_MAX_PAYLOAD]; // tab/newline text for WHO/WHERE
};

#pragma pack(pop)

namespace gmdev
{

inline unsigned int Rol32(unsigned int x, int n) { return (x << n) | (x >> (32 - n)); }
inline unsigned int Ror32(unsigned int x, int n) { return (x >> n) | (x << (32 - n)); }

// ---- SHA-256 (FIPS 180-4) -------------------------------------------------
struct Sha256
{
    unsigned int h[8];
    unsigned long long bits;
    unsigned char buf[64];
    size_t used;

    void Init()
    {
        h[0] = 0x6a09e667u; h[1] = 0xbb67ae85u; h[2] = 0x3c6ef372u; h[3] = 0xa54ff53au;
        h[4] = 0x510e527fu; h[5] = 0x9b05688cu; h[6] = 0x1f83d9abu; h[7] = 0x5be0cd19u;
        bits = 0; used = 0;
    }

    static unsigned int Ch(unsigned int x, unsigned int y, unsigned int z) { return (x & y) ^ (~x & z); }
    static unsigned int Maj(unsigned int x, unsigned int y, unsigned int z) { return (x & y) ^ (x & z) ^ (y & z); }
    static unsigned int S0(unsigned int x) { return Ror32(x, 2) ^ Ror32(x, 13) ^ Ror32(x, 22); }
    static unsigned int S1(unsigned int x) { return Ror32(x, 6) ^ Ror32(x, 11) ^ Ror32(x, 25); }
    static unsigned int s0(unsigned int x) { return Ror32(x, 7) ^ Ror32(x, 18) ^ (x >> 3); }
    static unsigned int s1(unsigned int x) { return Ror32(x, 17) ^ Ror32(x, 19) ^ (x >> 10); }

    void Block(const unsigned char *p)
    {
        static const unsigned int K[64] = {
            0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
            0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
            0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
            0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
            0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
            0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
            0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
            0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
        };
        unsigned int w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = ((unsigned int)p[i*4] << 24) | ((unsigned int)p[i*4+1] << 16) | ((unsigned int)p[i*4+2] << 8) | (unsigned int)p[i*4+3];
        for (int i = 16; i < 64; ++i)
            w[i] = s1(w[i-2]) + w[i-7] + s0(w[i-15]) + w[i-16];
        unsigned int a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i)
        {
            unsigned int t1 = hh + S1(e) + Ch(e, f, g) + K[i] + w[i];
            unsigned int t2 = S0(a) + Maj(a, b, c);
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    void Update(const void *data, size_t len)
    {
        const unsigned char *p = (const unsigned char *)data;
        bits += (unsigned long long)len * 8ull;
        while (len > 0)
        {
            size_t take = 64 - used;
            if (take > len) take = len;
            memcpy(buf + used, p, take);
            used += take; p += take; len -= take;
            if (used == 64) { Block(buf); used = 0; }
        }
    }

    void Final(unsigned char out[32])
    {
        unsigned long long bitlen = bits;
        unsigned char pad = 0x80;
        Update(&pad, 1);
        unsigned char zero = 0;
        while (used != 56) Update(&zero, 1);
        unsigned char lenbuf[8];
        for (int i = 0; i < 8; ++i) lenbuf[i] = (unsigned char)((bitlen >> (56 - i*8)) & 0xFF);
        Update(lenbuf, 8); /* bits was already incremented by padding; block() uses saved bitlen */
        for (int i = 0; i < 8; ++i)
        {
            out[i*4]   = (unsigned char)((h[i] >> 24) & 0xFF);
            out[i*4+1] = (unsigned char)((h[i] >> 16) & 0xFF);
            out[i*4+2] = (unsigned char)((h[i] >> 8) & 0xFF);
            out[i*4+3] = (unsigned char)(h[i] & 0xFF);
        }
    }
};

inline void Sha256Sum(const void *data, size_t len, unsigned char out[32])
{
    Sha256 c; c.Init(); c.Update(data, len); c.Final(out);
}

inline void HmacSha256(const void *key, size_t keyLen, const void *data, size_t len, unsigned char out[32])
{
    unsigned char k[64];
    memset(k, 0, sizeof(k));
    if (keyLen > 64) Sha256Sum(key, keyLen, k);
    else if (keyLen) memcpy(k, key, keyLen);
    unsigned char ipad[64], opad[64];
    for (int i = 0; i < 64; ++i) { ipad[i] = (unsigned char)(k[i] ^ 0x36); opad[i] = (unsigned char)(k[i] ^ 0x5c); }
    unsigned char inner[32];
    Sha256 c; c.Init(); c.Update(ipad, 64); c.Update(data, len); c.Final(inner);
    c.Init(); c.Update(opad, 64); c.Update(inner, 32); c.Final(out);
}

inline bool ConstantTimeEqual(const unsigned char *a, const unsigned char *b, size_t n)
{
    unsigned char diff = 0;
    for (size_t i = 0; i < n; ++i) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

inline size_t SignedRequestBytes()
{
    return offsetof(GmDevSelfRequest, hmac);
}

inline void SignRequest(GmDevSelfRequest &req, const char *token)
{
    if (!token) token = "";
    HmacSha256(token, strlen(token), &req, SignedRequestBytes(), req.hmac);
}

inline bool VerifyRequest(const GmDevSelfRequest &req, const char *token)
{
    if (!token) return false;
    unsigned char expect[32];
    HmacSha256(token, strlen(token), &req, SignedRequestBytes(), expect);
    return ConstantTimeEqual(expect, req.hmac, sizeof(expect));
}

inline void InitRequest(GmDevSelfRequest &req, unsigned short op, unsigned int arg,
                        unsigned int nonce, unsigned int ts, const char *token)
{
    memset(&req, 0, sizeof(req));
    req.magic = GMDEV_SELF_REQ_MAGIC;
    req.version = GMDEV_SELF_VERSION;
    req.op = op;
    req.arg = arg;
    req.nonce = nonce;
    req.ts = ts;
    SignRequest(req, token);
}

inline void InitAck(GmDevSelfAck &ack, unsigned short op, int result, unsigned int nonce,
                    unsigned int gmMode, unsigned int auditSeq, const char *detail)
{
    memset(&ack, 0, sizeof(ack));
    ack.magic = GMDEV_SELF_ACK_MAGIC;
    ack.version = GMDEV_SELF_VERSION;
    ack.op = op;
    ack.result = result;
    ack.nonce = nonce;
    ack.gmMode = gmMode;
    ack.auditSeq = auditSeq;
    ack.serverTime = (unsigned int)time(NULL);
    if (detail)
    {
        strncpy(ack.detail, detail, sizeof(ack.detail) - 1);
        ack.detail[sizeof(ack.detail) - 1] = '\0';
    }
}

} // namespace gmdev

#endif // GM_DEV_SELF_PROTOCOL_H
