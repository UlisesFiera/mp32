package main

import (
	"context"
	"log"
	"os"
	"strings"

	"golang.org/x/crypto/bcrypt"
)

// ensureRoot creates the root account from the environment, or resets it when
// it already exists, so the .env file is always the source of truth.
func (app *app) ensureRoot() error {
	username := strings.TrimSpace(os.Getenv("ROOT_USERNAME"))
	email := strings.ToLower(strings.TrimSpace(os.Getenv("ROOT_EMAIL")))
	password := os.Getenv("ROOT_PASSWORD")

	if username == "" || email == "" || password == "" {
		log.Println("root bootstrap skipped: ROOT_USERNAME, ROOT_EMAIL and ROOT_PASSWORD must be set")
		return nil
	}

	hash, err := bcrypt.GenerateFromPassword([]byte(password), bcrypt.DefaultCost)
	if err != nil {
		return err
	}

	_, err = app.db.Exec(context.Background(),
		`INSERT INTO users (name, username, email, password_hash, role)
		 VALUES ('Root', $1, $2, $3, 'root')
		 ON CONFLICT (username) DO UPDATE
		 SET email = EXCLUDED.email,
		     password_hash = EXCLUDED.password_hash,
		     role = 'root'`,
		username, email, hash,
	)

	return err
}