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
	"github.com/jackc/pgx/v5/pgconn"
)

// createAlbumRequest is the JSON body of POST /albums.
type createAlbumRequest struct {
	SerialNumber string  `json:"serial_number"`
	Title        string  `json:"title"`
	Creator      string  `json:"creator"`
	Cover        *string `json:"cover"`
	ReleaseDate  *string `json:"release_date"`
}

// albumEntry is the public view of one album.
type albumEntry struct {
	SerialNumber string  `json:"serial_number"`
	Title        string  `json:"title"`
	Creator      string  `json:"creator"`
	Cover        *string `json:"cover"`
	ReleaseDate  *string `json:"release_date"`
}

func (app *app) createAlbumHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.catalogUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	var req createAlbumRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	req.SerialNumber = strings.TrimSpace(req.SerialNumber)
	req.Title = strings.TrimSpace(req.Title)
	req.Creator = strings.TrimSpace(req.Creator)

	if req.SerialNumber == "" || len(req.SerialNumber) > 100 {
		writeError(w, http.StatusBadRequest, "validation_error", "serial_number is required and must be at most 100 characters")
		return
	}
	if req.Title == "" || len(req.Title) > 150 {
		writeError(w, http.StatusBadRequest, "validation_error", "title is required and must be at most 150 characters")
		return
	}
	if req.Creator == "" || len(req.Creator) > 150 {
		writeError(w, http.StatusBadRequest, "validation_error", "creator is required and must be at most 150 characters")
		return
	}

	var releaseDate *time.Time
	if req.ReleaseDate != nil && *req.ReleaseDate != "" {
		parsed, err := time.Parse("2006-01-02", *req.ReleaseDate)
		if err != nil {
			writeError(w, http.StatusBadRequest, "validation_error", "release_date must be YYYY-MM-DD")
			return
		}

		releaseDate = &parsed
	}

	_, err := app.db.Exec(r.Context(),
		`INSERT INTO albums (serial_number, title, creator, cover, release_date)
		 VALUES ($1, $2, $3, $4, $5)`,
		req.SerialNumber, req.Title, req.Creator, req.Cover, releaseDate,
	)
	if err != nil {
		var pgErr *pgconn.PgError
		if errors.As(err, &pgErr) && pgErr.Code == "23505" {
			writeError(w, http.StatusConflict, "album_exists", "an album with that serial_number already exists")
			return
		}

		log.Printf("create album failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not create album")
		return
	}

	out := albumEntry{
		SerialNumber: req.SerialNumber,
		Title:        req.Title,
		Creator:      req.Creator,
		Cover:        req.Cover,
	}
	if releaseDate != nil {
		formatted := releaseDate.Format("2006-01-02")
		out.ReleaseDate = &formatted
	}

	writeJSON(w, http.StatusCreated, out)
}

// addSongRequest is the JSON body of POST /albums/{serial}/songs.
type addSongRequest struct {
	Title    string `json:"title"`
	TrackN   int32  `json:"track_n"`
	Duration int32  `json:"duration"`
}

// songEntry is the public view of one song.
type songEntry struct {
	Title    string `json:"title"`
	TrackN   int32  `json:"track_n"`
	Duration int32  `json:"duration"`
}

func (app *app) addSongHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.catalogUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	serial := strings.TrimSpace(chi.URLParam(r, "serial"))

	var req addSongRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeError(w, http.StatusBadRequest, "invalid_json", "request body must be a valid JSON object")
		return
	}

	req.Title = strings.TrimSpace(req.Title)
	if req.Title == "" || len(req.Title) > 150 {
		writeError(w, http.StatusBadRequest, "validation_error", "title is required and must be at most 150 characters")
		return
	}
	if req.TrackN <= 0 {
		writeError(w, http.StatusBadRequest, "validation_error", "track_n must be greater than zero")
		return
	}
	if req.Duration <= 0 {
		writeError(w, http.StatusBadRequest, "validation_error", "duration must be greater than zero")
		return
	}

	var albumID int64
	err := app.db.QueryRow(r.Context(), `SELECT id FROM albums WHERE serial_number = $1`, serial).Scan(&albumID)
	if err != nil {
		if errors.Is(err, pgx.ErrNoRows) {
			writeError(w, http.StatusNotFound, "album_not_found", "no album with that serial_number")
			return
		}

		log.Printf("add song lookup failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not add song")
		return
	}

	_, err = app.db.Exec(r.Context(),
		`INSERT INTO songs (album_id, title, track_n, duration)
		 VALUES ($1, $2, $3, $4)`,
		albumID, req.Title, req.TrackN, req.Duration,
	)
	if err != nil {
		var pgErr *pgconn.PgError
		if errors.As(err, &pgErr) && pgErr.Code == "23505" {
			writeError(w, http.StatusConflict, "track_taken", "that track number is already used in this album")
			return
		}

		log.Printf("add song failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not add song")
		return
	}

	writeJSON(w, http.StatusCreated, songEntry{
		Title:    req.Title,
		TrackN:   req.TrackN,
		Duration: req.Duration,
	})
}

func (app *app) deleteAlbumHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.rootUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	serial := strings.TrimSpace(chi.URLParam(r, "serial"))

	tag, err := app.db.Exec(r.Context(), `DELETE FROM albums WHERE serial_number = $1`, serial)
	if err != nil {
		log.Printf("delete album failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete album")
		return
	}

	if tag.RowsAffected() == 0 {
		writeError(w, http.StatusNotFound, "album_not_found", "no album with that serial_number")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}

func (app *app) deleteSongHandler(w http.ResponseWriter, r *http.Request) {
	if _, err := app.rootUser(r); err != nil {
		writeAuthFailure(w, err)
		return
	}

	serial := strings.TrimSpace(chi.URLParam(r, "serial"))
	trackN, err := strconv.ParseInt(chi.URLParam(r, "track_n"), 10, 64)
	if err != nil {
		writeError(w, http.StatusBadRequest, "validation_error", "track_n must be a number")
		return
	}

	tag, err := app.db.Exec(r.Context(),
		`DELETE FROM songs
		 WHERE album_id = (SELECT id FROM albums WHERE serial_number = $1)
		   AND track_n = $2`,
		serial, trackN,
	)
	if err != nil {
		log.Printf("delete song failed: %v", err)
		writeError(w, http.StatusInternalServerError, "internal_error", "could not delete song")
		return
	}

	if tag.RowsAffected() == 0 {
		writeError(w, http.StatusNotFound, "song_not_found", "no song with that track number in this album")
		return
	}

	w.WriteHeader(http.StatusNoContent)
}
