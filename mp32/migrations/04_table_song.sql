
CREATE TABLE IF NOT EXISTS songs (
    -- ID
    id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,

    -- Public info
    album_id BIGINT NOT NULL REFERENCES albums(id),
    names VARCHAR(150) NOT NULL,
    duration INTEGER NOT NULL CHECK (duration > 0)
);
