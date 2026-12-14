package main

import (
	"errors"
	"net/http"

	"github.com/jackc/pgx/v5"
)

// errNotAuthenticated means the request has no usable session.
var errNotAuthenticated = errors.New("not authenticated")

// currentUser resolves the session cookie into a user row.
// Every authenticated handler calls this instead of repeating the query.
func (app *app) currentUser(r *http.Request) (userResponse, error) {
	cookie, err := r.Cookie("session")
	if err != nil {
		return userResponse{}, errNotAuthenticated
	}

	var u userResponse
	err = app.db.QueryRow(r.Context(),
		`SELECT u.id, u.name, u.username, u.email, u.created_at
		 FROM sessions s
		 JOIN users u ON u.id = s.user_id
		 WHERE s.token = $1 AND s.expires_at > NOW()`,
		cookie.Value,
	).Scan(&u.ID, &u.Name, &u.Username, &u.Email, &u.CreatedAt)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			return userResponse{}, errNotAuthenticated
		}
		return userResponse{}, err
	}

	return u, nil
}

// writeAuthFailure answers a failed currentUser call: 401 when the session is
// missing or dead, 500 when the database itself failed.
func writeAuthFailure(w http.ResponseWriter, err error) {
	if errors.Is(err, errNotAuthenticated) {
		writeError(w, http.StatusUnauthorized, "not_authenticated", "no active session")
		return
	}

	writeError(w, http.StatusInternalServerError, "internal_error", "could not process request")
}

// authHandler serves GET /auth: it returns the user behind the session cookie.
func (app *app) authHandler(w http.ResponseWriter, r *http.Request) {
	user, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	writeJSON(w, http.StatusOK, user)
}