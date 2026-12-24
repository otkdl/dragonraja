-- task-79 mercenary first slice: explicit migration (ISOLATED TEST DB ONLY by default).
-- DO NOT run this on the live/shared database unless the operator explicitly intends to.
-- MapServer never creates this table unless mercenary.ini [mercenary] AutoMigrate=1.
--
-- One row per owner character.  owner_name is the CHARLIST name, owner_char_id is
-- the numeric character id (chrlst.total_id).  state: 0=not hired(dismissed archive),
-- 1=active, 2=dead (awaiting hospital revive).  mode: 0=follow,1=hold,2=stop.
-- eq1..eq8 are reserved read-only equipment slots for the M1 equipment panel.
CREATE TABLE IF NOT EXISTS mercenary (
  owner_name       VARCHAR(32)  NOT NULL PRIMARY KEY,
  owner_char_id    INT          NOT NULL DEFAULT 0,
  merc_class       TINYINT UNSIGNED NOT NULL DEFAULT 1, -- 1 warrior,2 mage,3 priest,4 rogue
  name             VARCHAR(32)  NOT NULL DEFAULT '',
  level            INT          NOT NULL DEFAULT 1,
  exp              BIGINT       NOT NULL DEFAULT 0,
  state            TINYINT      NOT NULL DEFAULT 0,
  mode             TINYINT      NOT NULL DEFAULT 0,
  hp               INT          NOT NULL DEFAULT 0,
  eq1              INT          NOT NULL DEFAULT 0,
  eq2              INT          NOT NULL DEFAULT 0,
  eq3              INT          NOT NULL DEFAULT 0,
  eq4              INT          NOT NULL DEFAULT 0,
  eq5              INT          NOT NULL DEFAULT 0,
  eq6              INT          NOT NULL DEFAULT 0,
  eq7              INT          NOT NULL DEFAULT 0,
  eq8              INT          NOT NULL DEFAULT 0,
  created_at       DATETIME     NULL,
  updated_at       DATETIME     NULL,
  dismissed_at     DATETIME     NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Verification (run manually):
--   SELECT owner_name, merc_class, name, level, exp, state, mode, hp
--     FROM mercenary ORDER BY owner_name;
--   SHOW CREATE TABLE mercenary;
