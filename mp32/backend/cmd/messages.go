package main

import (
	"encoding/json"
	"errors"
	"log"
	"net/http"
	"strconv"
	"strings"
	"time"

	"github.com/go-chi/chi/v5"
	"github.com/jackc/pgx/v5"
)

// messageEntry is one message of a conversation, seen from the reader's side.
type messageEntry struct {
	ID        int64     `json:"id"`
	Mine      bool      `json:"mine"`
	Body      string    `json:"body"`
	CreatedAt time.Time `json:"created_at"`
	Read      bool      `json:"read"`
}

func (app *app) conversationHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	username := strings.TrimSpace(chi.URLParam(r, "username"))

	var targetID int64
	err = app.db.QueryRow(r.Context(), `SELECT id FROM users WHERE username = $1`, username).Scan(&targetID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("conversation lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load conversation")
		return
	}

	a, b := me.ID, targetID
	if a > b {
		a, b = b, a
	}

	// Only friends can read each other's messages.
	var exists int
	err = app.db.QueryRow(r.Context(),
		`SELECT 1 FROM friendships WHERE user_a = $1 AND user_b = $2 AND status = 'accepted'`,
		a, b,
	).Scan(&exists)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusForbidden, "not_friends", "you are not friends with that user")
			return
		}

		log.Printf("conversation friendship check failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load conversation")
		return
	}

	// The cursor is the highest id the client already has.
	after, _ := strconv.ParseInt(r.URL.Query().Get("after"), 10, 64)

	rows, err := app.db.Query(r.Context(),
		`SELECT id, sender_id, body, created_at, read_at IS NOT NULL
		 FROM messages
		 WHERE ((sender_id = $1 AND recipient_id = $2)
		     OR (sender_id = $2 AND recipient_id = $1))
		   AND id > $3
		 ORDER BY id DESC
		 LIMIT 100`,
		me.ID, targetID, after,
	)
	if err != nil {
		log.Printf("conversation query failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load conversation")
		return
	}
	defer rows.Close()

	messages := []messageEntry{}
	for rows.Next() {
		var m messageEntry
		var senderID int64
		if err := rows.Scan(&m.ID, &senderID, &m.Body, &m.CreatedAt, &m.Read); err != nil {
			log.Printf("conversation scan failed: %v", err)
			writeError(w, http.StatusInternalServerError, "internal_error", "could not load conversation")
			return
		}

		m.Mine = senderID == me.ID
		messages = append(messages, m)
	}
	if err := rows.Err(); err != nil {
		log.Printf("conversation query failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load conversation")
		return
	}

	// The query walks backwards to keep the newest page; the client reads forwards.
	for i, j := 0, len(messages)-1; i < j; i, j = i+1, j-1 {
		messages[i], messages[j] = messages[j], messages[i]
	}

	writeJSON(w, http.StatusOK, map[string]any{"messages": messages})
}

// sendMessageBody is the JSON body of POST /messages/{username}.
type sendMessageBody struct {
	Body string `json:"body"`
}

func (app *app) sendMessageHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	username := strings.TrimSpace(chi.URLParam(r, "username"))

	var req sendMessageBody
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	req.Body = strings.TrimSpace(req.Body)
	if req.Body == "" {
		writeError(w, http.StatusBadRequest, "validation_error", "body is required")
		return
	}
	if len(req.Body) > 4000 {
		writeError(w, http.StatusBadRequest, "validation_error", "body is too long")
		return
	}

	var targetID int64
	err = app.db.QueryRow(r.Context(), `SELECT id FROM users WHERE username = $1`, username).Scan(&targetID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("send message lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not send message")
		return
	}

	a, b := me.ID, targetID
	if a > b {
		a, b = b, a
	}

	var exists int
	err = app.db.QueryRow(r.Context(),
		`SELECT 1 FROM friendships WHERE user_a = $1 AND user_b = $2 AND status = 'accepted'`,
		a, b,
	).Scan(&exists)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusForbidden, "not_friends", "you are not friends with that user")
			return
		}

		log.Printf("send message friendship check failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not send message")
		return
	}

	var sent messageEntry
	sent.Mine = true
	err = app.db.QueryRow(r.Context(),
		`INSERT INTO messages (sender_id, recipient_id, body)
		 VALUES ($1, $2, $3)
		 RETURNING id, body, created_at`,
		me.ID, targetID, req.Body,
	).Scan(&sent.ID, &sent.Body, &sent.CreatedAt)
	if err != nil {
		log.Printf("send message insert failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not send message")
		return
	}

	writeJSON(w, http.StatusCreated, sent)
}

func (app *app) readConversationHandler(w http.ResponseWriter, r *http.Request) {
	me, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	username := strings.TrimSpace(chi.URLParam(r, "username"))

	var senderID int64
	err = app.db.QueryRow(r.Context(), `SELECT id FROM users WHERE username = $1`, username).Scan(&senderID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "user_not_found", "no user with that username")
			return
		}

		log.Printf("read conversation lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not mark conversation")
		return
	}

	// Only rows addressed to me are touched, so no other check is needed.
	if _, err := app.db.Exec(r.Context(),
		`UPDATE messages SET read_at = COALESCE(read_at, NOW())
		 WHERE recipient_id = $1 AND sender_id = $2 AND read_at IS NULL`,
		me.ID, senderID,
	); err != nil {
		log.Printf("read conversation failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not mark conversation")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}