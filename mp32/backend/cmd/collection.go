package main

import (
	"net/http"
)

// songResponse is one song inside an album.
type songResponse struct {
	ID       int64  `json:"id"`
	Title    string `json:"title"`
	TrackN   int32  `json:"track_n"`
	Duration int32  `json:"duration"`
}

// albumResponse is one album with its songs already nested.
type albumResponse struct {
	ID      int64          `json:"id"`
	Title   string         `json:"title"`
	Creator string         `json:"creator"`
	Cover   *string        `json:"cover"`
	Songs   []songResponse `json:"songs"`
}

func (app *app) collectionHandler(w http.ResponseWriter, r *http.Request) {
	user, err := app.currentUser(r)
	if err != nil {
		writeAuthFailure(w, err)
		return
	}

	// 1. Albums that belong to this user.
	rows, err := app.db.Query(r.Context(),
		`SELECT a.id, a.title, a.creator, a.cover
		 FROM albums a
		 JOIN user_albums ua ON ua.album_id = a.id
		 WHERE ua.user_id = $1
		 ORDER BY a.title, a.id`,
		user.ID,
	)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load collection")
		return
	}
	defer rows.Close()

	albums := []albumResponse{}
	ids := []int64{}
	for rows.Next() {
		var a albumResponse
		if err := rows.Scan(&a.ID, &a.Title, &a.Creator, &a.Cover); err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error", "could not load collection")
			return
		}

		a.Songs = []songResponse{}
		albums = append(albums, a)
		ids = append(ids, a.ID)
	}
	if err := rows.Err(); err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error", "could not load collection")
		return
	}

	// 2. Every song of those albums in one query, grouped in memory afterwards.
	if len(ids) > 0 {
		songRows, err := app.db.Query(r.Context(),
			`SELECT album_id, id, title, track_n, duration
			 FROM songs
			 WHERE album_id = ANY($1)
			 ORDER BY track_n, id`,
			ids,
		)
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error", "could not load collection")
			return
		}
		defer songRows.Close()

		byAlbum := make(map[int64][]songResponse, len(ids))
		for songRows.Next() {
			var albumID int64
			var s songResponse
			if err := songRows.Scan(&albumID, &s.ID, &s.Title, &s.TrackN, &s.Duration); err != nil {
				writeError(w, http.StatusInternalServerError, "internal_error", "could not load collection")
				return
			}

			byAlbum[albumID] = append(byAlbum[albumID], s)
		}
		if err := songRows.Err(); err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error", "could not load collection")
			return
		}

		for i := range albums {
			if songs, ok := byAlbum[albums[i].ID]; ok {
				albums[i].Songs = songs
			}
		}
	}

	writeJSON(w, http.StatusOK, map[string]any{"albums": albums})
}