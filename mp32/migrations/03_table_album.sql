
CREATE TABLE IF NOT EXISTS albums (
    -- ID
    id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,

    -- Private info
    serial_number VARCHAR(100) NOT NULL UNIQUE,

    -- Public info
    user_id BIGINT NOT NULL REFERENCES users(id),
    names VARCHAR(150) NOT NULL,
    cover TEXT,
    creator VARCHAR(150) NOT NULL,
    release_date DATE,
    upload_date TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
