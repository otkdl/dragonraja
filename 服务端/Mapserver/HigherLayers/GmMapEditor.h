// GmMapEditor.h -- M4a in-game GM map editor server side.
//
// The original .map/.toi2 files are never modified.  GM edits live in a small
// per-map overlay file (GameServerDataPath/gm-map-overlay/<map>.txt) plus an
// undo stack under <AuditDir>/gm-map-backups/<map>/.  The overlay is applied
// to TileMap at map startup and after every edit; "revert last/all" restores
// overlay snapshots and reloads the base map.
#pragma once

#include <string>

namespace gmmap
{

// Load the overlay for the current map and apply it to TileMap.  Must be
// called after MapBuild/LoadTOI and after the [GmDev] token/audit config is
// available (g_gmEnabled gate).  Safe to call again on map reload.
bool LoadAtStartup(const std::string &auditDir);

// Per-tick (MapServer main loop, ~100 ms): fires GM warp records when a player
// steps into a warp rectangle.  Must run on the main server thread.
void Tick();

// Runtime guards used by MapServer gameplay code (bounds checked).
bool IsNoAttack(int tileX, int tileY);
bool IsNoMagic(int tileX, int tileY);
bool IsNoWalk(int tileX, int tileY);
bool IsReady();

// Full sync text (meta + overlay lines).  Chunked by the AdminControl handler.
std::string BuildSyncText();
std::string MapKey();
std::string MapFilePath();

// Mutating operations.  Each returns true by pointer and reports a short
// human-readable message for the ACK/audit.  opName/args/detail are for audit.
bool ApplyAttr(const std::string &payload, std::string &msg, std::string &args, std::string &detail);
bool ApplyTile(const std::string &payload, std::string &msg, std::string &args, std::string &detail);
bool ApplyGround(const std::string &payload, std::string &msg, std::string &args, std::string &detail);
bool ApplyObject(const std::string &payload, std::string &msg, std::string &args, std::string &detail);
bool ApplyWarp(const std::string &payload, std::string &msg, std::string &args, std::string &detail);
bool ApplyRevert(const std::string &payload, std::string &msg, std::string &args, std::string &detail);

} // namespace gmmap
