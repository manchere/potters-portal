-- Notifications: each member's inbox (the bell in the mobile and desktop
-- apps). Like the live updates (0027), they're made by triggers: members
-- change things through the API server while the desktop app writes to the
-- database directly, so the database is the one place that sees it all.
--
-- A row says what happened, not how to word it: the apps write the text
-- from kind + data, in their own language. Names are copied into data so a
-- notification still reads right after a rename or a delete.
--
--   kind              who gets it   data
--   duty_assigned     the member    duty_id, duty_type_name, duty_type_icon, service_date
--   duty_removed      the member    (same)
--   duty_moved        the member    (same) + from_date
--   duty_reminder     the member    service_date, duties [{name, icon}]
--   request_new       Admins        request_id, member_name, message, duty_type_name,
--                                   duty_type_icon, service_date
--   request_approved  the member    request_id, duty_type_name, duty_type_icon, service_date
--   request_denied    the member    (same)
--   feedback_new      Admins        feedback_id, feedback_kind, subject, member_name
--   item_status       Admins        item_id, item_name, status
CREATE TABLE notifications (
    id          BIGSERIAL PRIMARY KEY,
    user_id     BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    kind        TEXT NOT NULL CHECK (kind IN (
                    'duty_assigned', 'duty_removed', 'duty_moved', 'duty_reminder',
                    'request_new', 'request_approved', 'request_denied',
                    'feedback_new', 'item_status')),
    data        JSONB NOT NULL DEFAULT '{}',
    read_at     TIMESTAMPTZ,  -- NULL: unread
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE INDEX notifications_user_id_idx ON notifications(user_id, created_at DESC);

-- One reminder per member per Sunday, however often they're asked for.
CREATE UNIQUE INDEX notifications_reminder_key
    ON notifications(user_id, (data->>'service_date')) WHERE kind = 'duty_reminder';

-- Open apps update their bell straight away.
CREATE TRIGGER notifications_log_change AFTER INSERT OR UPDATE OR DELETE ON notifications
    FOR EACH ROW EXECUTE FUNCTION log_change('id');

-- Adds one to a member's inbox. Does nothing for nobody, or for a member
-- who is just being deleted (which takes them off their duties).
CREATE FUNCTION notify_member(member BIGINT, what TEXT, details JSONB) RETURNS void
LANGUAGE plpgsql AS $$
BEGIN
    INSERT INTO notifications (user_id, kind, data)
    SELECT u.id, what, details FROM users u WHERE u.id = member;

    -- Now and then, drop what's older than 90 days.
    IF random() < 0.01 THEN
        DELETE FROM notifications WHERE created_at < now() - interval '90 days';
    END IF;
END;
$$;

-- Adds one to every Admin's inbox, except whoever did it.
CREATE FUNCTION notify_admins(except_member BIGINT, what TEXT, details JSONB) RETURNS void
LANGUAGE sql AS $$
    SELECT notify_member(u.id, what, details)
    FROM users u WHERE u.is_admin AND u.id IS DISTINCT FROM except_member;
$$;

-- --- Duties ----------------------------------------------------------------

CREATE FUNCTION duty_details(duty BIGINT, duty_type BIGINT, sunday DATE) RETURNS JSONB
LANGUAGE sql STABLE AS $$
    SELECT jsonb_build_object(
        'duty_id', duty, 'duty_type_id', duty_type, 'service_date', sunday,
        'duty_type_name', t.name, 'duty_type_icon', t.icon)
    FROM duty_types t WHERE t.id = duty_type;
$$;

-- Takes back an unread notification from the last 10 minutes about the
-- same member, duty type and Sunday. An Admin working on the schedule puts
-- people on and off again, and pasting over a Sunday deletes and re-adds
-- everyone; a pair that cancels out shouldn't reach anyone.
CREATE FUNCTION take_back_duty_notification(member BIGINT, what TEXT, duty_type BIGINT, sunday DATE) RETURNS BOOLEAN
LANGUAGE plpgsql AS $$
BEGIN
    DELETE FROM notifications WHERE id = (
        SELECT id FROM notifications
        WHERE user_id = member AND kind = what AND read_at IS NULL
          AND created_at > now() - interval '10 minutes'
          AND data->'duty_type_id' = to_jsonb(duty_type)
          AND data->>'service_date' = sunday::text
        ORDER BY id DESC LIMIT 1);
    RETURN FOUND;
END;
$$;

CREATE FUNCTION notify_duty_change() RETURNS trigger
LANGUAGE plpgsql AS $$
DECLARE
    earlier  notifications;
BEGIN
    -- The same member and duty on another Sunday: moved.
    IF TG_OP = 'UPDATE' AND NEW.member_id = OLD.member_id
       AND NEW.duty_type_id = OLD.duty_type_id
       AND NEW.service_date >= CURRENT_DATE THEN
        -- Not told about the duty (or its last move) for long: correct that
        -- one instead of adding another.
        SELECT * INTO earlier FROM notifications
        WHERE user_id = NEW.member_id AND kind IN ('duty_assigned', 'duty_moved') AND read_at IS NULL
          AND created_at > now() - interval '10 minutes'
          AND data->'duty_id' = to_jsonb(NEW.id)
        ORDER BY id DESC LIMIT 1;
        IF NOT FOUND THEN
            PERFORM notify_member(NEW.member_id, 'duty_moved',
                duty_details(NEW.id, NEW.duty_type_id, NEW.service_date)
                || jsonb_build_object('from_date', OLD.service_date));
        ELSIF earlier.data->>'from_date' = NEW.service_date::text THEN
            DELETE FROM notifications WHERE id = earlier.id;  -- moved back
        ELSE
            UPDATE notifications
            SET data = data || jsonb_build_object('service_date', NEW.service_date)
            WHERE id = earlier.id;
        END IF;
        RETURN NULL;
    END IF;

    -- Otherwise someone came off it, someone went on it, or both. Changes
    -- to past Sundays are nobody's news.
    IF TG_OP <> 'INSERT' AND OLD.member_id IS NOT NULL AND OLD.service_date >= CURRENT_DATE THEN
        IF NOT take_back_duty_notification(OLD.member_id, 'duty_assigned', OLD.duty_type_id, OLD.service_date) THEN
            PERFORM notify_member(OLD.member_id, 'duty_removed',
                duty_details(OLD.id, OLD.duty_type_id, OLD.service_date));
        END IF;
    END IF;
    IF TG_OP <> 'DELETE' AND NEW.member_id IS NOT NULL AND NEW.service_date >= CURRENT_DATE THEN
        IF NOT take_back_duty_notification(NEW.member_id, 'duty_removed', NEW.duty_type_id, NEW.service_date) THEN
            PERFORM notify_member(NEW.member_id, 'duty_assigned',
                duty_details(NEW.id, NEW.duty_type_id, NEW.service_date));
        END IF;
    END IF;
    RETURN NULL;
END;
$$;

CREATE TRIGGER duties_notify_added_removed AFTER INSERT OR DELETE ON duties
    FOR EACH ROW EXECUTE FUNCTION notify_duty_change();
-- Not for a change of notes only.
CREATE TRIGGER duties_notify_changed AFTER UPDATE ON duties
    FOR EACH ROW
    WHEN ((OLD.member_id, OLD.duty_type_id, OLD.service_date)
          IS DISTINCT FROM (NEW.member_id, NEW.duty_type_id, NEW.service_date))
    EXECUTE FUNCTION notify_duty_change();

-- Reminds a member of a Sunday they serve on, from 3 days before. The API
-- server and the desktop app call this whenever they read an inbox, so it
-- needs no daily job; one could call it for every member.
CREATE FUNCTION create_duty_reminders(member BIGINT) RETURNS void
LANGUAGE sql AS $$
    INSERT INTO notifications (user_id, kind, data)
    SELECT d.member_id, 'duty_reminder', jsonb_build_object(
        'service_date', d.service_date,
        'duties', jsonb_agg(jsonb_build_object('name', t.name, 'icon', t.icon) ORDER BY t.name))
    FROM duties d JOIN duty_types t ON t.id = d.duty_type_id
    WHERE d.member_id = member
      AND d.service_date BETWEEN CURRENT_DATE AND CURRENT_DATE + 3
      -- Only just given this duty: that notification is reminder enough.
      AND NOT EXISTS (
          SELECT 1 FROM notifications n
          WHERE n.user_id = member AND n.kind IN ('duty_assigned', 'duty_moved')
            AND n.data->'duty_type_id' = to_jsonb(d.duty_type_id)
            AND n.data->>'service_date' = d.service_date::text
            AND n.created_at >= d.service_date - 3)
      -- Checked here too, so reading an inbox doesn't use up an id each time.
      AND NOT EXISTS (
          SELECT 1 FROM notifications n
          WHERE n.user_id = member AND n.kind = 'duty_reminder'
            AND n.data->>'service_date' = d.service_date::text)
    GROUP BY d.member_id, d.service_date
    ON CONFLICT DO NOTHING;
$$;

-- --- Time-off requests -------------------------------------------------------

CREATE FUNCTION notify_request_change() RETURNS trigger
LANGUAGE plpgsql AS $$
DECLARE
    details  JSONB;
    sunday   DATE;
BEGIN
    SELECT duty_details(d.id, d.duty_type_id, d.service_date) || jsonb_build_object('request_id', NEW.id),
           d.service_date
    INTO details, sunday
    FROM duties d WHERE d.id = NEW.duty_id;

    IF TG_OP = 'INSERT' THEN
        PERFORM notify_admins(NEW.user_id, 'request_new', details || jsonb_build_object(
            'message', NEW.message,
            'member_name', (SELECT name FROM users WHERE id = NEW.user_id)));
        RETURN NULL;
    END IF;

    -- Decided: nothing left for the other Admins to do.
    UPDATE notifications SET read_at = now()
    WHERE kind = 'request_new' AND read_at IS NULL AND data->'request_id' = to_jsonb(NEW.id);

    IF NEW.status = 'approved' THEN
        -- Approving takes them off the duty in the same transaction (so with
        -- the same now()); "approved" already says so.
        DELETE FROM notifications
        WHERE user_id = NEW.user_id AND kind = 'duty_removed' AND created_at = now()
          AND data->'duty_id' = to_jsonb(NEW.duty_id);
    END IF;
    PERFORM notify_member(NEW.user_id, 'request_' || NEW.status, details);
    RETURN NULL;
END;
$$;

CREATE TRIGGER requests_notify_new AFTER INSERT ON non_availability_requests
    FOR EACH ROW EXECUTE FUNCTION notify_request_change();
CREATE TRIGGER requests_notify_decided AFTER UPDATE ON non_availability_requests
    FOR EACH ROW
    WHEN (OLD.status IS DISTINCT FROM NEW.status AND NEW.status IN ('approved', 'denied'))
    EXECUTE FUNCTION notify_request_change();

-- --- Feedback ------------------------------------------------------------------

CREATE FUNCTION notify_feedback_change() RETURNS trigger
LANGUAGE plpgsql AS $$
BEGIN
    IF TG_OP = 'INSERT' THEN
        PERFORM notify_admins(NEW.member_id, 'feedback_new', jsonb_build_object(
            'feedback_id', NEW.id, 'feedback_kind', NEW.kind, 'subject', NEW.subject,
            'member_name', (SELECT name FROM users WHERE id = NEW.member_id)));
    ELSE
        -- Marked done: nothing left for the other Admins to do.
        UPDATE notifications SET read_at = now()
        WHERE kind = 'feedback_new' AND read_at IS NULL AND data->'feedback_id' = to_jsonb(NEW.id);
    END IF;
    RETURN NULL;
END;
$$;

CREATE TRIGGER feedback_notify_new AFTER INSERT ON feedback
    FOR EACH ROW EXECUTE FUNCTION notify_feedback_change();
CREATE TRIGGER feedback_notify_done AFTER UPDATE ON feedback
    FOR EACH ROW WHEN (OLD.status = 'open' AND NEW.status = 'done')
    EXECUTE FUNCTION notify_feedback_change();

-- --- Inventory -------------------------------------------------------------------

CREATE FUNCTION notify_item_status() RETURNS trigger
LANGUAGE plpgsql AS $$
BEGIN
    PERFORM notify_admins(NULL, 'item_status', jsonb_build_object(
        'item_id', NEW.id, 'item_name', NEW.name, 'status', NEW.status));
    RETURN NULL;
END;
$$;

CREATE TRIGGER items_notify_status AFTER UPDATE ON items
    FOR EACH ROW
    WHEN (OLD.status IS DISTINCT FROM NEW.status AND NEW.status IN ('missing', 'broken', 'lost'))
    EXECUTE FUNCTION notify_item_status();
