// MercenaryManager.h -- task-79 first vertical slice (server-only, config-gated).
//
// Ownership model: a mercenary is a CHARLIST NPC entity (GT_MERCENARY) owned by one
// player character (owner name).  Persistent state lives in DB table `mercenary`
// keyed by (owner_name, merc_class): every owner may keep one saved record per
// class, with at most ONE row in state active(1)/dead(2) at a time (enforced by the
// generated active_owner unique key in sql/mercenary-schema.sql).  HIRE of a
// different class automatically archives the current mercenary and either restores
// the target class's saved record or creates a new Lv.1 one, in one transaction.
// DB schema is NEVER auto-created unless mercenary.ini [mercenary] AutoMigrate=1;
// use sql/mercenary-schema.sql (fresh + idempotent upgrade) explicitly.
//
// First-slice scope: hire/dismiss/status/follow/hold/stop/revive; one per owner;
// monster can target mercenary; mercenary auto-attacks owner's/its attackers;
// owner credit + independent mercenary exp/level/skill unlocks; death & revive;
// storage/audit.  Client UI, equipment change, class skills and stealing are M1/M2.
#pragma once

#include <string>

// Set by AdminControl once [GmDev] AuditDir is known (before first tick/command).
void MercenarySetAuditDir(const char* path);

// True when this CHARLIST is a mercenary entity (generationtype == GT_MERCENARY).
bool MercenaryIsEntity(const void* character);

// task-123: true when this CHARLIST is one of the four seated mercenary-bar NPCs.
bool MercenaryIsBarNpc(const void* character);
// task-123: true when this CHARLIST is an original hospital/healer NPC (#79).
bool MercenaryIsHospitalNpc(const void* character);

// Owner connection index (ctrlpc) for a mercenary entity; -1 when invalid/offline.
int MercenaryGetOwnerCn(const void* character);
// Owner player CHARLIST* (or NULL) for a mercenary entity.
void* MercenaryGetOwnerChar(const void* character);

// Per-entity combat stats (override global NPC_Gen_Ref for mercenaries).
int MercenaryGetAttackPower(const void* character);
int MercenaryGetDefenceValue(const void* character);

// Main-loop tick (called from NPC_AutoCreate every ~600ms).
void MercenaryTick(void);

// /merc chat command.  Returns true when handled (message consumed).
bool MercenaryHandleChat(int cn, const char* text);

// task-130: normal-player mercenary protocol (CMD_CHAT_DATA with
// CHATTYPE_MERC_PROTOCOL).  The owner is always the connection's current
// character; no admin token/port/force is involved.  Returns the reply text
// (DETAIL -> "D ...", PLAYER -> "P ...", actions -> "OK ..."/"ERR ...") and
// MercenarySendPlayerReply() delivers it as CHATTYPE_MERC_PROTOCOL_REPLY.
bool MercenaryHandlePlayerProtocol(int cn, const char *text, std::string &reply);
void MercenarySendPlayerReply(int cn, const std::string &text);

// GM AdminControl MERC\t<args> handler; returns an ASCII status line.
std::string MercenaryAdminCommand(const char* args);

// Called from killCharacter() when a mercenary entity dies.
void MercenaryOnMercDeath(void* victim, void* killer);

// Called at the end of addEXP(): grant independent mercenary exp (25% default).
// owner is the player who received the exp (may be the mercenary's owner),
// target the killed/hit monster.  Does not change player exp.
void MercenaryGrantCombatExp(void* owner, void* target, int exp, int criteria);

// Called from AddArea() after CMD_NPC_ADD for a mercenary so the newly-entering
// viewer gets the custom Merc-* name / owner label.
void MercenaryOnEntityAdded(int viewerCn, int npcId);

// task-155: monster taunt/aggro integration.  While a Taunt lock is active for
// this monster NPC index, the legacy monster AI's target re-selection
// (CAIManager::FindTarget -> NPC_IsWhoNearPC) must keep returning the taunting
// mercenary's wire target id (npcIndex + 10000).  Returns -1 when there is no
// active lock (expired, merc dead/dismissed, owner offline/GM, monster gone).
int MercenaryTauntTargetForMonster(int monsterIdx, unsigned long nowMs);

// task-162: called when a mercenary damages an ordinary monster (physical/magic).
// Writes the same 8 s lock for that monster only, so old client-driven AI monsters
// (ChairNum==0: SCHOLIUM2 newbie Rat/Slime/Cow/Sheep...) chase and attack the
// mercenary through the server-side driver, and legacy server-AI monsters keep
// targeting the mercenary through CAIManager::FindTarget.
void MercenaryTauntOnMercHit(void* monsterPtr, void* mercPtr);
