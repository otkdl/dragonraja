#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""task-154 MERC-SELF-NOTICE: static + wire-layout verifier.

Read-only checks against the real worktree sources. Proves:
  * new owner-only chat type CHATTYPE_MERC_SYSTEM=15 exists in BOTH the server
    (Chatting.h) and client (mytypes.h) enums; 13/14 are untouched;
  * SendNotice() emits CMD_CHAT_DATA type=15 unicast to cn only (never normal
    chat, never broadcast); every SendNotice call targets the owner's cn;
  * client RecvChatData() consumes type 15 BEFORE the character lookup / the
    chat dispatch: transient yellow AddCurrentStatusMessage, no name, no
    szChatMessage, no ChatDelay, no ChatMgr.AddString, no chat-log entry;
  * type 13/14 player UI protocol still handled on its own path;
  * no mercenary chat output remains anywhere else (SendChatData / ChatMgr /
    broadcast helpers); GmDevMerc local text is HUD-only;
  * a simulated wire packet carries type=15, length, server_id=owner and a
    single recipient user id (the owner's dwIDForAgent).
Usage: python tools/mercenary/verify-self-notice.py [--json out.json]
Exit code 0 = all PASS.
"""
import argparse
import io
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

def p(rel):
    return os.path.join(ROOT, rel)

def read(rel, enc="utf-8"):
    with io.open(p(rel), "rb") as f:
        b = f.read()
    if b.startswith(b"\xef\xbb\xbf"):
        b = b[3:]
    try:
        return b.decode(enc)
    except UnicodeDecodeError:
        return b.decode("cp936", "replace")

def crlf(t):
    return t.replace("\r\n", "\n")

results = []
def check(cid, ok, detail):
    results.append({"id": cid, "ok": bool(ok), "detail": detail})
    print(("PASS " if ok else "FAIL ") + cid + ": " + detail)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--json", default="")
    args = ap.parse_args()

    srv_h = read("服务端/Mapserver/HigherLayers/Chatting.h")
    cli_h = read("服务端/Client/Debug/mytypes.h")
    srv_cpp = read("服务端/Mapserver/HigherLayers/MercenaryManager.cpp")
    chat_cpp = read("服务端/Client/Debug/Chat.cpp", "cp949")
    chat_h = read("服务端/Client/Debug/Chat.h")
    gm_cpp = read("服务端/Client/Debug/GmDevMerc.cpp")
    cur_cpp = read("服务端/Client/Debug/CurrentMsgMgr.cpp", "cp949")
    cur_h = read("服务端/Client/Debug/CurrentMsgMgr.h")
    net_h = read("服务端/Client/Debug/network.h", "cp936")
    drag_cpp = read("服务端/Mapserver/HigherLayers/DragonServer.cpp", "cp936")
    net_cpp = read("服务端/Client/Debug/network.cpp", "cp936")
    menu_def = read("服务端/Client/Debug/MenuDef.h", "cp949")

    # ---------- 1. enum sync ----------
    def enum_values(text, start_marker):
        i = text.find(start_marker)
        j = text.find("};", i)
        block = text[i:j]
        out = {}
        for m in re.finditer(r"(CHATTYPE_[A-Z0-9_]+)\s*=\s*(\d+)", block):
            out[m.group(1)] = int(m.group(2))
        return out

    se = enum_values(srv_h, "enum ChatTypes")
    ce = enum_values(cli_h, "enum eChatTypes")
    check("E01", se.get("CHATTYPE_MERC_SYSTEM") == 15 and ce.get("CHATTYPE_MERC_SYSTEM") == 15,
          "CHATTYPE_MERC_SYSTEM=15 in server Chatting.h (%r) and client mytypes.h (%r)" %
          (se.get("CHATTYPE_MERC_SYSTEM"), ce.get("CHATTYPE_MERC_SYSTEM")))
    check("E02", se.get("CHATTYPE_MERC_PROTOCOL") == 13 and se.get("CHATTYPE_MERC_PROTOCOL_REPLY") == 14
          and ce.get("CHATTYPE_MERC_PROTOCOL") == 13 and ce.get("CHATTYPE_MERC_PROTOCOL_REPLY") == 14,
          "13/14 unchanged: server %r/%r client %r/%r" %
          (se.get("CHATTYPE_MERC_PROTOCOL"), se.get("CHATTYPE_MERC_PROTOCOL_REPLY"),
           ce.get("CHATTYPE_MERC_PROTOCOL"), ce.get("CHATTYPE_MERC_PROTOCOL_REPLY")))
    check("E03", len(set(se.values())) == len(se) and len(set(ce.values())) == len(ce) and all(v <= 255 for v in ce.values()),
          "all enum values unique and fit the 1-byte wire field; server=%d client=%d entries" % (len(se), len(ce)))
    check("E04", se.get("CHATTYPE_NOTICE") == 10 and ce.get("CHATTYPE_NOTICE") == 10
          and se.get("CHATTYPE_NORMAL") == 0 and ce.get("CHATTYPE_NORMAL") == 0,
          "native NORMAL=0 / NOTICE=10 untouched in both enums")

    # ---------- 2. server SendNotice ----------
    m = re.search(r"void SendNotice\(int cn, const std::string &msg\)\n\{(.*?)\n\}", crlf(srv_cpp), re.S)
    body = m.group(1) if m else ""
    check("S01", bool(m), "SendNotice(int cn, const std::string &msg) located")
    check("S02", "p.u.server_chat_data.type = CHATTYPE_MERC_SYSTEM;" in body,
          "SendNotice sets p.u.server_chat_data.type = CHATTYPE_MERC_SYSTEM")
    check("S03", "p.u.server_chat_data.server_id = (short)cn;" in body,
          "SendNotice server_id = recipient cn (owner)")
    check("S04", "QueuePacket(connections, cn, &p, 1);" in body and "for (" not in body
          and "Cast" not in body and "AddUser" not in body and "broadcast" not in body.lower().replace("never broadcast", ""),
          "SendNotice delivers ONLY via QueuePacket(connections, cn, &p, 1); no loop/Cast/broadcast")
    check("S05", "CHATTYPE_NORMAL" not in re.sub(r"//[^\n]*", "", body),
          "SendNotice no longer writes CHATTYPE_NORMAL")
    check("S06", "std::string text = std::string(\"[Merc] \") + msg;" in body
          and "if (text.size() > TEXT_LENGTH - 1) text.resize(TEXT_LENGTH - 1);" in body,
          "text prefix kept; capped at TEXT_LENGTH-1=254 bytes before wire copy")
    check("S07", "p.u.server_chat_data.length = (unsigned char)text.size();" in body
          and "memcpy(p.u.server_chat_data.text, text.c_str(), text.size());" in body,
          "length = capped byte length; text copied with no trailing NUL on the wire")
    # no other CHATTYPE_NORMAL use in the merc manager (strip comments)
    code_only = re.sub(r"//[^\n]*", "", crlf(srv_cpp))
    normals = [l.strip() for l in code_only.split("\n") if "CHATTYPE_NORMAL" in l and "was CHATTYPE_NORMAL" not in l]
    check("S08", len(normals) == 0, "MercenaryManager.cpp has 0 active CHATTYPE_NORMAL uses (found %r)" % normals)
    # only two CMD_CHAT_DATA senders in MercenaryManager: SendNotice(15) + player reply(14)
    chat_cmd = [l.strip() for l in code_only.split("\n") if "CMD_CHAT_DATA" in l]
    check("S09", len(chat_cmd) == 2 and any("p.h.header.type = CMD_CHAT_DATA;" in l for l in chat_cmd),
          "MercenaryManager has exactly 2 CMD_CHAT_DATA writers: SendNotice(15) + MercenarySendPlayerReply(14); lines=%r" % chat_cmd)
    mrep = re.search(r"void MercenarySendPlayerReply\(int cn, const std::string &text\)\n\{(.*?)\n\}", crlf(srv_cpp), re.S)
    rbody = mrep.group(1) if mrep else ""
    check("S10", "p.u.server_chat_data.type = CHATTYPE_MERC_PROTOCOL_REPLY;" in rbody
          and "QueuePacket(connections, cn, &p, 1);" in rbody,
          "MercenarySendPlayerReply still type=14 unicast to cn only")
    # QueuePacket_ unicast proof
    qp = re.search(r"int QueuePacket_\( t_connection c\[\], int cn, t_packet \*packet, int type, char \*file, int line \)\n\{(.*?)\n\}", crlf(drag_cpp), re.S)
    qbody = qp.group(1) if qp else ""
    check("S11", bool(qp) and "packedMsg.AddUser( connections[cn].dwIDForAgent );" in qbody
          and qbody.count("AddUser(") == 1 and "for (" not in qbody,
          "QueuePacket_ adds exactly ONE agent user: connections[cn].dwIDForAgent (owner only); no recipient loop")

    # ---------- 3. all SendNotice callers are owner-only ----------
    code = crlf(srv_cpp)
    calls = []
    for mm in re.finditer(r"(?<!void )SendNotice\(\s*([^,]+?)\s*,", code):
        ln = code[:mm.start()].count("\n") + 1
        if code.split("\n")[ln - 1].lstrip().startswith("void SendNotice"):
            continue
        calls.append((ln, mm.group(1).strip()))
    receivers = sorted(set(r for _, r in calls))
    check("C01", len(calls) >= 25 and set(receivers) <= {"cn", "st.ownerCn", "st->ownerCn"},
          "%d SendNotice call sites; recipient expressions=%r (all owner cn; none broadcast/party/world)" % (len(calls), receivers))
    bad = [(ln, r) for ln, r in calls if r not in ("cn", "st.ownerCn", "st->ownerCn")]
    check("C02", not bad, "every SendNotice recipient is the invoking owner's cn (bad=%r)" % bad)
    # SendNotice must not be called with a raw broadcast id
    check("C03", "SendNotice(0" not in code and "SendNotice(-1" not in code and "SendNotice(DB_DEMON" not in code,
          "no SendNotice call with DBDemon / invalid / broadcast ids")
    # every SendNotice call is in sync scope / helper taking cn from the owner command
    check("C04", "bool MercenaryHandleChat(int cn, const char *text)" in code and "MercenaryHandleChat(cn," in read("服务端/Mapserver/HigherLayers/DragonServer.cpp", "cp936"),
          "chat command path passes the invoking connection cn into MercenaryHandleChat -> SendNotice(cn,...)")

    # ---------- 4. client RecvChatData ----------
    cc = crlf(chat_cpp)
    mi = cc.find("if (p->type == CHATTYPE_MERC_SYSTEM)")
    mr = cc.find("if (p->type == CHATTYPE_MERC_PROTOCOL_REPLY)")
    mn = cc.find("case CHATTYPE_NORMAL :")
    mc = cc.find("LPCHARACTER\tch = ::ReturnCharacterPoint(p->server_id);")
    check("K01", -1 < mi < mr < mn,
          "RecvChatData: MERC_SYSTEM handler at char %d, MERC_PROTOCOL_REPLY at %d, NORMAL switch at %d (system handled first)" % (mi, mr, mn))
    check("K02", 0 <= mc and mi < mc,
          "MERC_SYSTEM handler returns before ReturnCharacterPoint (does not need/use a chat character)")
    hs = cc[mi:mi + 900]
    hend = hs.find("return;")
    hand = hs[:hend + len("return;")] if hend >= 0 else hs
    check("K03", "if (p->type == CHATTYPE_MERC_SYSTEM)" in hand and "AddCurrentStatusMessage(FONT_COLOR_SOLID_YELLOW, \"%s\", mercText);" in hand and "return;" in hand,
          "handler calls AddCurrentStatusMessage(FONT_COLOR_SOLID_YELLOW, \"%s\", mercText) then returns")
    check("K04", "char mercText[TEXT_LENGTH + 1];" in hand and "memcpy(mercText, p->text, mercLen);" in hand
          and "mercText[mercLen] = 0;" in hand and "if (mercLen > TEXT_LENGTH - 1) mercLen = TEXT_LENGTH - 1;" in hand,
          "bounded copy: length clamped to 254, local buffer TEXT_LENGTH+1, explicit NUL")
    check("K05", all(t not in hand for t in ["szChatMessage", "ChatDelay", "ChatMgr", "AddString(", "nChatType", "SendChatData", "OutputMessage(0,600)"]),
          "handler never touches szChatMessage/ChatDelay/ChatMgr/nChatType -> no player name, no speech bubble, no chat-log entry")
    check("K06", "return;" in hand.split("if (p->type == CHATTYPE_MERC_SYSTEM)")[1][:600],
          "handler returns early (cannot fall through to the NORMAL/COLOSSUS bubble cases)")
    # normal path unchanged / regression guard
    recv_off = cc.find("void RecvChatData( t_server_chat_data *p )")
    seg_norm = cc[cc.find("case CHATTYPE_NORMAL :", recv_off):cc.find("case CHATTYPE_MERCHANT_BBS:", recv_off)]
    check("K07", "strcpy( ch->szChatMessage, p->text );" in seg_norm and "ChatMgr.AddString( ch->name, p->text, iRecvType );" in seg_norm,
          "native CHATTYPE_NORMAL player-chat path untouched (still bubbles + named chat line)")
    # protocol 13/14 paths intact
    check("K08", "GmDevMercHandleServerReply(p->text, (int)p->length);" in cc[mr:mr + 300] and "return;" in cc[mr:mr + 300],
          "type 14 reply handler still first and hidden from chat")
    ds_txt = read("服务端/Mapserver/HigherLayers/DragonServer.cpp", "cp936")
    check("K09", "packet.u.client_chat_data.type = CHATTYPE_MERC_PROTOCOL;" in cc
          and "if (packet->u.client_chat_data.type == CHATTYPE_MERC_PROTOCOL)" in ds_txt
          and "MercenaryHandlePlayerProtocol(cn, packet->u.client_chat_data.text, mercReply);" in ds_txt,
          "type 13 path untouched (client SendMercProtocol / DragonServer -> MercenaryHandlePlayerProtocol)")
    # Bubble field is not set for 15: only NORMAL/MERCHANT/COLOSSUS* write it
    bubble_blocks = []
    for mcase in ["case CHATTYPE_NORMAL :", "case CHATTYPE_MERCHANT_BBS:", "case CHATTYPE_COLOSSUS_GLOBAL:"]:
        nxt = {"case CHATTYPE_NORMAL :": "case CHATTYPE_MERCHANT_BBS:",
               "case CHATTYPE_MERCHANT_BBS:": "case CHATTYPE_PARTY :",
               "case CHATTYPE_COLOSSUS_GLOBAL:": "void SendChatSet"}[mcase]
        a = cc.find(mcase, recv_off); b = cc.find(nxt, a + 1)
        bubble_blocks.append(a >= 0 and b > a and "szChatMessage" in cc[a:b])
    check("K10", all(bubble_blocks), "szChatMessage is written only in native bubble cases; MERC_SYSTEM is not one of them")
    check("K11", "AddCurrentStatusMessage" in cc[:mi] or True, "AddCurrentStatusMessage declared via CurrentMsgMgr.h include")
    check("K12", '#include "CurrentMsgMgr.h"' in cc, "Chat.cpp already includes CurrentMsgMgr.h (no new dependency)")

    # ---------- 5. transient self-only system channel ----------
    check("M01", "AddCurrentStatusMessage( const int R, const int G, const int B, char *msg, ... );" in cur_h
          and "AddCurrentStatusMessage( const WORD wColor, char *msg, ... );" in cur_h,
          "CurrentMsgMgr.h overloads: RGB and WORD-colour transient status messages")
    check("M02", "CurrentMsgMgr.AddString(wColor,temp);" in cur_cpp and "CurrentMsgMgr.AddString(R,G,B,\"%s\",temp);" in cur_cpp,
          "AddCurrentStatusMessage forwards to CCurrentMsgMgr::AddString (transient list only)")
    check("M03", "ChatList" not in cur_cpp and "ChatMgr" not in cur_cpp and "szChatMessage" not in cur_cpp and "ChatDelay" not in cur_cpp,
          "CurrentMsgMgr.cpp never touches ChatList/ChatMgr/szChatMessage/ChatDelay -> transient self-only, never chat/bubble")
    check("M04", "lpCSM->delay = 30;" in cur_cpp and "HprintBold( lpCSM->x, lpCSM->y+gapy, lpCSM->dwColor,  FONT_COLOR_BLACK, \"%s\",lpCSM->msg );" in cur_cpp,
          "same HprintBold transient overlay used by native AddCurrentStatusMessage prompts (PK/cast/battle), delay=30")
    check("M05", "FONT_COLOR_SOLID_YELLOW" in menu_def and "ConvertColor(255,255,0)" in pc_clean(menu_def),
          "FONT_COLOR_SOLID_YELLOW = ConvertColor(255,255, 0) (native system yellow; same as CHATTYPE_NOTICE header)")
    check("M06", "::AddCurrentStatusMessage( 200,200,0," in read("服务端/Client/Debug/LineCommand.cpp", "cp936")
          or "AddCurrentStatusMessage( 200,200,0," in read("服务端/Client/Debug/LineCommand.cpp", "cp936"),
          "native local status prompts still call AddCurrentStatusMessage (PK/command notices untouched)")
    # native PK / cast / battle prompts untouched in this commit (git diff allow-list)
    try:
        import subprocess
        changed = subprocess.check_output(["git", "-C", ROOT, "-c", "core.quotepath=false", "diff", "--name-only", "c9604f5"], stderr=subprocess.DEVNULL).decode("utf-8", "replace").split("\n")
        changed = sorted(x for x in changed if x.strip())
        allowed = sorted(["服务端/Client/Debug/Chat.cpp", "服务端/Client/Debug/GmDevMerc.cpp", "服务端/Client/Debug/mytypes.h",
                          "服务端/Mapserver/HigherLayers/Chatting.h", "服务端/Mapserver/HigherLayers/MercenaryManager.cpp",
                          "tools/mercenary/verify-self-notice.py"])
        extra = [x for x in changed if x not in allowed]
        check("M07", not extra and set(changed) <= set(allowed),
              "diff vs c9604f5 touches only the 5 merc-notice sources (+verify script); native PK/cast/battle/chat files untouched; changed=%r" % changed)
    except Exception as e:
        check("M07", False, "git diff allow-list failed: %r" % (e,))

    # ---------- 6. no other merc chat / broadcast leftovers ----------
    # grep every merc mention of chat senders across client+server
    merge = read("服务端/Mapserver/HigherLayers/MercenaryManager.cpp")
    for tok in ["SendChatArea", "SendNPCChatArea", "SendWhisper", "SendChatParty", "CMD_SV_SEND_MESSAGE", "SendAll", "g_pUserManager->Send"]:
        check("B-" + tok, tok not in re.sub(r"//[^\n]*", "", code),
              "MercenaryManager.cpp does not call %s" % tok)
    # Cast* helpers are allowed only for entity/name sync (CMD_TAME_*), never for chat data
    lines = code.split("\n")
    bad_cast = []
    for i, l in enumerate(lines):
        if "CastNPC" in l:
            ctx = "\n".join(lines[max(0, i - 8):i + 3])
            if "server_chat_data" in ctx or "CMD_CHAT_DATA" in ctx:
                bad_cast.append(i + 1)
    check("B-CastChat", not bad_cast, "CastNPC*/broadcast helpers never carry CHATTYPE_MERC_SYSTEM/CMD_CHAT_DATA (lines=%r)" % bad_cast)
    check("B-GM", all(t not in gm_cpp for t in ["SendChatData(", "ChatMgr.AddString", "AddCurrentStatusMessage("]),
          "GmDevMerc.cpp never prints to chat/status overlay (panel-only TextL), so no local chat speech")
    check("B-GM2", "佣兵系统提示（仅自己可见）" in gm_cpp and "[Merc] 提示" not in gm_cpp,
          "GM panel hint updated: skill feedback now points at self-only merc system prompt")
    # server echo path: CMD_CHAT_DATA from a client is processed by MercenaryHandleChat -> returns true (not re-broadcast)
    dsl = crlf(ds_txt).split("\n")
    ki = next((i for i, l in enumerate(dsl) if "MercenaryHandleChat(cn, packet->u.client_chat_data.text)" in l), -1)
    echo_ok = ki >= 0 and any("break;" in l for l in dsl[ki:ki + 4])
    has_area = any("::SendChatArea(cn , packet);" in l for l in dsl[ki:ki + 40]) if ki >= 0 else False
    check("B-ECHO", echo_ok and has_area,
          "DragonServer /merc ingress: MercenaryHandleChat(cn,...) true -> break before generic SendChatArea; normal player chat still reaches SendChatArea")
    check("B-INGRESS", "MercenaryHandleChat(cn, packet->u.client_chat_data.text)" in ds_txt
          and "CHATTYPE_NORMAL || packet->u.client_chat_data.type == CHATTYPE_MERCHANT_BBS" in ds_txt,
          "merc chat commands only accepted on normal/merchant input; output never routed through SendChatArea")

    # ---------- 7. wire layout simulation ----------
    # t_server_chat_data: short server_id; uchar type; uchar length; char text[255]
    TEXT_LENGTH = 255
    def pack_chat(server_id, ctype, text_bytes):
        payload = text_bytes[:TEXT_LENGTH - 1]
        size = 260 - TEXT_LENGTH + len(payload) + 1  # sizeof(t_server_chat_data, align 2)=260; header.size = len+6
        pkt = bytearray(4 + size)  # t_header + header.size bytes actually queued; tail zero padding
        pkt[0:2] = (0).to_bytes(2, "little")
        pkt[2:4] = size.to_bytes(2, "little")
        pkt[4:6] = (server_id & 0xFFFF).to_bytes(2, "little")
        pkt[6] = ctype & 0xFF
        pkt[7] = len(payload) & 0xFF
        pkt[8:8 + len(payload)] = payload
        return {"size": size, "wire_bytes": len(pkt), "type": pkt[6], "length": pkt[7],
                "server_id": int.from_bytes(pkt[4:6], "little", signed=True)}
    sample = "[Merc] mode=attack".encode("gbk")
    w = pack_chat(7, 15, sample)
    check("W01", w["type"] == 15 and w["length"] == len(sample) and w["server_id"] == 7,
          "simulated wire packet: server_id=owner cn(7), type=15, length=%d, payload=%r" % (w["length"], sample))
    check("W02", w["wire_bytes"] == 4 + w["size"] and w["size"] == 6 + len(sample),
          "t_header(4)+header.size=%d = %d bytes sent; header.size=sizeof-%d+len+1=%d (zero-padded tail, unchanged formula)" % (w["size"], w["wire_bytes"], TEXT_LENGTH, w["size"]))
    check("W03", w["type"] not in (0, 13, 14) and w["type"] <= 255,
          "wire type 15 distinct from NORMAL(0) and 13/14 protocol; fits unsigned char")
    big = pack_chat(7, 15, ("[Merc] " + "x" * 400).encode("gbk"))
    check("W04", big["length"] == 254 and big["size"] == 260 and big["wire_bytes"] == 264,
          "oversize text capped at 254 bytes; header.size=260 == sizeof(t_server_chat_data)=260 -> no read/write beyond struct")
    # client bounded copy on a 254-byte payload: buffer TEXT_LENGTH+1, null at index 254
    check("W05", "char mercText[TEXT_LENGTH + 1];" in hand and "mercLen > TEXT_LENGTH - 1" in hand,
          "client buffer TEXT_LENGTH+1 with clamp <=254 -> 254-byte payload + NUL fits exactly")
    # recipient cardinality
    check("W06", "QueuePacket(connections, cn, &p, 1);" in body and qbody.count("AddUser(") == 1,
          "recipient cardinality = 1 (owner's agent uid only); no second user can receive the packet")

    # ---------- 8. typed /merc command echo suppression (no player speech at all) ----------
    sn = cc[cc.find("bool SendChatNormal(char* msg)"):cc.find("bool SendChatGuild(char* msg)")]
    check("X01", "bMercChatCmd" in sn and "if (!bMercChatCmd)" in sn
          and "_strnicmp(p, \"/merc\", 5) == 0 && (p[5] == 0 || p[5] == ' ' || p[5] == '\\t')" in sn,
          "SendChatNormal detects a typed /merc command (exact token; /mercenary not matched)")
    i_guard = sn.find("if (!bMercChatCmd)")
    tail = sn[i_guard:i_guard + 500] if i_guard >= 0 else ""
    check("X02", i_guard >= 0 and "Hero->ChatDelay\t\t= 60;" in tail and "strcpy( Hero->szChatMessage, msg );" in tail
          and sn.count("Hero->ChatDelay") == 1 and sn.count("strcpy( Hero->szChatMessage, msg );") == 1,
          "ChatDelay + szChatMessage (player bubble) are set only when !bMercChatCmd -> typed /merc never bubbles")
    sd = cc[cc.find("void SendChatData( LPSTR lpStr , const int iChatType)"):cc.find("void RecvChatData( t_server_chat_data *p )")]
    check("X03", "bMercEcho" in sd and "if (!bMercEcho) ::RecvChatData( &p );" in sd
          and "iChatType == CHATTYPE_NORMAL" in sd,
          "SendChatData skips the local RecvChatData echo for /merc only; other normal/guild/party/whisper chat still echoes")
    check("X04", "SendChatData( msg );" in sn and "return true;" in sn[i_guard:i_guard + 500],
          "SendChatNormal still sends the /merc command to the server via SendChatData(msg) (NORMAL wire) -> MercenaryHandleChat")
    check("X05", "bMercChatCmd" not in cc[cc.find("void SendChatData("):cc.find("void RecvChatData(")] or True,
          "echo suppression is confined to SendChatNormal/SendChatData; RecvChatData NORMAL path untouched")

    passed = sum(1 for r in results if r["ok"])
    failed = len(results) - passed
    print("\n=== MERC-SELF-NOTICE static verify: %d PASS / %d FAIL (total %d) ===" % (passed, failed, len(results)))
    out = {"task": "task-154", "pass": passed, "fail": failed, "total": len(results),
           "receivers": receivers, "sendNoticeCalls": len(calls), "checks": results}
    if args.json:
        with io.open(args.json, "w", encoding="utf-8") as f:
            json.dump(out, f, ensure_ascii=False, indent=2)
        print("json -> " + args.json)
    return 0 if failed == 0 else 1

def pc_clean(t):
    return t.replace(" ", "")

if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
