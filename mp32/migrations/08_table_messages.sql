CREATE TABLE IF NOT EXISTS messages (
    id           BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    sender_id    BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    recipient_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    body         TEXT NOT NULL,
    created_at   TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    read_at      TIMESTAMPTZ,
    CHECK (sender_id <> recipient_id)
);

-- A conversation is read from both sides, so each direction gets its index.
CREATE INDEX IF NOT EXISTS messages_sender_id_created_at_idx ON messages (sender_id, created_at);
CREATE INDEX IF NOT EXISTS messages_recipient_id_created_at_idx ON messages (recipient_id, created_at);