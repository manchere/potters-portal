-- One record per Sunday: how many came (one headcount, by an usher) and
-- the offering collected. Entered by members of the Ushering team or an
-- Admin, from the mobile app (Home > Sunday count) or the desktop
-- Attendance page.
--
-- offering_cents is the offering in euro cents (NULL until it's known), so
-- sums stay exact.
CREATE TABLE sunday_records (
    service_date    DATE PRIMARY KEY CHECK (EXTRACT(ISODOW FROM service_date) = 7),
    attendance      INTEGER NOT NULL DEFAULT 0 CHECK (attendance >= 0),
    offering_cents  BIGINT CHECK (offering_cents >= 0),
    notes           TEXT NOT NULL DEFAULT '',
    recorded_by     INTEGER REFERENCES users(id) ON DELETE SET NULL,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT now()
);

-- Live updates (see 0027): the row is named by its date.
CREATE TRIGGER sunday_records_log_change AFTER INSERT OR UPDATE OR DELETE ON sunday_records
    FOR EACH ROW EXECUTE FUNCTION log_change('service_date');
