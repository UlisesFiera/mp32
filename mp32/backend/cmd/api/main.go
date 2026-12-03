
package main

import (
	"log"
	"os"

	"mp32/internal/database"
	"mp32/internal/server"
)

func main() {
	config := server.Config{
		Addr: ":8080",
	}

	db, err := database.NewDB(os.Getenv("DATABASE_URL"))
	if err != nil {
		log.Fatal("Database initialization failed: ", err)
	}
	defer db.Close()

	log.Println("PostgreSQL connection established")

	api := server.NewApp(config, db)

	if err := api.Run(); err != nil {
		log.Printf("Server has failed to start, err: %s", err)
		os.Exit(1)
	}
}
