-- task-79 / M1 / task-129 AUTO-REPLACE: explicit schema (fresh install AND
-- idempotent upgrade of the old one-row-per-owner table).
-- DO NOT run this on the live/shared database unless the operator explicitly intends to.
-- MapServer never creates/alter this table unless mercenary.ini [mercenary] AutoMigrate=1.
--
-- task-129 model: one row per (owner_name, merc_class), so every character can keep
-- one saved record per class.  state: 0=archived (dismissed or auto-replaced),
-- 1=active (current mercenary), 2=dead (current mercenary awaiting hospital revive).
-- task-168 mode: 0=follow, 1=hold, 2=stop, 3=attack (UI name "跟随+攻击", default).
--   The DEFAULT 3 is for brand-new tables / manual INSERTs that omit mode only; the
--   server always writes mode explicitly.  Existing rows are never rewritten by
--   this script: valid stored 0/1/2/3 (including the old 0 = follow) stay as-is.
-- At most ONE row per owner may be state 1 or 2: the generated column active_owner
-- is owner_name for active/dead rows and NULL for archives, and its UNIQUE key makes
-- a double-active state impossible in the database itself.  The server additionally
-- performs archive-old -> restore/new-target in one InnoDB transaction.
-- eq1..eq8 are the reserved equipment slots (persisted verbatim across switches);
-- dismissed_at is set when a row is archived and cleared when it becomes current.
--
-- Old data compatibility: the legacy table has PRIMARY KEY(owner_name) and is
-- upgraded in place.  Its existing row is kept as-is (an already archived state=0
-- row stays the saved record for its class; an active/dead row stays current).
-- No rows are deleted or rewritten by this migration.
--
-- Pre-migration backup (recommended, on the target DB):
--   mysqldump --single-transaction --databases <db> --tables mercenary > mercenary-pre-auto-replace.sql
-- Rollback: sql/mercenary-rollback-auto-replace.sql (lossy for multi-class archives;
-- restore the dump for full fidelity).
--
-- Usage: mysql -h127.0.0.1 -P<port> -uroot <db> < mercenary-schema.sql
-- The script is safe to run repeatedly (fresh, already-migrated, or legacy table).

CREATE TABLE IF NOT EXISTS mercenary (
  owner_name       VARCHAR(32)      NOT NULL,
  owner_char_id    INT              NOT NULL DEFAULT 0,
  merc_class       TINYINT UNSIGNED NOT NULL DEFAULT 1, -- 1 warrior,2 mage,3 priest,4 rogue
  name             VARCHAR(32)      NOT NULL DEFAULT '',
  level            INT              NOT NULL DEFAULT 1,
  exp              BIGINT           NOT NULL DEFAULT 0,
  state            TINYINT          NOT NULL DEFAULT 0,
  mode             TINYINT          NOT NULL DEFAULT 3, -- task-168: fresh default = 跟随+攻击; existing rows untouched
  hp               INT              NOT NULL DEFAULT 0,
  eq1              INT              NOT NULL DEFAULT 0,
  eq2              INT              NOT NULL DEFAULT 0,
  eq3              INT              NOT NULL DEFAULT 0,
  eq4              INT              NOT NULL DEFAULT 0,
  eq5              INT              NOT NULL DEFAULT 0,
  eq6              INT              NOT NULL DEFAULT 0,
  eq7              INT              NOT NULL DEFAULT 0,
  eq8              INT              NOT NULL DEFAULT 0,
  created_at       DATETIME         NULL,
  updated_at       DATETIME         NULL,
  dismissed_at     DATETIME         NULL,
  active_owner     VARCHAR(32) GENERATED ALWAYS AS
                     (CASE WHEN state IN (1,2) THEN owner_name ELSE NULL END) STORED,
  PRIMARY KEY (owner_name, merc_class),
  UNIQUE KEY uniq_merc_active_owner (active_owner)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- ---- idempotent in-place upgrade of the legacy one-row-per-owner table --------
DROP PROCEDURE IF EXISTS merc_migrate_auto_replace;
DELIMITER //
CREATE PROCEDURE merc_migrate_auto_replace()
BEGIN
  DECLARE v_pk INT DEFAULT 0;
  DECLARE v_col INT DEFAULT 0;
  DECLARE v_idx INT DEFAULT 0;

  SELECT COUNT(*) INTO v_pk FROM information_schema.STATISTICS
   WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary'
     AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class';
  IF v_pk = 0 THEN
    -- Legacy PK(owner_name) -> PK(owner_name, merc_class).  The legacy PK guaranteed
    -- at most one row per owner, so no duplicate (owner,class) can exist here.
    ALTER TABLE mercenary DROP PRIMARY KEY, ADD PRIMARY KEY (owner_name, merc_class);
  END IF;

  SELECT COUNT(*) INTO v_col FROM information_schema.COLUMNS
   WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND COLUMN_NAME='active_owner';
  IF v_col = 0 THEN
    ALTER TABLE mercenary ADD COLUMN active_owner VARCHAR(32) GENERATED ALWAYS AS
      (CASE WHEN state IN (1,2) THEN owner_name ELSE NULL END) STORED;
  END IF;

  SELECT COUNT(*) INTO v_idx FROM information_schema.STATISTICS
   WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary'
     AND INDEX_NAME='uniq_merc_active_owner';
  IF v_idx = 0 THEN
    -- Fails loudly (and aborts the migration) if a broken legacy table somehow
    -- holds two non-archived rows for the same owner; nothing is deleted silently.
    ALTER TABLE mercenary ADD UNIQUE KEY uniq_merc_active_owner (active_owner);
  END IF;
END//
DELIMITER ;
CALL merc_migrate_auto_replace();
DROP PROCEDURE IF EXISTS merc_migrate_auto_replace;

-- Verification (run manually):
--   SHOW CREATE TABLE mercenary;
--   SELECT owner_name, merc_class, name, level, exp, state, mode, hp, active_owner
--     FROM mercenary ORDER BY owner_name, merc_class;
