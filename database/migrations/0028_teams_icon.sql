-- Teams (Ushers, Sound desk, Media, ...) get an emoji icon like duty types
-- already have, picked from a suggested list in Add/Edit Team and shown
-- inside the team's badge. Existing teams start with the generic 👥.
ALTER TABLE teams ADD COLUMN icon TEXT NOT NULL DEFAULT '👥';
