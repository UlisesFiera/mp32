package main

import (
	"errors"
	"log"
	"net/http"

	"github.com/jackc/pgx/v5"
)

// Roles stored in users.role.
const (
	roleUser       = "user"
	roleEnterprise = "enterprise"
	roleRoot       = "root"
)

// errForbidden means the role is valid but not allowed to use this endpoint.
var errForbidden = errors.New("forbidden")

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
		`SELECT u.id, u.name, u.username, u.email, u.role, u.created_at
		 FROM sessions s
		 JOIN users u ON u.id = s.user_id
		 WHERE s.token = $1 AND s.expires_at > NOW()`,
		cookie.Value,
	).Scan(&u.ID, &u.Name, &u.Username, &u.Email, &u.Role, &u.CreatedAt)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			return userResponse{}, errNotAuthenticated
		}
		return userResponse{}, err
	}

	return u, nil
}

// appUser is currentUser plus the rule that enterprise accounts only manage
// the catalogue, so they cannot use the social features.
func (app *app) appUser(r *http.Request) (userResponse, error) {
	user, err := app.currentUser(r)
	if err != nil {
		return userResponse{}, err
	}

	if user.Role == roleEnterprise {
		return userResponse{}, errForbidden
	}

	return user, nil
}

// rootUser is currentUser plus the rule that only root may pass.
func (app *app) rootUser(r *http.Request) (userResponse, error) {
	user, err := app.currentUser(r)
	if err != nil {
		return userResponse{}, err
	}

	if user.Role != roleRoot {
		return userResponse{}, errForbidden
	}

	return user, nil
}

// catalogUser allows the roles that manage the album catalogue.
func (app *app) catalogUser(r *http.Request) (userResponse, error) {
	user, err := app.currentUser(r)
	if err != nil {
		return userResponse{}, err
	}

	if user.Role != roleEnterprise && user.Role != roleRoot {
		return userResponse{}, errForbidden
	}

	return user, nil
}

// writeAuthFailure answers a failed currentUser call: 401 when the session is
// missing or dead, 500 when the database itself failed.
func writeAuthFailure(w http.ResponseWriter, err error) {
	if errors.Is(err, errNotAuthenticated) {
		writeError(w, http.StatusUnauthorized, "not_authenticated", "no active session")
		return
	}

	if errors.Is(err, errForbidden) {
		writeError(w, http.StatusForbidden, "forbidden", "your role cannot use this feature")
		return
	}

	log.Printf("auth failure: %v", err)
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
