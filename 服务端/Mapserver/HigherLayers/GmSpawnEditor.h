// GmSpawnEditor.h -- M4b server-side GM spawn point editor.
//
// The original .skb file is never modified.  GM spawn edits live in a
// standalone per-map overlay:
//   <GameServerDataPath>/gm-spawn-overlay/<mapkey>.gm-spawn.txt
// plus global defaults in
//   <GameServerDataPath>/gm-spawn-overlay/_spawn-global.gm-spawn.txt
// and an undo stack under <AuditDir>/gm-spawn-backups/<mapkey>/undo-*.txt.
//
// The base spawn table (NPCgeneratePosition[0..baseCount-1], loaded from SKB)
// is treated as immutable; overlay-managed base points and GM-added points are
// driven by gmspawn::Tick() instead of the legacy 10-second NPC_AutoCreationProc.
#pragma once

#include <string>

namespace gmspawn
{

// Must be called after LoadSkillMapTable() has filled NPCgeneratePosition and
// after the [GmDev] config is available.  auditDir is the same AuditDir used by
// the GM map editor.  Returns false if the spawn overlay could not be prepared.
bool LoadAtStartup(const std::string &auditDir);

// Runtime state prepared?  Spawn ops are rejected while this is false.
bool IsReady();

// Chunked sync body (see protocol doc / lead contract):
//   V 1
//   G <enabled> <default_count> <default_range> <default_respawn>
//     <max_count> <max_range> <max_total_alive>
//   C <baseCount> <customCount> <nextId>
//   P <id> <npcindex> <x> <y> <count> <range> <respawn> <enabled> <editable>
//     <origin> <edited>
//   E
std::string BuildSyncText();

// Mutation op (GMDEV_MAP_OP_SPAWN): base/baseoff/baseon/basereset/add/set/
// disable/enable/del/revert.  See spawn-design.md for the exact text grammar.
bool ApplyMutation(const std::string &payload, std::string &msg,
                   std::string &args, std::string &detail);

// Global defaults op (GMDEV_MAP_OP_SPAWN_GLOBAL): key=value text.
bool ApplyGlobal(const std::string &payload, std::string &msg,
                 std::string &args, std::string &detail);

// True for runtime NPCgeneratePosition slots that are owned by the spawn
// overlay (an overridden/disabled base point, or any custom point).  The
// legacy NPC_AutoCreationProc must skip these; gmspawn::Tick drives them.
bool IsManagedSlot(int arrayIndex);

// Called from NPC_AutoCreate() after NPC_AutoCreationProc/2 (every long_terms
// tick, ~600 ms).  Fills due, enabled overlay points and honours respawn_sec.
void Tick();

// Called from killCharacter() after deadcount is assigned.  The argument is
// really CHARLIST*; void* avoids pulling CharList.h into this header.
// For an overlay-managed point with respawn_sec > 0 it shortens the corpse
// phase (deadcount=2) and schedules the refill at kill_time + respawn_sec.
void OnNpcKilled(void *npc);

// Called from RemoveNPCList() after curnpc was decremented for GT_SKB_FILE.
void OnGenerationRemoved(int arrayIndex);

} // namespace gmspawn
