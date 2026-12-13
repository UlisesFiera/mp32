CREATE TABLE IF NOT EXISTS friendships (
    user_a       BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    user_b       BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    status       TEXT NOT NULL DEFAULT 'pending'
                 CHECK (status IN ('pending', 'accepted', 'blocked')),
    requested_by BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    created_at   TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (user_a, user_b),
    CHECK (user_a < user_b),
    CHECK (requested_by IN (user_a, user_b))
);

-- The primary key indexes user_a; this one covers the other side of the pair.
CREATE INDEX IF NOT EXISTS friendships_user_b_idx ON friendships (user_b);