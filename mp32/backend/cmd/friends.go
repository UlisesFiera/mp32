package main

import (
	"encoding/json"
	"errors"
	"log"
	"net/http"
	"strings"

	"github.com/go-chi/chi/v5"
	"github.com/jackc/pgx/v5"
)

// friendEntry is the public view of the other side of a friendship.
type friendEntry struct {
	Username string `json:"username"`
	Name     string `json:"name"`
}

func (app *app) listFriendsHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	// The pair is stored ordered, so the other user is whichever side is not me.
	rows, err := app.db.Query(r.Context(),
		`SELECT u.username, u.name, f.status, f.requested_by
		 FROM friendships f
		 JOIN users u ON u.id = CASE
		                          WHEN f.user_a = $1 THEN f.user_b
		                          ELSE f.user_a
		                        END
		 WHERE $1 IN (f.user_a, f.user_b)
		   AND f.status IN ('pending', 'accepted')
		 ORDER BY u.username`,
		me.ID,
	)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load friends")
		return
	}
	defer rows.Close()

	// Always three arrays, never null, so the frontend can iterate without checks.
	friends := []friendEntry{}
	incoming := []friendEntry{}
	outgoing := []friendEntry{}

	for rows.Next() {
		var entry friendEntry
		var status string
		var requestedBy int64
		if err := rows.Scan(&entry.Username, &entry.Name, &status, &requestedBy); err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error", "could not load friends")
			return
		}

		switch {
		case status == "accepted":
			friends = append(friends, entry)
		case requestedBy == me.ID:
			outgoing = append(outgoing, entry)
		default:
			incoming = append(incoming, entry)
		}
	}
	if err := rows.Err(); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load friends")
		return
	}

	writeJSON(w, http.StatusOK, map[string]any{
		"friends":  friends,
		"incoming": incoming,
		"outgoing": outgoing,
	})
}

// friendRequestBody is the JSON body of POST /friends.
type friendRequestBody struct {
	Username string `json:"username"`
}

func (app *app) requestFriendHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	var req friendRequestBody
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	req.Username = strings.TrimSpace(req.Username)
	if req.Username == "" {
		writeError(w, http.StatusBadRequest, "validation_error", "username is required")
		return
	}

	if req.Username == me.Username {
		writeError(w, http.StatusBadRequest, "validation_error", "you cannot add yourself")
		return
	}

	ctx := r.Context()
	tx, err := app.db.Begin(ctx)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create request")
		return
	}
	// Safety net: if anything below returns early, nothing is committed.
	defer tx.Rollback(ctx)

	var targetID int64
	err = tx.QueryRow(ctx, `SELECT id FROM users WHERE username = $1`, req.Username).Scan(&targetID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create request")
		return
	}

	// The pair is stored ordered, so this is the row that would already exist.
	a, b := me.ID, targetID
	if a > b {
		a, b = b, a
	}

	var status string
	var requestedBy int64
	err = tx.QueryRow(ctx,
		`SELECT status, requested_by FROM friendships WHERE user_a = $1 AND user_b = $2`,
		a, b,
	).Scan(&status, &requestedBy)
	if err == nil {
		switch status {
		case "accepted":
			writeError(w, http.StatusConflict, "already_friends", "you are already friends")
		case "blocked":
			writeError(w, http.StatusForbidden, "blocked", "this user is blocked")
		default:
			writeError(w, http.StatusConflict, "request_pending", "a request already exists")
		}
		return
	}
	if !errors.Is(err, pgx.ErrNoRows) {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create request")
		return
	}

	// Both writes belong to the same logical fact: request plus notification.
	if _, err := tx.Exec(ctx,
		`INSERT INTO friendships (user_a, user_b, status, requested_by)
		 VALUES ($1, $2, 'pending', $3)`,
		a, b, me.ID,
	); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create request")
		return
	}

	if _, err := tx.Exec(ctx,
		`INSERT INTO notifications (user_id, actor_id, type, payload)
		 VALUES ($1, $2, 'friend_request', jsonb_build_object('username', $3::text))`,
		targetID, me.ID, me.Username,
	); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create request")
		return
	}

	if err := tx.Commit(ctx); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create request")
		return
	}

	writeJSON(w, http.StatusCreated, map[string]any{
		"username":   req.Username,
		"friendship": "pending_out",
	})
}

func (app *app) acceptFriendHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	// The username comes from the route pattern /friends/{username}/accept.
	username := strings.TrimSpace(chi.URLParam(r, "username"))

	ctx := r.Context()
	tx, err := app.db.Begin(ctx)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}
	defer tx.Rollback(ctx)

	var targetID int64
	err = tx.QueryRow(ctx, `SELECT id FROM users WHERE username = $1`, username).Scan(&targetID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("accept friend lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}

	a, b := me.ID, targetID
	if a > b {
		a, b = b, a
	}

	var status string
	var requestedBy int64
	err = tx.QueryRow(ctx,
		`SELECT status, requested_by FROM friendships WHERE user_a = $1 AND user_b = $2`,
		a, b,
	).Scan(&status, &requestedBy)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "request_not_found", "there is no request with that user")
			return
		}

		log.Printf("accept friend lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}

	if status == "blocked" {
		writeError(w, http.StatusForbidden, "blocked", "this user is blocked")
		return
	}
	if requestedBy == me.ID {
		writeError(w, http.StatusForbidden, "not_addressed", "only the receiver can accept a request")
		return
	}
	if status == "accepted" {
		// Idempotent: the caller already got what it wanted.
		writeJSON(w, http.StatusOK, map[string]any{
			"username":   username,
			"friendship": "accepted",
		})
		return
	}

	if _, err := tx.Exec(ctx,
		`UPDATE friendships SET status = 'accepted' WHERE user_a = $1 AND user_b = $2`,
		a, b,
	); err != nil {
		log.Printf("accept friend update failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}

	// The requester gets told; the original request stops being actionable.
	if _, err := tx.Exec(ctx,
		`INSERT INTO notifications (user_id, actor_id, type, payload)
		 VALUES ($1, $2, 'friend_accepted', jsonb_build_object('username', $3::text))`,
		requestedBy, me.ID, me.Username,
	); err != nil {
		log.Printf("accept friend notification failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}

	if _, err := tx.Exec(ctx,
		`UPDATE notifications SET resolved_at = NOW()
		 WHERE user_id = $1 AND actor_id = $2 AND type = 'friend_request' AND resolved_at IS NULL`,
		me.ID, requestedBy,
	); err != nil {
		log.Printf("accept friend resolve failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}

	if err := tx.Commit(ctx); err != nil {
		log.Printf("accept friend commit failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not accept request")
		return
	}

	writeJSON(w, http.StatusOK, map[string]any{
		"username":   username,
		"friendship": "accepted",
	})
}

func (app *app) deleteFriendHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	username := strings.TrimSpace(chi.URLParam(r, "username"))

	ctx := r.Context()
	tx, err := app.db.Begin(ctx)
	if err != nil {
		log.Printf("delete friend begin failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete friendship")
		return
	}
	defer tx.Rollback(ctx)

	var targetID int64
	err = tx.QueryRow(ctx, `SELECT id FROM users WHERE username = $1`, username).Scan(&targetID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("delete friend lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete friendship")
		return
	}

	a, b := me.ID, targetID
	if a > b {
		a, b = b, a
	}

	// Deleting a row that is not there is not an error: the end state is the same.
	if _, err := tx.Exec(ctx,
		`DELETE FROM friendships WHERE user_a = $1 AND user_b = $2`,
		a, b,
	); err != nil {
		log.Printf("delete friend failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete friendship")
		return
	}

	// A request that no longer exists must stop being actionable in both inboxes.
	if _, err := tx.Exec(ctx,
		`UPDATE notifications SET resolved_at = NOW()
		 WHERE type = 'friend_request' AND resolved_at IS NULL
		   AND ((user_id = $1 AND actor_id = $2) OR (user_id = $2 AND actor_id = $1))`,
		me.ID, targetID,
	); err != nil {
		log.Printf("delete friend resolve failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete friendship")
		return
	}

	if err := tx.Commit(ctx); err != nil {
		log.Printf("delete friend commit failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete friendship")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}